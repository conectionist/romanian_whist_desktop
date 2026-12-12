#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

#include "CardStringMaker.h"
#include "GameFixtures.h"

#include "engine/GameBridge.h"
#include "table/TrickItem.h"

#include <romanian_whist/GameEngine.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <thread>
#include <utility>
#include <vector>

using namespace romanian_whist;

using fixtures::StepWatcher;

namespace
{
// Both forward to tests/GameFixtures.h, which the other suites share. They stay as thin local names
// so the call sites below stay short.
Pacing instant()
{
    return fixtures::instant();
}

GameSetup buildSetup(std::optional<std::uint32_t> seed = 42u)
{
    return fixtures::buildSetup(2, seed);
}

}

TEST_CASE("pace() returns early on cancelPacing(), and does not throw", "[bridge]")
{
    // The assertion the whole shutdown path rests on. The provider has to throw, as IMoveProvider
    // has no non-throwing way to say "abandon", but pace() can return: the game thread then reaches
    // its next boundary, reads the stop flag and ends cleanly through onGameStopped().
    GameBridge bridge(std::nullopt,
                      Pacing{ std::chrono::milliseconds(30000), std::chrono::milliseconds(30000),
                              std::chrono::milliseconds(30000) });

    std::atomic<bool> returnedNormally{ false };
    std::atomic<bool> threw{ false };

    const auto started = std::chrono::steady_clock::now();

    // pace() is private, so it is driven through a callback that ends in one: onRoundScored() paces
    // for the trick dwell, 30 seconds here. onRoundComplete would not do: it does not pace, so this
    // would pass in a microsecond and test only that cancelPacing() does not crash.
    GameEngine engine;
    engine.start(buildSetup());

    std::thread worker([&]
    {
        try
        {
            bridge.onRoundScored(engine);
            returnedNormally = true;
        }
        catch(...)
        {
            threw = true;
        }
    });

    std::this_thread::sleep_for(std::chrono::milliseconds(50));

    bridge.cancelPacing();
    worker.join();

    const auto elapsed = std::chrono::steady_clock::now() - started;

    // Thrown instead, a cancel would win the race against requestStop() nearly every time, as a
    // spectator game sleeps in pace() (250ms a play, 1200ms a trick), and the clean path would not
    // run.
    REQUIRE(returnedNormally);
    REQUIRE_FALSE(threw);

    // It came back on the cancel rather than waiting out the 30-second dwell.
    REQUIRE(elapsed < std::chrono::seconds(20));
}

TEST_CASE("pace() actually waits when nothing has cancelled it", "[bridge]")
{
    // The counterweight to the tests that assert pace() comes back promptly and does not throw,
    // which a pace() that never waited would satisfy. Pacing is the difference between a watchable
    // game and cards appearing at once, and nothing else in the suite would notice it going away.
    GameEngine engine;
    engine.start(buildSetup());

    // Two dwells, not one: a lower bound alone is also met by a pace() that ignores its argument
    // and sleeps a fixed amount. The same callback at 200ms and at 0, landing on opposite sides of
    // one threshold, pins that the argument is read.
    GameBridge paced(std::nullopt,
                     Pacing{ std::chrono::milliseconds(0), std::chrono::milliseconds(0),
                             std::chrono::milliseconds(200) });

    auto started = std::chrono::steady_clock::now();
    paced.onRoundScored(engine);
    const auto waited = std::chrono::steady_clock::now() - started;

    // A short dwell and a generous split: the assertion is that it waited, not how precisely, and a
    // loaded machine must not be able to fail it.
    REQUIRE(waited >= std::chrono::milliseconds(100));

    GameBridge instantly(std::nullopt, instant());

    started = std::chrono::steady_clock::now();
    instantly.onRoundScored(engine);
    const auto immediate = std::chrono::steady_clock::now() - started;

    // The same callback, the same engine, the same publish - only the dwell
    // differs, so this is the dwell and nothing else.
    REQUIRE(immediate < std::chrono::milliseconds(100));
}

TEST_CASE("setPaused() holds pace() past its delay, and resuming releases it", "[bridge]")
{
    // The first indefinite wait in the client: the waits above come back on their own, this one
    // only when somebody says so. A close on a paused game hangs forever unless cancelPacing()
    // lands, as requestStop() cannot reach a thread inside pace().
    GameEngine engine;
    engine.start(buildSetup());

    // Instant pacing, deliberately: with a long dwell this would pass whether the pause worked or
    // not, as the wait it measures would be the beat. At zero, all the time spent in
    // onRoundScored() is the pause.
    GameBridge bridge(std::nullopt, instant());
    bridge.setPaused(true);

    std::atomic<bool> returned{ false };

    std::thread worker([&]
    {
        bridge.onRoundScored(engine);
        returned = true;
    });

    // Long enough that a pace() which ignored the flag would have finished many times over: its
    // dwell is zero.
    std::this_thread::sleep_for(fixtures::kStaysBlocked);
    // Observed here, asserted after the join. A failing `REQUIRE` unwinds, and unwinding past an
    // unjoined std::thread is std::terminate: the mutation this case catches would abort the run,
    // and every later case, instead of failing this one.
    const bool heldWhilePaused = !returned;

    const auto resumed = std::chrono::steady_clock::now();
    bridge.setPaused(false);
    worker.join();

    REQUIRE(heldWhilePaused);
    REQUIRE(returned);

    // It came back on the resume rather than at some later moment of its own, which is what says
    // the resume is the thing that released it.
    REQUIRE(std::chrono::steady_clock::now() - resumed < std::chrono::seconds(5));
}

TEST_CASE("A pace entered while paused takes no dwell after the release", "[bridge]")
{
    // Cannot use instant(): at a zero dwell it passes with or without the guard in
    // pace(). The dwell is 3 * kStaysBlocked, and what is left of it at the release
    // must not be waited out.
    GameEngine engine;
    engine.start(buildSetup());

    GameBridge bridge(std::nullopt,
                      Pacing{ std::chrono::milliseconds(0), std::chrono::milliseconds(0),
                              3 * fixtures::kStaysBlocked });
    bridge.setPaused(true);

    std::atomic<bool> returned{ false };
    std::atomic<bool> scored{ false };

    // No context object, so the handler runs on the worker thread and needs no event loop.
    QObject::connect(&bridge, &GameBridge::roundScored, [&scored] { scored = true; });

    std::thread worker([&]
    {
        bridge.onRoundScored(engine);
        returned = true;
    });

    // roundScored fires just before pace(). A worker that starts late would reach pace() after
    // the release, see no pause and take the whole dwell, failing a correct bridge.
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(5);
    while(!scored && std::chrono::steady_clock::now() < deadline)
        std::this_thread::sleep_for(std::chrono::milliseconds(10));

    const bool roundScored = scored;

    // Comfortably inside the dwell, so a bridge that skipped the hold instead of the dwell fails
    // here rather than passing on a technicality.
    std::this_thread::sleep_for(fixtures::kStaysBlocked);
    // Observed here, asserted after the join: a `REQUIRE` that unwinds past an unjoined std::thread
    // is std::terminate, so the mutation this case catches would abort the run.
    const bool heldWhilePaused = !returned;

    const auto resumed = std::chrono::steady_clock::now();
    bridge.setPaused(false);
    worker.join();
    const auto afterRelease = std::chrono::steady_clock::now() - resumed;

    REQUIRE(roundScored);
    REQUIRE(heldWhilePaused);

    // A pace() that waited the dwell out would leave about 2 * kStaysBlocked after the
    // release. One is loose enough for a loaded machine, and tight enough that two thirds
    // of the dwell cannot hide in it.
    REQUIRE(afterRelease < fixtures::kStaysBlocked);
}

TEST_CASE("cancelPacing() releases a paused pace(), and still does not throw", "[bridge]")
{
    // requestStop() cannot reach a thread inside pace(): the engine reads that flag at boundaries.
    // A paused pace() has no timeout either, so cancelPacing() alone ends it, and calling it
    // unconditionally from GameController::stop() keeps a close from hanging in thread.wait().
    GameEngine engine;
    engine.start(buildSetup());

    GameBridge bridge(std::nullopt, instant());
    bridge.setPaused(true);

    std::atomic<bool> returnedNormally{ false };
    std::atomic<bool> threw{ false };

    std::thread worker([&]
    {
        try
        {
            bridge.onRoundScored(engine);
            returnedNormally = true;
        }
        catch(...)
        {
            threw = true;
        }
    });

    // Observed rather than asserted: a `REQUIRE` here would unwind past an unjoined std::thread,
    // which is std::terminate.
    std::this_thread::sleep_for(fixtures::kStaysBlocked);
    const bool heldWhilePaused = !returnedNormally && !threw;

    // Not setPaused(false): a close does not have to know the game was paused. stop() calls this
    // and nothing else, and it is enough.
    bridge.cancelPacing();

    // Bounded, with a rescue. If the paused wait forgot the cancel, written `[this]{ return
    // !pacingPaused; }`, the cancel above releases nothing and join() would hang the whole suite
    // instead of failing this assertion.
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(5);
    while(!returnedNormally && !threw && std::chrono::steady_clock::now() < deadline)
        std::this_thread::sleep_for(std::chrono::milliseconds(10));

    const bool cancelReleasedIt = returnedNormally || threw;

    // The rescue is setPaused(false), not another cancel, which is what is broken: lifting the
    // pause is the one thing that still ends the wait, so the failure can print.
    if(!cancelReleasedIt)
        bridge.setPaused(false);

    worker.join();

    REQUIRE(heldWhilePaused);
    REQUIRE(cancelReleasedIt);
    // Non-throwing too: a pace() that threw would take the clean shutdown path away on the one path
    // a player reaches by pausing and then closing the window.
    REQUIRE(returnedNormally);
    REQUIRE_FALSE(threw);
}

TEST_CASE("A resumed game is not still paused at its next beat", "[bridge]")
{
    // The counterweight: the two tests above would pass against a setPaused() that latched on its
    // first true and cleared on its first false, or consulted the flag only once. This pins that
    // the flag is read at every wait, so a game paused and resumed paces normally.
    GameEngine engine;
    engine.start(buildSetup());

    GameBridge bridge(std::nullopt, instant());

    bridge.setPaused(true);
    bridge.setPaused(false);

    const auto started = std::chrono::steady_clock::now();
    bridge.onRoundScored(engine);
    const auto elapsed = std::chrono::steady_clock::now() - started;

    // On the test's own thread, with nothing standing by to release it: a pace() still holding the
    // pause would deadlock here rather than fail, so the timeout is the suite's, not an
    // assertion's. There is no way to observe that it did not block except by not blocking.
    REQUIRE(elapsed < std::chrono::seconds(5));
}

TEST_CASE("A bot is given a beat before it is asked for a card", "[bridge]")
{
    // The beat that makes the seat on turn visible: onCardRequested publishes the frame naming who
    // is thinking and onCardPlayed supersedes it within a millisecond, so without this wait that
    // frame is never seen. The other pacing tests drive onRoundScored and would stay green.
    GameBridge bridge(std::nullopt,
                      Pacing{ std::chrono::milliseconds(0), std::chrono::milliseconds(200),
                              std::chrono::milliseconds(0) });

    GameEngine engine;
    engine.start(buildSetup());

    const auto started = std::chrono::steady_clock::now();
    bridge.onCardRequested(engine, Seat{ 0u });
    const auto elapsed = std::chrono::steady_clock::now() - started;

    REQUIRE(elapsed >= std::chrono::milliseconds(100));
}

TEST_CASE("The human is not made to wait before being asked for a card", "[bridge]")
{
    // Their own deliberation is the pause. Pacing before the prompt would only
    // delay the prompt, which is the one thing a player is waiting for.
    GameBridge bridge(Seat{ 0u }, Pacing{ std::chrono::seconds(30), std::chrono::seconds(30),
                                          std::chrono::seconds(30) });

    GameEngine engine;
    engine.start(buildSetup());

    const auto started = std::chrono::steady_clock::now();
    bridge.onCardRequested(engine, Seat{ 0u });
    const auto elapsed = std::chrono::steady_clock::now() - started;

    REQUIRE(elapsed < std::chrono::seconds(5));
}

TEST_CASE("The frames after a card and after a round take no dwell of their own", "[bridge]")
{
    // Where the pacing is not, as assertions: no other test in this file notices it. Thirty seconds
    // apiece, so a wait that came back would not be mistaken for a slow machine.
    GameBridge bridge(std::nullopt, Pacing{ std::chrono::seconds(30), std::chrono::seconds(30),
                                            std::chrono::seconds(30) });

    GameEngine engine;
    engine.start(buildSetup());

    const auto started = std::chrono::steady_clock::now();

    // onCardPlayed: the beat belongs to onCardRequested. Pacing here too would spend two per card,
    // the second on a table unchanged since the first, as the next frame is the next seat's
    // request.
    bridge.onCardPlayed(engine, Seat{ 0u }, Card(Rank::Ace, Suit::Spades));

    // onRoundComplete: the dwell belongs to onRoundScored, the last callback naming the round just
    // scored. Paced here it would land on the next round before its deal: no trump, no bets,
    // nothing to read.
    bridge.onRoundComplete(engine);

    const auto elapsed = std::chrono::steady_clock::now() - started;

    REQUIRE(elapsed < std::chrono::seconds(5));
}

TEST_CASE("cancelPacing() latches, so later waits do not block either", "[bridge]")
{
    // A close cancels once, but the game thread may pass through several more paced callbacks
    // before it reaches a boundary that reads the stop flag. Every one of those has to fall
    // straight through, or the close waits out a dwell per callback.
    GameBridge bridge(std::nullopt,
                      Pacing{ std::chrono::milliseconds(30000), std::chrono::milliseconds(30000),
                              std::chrono::milliseconds(30000) });

    GameEngine engine;
    engine.start(buildSetup());

    bridge.cancelPacing();

    const auto started = std::chrono::steady_clock::now();

    bridge.onRoundScored(engine);
    bridge.onRoundScored(engine);
    bridge.onRoundScored(engine);

    const auto elapsed = std::chrono::steady_clock::now() - started;

    REQUIRE(elapsed < std::chrono::seconds(5));
}

TEST_CASE("Every publishing callback emits a snapshot the GUI thread owns", "[bridge]")
{
    // The engine has no locking, so what crosses to the GUI thread is a value, never a reference
    // into the engine. The shared_ptr is to a const snapshot, so two threads cannot hold the same
    // mutable one.
    GameBridge bridge(std::nullopt, instant());

    std::vector<std::shared_ptr<const GameSnapshot>> seen;
    QObject::connect(&bridge, &GameBridge::stateChanged,
                     [&seen](std::shared_ptr<const GameSnapshot> snapshot)
    { seen.push_back(std::move(snapshot)); });

    GameEngine engine;
    engine.addObserver(&bridge);
    engine.start(buildSetup());
    engine.run();

    REQUIRE_FALSE(seen.empty());

    for(const auto& snapshot : seen)
    {
        REQUIRE(snapshot != nullptr);
        REQUIRE(snapshot->seats.size() == 2);
    }

    // The first one is onGameStarted's, which fires before the deal.
    REQUIRE(seen.front()->roundNumber == 1);
    REQUIRE_FALSE(seen.front()->hasTrump);

    // A spectator game names no human seat, so no hand is ever filled.
    for(const auto& snapshot : seen)
        REQUIRE(snapshot->humanSeat == -1);
}

TEST_CASE("The bridge fills the seats' open cards only when told to", "[bridge]")
{
    for(const bool open : { false, true })
    {
        INFO("open hands " << open);

        GameBridge bridge(std::nullopt, instant());
        bridge.setOpenHands(open);

        std::vector<std::shared_ptr<const GameSnapshot>> seen;
        QObject::connect(&bridge, &GameBridge::stateChanged,
                         [&seen](std::shared_ptr<const GameSnapshot> snapshot)
        { seen.push_back(std::move(snapshot)); });

        GameEngine engine;
        engine.addObserver(&bridge);
        engine.start(buildSetup());
        engine.run();

        REQUIRE_FALSE(seen.empty());

        bool sawCards = false;

        for(const auto& snapshot : seen)
        {
            REQUIRE(snapshot->openHands == open);

            for(const SeatView& seat : snapshot->seats)
            {
                REQUIRE(seat.openHand.size() == (open ? seat.cardsLeft : 0u));
                sawCards = sawCards || !seat.openHand.empty();
            }
        }

        REQUIRE(sawCards == open);
    }
}

TEST_CASE("Every snapshot carries each seat's gender and face from its profile", "[bridge]")
{
    // The engine knows only names, so the gender and the avatar reach a seat from the deal's
    // profiles, seat i from profile i, on every snapshot and not only the first.
    using Seen = std::pair<Gender, std::string>;

    const auto genders = [](std::vector<PlayerProfile> profiles)
    {
        GameBridge bridge(std::nullopt, instant());
        bridge.setProfiles(std::move(profiles));

        std::vector<std::vector<Seen>> seen;
        QObject::connect(&bridge, &GameBridge::stateChanged,
                         [&seen](std::shared_ptr<const GameSnapshot> snapshot)
        {
            std::vector<Seen> seats;

            for(const SeatView& seat : snapshot->seats)
                seats.emplace_back(seat.gender, seat.avatar);

            seen.push_back(std::move(seats));
        });

        GameEngine engine;
        engine.addObserver(&bridge);
        engine.start(buildSetup());
        engine.run();

        return seen;
    };

    SECTION("each seat as its profile says")
    {
        // Seat 1 Female, against SeatView's Male, so a bridge that stamped
        // nothing fails.
        const auto seen = genders({ { "Ana", Gender::Male, "man-hat-mustache" },
                                    { "Bogdan", Gender::Female, "woman-long-red-hair" } });

        REQUIRE_FALSE(seen.empty());

        for(const auto& seats : seen)
            REQUIRE(seats
                    == std::vector<Seen>{ { Gender::Male, "man-hat-mustache" },
                                          { Gender::Female, "woman-long-red-hair" } });
    }

    SECTION("a seat without a profile keeps the default")
    {
        const auto seen = genders({ { "Ana", Gender::Female, "woman-long-brown-hair" } });

        REQUIRE_FALSE(seen.empty());

        for(const auto& seats : seen)
            REQUIRE(seats
                    == std::vector<Seen>{ { Gender::Female, "woman-long-brown-hair" },
                                          { Gender::Male, "" } });
    }
}

TEST_CASE("A game that ends on its own reports winners, not a first row", "[bridge]")
{
    // getWinners() rather than standings.front(): a drawn game has more than one winner, and
    // reading the first row quietly names one of them.
    GameBridge bridge(std::nullopt, instant());

    std::vector<Standing> standings;
    std::vector<Standing> winners;
    int gameOverCount = 0;
    int stoppedCount = 0;

    QObject::connect(&bridge, &GameBridge::gameOver,
                     [&](std::vector<Standing> s, std::vector<Standing> w)
    {
        standings = std::move(s);
        winners = std::move(w);
        gameOverCount++;
    });

    QObject::connect(&bridge, &GameBridge::gameStopped, [&] { stoppedCount++; });

    GameEngine engine;
    engine.addObserver(&bridge);
    engine.start(buildSetup());
    engine.run();

    REQUIRE(gameOverCount == 1);

    // onGameStopped fires instead of onGameOver, never alongside it.
    REQUIRE(stoppedCount == 0);

    REQUIRE(standings.size() == 2);
    REQUIRE_FALSE(winners.empty());

    // Whoever won is on the top score, and holds first place.
    for(const Standing& winner : winners)
    {
        REQUIRE(winner.place == 1);
        REQUIRE(winner.score == standings.front().score);
    }
}

TEST_CASE("The round result reports the round it was scored in", "[bridge]")
{
    // roundScored carries a payload because the engine keeps only the current round's score, and
    // committing clears it. It is built in onRoundScored(), the last callback where
    // getCurrentRoundIndex() names that round; by onRoundComplete() it would name the next.
    GameEngine engine;
    // Driven through a real seeded game rather than a hand-built engine, so the numbers are the
    // engine's own.
    engine.start(fixtures::buildSetup(2, 42u));

    GameBridge bridge(std::nullopt, instant());

    std::vector<RoundResult> results;
    QObject::connect(&bridge, &GameBridge::roundScored,
                     [&results](RoundResult result) { results.push_back(std::move(result)); });

    engine.addObserver(&bridge);
    engine.run();

    REQUIRE_FALSE(results.empty());
    REQUIRE(results.size() == engine.getRoundCount());

    // One per round, in order, each naming its own. A result built one callback later would be off
    // by one everywhere but the last round, where the index does not advance, so it would hide
    // there.
    for(std::size_t i = 0; i < results.size(); i++)
    {
        INFO("result " << i);
        REQUIRE(results[i].roundNumber == i + 1);
        REQUIRE(results[i].roundCount == engine.getRoundCount());
        REQUIRE(results[i].trickCount
                == engine.getRound(static_cast<unsigned int>(i)).getTrickCount());
        REQUIRE(results[i].roundType
                == engine.getRound(static_cast<unsigned int>(i)).getRoundType());
        REQUIRE(results[i].seats.size() == engine.getPlayerCount());
    }
}

TEST_CASE("The round result carries the score and the total it is not yet in", "[bridge]")
{
    // Inside this callback getRoundScore() is what the round was worth and getTotalScore() is the
    // committed total it has not been folded into, as IGameObserver.h says, so the projection is
    // their sum: a client reading one for the other is wrong on every row of every sheet.
    GameEngine engine;
    engine.start(fixtures::buildSetup(2, 42u));

    GameBridge bridge(std::nullopt, instant());

    std::vector<RoundResult> results;
    QObject::connect(&bridge, &GameBridge::roundScored,
                     [&results](RoundResult result) { results.push_back(std::move(result)); });

    engine.addObserver(&bridge);
    engine.run();

    REQUIRE(results.size() > 1);

    // The first round starts from nothing committed.
    for(const RoundSeatResult& seat : results.front().seats)
        REQUIRE(seat.totalScore == 0);

    // A running total across the game, which makes this a test of the split rather than of
    // arithmetic: each round's totalScore must equal the previous round's projection.
    for(std::size_t i = 1; i < results.size(); i++)
    {
        for(std::size_t s = 0; s < results[i].seats.size(); s++)
        {
            const RoundSeatResult& now = results[i].seats[s];
            const RoundSeatResult& before = results[i - 1].seats[s];

            INFO("round " << i + 1 << ", seat " << now.name);
            REQUIRE(now.totalScore == before.totalScore + before.roundScore);
        }
    }

    // And the last projection is the score the game actually ends on, which ties
    // the whole chain to something outside it.
    for(const Standing& standing : engine.getStandings())
    {
        const RoundSeatResult& last = results.back().seats.at(standing.seat.index);

        INFO("final standing for " << standing.name);
        REQUIRE(last.totalScore + last.roundScore == standing.score);
    }
}

TEST_CASE("The round result says whether the next round counts for streaks", "[bridge]")
{
    // The one field no snapshot could carry, hence RoundResult. One-card rounds count for neither
    // direction of a streak, so the sheet's warning that a fifth costs 10 is wrong when the next
    // round deals one card, and only the game thread can ask getRound(index + 1).
    GameEngine engine;
    engine.start(fixtures::buildSetup(2, 42u));

    GameBridge bridge(std::nullopt, instant());

    std::vector<RoundResult> results;
    QObject::connect(&bridge, &GameBridge::roundScored,
                     [&results](RoundResult result) { results.push_back(std::move(result)); });

    engine.addObserver(&bridge);
    engine.run();

    REQUIRE(results.size() == engine.getRoundCount());

    for(std::size_t i = 0; i < results.size(); i++)
    {
        const bool isLast = i + 1 == results.size();

        INFO("round " << i + 1 << " of " << results.size());

        if(isLast)
        {
            // No next round to count. The default schedule ends with a Forehead and a Hidden round,
            // both one card, so a version that read this off the current round would also answer
            // false here, which is why the loop below matters more than this line.
            REQUIRE_FALSE(results[i].nextRoundCountsForStreaks);
            continue;
        }

        const unsigned int nextCards =
            engine.getRound(static_cast<unsigned int>(i) + 1).getTrickCount();

        REQUIRE(results[i].nextRoundCountsForStreaks == (nextCards != 1));
    }

    // And both answers occur in this schedule, so the loop above cannot pass by the field being
    // constant. A 1-8-1 game opens with one-card rounds and climbs, so it has both.
    const auto counts = [&results](bool value)
    {
        return std::count_if(results.begin(), results.end(), [value](const RoundResult& r)
        { return r.nextRoundCountsForStreaks == value; });
    };

    REQUIRE(counts(true) > 0);
    REQUIRE(counts(false) > 0);
}

TEST_CASE("A stopped game reports gameStopped and never gameOver", "[bridge]")
{
    // What a window closed mid-game produces. A client that only handles
    // onGameOver() is silent on the exact path it was written for.
    GameBridge bridge(std::nullopt, instant());

    int gameOverCount = 0;
    int stoppedCount = 0;

    QObject::connect(&bridge, &GameBridge::gameOver,
                     [&](std::vector<Standing>, std::vector<Standing>) { gameOverCount++; });
    QObject::connect(&bridge, &GameBridge::gameStopped, [&] { stoppedCount++; });

    GameEngine engine;
    engine.addObserver(&bridge);
    engine.start(buildSetup());

    // Requested before run(), so it is honoured at the first boundary rather
    // than racing the schedule.
    engine.requestStop();
    engine.run();

    REQUIRE(stoppedCount == 1);
    REQUIRE(gameOverCount == 0);
}

TEST_CASE("The round type is cached for the provider, which cannot read it itself", "[bridge]")
{
    // PlayContext carries no roundType the way BetContext does, so this cache is the only way
    // playCard() learns of a blind round. The hand size cannot tell either: a Normal 1-trick
    // round looks like a Forehead one.
    GameBridge bridge(std::nullopt, instant());

    // Fresh bridges report Normal, which is the right default for a game that
    // has not started.
    REQUIRE(bridge.currentRoundType() == RoundType::Normal);

    GameEngine engine;

    GameSetup setup = buildSetup();
    setup.all1GamesAreForehead = true;
    engine.start(std::move(setup));

    bridge.onRoundStarted(engine);

    REQUIRE(bridge.currentRoundType() == RoundType::Forehead);
    REQUIRE(engine.getCurrentRoundTrickCount() == 1);
}

TEST_CASE("A Forehead round you play in holds at its start, before anyone bids", "[bridge]")
{
    // Held in onRoundStarted() itself: the next beat is after the first bid, so a hold that waited
    // for it would let a bot ahead of you bid under the notice.
    GameEngine engine;

    GameSetup setup = buildSetup();
    setup.all1GamesAreForehead = true;
    engine.start(std::move(setup));

    GameBridge bridge(Seat{ 0u }, instant());
    bridge.setHoldsForeheadRounds(true);

    std::atomic<int> frames{ 0 };
    std::atomic<int> notices{ 0 };
    QObject::connect(&bridge, &GameBridge::stateChanged,
                     [&frames](const std::shared_ptr<const GameSnapshot>&) { frames++; });
    QObject::connect(&bridge, &GameBridge::foreheadRoundHeld, [&notices] { notices++; });

    // The notice's "OK" ends the hold, and so does a stop, which can come while it is up.
    const bool byOk = GENERATE(true, false);

    std::atomic<bool> returned{ false };

    std::thread worker([&]
    {
        bridge.onRoundStarted(engine);
        returned = true;
    });

    // Observed rather than asserted: a `REQUIRE` here would unwind past an unjoined std::thread.
    std::this_thread::sleep_for(fixtures::kStaysBlocked);
    const bool held = !returned;
    const int framesHeld = frames;
    const int noticesHeld = notices;

    if(byOk)
        bridge.releaseForeheadRound();
    else
        bridge.cancelPacing();

    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(5);
    while(!returned && std::chrono::steady_clock::now() < deadline)
        std::this_thread::sleep_for(std::chrono::milliseconds(10));

    const bool ended = returned;

    // The rescue is the other way out, so that a failure prints instead of hanging the suite.
    if(!ended && byOk)
        bridge.cancelPacing();
    else if(!ended)
        bridge.releaseForeheadRound();

    worker.join();

    // The round's frame and then word of the hold, so the window has the table to show it over.
    REQUIRE(held);
    REQUIRE(framesHeld == 1);
    REQUIRE(noticesHeld == 1);
    REQUIRE(ended);
}

TEST_CASE("No other round holds at its start", "[bridge]")
{
    // A Normal round, a spectator's Forehead round, and a game whose window shows no notice: the
    // controller's own tests play the last kind, and nothing there would release a hold.
    const int which = GENERATE(0, 1, 2);

    GameEngine engine;

    GameSetup setup = buildSetup();
    setup.all1GamesAreForehead = which != 0;
    engine.start(std::move(setup));

    GameBridge bridge(which == 1 ? std::optional<Seat>() : std::optional<Seat>(Seat{ 0u }),
                      instant());
    bridge.setHoldsForeheadRounds(which != 2);

    std::atomic<int> notices{ 0 };
    QObject::connect(&bridge, &GameBridge::foreheadRoundHeld, [&notices] { notices++; });

    std::atomic<bool> returned{ false };

    std::thread worker([&]
    {
        bridge.onRoundStarted(engine);
        returned = true;
    });

    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(5);
    while(!returned && std::chrono::steady_clock::now() < deadline)
        std::this_thread::sleep_for(std::chrono::milliseconds(10));

    const bool byItself = returned;

    if(!byItself)
        bridge.cancelPacing();

    worker.join();

    REQUIRE(byItself);
    REQUIRE(notices == 0);
}

TEST_CASE("Every snapshot names the seat on turn, or nobody", "[bridge]")
{
    // The other half of what refreshFromEngine() leaves to the caller: GameEngine models whose turn
    // it is, with the meaning of the snapshot's -1, so publish() asks rather than tracks. Checked
    // over a real schedule, as callbacks driven by hand leave the engine's own activeSeat empty.
    GameBridge bridge(std::nullopt, instant());

    // The field is checked, not turnChanged(): that announces a turn starting, and half the frames
    // below have nobody on turn, which it has no way to express.
    std::shared_ptr<const GameSnapshot> latest;
    QObject::connect(&bridge, &GameBridge::stateChanged,
                     [&latest](std::shared_ptr<const GameSnapshot> snapshot)
    { latest = std::move(snapshot); });

    // Records rather than asserts: a `REQUIRE` here would throw through the engine's dispatch guard
    // mid-walk, for a failure that reads just as well after run() returns.
    class ActiveSeatChecker : public IGameObserver
    {
    public:
        explicit ActiveSeatChecker(const std::shared_ptr<const GameSnapshot>& _latest)
            : latest(_latest)
        {
        }

        void onGameStarted(const GameEngine& e) override { check(e); }
        void onRoundStarted(const GameEngine& e) override { check(e); }
        void onBetRequested(const GameEngine& e, Seat) override { check(e); }
        void onBetPlaced(const GameEngine& e, Seat, unsigned int) override { check(e); }
        void onBettingComplete(const GameEngine& e) override { check(e); }
        void onTrickStarted(const GameEngine& e, unsigned int, Seat) override { check(e); }
        void onCardRequested(const GameEngine& e, Seat) override { check(e); }
        void onCardPlayed(const GameEngine& e, Seat, const Card&) override { check(e); }
        void onTrickWon(const GameEngine& e, Seat, unsigned int) override { check(e); }
        void onRoundScored(const GameEngine& e) override { check(e); }
        void onRoundComplete(const GameEngine& e) override { check(e); }
        void onGameOver(const GameEngine& e) override { check(e); }

        // Deliberately not onGameStopped: it is the one callback that publishes
        // nothing, so the latest snapshot there belongs to some earlier frame. A
        // game run to the end never reaches it anyway.

        unsigned int frames = 0;
        unsigned int disagreed = 0;
        bool sawSeat = false;
        bool sawNobody = false;

    private:
        void check(const GameEngine& engine)
        {
            const std::optional<Seat> active = engine.getActiveSeat();
            const int expected = active ? static_cast<int>(active->index) : -1;

            ++frames;

            if(!latest || latest->activeSeat != expected)
                ++disagreed;

            if(expected == -1)
                sawNobody = true;
            else
                sawSeat = true;
        }

        const std::shared_ptr<const GameSnapshot>& latest;
    };

    ActiveSeatChecker checker(latest);

    GameEngine engine;
    // After the bridge, so the latest snapshot is this callback's own: addObserver() pushes back
    // and each notification walks the list front to back, so the bridge has already published.
    engine.addObserver(&bridge);
    engine.addObserver(&checker);
    engine.start(buildSetup());
    engine.run();

    REQUIRE(checker.frames > 0);
    REQUIRE(checker.disagreed == 0);

    // Both halves, so the test cannot pass by saying "nobody" to everything -
    // which is exactly what a publish() that stopped filling the field would do.
    REQUIRE(checker.sawSeat);
    REQUIRE(checker.sawNobody);
}

TEST_CASE("The lead rhombus marks the seat the engine has leading, across a real game", "[bridge]")
{
    // trickitem::leadSeat() reads the snapshot's phase, the trick's first entry and the engine's
    // leader. Whether that is right depends on the bridge's frames, so it is checked over a whole
    // schedule.
    GameBridge bridge(std::nullopt, instant());

    std::shared_ptr<const GameSnapshot> latest;
    QObject::connect(&bridge, &GameBridge::stateChanged,
                     [&latest](std::shared_ptr<const GameSnapshot> snapshot)
    { latest = std::move(snapshot); });

    // After the bridge, so the latest snapshot is this callback's own: observers are called in
    // registration order, so the bridge has already published.
    class LeadChecker : public IGameObserver
    {
    public:
        explicit LeadChecker(const std::shared_ptr<const GameSnapshot>& _latest) : latest(_latest)
        {
        }

        // Every bidding frame marks nobody, most of all the last onBetPlaced's, where every bet is
        // in, the table is empty and the last bidder is still on turn.
        void onBetRequested(const GameEngine&, Seat) override { checkNone(); }
        void onBetPlaced(const GameEngine&, Seat, unsigned int) override { checkNone(); }

        void onBettingComplete(const GameEngine&) override
        {
            // Play has begun, so this frame has to mark the leader - not skip it.
            if(!latest || !trickitem::leadSeat(*latest))
                ++wrong;

            checkEmpty();
        }

        void onTrickStarted(const GameEngine&, unsigned int, Seat) override { checkEmpty(); }
        void onCardRequested(const GameEngine&, Seat) override { checkEmpty(); }

        // Once a round's play is over nobody is marked, though its last trick is still on the table
        // and the engine's leader still names somebody.
        void onRoundScored(const GameEngine&) override { checkNone(); }
        void onRoundComplete(const GameEngine&) override { checkNone(); }
        void onGameOver(const GameEngine&) override { checkNone(); }

        unsigned int marked = 0;
        unsigned int unmarked = 0;
        unsigned int wrong = 0;

    private:
        void checkEmpty()
        {
            if(!latest || !latest->table.empty())
                return;

            const std::optional<unsigned int> lead = trickitem::leadSeat(*latest);

            if(!lead)
                return;

            ++marked;

            // From onBettingComplete on, with nothing on the table, the mark is the seat the engine
            // will have lead: snapshot.leadSeat is getTrickLeaderSeat() then.
            if(*lead != latest->leadSeat)
                ++wrong;
        }

        void checkNone()
        {
            if(!latest)
                return;

            ++unmarked;

            if(trickitem::leadSeat(*latest))
                ++wrong;
        }

        const std::shared_ptr<const GameSnapshot>& latest;
    };

    LeadChecker checker(latest);

    GameEngine engine;
    engine.addObserver(&bridge);
    engine.addObserver(&checker);
    engine.start(fixtures::buildSetup(4));
    engine.run();

    // Some frame had to mark a leader before a card was down, and some had to mark
    // nobody, or this checked nothing: every trick's lead request is one, and every
    // bid the other.
    REQUIRE(checker.marked > 0);
    REQUIRE(checker.unmarked > 0);
    REQUIRE(checker.wrong == 0);
}

// The menu bar's Settings apply the bot speed to the game in play, so setPacing() must take effect
// mid-game. Driven through onRoundScored(), whose dwell is the longest beat there is.
TEST_CASE("setPacing() cuts short a beat already under way", "[bridge]")
{
    // A dwell of thirty seconds, changed to nothing a moment in. A pace() that read its length
    // once, on the way in, would sit the thirty out; one that works its deadline out again on the
    // wake setPacing() sends comes back now.
    GameEngine engine;
    engine.start(buildSetup());

    GameBridge bridge(std::nullopt,
                      Pacing{ std::chrono::milliseconds(30000), std::chrono::milliseconds(30000),
                              std::chrono::milliseconds(30000) });

    std::atomic<bool> returned{ false };

    std::thread worker([&]
    {
        bridge.onRoundScored(engine);
        returned = true;
    });

    // Observed here, asserted after the join: a `REQUIRE` that unwinds past an unjoined thread is
    // std::terminate.
    std::this_thread::sleep_for(fixtures::kStaysBlocked);
    const bool stillWaiting = !returned;

    // Taken here and not before the watch, so a longer watch does not use up the
    // rescue deadline or the elapsed bound.
    const auto started = std::chrono::steady_clock::now();

    bridge.setPacing(instant());

    // Bounded, with a rescue only if the change does not land: a cancel ends the dwell either way,
    // so a failure is a failed assertion, not a thirty-second hang. Polled, so a pass does not wait
    // out the rescue's five seconds, as a thread that always slept them would.
    const auto deadline = started + std::chrono::seconds(5);
    while(!returned && std::chrono::steady_clock::now() < deadline)
        std::this_thread::sleep_for(std::chrono::milliseconds(10));

    const auto elapsed = std::chrono::steady_clock::now() - started;

    if(!returned)
        bridge.cancelPacing();

    worker.join();

    REQUIRE(stillWaiting);
    REQUIRE(returned);
    REQUIRE(elapsed < std::chrono::seconds(3));
}

TEST_CASE("setPacing() lengthens the beats that follow", "[bridge]")
{
    // The other direction: a bridge built instant takes no dwell, and one slowed afterwards takes
    // the new one, so the change is read, not merely accepted.
    GameEngine engine;
    engine.start(buildSetup());

    GameBridge bridge(std::nullopt, instant());

    auto started = std::chrono::steady_clock::now();
    bridge.onRoundScored(engine);
    REQUIRE(std::chrono::steady_clock::now() - started < std::chrono::milliseconds(100));

    bridge.setPacing(Pacing{ std::chrono::milliseconds(0), std::chrono::milliseconds(0),
                             std::chrono::milliseconds(200) });

    started = std::chrono::steady_clock::now();
    bridge.onRoundScored(engine);
    REQUIRE(std::chrono::steady_clock::now() - started >= std::chrono::milliseconds(100));
}

TEST_CASE("setPacing() turns the wait after each round on for the next round", "[bridge]")
{
    // Settings' "Wait for me after each round", turned on mid-game: the bridge holds itself at the
    // next result, as a game dealt with it on does, because its queued signal would reach the
    // window after a zero-dwell game thread had passed the wait.
    GameEngine engine;
    engine.start(buildSetup());

    GameBridge bridge(std::nullopt, instant());

    Pacing waiting = instant();
    waiting.waitAfterEachRound = true;
    bridge.setPacing(waiting);

    std::atomic<bool> returned{ false };

    std::thread worker([&]
    {
        bridge.onRoundScored(engine);
        returned = true;
    });

    // Every delay is zero, so anything still inside onRoundScored() after this
    // long is held.
    std::this_thread::sleep_for(fixtures::kStaysBlocked);
    const bool held = !returned;

    // The window's Continue.
    bridge.setPaused(false);
    worker.join();

    REQUIRE(held);
    REQUIRE(returned);
}

TEST_CASE("The round result says whether the bridge held the game for it", "[bridge]")
{
    // The result carries the round wait the bridge acted on, read once. Without it the window would
    // decide whether its sheet is holding from its own copy of the setting, a second copy that
    // Settings has to keep in step mid-game.
    GameEngine engine;
    engine.start(buildSetup());

    GameBridge bridge(std::nullopt, instant());

    std::vector<RoundResult> results;
    QObject::connect(&bridge, &GameBridge::roundScored,
                     [&results](RoundResult result) { results.push_back(std::move(result)); });

    // Unwaited: every delay is zero, so this returns at once, and held nothing.
    bridge.onRoundScored(engine);

    REQUIRE(results.size() == 1);
    REQUIRE_FALSE(results.back().held);

    // Waited, turned on the way Settings does it.
    Pacing waiting = instant();
    waiting.waitAfterEachRound = true;
    bridge.setPacing(waiting);

    std::atomic<bool> returned{ false };

    std::thread worker([&]
    {
        bridge.onRoundScored(engine);
        returned = true;
    });

    std::this_thread::sleep_for(fixtures::kStaysBlocked);
    const bool heldThread = !returned;

    // The window's Continue.
    bridge.setPaused(false);
    worker.join();

    REQUIRE(heldThread);
    REQUIRE(results.size() == 2);
    REQUIRE(results.back().held);
}

namespace
{
// A callback run on a thread of its own, as the game thread runs it, so that a hold can be watched
// from the test thread. On the way out it cancels the bridge's holds and joins, so a failed check
// that unwinds past a held callback does not hang the suite.
class OnGameThread
{
public:
    OnGameThread(GameBridge& _bridge, std::function<void()> work)
        : bridge(_bridge),
          thread([this, work = std::move(work)]
    {
        work();
        done = true;
    })
    {
    }

    ~OnGameThread()
    {
        bridge.cancelPacing();
        thread.join();
    }

    [[nodiscard]] bool returned() const { return done; }

    // Returns false on timeout rather than hanging.
    bool awaitReturn(std::chrono::milliseconds within = std::chrono::seconds(5))
    {
        const auto deadline = std::chrono::steady_clock::now() + within;

        while(!done && std::chrono::steady_clock::now() < deadline)
            std::this_thread::sleep_for(std::chrono::milliseconds(1));

        return done;
    }

private:
    GameBridge& bridge;
    std::atomic<bool> done{ false };
    std::thread thread;
};
}

TEST_CASE("A game that is not stepped raises no step and holds nowhere", "[bridge][step]")
{
    GameEngine engine;
    engine.start(buildSetup());

    GameBridge bridge(Seat{ 0u }, instant());
    StepWatcher watcher(bridge);

    OnGameThread worker(bridge, [&] { bridge.onRoundComplete(engine); });

    REQUIRE(worker.awaitReturn());
    REQUIRE(watcher.count() == 0);

    // Nothing was held, so there is nothing to release.
    REQUIRE_FALSE(bridge.releaseStep());
}

TEST_CASE("Each of the thirteen callbacks ends in its own step", "[bridge][step]")
{
    // A callback that forgot its step would be silent in a game, where the next one holds
    // instead: the coach would then be a step behind for the rest of the game.
    GameEngine engine;
    engine.start(buildSetup());

    GameBridge bridge(Seat{ 0u }, instant());
    bridge.setStepped(true);

    StepWatcher watcher(bridge);
    watcher.releaseAtOnce();

    const Seat seat{ 1u };
    const Card card(Rank::Ace, Suit::Clubs);
    const unsigned int trick = engine.getCurrentTrickNumber();

    bridge.onGameStarted(engine);
    bridge.onRoundStarted(engine);
    bridge.onBetRequested(engine, seat);
    bridge.onBetPlaced(engine, seat, 0u);
    bridge.onBettingComplete(engine);
    bridge.onTrickStarted(engine, 4u, seat);
    bridge.onCardRequested(engine, seat);
    bridge.onCardPlayed(engine, seat, card);
    bridge.onTrickWon(engine, seat, 4u);
    bridge.onRoundScored(engine);
    bridge.onRoundComplete(engine);
    bridge.onGameOver(engine);
    bridge.onGameStopped(engine);

    const std::vector<GameStep> expected = {
        { StepKind::GameStarted },
        { StepKind::RoundStarted },
        { StepKind::BetRequested, 1 },
        { StepKind::BetPlaced, 1 },
        { StepKind::BettingComplete },
        { StepKind::TrickStarted, 1, 4u },
        { StepKind::CardRequested, 1, trick },
        { StepKind::CardPlayed, 1, trick },
        { StepKind::TrickWon, 1, 4u },
        { StepKind::RoundScored },
        { StepKind::RoundComplete },
        { StepKind::GameOver },
        { StepKind::GameStopped },
    };

    REQUIRE(watcher.steps() == expected);
}

TEST_CASE("A stepped callback holds after its frame until the step is released", "[bridge][step]")
{
    GameEngine engine;
    engine.start(buildSetup());

    GameBridge bridge(Seat{ 0u }, instant());
    bridge.setStepped(true);

    StepWatcher watcher(bridge);

    std::atomic<int> frames{ 0 };
    QObject::connect(&bridge, &GameBridge::stateChanged,
                     [&frames](const std::shared_ptr<const GameSnapshot>&) { frames++; });

    OnGameThread worker(bridge, [&] { bridge.onRoundComplete(engine); });

    REQUIRE(watcher.awaitCount(1));

    // The frame went out first, and the callback has not come back.
    const int framesAtStep = frames;
    std::this_thread::sleep_for(fixtures::kStaysBlocked);
    const bool heldAtStep = !worker.returned();

    REQUIRE(framesAtStep == 1);
    REQUIRE(heldAtStep);
    REQUIRE(bridge.releaseStep());
    REQUIRE(worker.awaitReturn());

    // The one step is spent: a second release finds nothing.
    REQUIRE_FALSE(bridge.releaseStep());
    REQUIRE(watcher.count() == 1);
}

TEST_CASE("A release that comes before the step does not release it", "[bridge][step]")
{
    GameEngine engine;
    engine.start(buildSetup());

    GameBridge bridge(Seat{ 0u }, instant());
    bridge.setStepped(true);

    StepWatcher watcher(bridge);

    REQUIRE_FALSE(bridge.releaseStep());

    OnGameThread worker(bridge, [&] { bridge.onRoundComplete(engine); });

    REQUIRE(watcher.awaitCount(1));

    std::this_thread::sleep_for(fixtures::kStaysBlocked);
    const bool heldAtStep = !worker.returned();

    REQUIRE(heldAtStep);
    REQUIRE(bridge.releaseStep());
    REQUIRE(worker.awaitReturn());
}

TEST_CASE("A stepped game skips its timed beats, and its dwell", "[bridge][step]")
{
    // Thirty seconds each: a hold that kept the timed wait as well would sit in it, and the
    // deadline below would pass.
    const std::chrono::milliseconds thirtySeconds(30000);

    GameEngine engine;
    engine.start(buildSetup());

    GameBridge bridge(Seat{ 0u }, Pacing{ thirtySeconds, thirtySeconds, thirtySeconds });
    bridge.setStepped(true);

    StepWatcher watcher(bridge);
    watcher.releaseAtOnce();

    // A bot's bid is a beat, the end of the bids another, and a scored round the dwell.
    OnGameThread worker(bridge, [&]
    {
        bridge.onBetPlaced(engine, Seat{ 1u }, 0u);
        bridge.onBettingComplete(engine);
        bridge.onRoundScored(engine);
    });

    REQUIRE(worker.awaitReturn(std::chrono::seconds(10)));
    REQUIRE(watcher.count() == 3);
}

TEST_CASE("A stepped game still holds while it is paused", "[bridge][step]")
{
    GameEngine engine;
    engine.start(buildSetup());

    GameBridge bridge(Seat{ 0u }, instant());
    bridge.setStepped(true);
    bridge.setPaused(true);

    StepWatcher watcher(bridge);
    watcher.releaseAtOnce();

    OnGameThread worker(bridge, [&] { bridge.onBettingComplete(engine); });

    REQUIRE(watcher.awaitCount(1));

    // The step is released already, and the pause holds on.
    std::this_thread::sleep_for(fixtures::kStaysBlocked);
    const bool heldByPause = !worker.returned();

    REQUIRE(heldByPause);

    bridge.setPaused(false);

    REQUIRE(worker.awaitReturn());
}

TEST_CASE("A scored round's wait for Continue comes after its step, whichever is first",
          "[bridge][step]")
{
    // Continue can land while the step is held, which is what the window's results sheet allows:
    // the pause is set before the step, so that Continue clears it and a later release finds
    // nothing left to wait for.
    const bool continueFirst = GENERATE(true, false);

    GameEngine engine;
    engine.start(buildSetup());

    Pacing waiting = instant();
    waiting.waitAfterEachRound = true;

    GameBridge bridge(Seat{ 0u }, waiting);
    bridge.setStepped(true);

    std::vector<RoundResult> results;
    QObject::connect(&bridge, &GameBridge::roundScored,
                     [&results](RoundResult result) { results.push_back(std::move(result)); });

    StepWatcher watcher(bridge);

    OnGameThread worker(bridge, [&] { bridge.onRoundScored(engine); });

    REQUIRE(watcher.awaitCount(1));

    // The result went out before the step.
    REQUIRE(results.size() == 1);
    REQUIRE(results.back().held);

    if(continueFirst)
    {
        bridge.setPaused(false);

        std::this_thread::sleep_for(fixtures::kStaysBlocked);
        const bool heldByStep = !worker.returned();

        REQUIRE(heldByStep);
        REQUIRE(bridge.releaseStep());
        REQUIRE(worker.awaitReturn());
    }
    else
    {
        REQUIRE(bridge.releaseStep());

        std::this_thread::sleep_for(fixtures::kStaysBlocked);
        const bool heldByPause = !worker.returned();

        REQUIRE(heldByPause);

        bridge.setPaused(false);

        REQUIRE(worker.awaitReturn());
    }
}

TEST_CASE("A Forehead round's notice holds before its step", "[bridge][step]")
{
    GameEngine engine;

    GameSetup setup = buildSetup();
    setup.all1GamesAreForehead = true;
    engine.start(std::move(setup));

    GameBridge bridge(Seat{ 0u }, instant());
    bridge.setHoldsForeheadRounds(true);
    bridge.setStepped(true);

    StepWatcher watcher(bridge);

    std::atomic<int> notices{ 0 };
    QObject::connect(&bridge, &GameBridge::foreheadRoundHeld, [&notices] { notices++; });

    OnGameThread worker(bridge, [&] { bridge.onRoundStarted(engine); });

    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(5);
    while(notices == 0 && std::chrono::steady_clock::now() < deadline)
        std::this_thread::sleep_for(std::chrono::milliseconds(1));

    // Under the notice there is no step yet, and a release has nothing to release.
    std::this_thread::sleep_for(fixtures::kStaysBlocked);
    const std::size_t stepsUnderNotice = watcher.count();
    const bool releasedUnderNotice = bridge.releaseStep();

    REQUIRE(notices == 1);
    REQUIRE(stepsUnderNotice == 0);
    REQUIRE_FALSE(releasedUnderNotice);

    bridge.releaseForeheadRound();

    REQUIRE(watcher.awaitCount(1));

    std::this_thread::sleep_for(fixtures::kStaysBlocked);
    const bool heldAtStep = !worker.returned();

    REQUIRE(heldAtStep);
    REQUIRE(bridge.releaseStep());
    REQUIRE(worker.awaitReturn());
}

TEST_CASE("cancelPacing() ends a held step, and no later step holds", "[bridge][step]")
{
    GameEngine engine;
    engine.start(buildSetup());

    GameBridge bridge(Seat{ 0u }, instant());
    bridge.setStepped(true);

    StepWatcher watcher(bridge);

    OnGameThread worker(bridge, [&] { bridge.onRoundComplete(engine); });

    REQUIRE(watcher.awaitCount(1));

    bridge.cancelPacing();

    REQUIRE(worker.awaitReturn());

    // After a stop nobody is left to release a step, so none is raised or held.
    OnGameThread later(bridge, [&]
    {
        bridge.onRoundComplete(engine);
        bridge.onGameStopped(engine);
    });

    REQUIRE(later.awaitReturn());
    REQUIRE(watcher.count() == 1);
    REQUIRE_FALSE(bridge.releaseStep());
}

TEST_CASE("A whole game played with every step released at once is the unstepped game",
          "[bridge][step]")
{
    // Driven on this thread: each step is released inside its own signal, so nothing waits.
    const auto play = [](bool stepped)
    {
        GameBridge bridge(std::nullopt, instant());
        bridge.setStepped(stepped);

        StepWatcher watcher(bridge);
        watcher.releaseAtOnce();

        std::vector<Standing> standings;
        QObject::connect(&bridge, &GameBridge::gameOver,
                         [&standings](std::vector<Standing> result, std::vector<Standing>)
        { standings = std::move(result); });

        GameEngine engine;
        engine.addObserver(&bridge);
        engine.start(buildSetup());
        engine.run();

        return std::pair{ standings, watcher.count() };
    };

    const auto [plain, plainSteps] = play(false);
    const auto [held, heldSteps] = play(true);

    REQUIRE(plainSteps == 0);
    REQUIRE(heldSteps > 0);
    REQUIRE_FALSE(plain.empty());
    REQUIRE(held.size() == plain.size());

    for(std::size_t i = 0; i < plain.size(); i++)
    {
        REQUIRE(held[i].seat.index == plain[i].seat.index);
        REQUIRE(held[i].score == plain[i].score);
    }
}
