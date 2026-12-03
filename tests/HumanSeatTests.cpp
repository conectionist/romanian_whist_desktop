#include <catch2/catch_test_macros.hpp>

#include "GameFixtures.h"

#include "engine/GameAbandoned.h"
#include "engine/GameBridge.h"
#include "engine/GameController.h"
#include "engine/QtMoveProvider.h"

#include <romanian_whist/GameEngine.h>
#include <romanian_whist/RoundType.h>
#include <romanian_whist/Seat.h>

#include <QCoreApplication>
#include <QObject>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstddef>
#include <map>
#include <memory>
#include <optional>
#include <thread>
#include <utility>
#include <vector>

using namespace romanian_whist;

// What changes when a seat has a person in it: GameController::start() filling a seat,
// QtMoveProvider parking in a real game, and the half of refreshFromEngine() that needs a viewer.
// All are silent when wrong: a dropped humanSeat renders a correct table with an empty hand.

// The first two cases drive a real GameController on a real thread. The rest run the engine
// synchronously on this thread, as the snapshot sequence tests do: which prompt carried what is
// not a threading question, and a thread only adds a chance to hang.

namespace
{
constexpr std::size_t kSeats = 4;

// Not seat 0: a spectator game already puts its first seat there, so a client or a test that
// lost track of the human entirely would agree with seat 0 and with nothing else.
constexpr std::size_t kHumanSeat = 1;

// What a prompt asked, kept so the whole stream can be asserted over after the
// game rather than one prompt at a time inside it.
struct BetRecord
{
    unsigned int promptId = 0;
    std::size_t handSize = 0;
    RoundType roundType = RoundType::Normal;
    std::size_t cardsShown = 0;

    // Engaged for the final bidder only, and only while the value is still in range. Recorded so a
    // case can assert the rule was exercised: a whole game in which no prompt ever carried one says
    // nothing about honouring it.
    std::optional<unsigned int> forbidden;
};

struct PlayRecord
{
    unsigned int promptId = 0;
    bool blind = false;
    std::size_t entries = 0;
    std::size_t handIndex = 0;
    bool anyLegal = false;
};

struct Transcript
{
    std::vector<BetRecord> bets;
    std::vector<PlayRecord> plays;
    std::vector<GameSnapshot> frames;

    // Set when the ceiling below was hit and the game was abandoned out from
    // under the engine rather than allowed to run on. See kPromptCeiling.
    bool looped = false;
};

// The deadline this file would otherwise lack. makeBet() and playCard() re-prompt rather than
// pass on an illegal answer, so an answerer that keeps giving one (a firstLegalSlot() ignoring
// legality) hangs the suite with no output. A game raises about 120 prompts: only a loop gets here.
constexpr std::size_t kPromptCeiling = 5000;

// Plays a whole seated game on this thread and returns everything it was asked and everything
// it published.
Transcript playSeatedGame()
{
    Transcript transcript;

    GameBridge bridge(Seat{ static_cast<unsigned int>(kHumanSeat) }, fixtures::instant());
    QtMoveProvider provider(&bridge);

    // Past the ceiling, stop answering and wake the provider so it throws instead. abandon() is the
    // way out of a parked provider and it latches, so it is safe to call from inside the emission
    // the provider is waiting on, which is where a loop leaves us.
    const auto exhausted = [&]
    {
        if(transcript.bets.size() + transcript.plays.size() < kPromptCeiling)
            return false;

        transcript.looped = true;
        provider.abandon();

        return true;
    };

    // No receiver context, so these are direct: the handler runs on the thread
    // raising the prompt, which is this one.
    QObject::connect(&bridge, &GameBridge::betRequested, [&](BetPrompt prompt)
    {
        transcript.bets.push_back(BetRecord{ prompt.promptId, prompt.handSize, prompt.roundType,
                                             prompt.hand.size(), prompt.forbiddenBet });

        if(exhausted())
            return;

        // Answering from inside the emission is sanctioned: QtMoveProvider drops its lock across
        // the emit so that submit() can be called on the emitting thread.
        provider.submit(prompt.promptId, fixtures::lowestLegalBid(prompt));
    });

    QObject::connect(&bridge, &GameBridge::cardRequested, [&](PlayPrompt prompt)
    {
        const bool anyLegal = std::any_of(prompt.entries.begin(), prompt.entries.end(),
                                          [](const HandEntry& entry) { return entry.legal; });

        transcript.plays.push_back(PlayRecord{ prompt.promptId, prompt.blind, prompt.entries.size(),
                                               prompt.handIndex.size(), anyLegal });

        if(exhausted())
            return;

        // Through handIndex, the translation the prompt shape exists for and the one a click
        // handler makes. Submitting the slot itself would play a different card, and no engine
        // rule would object.
        const std::size_t slot = fixtures::firstLegalSlot(prompt);
        provider.submit(prompt.promptId, prompt.handIndex[slot]);
    });

    QObject::connect(&bridge, &GameBridge::stateChanged,
                     [&](std::shared_ptr<const GameSnapshot> snapshot)
    { transcript.frames.push_back(*snapshot); });

    // buildSetup() leaves the human's seat null. It is filled with a SeatProvider, the non-owning
    // forwarder, as GameController::start() does: GameSetup destroys its providers with the engine,
    // and the QtMoveProvider a click handler points at must not be the one in there.
    GameSetup setup = fixtures::buildSetup(kSeats, 42u, kHumanSeat);
    // .at(), matching GameController::start(): a seat past the end of the table
    // is an exception rather than undefined behaviour, and this file's seat count
    // and human seat are two constants that could drift apart.
    setup.seats.at(kHumanSeat).moveProvider = std::make_unique<SeatProvider>(&provider);

    GameEngine engine;
    engine.addObserver(&bridge);
    engine.start(std::move(setup));

    try
    {
        engine.run();
    }
    catch(const GameAbandoned&)
    {
        // Only ever the ceiling above: nothing else in this file abandons. The
        // engine is left mid-round and unresumable, which is fine - it is
        // destroyed on the next line either way - and `looped` is what the
        // assertion below reports.
    }

    // The floor the cases below stand on, asserted once: they index and divide by these, and a
    // game that ended early would pass several vacuously. `looped` comes first because it explains
    // the rest: a stand-in that re-prompts forever fails every case on a short transcript.
    REQUIRE(!transcript.looped);
    REQUIRE(transcript.frames.size() > 500);
    REQUIRE(!transcript.bets.empty());
    REQUIRE(!transcript.plays.empty());

    return transcript;
}

// Every round's trick count, read off the published frames rather than re-derived from the
// structure. The human plays one card per trick, so the sum is exactly how many card prompts a
// game with no re-prompting raises.
std::map<unsigned int, unsigned int> trickCounts(const std::vector<GameSnapshot>& frames)
{
    std::map<unsigned int, unsigned int> counts;

    for(const GameSnapshot& frame : frames)
    {
        // The maximum per round: the first frame of a round can be published before the count is
        // meaningful, and the final round is published again after it is scored.
        unsigned int& count = counts[frame.roundNumber];
        count = std::max(count, frame.trickCount);
    }

    return counts;
}
}

TEST_CASE("A seated game reaches game over through the controller", "[humanseat]")
{
    // The positive path through start()'s seat filling. Answers are given directly on the game
    // thread, so nothing crosses GameController's queued relay: deleting it leaves this case green
    // and fails the next, so passing here and failing there says the seat is fine, not the relay.
    GameController controller;
    controller.prepare(Seat{ static_cast<unsigned int>(kHumanSeat) }, fixtures::instant());

    REQUIRE(controller.provider() != nullptr);

    // Direct on the bridge, so this runs on the game thread as the prompt is
    // raised - the same inline answer the synchronous cases below make, and the
    // one a queued handler could not make without the event loop pumped.
    QObject context;

    QObject::connect(controller.bridge(), &GameBridge::betRequested,
                     &context, [&controller](BetPrompt prompt) {
        controller.provider()->submit(prompt.promptId, fixtures::lowestLegalBid(prompt));
    }, Qt::DirectConnection);

    QObject::connect(controller.bridge(), &GameBridge::cardRequested, &context,
                     [&controller](PlayPrompt prompt)
    {
        const std::size_t slot = fixtures::firstLegalSlot(prompt);
        controller.provider()->submit(prompt.promptId, prompt.handIndex[slot]);
    }, Qt::DirectConnection);

    fixtures::Outcome outcome(controller);

    controller.start(fixtures::buildSetup(kSeats, 42u, kHumanSeat));

    REQUIRE(outcome.await(std::chrono::seconds(30)));

    // All three counts, not just the first: "the game ended" is also true of one that failed on an
    // unfilled seat or was stopped, and the question is which ending a seated game reaches.
    REQUIRE(outcome.failedCount == 0);
    REQUIRE(outcome.stoppedCount == 0);
    REQUIRE(outcome.overCount == 1);

    controller.stop();
}

TEST_CASE("Both prompts reach the GUI through the controller's queued relay", "[humanseat]")
{
    // The production path: prompts raised on the game thread, marshalled across, and answered by
    // submit() from the GUI thread while the game thread is parked. It guards the two relay
    // connects in prepare(): deleting either parks the game forever, with nothing printed.

    // Nothing here guards the prompts' qRegisterMetaType calls and Q_DECLARE_METATYPE lines: Qt 6
    // registers the types itself, so deleting them still passes. They stay for a Qt that does not,
    // where the game hangs on the player's turn. Do not read this case as cover for deleting them.
    GameController controller;
    controller.prepare(Seat{ static_cast<unsigned int>(kHumanSeat) }, fixtures::instant());

    QObject context;
    std::atomic<int> bets{ 0 };
    std::atomic<int> cards{ 0 };

    // To the controller, not the bridge, and with no explicit connection type: that is the point.
    // start() moves the bridge to the game thread, so the relay is queued and these handlers run
    // here, on the test thread, standing in for the window.
    QObject::connect(&controller, &GameController::betRequested, &context, [&](BetPrompt prompt)
    {
        bets++;
        controller.provider()->submit(prompt.promptId, fixtures::lowestLegalBid(prompt));
    });

    QObject::connect(&controller, &GameController::cardRequested, &context, [&](PlayPrompt prompt)
    {
        cards++;
        const std::size_t slot = fixtures::firstLegalSlot(prompt);
        controller.provider()->submit(prompt.promptId, prompt.handIndex[slot]);
    });

    fixtures::Outcome outcome(controller);

    // Two seats, so the schedule is short. The point here is the boundary, not
    // the table.
    controller.start(fixtures::buildSetup(2, 42u, kHumanSeat));

    // Pumped, not awaited: Outcome::await() would deadlock here. The game thread is parked in the
    // prompt waiting for an answer only this thread can deliver, by running its event loop, so a
    // blocking wait would last until the 30 second timeout. A bot game needs nothing from here.
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(30);

    while(outcome.overCount == 0 && outcome.stoppedCount == 0 && outcome.failedCount == 0
          && std::chrono::steady_clock::now() < deadline)
    {
        QCoreApplication::processEvents();

        // So the wait is not a hot spin. One millisecond against a schedule of a
        // few hundred prompts is well under a second of added run time.
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }

    // Named separately so a failure says which relay is missing rather than only that the game did
    // not finish.
    REQUIRE(bets > 0);
    REQUIRE(cards > 0);

    // The game can only end if the human is asked and answers, so reaching onGameOver means both
    // relays carried a payload.
    REQUIRE(outcome.failedCount == 0);
    REQUIRE(outcome.stoppedCount == 0);
    REQUIRE(outcome.overCount == 1);

    controller.stop();
}

TEST_CASE("Every frame of a seated game names the human, and only the human", "[humanseat]")
{
    const Transcript transcript = playSeatedGame();

    for(const GameSnapshot& frame : transcript.frames)
    {
        // Set before the refresh, which is what gives canSeeHand() a viewer. At its default
        // every hand in this file's other cases is empty while the table still renders
        // perfectly, and that failure is silent.
        REQUIRE(frame.humanSeat == static_cast<int>(kHumanSeat));
        REQUIRE(frame.seats.size() == kSeats);

        for(std::size_t i = 0; i < frame.seats.size(); i++)
            REQUIRE(frame.seats[i].isHuman == (i == kHumanSeat));
    }
}

TEST_CASE("In a normal round the human sees their own hand and nobody else's", "[humanseat]")
{
    const Transcript transcript = playSeatedGame();

    bool sawOwnHand = false;

    for(const GameSnapshot& frame : transcript.frames)
    {
        if(frame.roundType != RoundType::Normal)
            continue;

        sawOwnHand = sawOwnHand || !frame.hand.empty();

        // canSeeHand() in a Normal round is "only your own", and this is the
        // half of it a spectator game could never exercise. A seat hand filled
        // here would be the client showing a player the table's cards.
        for(std::size_t i = 0; i < frame.seats.size(); i++)
        {
            if(i != kHumanSeat)
                REQUIRE(frame.seats[i].hand.empty());
        }
    }

    REQUIRE(sawOwnHand);
}

TEST_CASE("A Forehead round shows every hand but the human's own", "[humanseat]")
{
    // "You cannot see your own card but you can see everyone else's" is two separate facts on the
    // snapshot, and a client that got one right and the other wrong would look plausible.
    const Transcript transcript = playSeatedGame();

    bool sawForehead = false;
    bool sawAnotherHand = false;

    for(const GameSnapshot& frame : transcript.frames)
    {
        if(frame.roundType != RoundType::Forehead)
            continue;

        sawForehead = true;

        // Never, on any frame of the round: canSeeHand(human, human) is false in
        // Forehead, so this is empty while the engine is waiting on a card - the
        // exact reason the hand a player clicks comes from the prompt.
        REQUIRE(frame.hand.empty());

        for(std::size_t i = 0; i < frame.seats.size(); i++)
        {
            if(i == kHumanSeat)
                continue;

            // Not on every frame, as a hand is empty again once its card is played: "at some
            // point in the round" is what a widget needs to have something to draw.
            sawAnotherHand = sawAnotherHand || !frame.seats[i].hand.empty();
        }
    }

    REQUIRE(sawForehead);
    REQUIRE(sawAnotherHand);
}

TEST_CASE("A Hidden round shows nobody's hand at all", "[humanseat]")
{
    const Transcript transcript = playSeatedGame();

    bool sawHidden = false;

    for(const GameSnapshot& frame : transcript.frames)
    {
        if(frame.roundType != RoundType::Hidden)
            continue;

        sawHidden = true;

        REQUIRE(frame.hand.empty());

        for(const SeatView& seat : frame.seats)
            REQUIRE(seat.hand.empty());
    }

    REQUIRE(sawHidden);
}

TEST_CASE("A blind round's prompts carry the way back and nothing else", "[humanseat]")
{
    // The two rounds every default game ends with, where a snapshot-driven hand stalls the game.
    // The hand is not sent at all, so a widget has only a count of positions to work from.
    const Transcript transcript = playSeatedGame();

    std::vector<PlayRecord> blind;

    for(const PlayRecord& play : transcript.plays)
    {
        if(play.blind)
            blind.push_back(play);
    }

    // endWithForeheadAndHidden appends exactly one of each, and both are 1-trick
    // rounds, so the human is asked for exactly one card in each.
    // all1GamesAreForehead is left false, so no round in the middle of the
    // schedule is blind.
    REQUIRE(blind.size() == 2);

    for(const PlayRecord& play : blind)
    {
        REQUIRE(play.entries == 0);
        REQUIRE(play.handIndex == 1);
    }

    // And the bid side of the same rule. BetPrompt has no `blind` flag - it
    // carries the round type, which is what makeBet() branches on - so the two
    // blind rounds are found by type and the emptiness is the assertion.
    std::size_t blindBets = 0;

    for(const BetRecord& bet : transcript.bets)
    {
        if(bet.roundType == RoundType::Normal)
        {
            // The whole hand, laid out with no legal set: a bidding screen greys
            // nothing, so every card reads legal and all of them are shown.
            REQUIRE(bet.cardsShown == bet.handSize);
            continue;
        }

        blindBets++;
        REQUIRE(bet.cardsShown == 0);
    }

    REQUIRE(blindBets == 2);
}

TEST_CASE("Every playable prompt is complete and parallel", "[humanseat]")
{
    const Transcript transcript = playSeatedGame();

    for(const PlayRecord& play : transcript.plays)
    {
        if(play.blind)
            continue;

        // entries and handIndex are parallel by construction - HandLayout builds
        // both from one sort - and a widget indexes the second with a slot it
        // read off the first. A pair that disagreed in length would be an
        // out-of-range read on the last card of a hand and nowhere else.
        REQUIRE(play.entries == play.handIndex);

        // playCard() returns without raising a prompt when nothing is legal, so
        // a raised prompt with no legal slot is a state that should not exist -
        // and it is the state in which a correct widget draws a hand the player
        // cannot click.
        REQUIRE(play.anyLegal);
    }
}

TEST_CASE("No prompt was raised twice for one decision", "[humanseat]")
{
    // A re-prompt shows from outside only as a count. makeBet() and playCard() ask again rather
    // than pass on an answer that breaks the rules, so an answerer that ignored forbiddenBet or
    // submitted a display slot would still finish the game, with more prompts than decisions.
    const Transcript transcript = playSeatedGame();

    const std::map<unsigned int, unsigned int> tricks = trickCounts(transcript.frames);

    std::size_t expectedPlays = 0;

    for(const auto& [round, count] : tricks)
    {
        static_cast<void>(round);
        expectedPlays += count;
    }

    // The human's share is one bid per round and one card per trick.
    REQUIRE(transcript.bets.size() == tricks.size());
    REQUIRE(transcript.plays.size() == expectedPlays);

    // The teeth of the count above. getForbiddenBet() is engaged for the final bidder only, so a
    // game in which the human never bid last, or not with a value still in range, exercises the
    // rule zero times, and an answerer that ignored it would pass the count vacuously.
    REQUIRE(std::any_of(transcript.bets.begin(), transcript.bets.end(),
                        [](const BetRecord& bet) { return bet.forbidden.has_value(); }));

    // The generation is bumped once per raise and shared between the two kinds
    // of prompt, so every prompt in a game carries a distinct, increasing id -
    // which is what lets submit() tell an answer to one from an answer to the
    // other over a single channel.
    std::vector<unsigned int> ids;

    for(const BetRecord& bet : transcript.bets)
        ids.push_back(bet.promptId);

    for(const PlayRecord& play : transcript.plays)
        ids.push_back(play.promptId);

    std::sort(ids.begin(), ids.end());

    REQUIRE(std::adjacent_find(ids.begin(), ids.end()) == ids.end());
}
