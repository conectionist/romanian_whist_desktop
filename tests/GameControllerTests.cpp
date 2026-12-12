#include <catch2/catch_test_macros.hpp>

#include "CardStringMaker.h"
#include "GameFixtures.h"

#include "engine/GameController.h"
#include "paint/Avatars.h"
#include "ui/NewGameDialog.h"

#include <romanian_whist/AiMoveProvider.h>
#include <romanian_whist/GameEngine.h>
#include <romanian_whist/IMoveProvider.h>
#include <romanian_whist/strategies/CyborgStrategy.h>
#include <romanian_whist/strategies/LowRiskStrategy.h>
#include <romanian_whist/strategies/ReckonerStrategy.h>
#include <romanian_whist/strategies/common/RoundMemory.h>
#include <romanian_whist/strategies/reckoner/ReckonerKnobs.h>

#include <QCoreApplication>
#include <QEventLoop>
#include <QStringList>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <mutex>
#include <optional>
#include <stdexcept>
#include <string>
#include <thread>
#include <utility>
#include <vector>

using namespace romanian_whist;

// The shutdown cases, where this client can hang or crash. Every test drives a real engine on a
// real worker thread, and nothing waits without a deadline: a hung threading test prints nothing.

namespace
{
// Thin local names for the fixtures' instant() and buildSetup(), so the call sites stay short,
// including those that pass a different seed.
Pacing instant()
{
    return fixtures::instant();
}

GameSetup buildSetup(std::optional<std::uint32_t> seed = 42u)
{
    return fixtures::buildSetup(2, seed);
}

// A provider that throws something the client never wraps, to reach the run
// slot's catch-all rather than its GameAbandoned arm.
class ThrowingProvider : public IMoveProvider
{
public:
    unsigned int makeBet(const BetContext&) override { throw std::runtime_error("bot exploded"); }

    std::optional<std::size_t> playCard(const PlayContext&) override
    {
        throw std::runtime_error("bot exploded");
    }
};

// Shared with HumanSeatTests through tests/GameFixtures.h; named here so call sites stay
// unqualified.
using fixtures::CallbackLog;
using fixtures::Outcome;
using fixtures::StepWatcher;
using fixtures::StopOnExit;

// What a watching strategy's memory says about its table, latched inside a slot: the strategy dies
// with the engine in runGame(), so reading it after gameOver is a use-after-free. A direct
// connection runs the slot on the game thread, where the memory is safe to touch.
struct Latches
{
    std::atomic<unsigned int> mySeat{ 99 };
    std::atomic<unsigned int> playerCount{ 99 };
    // The maximum, not the last value: initRound() clears completedTricks, and in the one-card
    // rounds the bridge (registered first) sees a trick before the strategy records it.
    std::atomic<unsigned int> mostCompletedTricks{ 0 };
};

// One latch serves both strategies: ReckonerTracker derives from common::RoundMemory, and the
// Cyborg's getMemory() returns one.
void latch(Latches& into, const common::RoundMemory& memory)
{
    into.mySeat = memory.mySeat;
    into.playerCount = memory.playerCount;
    into.mostCompletedTricks = std::max(into.mostCompletedTricks.load(),
                                        static_cast<unsigned int>(memory.completedTricks.size()));
}
}

TEST_CASE("stop() before prepare() does nothing and does not crash", "[controller]")
{
    // A window closed during setup, or a controller that was never used. Two of
    // the three pointers stop() touches are null here.
    GameController controller;

    controller.stop();
    controller.stop();

    REQUIRE(controller.bridge() == nullptr);
    REQUIRE(controller.provider() == nullptr);
}

TEST_CASE("A spectator game has no provider at all", "[controller]")
{
    // A spectator game never has a provider, so an unguarded movePlayer->abandon() in stop() would
    // crash on every close of one.
    GameController controller;
    controller.prepare(std::nullopt, instant());

    REQUIRE(controller.bridge() != nullptr);
    REQUIRE(controller.provider() == nullptr);

    controller.stop();
}

TEST_CASE("A game left to itself reaches onGameOver", "[controller]")
{
    GameController controller;
    controller.prepare(std::nullopt, instant());

    Outcome outcome(controller);

    controller.start(buildSetup());

    REQUIRE(outcome.await());
    REQUIRE(outcome.overCount == 1);
    REQUIRE(outcome.stoppedCount == 0);
    REQUIRE(outcome.failedCount == 0);

    controller.stop();
}

TEST_CASE("Each game is prepared with the controller's open-hands setting of that moment",
          "[controller]")
{
    GameController controller;

    // The flag every frame of the game just played carried, and whether any frame had cards in
    // the open. Read on the game thread through a direct connection, then after the game is over.
    const auto play = [&controller](bool open)
    {
        controller.setOpenHands(open);
        controller.prepare(std::nullopt, instant());

        struct Frames
        {
            std::mutex mutex;
            std::vector<bool> flags;
            bool sawCards = false;
        } frames;

        QObject context;
        QObject::connect(controller.bridge(), &GameBridge::stateChanged, &context,
                         [&frames](std::shared_ptr<const GameSnapshot> snapshot)
        {
            std::scoped_lock lock(frames.mutex);
            frames.flags.push_back(snapshot->openHands);

            for(const SeatView& seat : snapshot->seats)
                frames.sawCards = frames.sawCards || !seat.openHand.empty();
        }, Qt::DirectConnection);

        Outcome outcome(controller);
        controller.start(buildSetup());

        REQUIRE(outcome.await());
        REQUIRE(outcome.overCount == 1);

        controller.stop();

        std::scoped_lock lock(frames.mutex);

        REQUIRE_FALSE(frames.flags.empty());
        REQUIRE(std::ranges::all_of(frames.flags, [open](bool flag) { return flag == open; }));
        REQUIRE(frames.sawCards == open);
    };

    // On and then off, on one controller: the setting is read again by each prepare().
    play(true);
    play(false);
}

TEST_CASE("A game dealt from New Game publishes the genders and faces it was dealt", "[controller]")
{
    // The whole route: buildDeal() puts the profiles on the deal, start() hands them to the bridge
    // before the game thread starts, and every snapshot carries them. Watched, so bot i is seat i
    // and nobody has to answer a prompt.
    newgame::Config config;
    config.spectator = true;
    config.bots = { { "Ana", Gender::Female },
                    { "Bogdan", Gender::Male },
                    { "Elena", Gender::Female } };
    config.botLevels = { newgame::BotLevel::LowRisk, newgame::BotLevel::Ducking,
                         newgame::BotLevel::LowRisk };
    config.shuffleSeed = 42u;

    GameController controller;
    controller.prepare(newgame::humanSeatOf(config), instant());

    std::mutex mutex;
    std::size_t snapshots = 0;
    std::size_t wrong = 0;

    QObject context;
    QObject::connect(controller.bridge(), &GameBridge::stateChanged, &context,
                     [&](std::shared_ptr<const GameSnapshot> snapshot)
    {
        const std::vector<Gender> dealt = { Gender::Female, Gender::Male, Gender::Female };
        std::vector<Gender> seats;
        bool faces = true;

        // Each seat also has a face of its gender: buildDeal() chose them and the bridge carried
        // them.
        for(const SeatView& seat : snapshot->seats)
        {
            seats.push_back(seat.gender);

            const avatars::Avatar* avatar = avatars::find(seat.avatar);
            faces = faces && avatar != nullptr && avatars::suits(*avatar, seat.gender);
        }

        std::lock_guard lock(mutex);
        snapshots++;

        if(seats != dealt || !faces)
            wrong++;
    }, Qt::DirectConnection);

    Outcome outcome(controller);

    controller.start(newgame::buildDeal(config));

    REQUIRE(outcome.await());
    REQUIRE(outcome.overCount == 1);

    controller.stop();

    std::lock_guard lock(mutex);
    REQUIRE(snapshots > 0);
    REQUIRE(wrong == 0);
}

TEST_CASE("A Reckoner seat is registered with the engine before it starts", "[controller]")
{
    // What buildDeal() cannot prove alone: NewGameTests asserts that a Reckoner level yields an
    // observer, and this asserts the observer reaches the engine before start(), which fires
    // onGameStarted() as its last act, where the strategy resolves its own seat from its name.
    static_assert(reckoner::ReckonerKnobs::alpha().K_play == 0
                      && reckoner::ReckonerKnobs::alpha().K_bid == 0,
                  "the seat below relies on Alpha sampling nothing");

    const auto reckonerConfig = []
    {
        newgame::Config config;
        config.spectator = true; // so bot i is seat i, with no human seat shifting them
        config.bots = { { "Ana", Gender::Female },
                        { "Bogdan", Gender::Male },
                        { "Reckoner", Gender::Male } };
        config.botLevels = { newgame::BotLevel::LowRisk, newgame::BotLevel::Ducking,
                             // Alpha samples nothing (K_play and K_bid are 0), so the whole
                             // 23-round game costs only the base policy. Registration is the same
                             // code at every preset.
                             newgame::BotLevel::ReckonerAlpha };
        config.shuffleSeed = 42u;

        return config;
    };

    SECTION("registered, it knows the table it is sitting at")
    {
        GameController controller;
        controller.prepare(std::nullopt, instant());

        GameDeal deal = newgame::buildDeal(reckonerConfig());

        REQUIRE(deal.observers.size() == 1);

        ReckonerStrategy* reckoner = dynamic_cast<ReckonerStrategy*>(deal.observers.front());
        REQUIRE(reckoner != nullptr);

        Latches latches;
        QObject latchContext;

        QObject::connect(controller.bridge(), &GameBridge::trickWon, &latchContext,
                         [&latches, reckoner](unsigned int, unsigned int)
        { latch(latches, reckoner->getTracker()); }, Qt::DirectConnection);

        Outcome outcome(controller);

        controller.start(std::move(deal));

        REQUIRE(outcome.await());
        REQUIRE(outcome.overCount == 1);
        REQUIRE(outcome.failedCount == 0);

        // Joined before the assertions, so nothing is still writing the latches. They are plain
        // values, so the engine being gone by then does not matter.
        controller.stop();

        // The tracker leaves its defaults (4 players, seat 0, no completed trick) only through
        // observer callbacks, so a Reckoner that never heard them cannot satisfy these.
        REQUIRE(latches.playerCount == 3);
        REQUIRE(latches.mySeat == 2);
        REQUIRE(latches.mostCompletedTricks > 0);
    }

    SECTION("unregistered, it refuses to play at all rather than playing badly")
    {
        // The mutation that has to make the section above fail: dropping the observers is a
        // one-line change that nothing else in this suite would notice.
        GameController controller;
        controller.prepare(std::nullopt, instant());

        GameDeal deal = newgame::buildDeal(reckonerConfig());

        REQUIRE(dynamic_cast<ReckonerStrategy*>(deal.observers.front()) != nullptr);

        // ReckonerStrategy throws from its first decision when it never saw a round start, so the
        // run slot reports gameFailed instead of a quietly weak opponent.
        deal.observers.clear();

        Outcome outcome(controller);

        controller.start(std::move(deal));

        REQUIRE(outcome.await());

        // `overCount` is the half that matters: a game that reached its standings would mean the
        // bot played all 23 rounds from a memory it never received.
        REQUIRE(outcome.failedCount == 1);
        REQUIRE(outcome.overCount == 0);

        controller.stop();

        // The message has to name the fix: a std::logic_error that only says something went wrong
        // leaves the reader hunting for the unregistered observer.
        const std::string failure = outcome.failureMessage();

        INFO("failure was: " << failure);
        REQUIRE(failure.find("never registered as an observer") != std::string::npos);
        REQUIRE(failure.find("makeReckonerSeat") != std::string::npos);
    }
}

TEST_CASE("A Cyborg seat is registered with the engine before it starts", "[controller]")
{
    // The other strategy that watches, at the same table: registration is the same code, so a level
    // that bypassed it would break the Cyborg the same way.
    const auto cyborgConfig = []
    {
        newgame::Config config;
        config.spectator = true; // so bot i is seat i, with no human seat shifting them
        config.bots = { { "Ana", Gender::Female },
                        { "Bogdan", Gender::Male },
                        { "Cyborg", Gender::Male } };
        config.botLevels = { newgame::BotLevel::LowRisk, newgame::BotLevel::Ducking,
                             newgame::BotLevel::Cyborg };
        config.shuffleSeed = 42u;

        return config;
    };

    SECTION("registered, it knows the table it is sitting at")
    {
        GameController controller;
        controller.prepare(std::nullopt, instant());

        GameDeal deal = newgame::buildDeal(cyborgConfig());

        REQUIRE(deal.observers.size() == 1);

        CyborgStrategy* cyborg = dynamic_cast<CyborgStrategy*>(deal.observers.front());
        REQUIRE(cyborg != nullptr);

        Latches latches;

        // Both start where a healthy game cannot leave them. Finishing proves nothing: a Cyborg
        // registered after start() reads the wrong seat, hands decisions to LowRisk's heuristics,
        // and still reaches gameOver.
        std::atomic<bool> seated{ false };
        std::atomic<std::size_t> fallbacks{ 99 };

        QObject latchContext;

        // The fallback count is final at the last trick: a decision precedes the trick it is played
        // to, so the last trickWon of the game comes after the last decision there is.
        QObject::connect(controller.bridge(), &GameBridge::trickWon, &latchContext,
                         [&latches, &seated, &fallbacks, cyborg](unsigned int, unsigned int)
        {
            latch(latches, cyborg->getMemory());
            seated = cyborg->isSeated();
            fallbacks = cyborg->getFallbacksTaken();
        }, Qt::DirectConnection);

        Outcome outcome(controller);

        controller.start(std::move(deal));

        REQUIRE(outcome.await());
        REQUIRE(outcome.overCount == 1);
        REQUIRE(outcome.failedCount == 0);

        controller.stop();

        REQUIRE(latches.playerCount == 3);
        REQUIRE(latches.mySeat == 2);
        REQUIRE(latches.mostCompletedTricks > 0);
        REQUIRE(seated);

        // The engine asserts the same of a whole game at every table size
        // (CyborgPlayTests, CyborgRobustnessTests); this is it holding through
        // this client's deal and this client's registration.
        REQUIRE(fallbacks == 0);
    }

    SECTION("unregistered, it refuses to play at all rather than playing badly")
    {
        // Dropping the observers is the mutation that has to make the section above fail: nothing
        // else here would notice them going missing.
        GameController controller;
        controller.prepare(std::nullopt, instant());

        GameDeal deal = newgame::buildDeal(cyborgConfig());

        REQUIRE(dynamic_cast<CyborgStrategy*>(deal.observers.front()) != nullptr);

        deal.observers.clear();

        Outcome outcome(controller);

        controller.start(std::move(deal));

        REQUIRE(outcome.await());
        REQUIRE(outcome.failedCount == 1);
        REQUIRE(outcome.overCount == 0);

        controller.stop();

        const std::string failure = outcome.failureMessage();

        INFO("failure was: " << failure);
        REQUIRE(failure.find("never registered as an observer") != std::string::npos);
        REQUIRE(failure.find("makeCyborgSeat") != std::string::npos);
    }

    SECTION("a name with spaces round it is the Cyborg's and its seat's alike")
    {
        // A Config built by hand reaches buildDeal() without the dialog's reading of its names.
        newgame::Config config = cyborgConfig();
        config.bots.at(2).name = "  Cyborg  ";

        GameController controller;
        controller.prepare(std::nullopt, instant());

        GameDeal deal = newgame::buildDeal(config);

        REQUIRE(deal.setup.seats.at(2).name == "Cyborg");

        Outcome outcome(controller);

        controller.start(std::move(deal));

        REQUIRE(outcome.await());
        REQUIRE(outcome.failedCount == 0);
        REQUIRE(outcome.overCount == 1);

        controller.stop();
    }

    SECTION("registered under a name no seat has, it refuses to start")
    {
        // Unreachable through buildDeal(), which gives the strategy and its seat one name, so the
        // rename below is the whole setup. Only the Cyborg throws on a name that matches no seat.
        GameController controller;
        controller.prepare(std::nullopt, instant());

        GameDeal deal = newgame::buildDeal(cyborgConfig());

        REQUIRE(dynamic_cast<CyborgStrategy*>(deal.observers.front()) != nullptr);

        // The strategy still believes it is called "Cyborg"; the table no longer
        // has anybody by that name.
        deal.setup.seats.at(2).name = "Cristina";

        Outcome outcome(controller);

        // Other refusals come before start() moves anything, but this one comes out of
        // onGameStarted(), after the seats moved into the engine's Players. Only a sanitizer run
        // shows that the strategies' destruction is clean.
        controller.start(std::move(deal));

        REQUIRE(outcome.await());
        REQUIRE(outcome.failedCount == 1);
        REQUIRE(outcome.overCount == 0);

        controller.stop();

        const std::string failure = outcome.failureMessage();

        INFO("failure was: " << failure);
        REQUIRE(failure.find("no seat at this table is named") != std::string::npos);
        REQUIRE(failure.find("makeCyborgSeat") != std::string::npos);
    }
}

TEST_CASE("The default table registers every one of its watching seats", "[controller]")
{
    // The game the client opens on: four seats, a human, a Reckoner, a Cyborg and a LowRisk that
    // watches nothing. The cases above have one watching strategy and no human seat, so two
    // observer types in one run and a human seat that start() fills by index are tested only here.
    static_assert(reckoner::ReckonerKnobs::alpha().K_play == 0
                      && reckoner::ReckonerKnobs::alpha().K_bid == 0,
                  "the override below relies on Alpha sampling nothing");

    newgame::Config config = newgame::defaults();

    // The Reckoner is overridden to Alpha: the default is Beta, which samples sixty imagined deals
    // a card, a cost this suite should not carry to count observers. Registration is the same code
    // at every level.
    for(auto& level : config.botLevels)
        if(newgame::isReckoner(level))
            level = newgame::BotLevel::ReckonerAlpha;

    config.shuffleSeed = 42u;

    REQUIRE(config.bots.size() == 3);
    REQUIRE_FALSE(config.spectator);

    GameController controller;
    controller.prepare(newgame::humanSeatOf(config), instant());

    REQUIRE(controller.provider() != nullptr);

    GameDeal deal = newgame::buildDeal(config);

    // One per bot that watches, and none for the human - whose seat is the null
    // one start() is about to fill - or for LowRisk.
    REQUIRE(deal.observers.size() == 2);
    REQUIRE(deal.setup.seats.size() == 4);
    REQUIRE(deal.setup.seats.at(newgame::humanSeatOf(config)->index).moveProvider == nullptr);

    // Each the type its seat was dealt, in seat order, then read through the memory the two share,
    // so one mask below covers both.
    ReckonerStrategy* reckoner = dynamic_cast<ReckonerStrategy*>(deal.observers.at(0));
    CyborgStrategy* cyborg = dynamic_cast<CyborgStrategy*>(deal.observers.at(1));
    REQUIRE(reckoner != nullptr);
    REQUIRE(cyborg != nullptr);

    const std::vector<const common::RoundMemory*> memories = { &reckoner->getTracker(),
                                                               &cyborg->getMemory() };

    // Every seat separately: one observer registered twice would satisfy a count and nothing else,
    // and the seat each one resolves tells them apart. Seats 1 and 2, since the human holds seat 0.
    std::atomic<unsigned int> seatsSeen{ 0 };
    std::atomic<unsigned int> tableSize{ 0 };

    QObject latchContext;

    // The human's seat has to be answered, unlike in the all-bot cases: the engine parks in
    // QtMoveProvider and await() times out. Answered inline on the game thread with the fixtures'
    // lowest-legal helpers, as an illegal answer is re-prompted instead of failing.
    QObject::connect(controller.bridge(), &GameBridge::betRequested,
                     &latchContext, [&controller](BetPrompt prompt) {
        controller.provider()->submit(prompt.promptId, fixtures::lowestLegalBid(prompt));
    }, Qt::DirectConnection);

    QObject::connect(controller.bridge(), &GameBridge::cardRequested, &latchContext,
                     [&controller](PlayPrompt prompt)
    {
        const std::size_t slot = fixtures::firstLegalSlot(prompt);
        controller.provider()->submit(prompt.promptId, prompt.handIndex[slot]);
    }, Qt::DirectConnection);

    QObject::connect(controller.bridge(), &GameBridge::trickWon, &latchContext,
                     [&memories, &seatsSeen, &tableSize](unsigned int, unsigned int)
    {
        unsigned int mask = 0;
        for(const common::RoundMemory* memory : memories)
            mask |= 1u << memory->mySeat;

        seatsSeen = mask;
        tableSize = memories.front()->playerCount;
    }, Qt::DirectConnection);

    Outcome outcome(controller);

    controller.start(std::move(deal));

    REQUIRE(outcome.await(std::chrono::seconds(60)));
    REQUIRE(outcome.overCount == 1);
    REQUIRE(outcome.failedCount == 0);

    controller.stop();

    REQUIRE(tableSize == 4);

    // Seats 1 and 2 and no other: neither thinks it is the other, the Reckoner did not fall back to
    // the seat-0 default (the human's), and seat 3 is LowRisk's. A Cyborg that never hears
    // onGameStarted() also sits at seat 0, so registered after start() the mask reads 0b0001.
    REQUIRE(seatsSeen == 0b0110);
}

TEST_CASE("stop() after the game finished on its own is safe", "[controller]")
{
    // The ordinary case, not an edge one: the player reads the standings and then closes the
    // window. The run slot has returned and the engine is destroyed by then, so every line of
    // stop() is guarded or operating on an object the controller still owns.
    GameController controller;
    controller.prepare(std::nullopt, instant());

    Outcome outcome(controller);
    controller.start(buildSetup());

    REQUIRE(outcome.await());
    REQUIRE(outcome.overCount == 1);

    controller.stop();
    controller.stop(); // and again, because a window close is followed by ~GameController

    REQUIRE(outcome.overCount == 1);
    REQUIRE(outcome.stoppedCount == 0);
}

TEST_CASE("A stop while the game is parked on a prompt ends it", "[controller]")
{
    // Both parked cases, this and the card one after it, are the GameAbandoned path; every other
    // shutdown case never parks and only sleeps in pace(), which cancelPacing() returns from. A
    // parked provider is woken by abandon(), which throws.
    GameController controller;

    // The engine sits in makeBet() for as long as the player takes to decide, so the window must
    // stay closable: that is why the bid strip is a panel rather than a QDialog, whose exec() would
    // take the close button.
    controller.prepare(Seat{ 1u }, instant());

    REQUIRE(controller.provider() != nullptr);

    // Answers nothing, which is the point - it only reports that the engine has
    // actually reached the prompt. Stopping before it gets there would exercise
    // the latch instead, which the case below already covers.
    std::atomic<bool> parked{ false };

    QObject prompts;

    QObject::connect(controller.bridge(), &GameBridge::betRequested, &prompts,
                     [&parked](BetPrompt) { parked = true; }, Qt::DirectConnection);

    Outcome outcome(controller);

    controller.start(fixtures::buildSetup(2, 42u, 1));

    // Spun on rather than slept past: the deal has to happen first, and how long
    // that takes is not something to guess at. Deadlined, because a test that
    // hangs prints nothing.
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(10);

    while(!parked && std::chrono::steady_clock::now() < deadline)
        std::this_thread::sleep_for(std::chrono::milliseconds(1));

    // A `CHECK` outside the spin, not a `REQUIRE`: a throw would unwind `outcome`, `parked` and
    // `prompts` under a game thread still writing to them. The message goes out before stop(),
    // which a game that never parked may not answer.
    CHECK(parked.load());

    if(!parked)
    {
        controller.stop();
        return;
    }

    // The join is the assertion, on another thread because stop() fails here by never returning: if
    // abandon() misses the parked provider, stop() sits in thread.wait() forever, as requestStop()
    // is only read at boundaries and the game thread is inside a condition variable.
    std::atomic<bool> returned{ false };

    std::thread stopper([&controller, &returned]
    {
        controller.stop();
        returned = true;
    });

    // Deadlined like every other wait in this file; the rescue below turns the hang into a failed
    // assertion.
    const auto stopDeadline = std::chrono::steady_clock::now() + std::chrono::seconds(10);

    while(!returned && std::chrono::steady_clock::now() < stopDeadline)
        std::this_thread::sleep_for(std::chrono::milliseconds(1));

    const bool joined = returned.load();

    // The rescue, and what stop() was supposed to do. Only a latch and a notify, so it is safe
    // while stop() is blocked in the join; without it the stopper thread never finishes, ~thread
    // calls std::terminate and the failure below is never printed.
    if(!joined)
        controller.provider()->abandon();

    stopper.join();

    REQUIRE(joined);

    // Which ending: the throw was caught rather than the game merely finishing. GameAbandoned
    // unwinds run() before any observer callback, so none of onGameOver, onGameStopped or
    // gameFailed fires; the run slot's GameAbandoned arm reports nothing, as the window is closing.
    REQUIRE(outcome.overCount == 0);
    REQUIRE(outcome.failedCount == 0);
    REQUIRE(outcome.stoppedCount == 0);
}

TEST_CASE("A stop while the game is parked on a card ends it", "[controller]")
{
    // Insurance rather than discovery: the sibling above stops a provider parked in makeBet() and
    // QtMoveProviderTests abandons one parked in playCard(), but nothing says that stop() reaches a
    // hand.
    GameController controller;

    // makeBet() and playCard() share one mutex, one condition variable and one `abandoned` flag,
    // with a symmetric check-and-throw around each wait: a bug reaching one and not the other is a
    // typo in one of four lines.
    controller.prepare(Seat{ 1u }, instant());

    REQUIRE(controller.provider() != nullptr);

    QObject prompts;

    // The bet is answered inline, as nothing plays a card until bidding is done; submit() takes
    // only a mutex and a condition variable, so any thread may call it. The bid is legal, because
    // makeBet() re-prompts an illegal one forever and the run hangs.
    QObject::connect(controller.bridge(), &GameBridge::betRequested,
                     &prompts, [&controller](BetPrompt prompt) {
        controller.provider()->submit(prompt.promptId, fixtures::lowestLegalBid(prompt));
    }, Qt::DirectConnection);

    // The card is left unanswered: this only reports that the engine reached the prompt, which
    // parks the game thread inside playCard() for the stop below to land on.
    std::atomic<bool> parked{ false };

    QObject::connect(controller.bridge(), &GameBridge::cardRequested, &prompts,
                     [&parked](PlayPrompt) { parked = true; }, Qt::DirectConnection);

    Outcome outcome(controller);

    // Two seats, the human at 1. Seat 0 opens and leads, so the human is asked
    // for a card in round 1 whatever the deal - there is no line of play that
    // reaches game over without asking.
    controller.start(fixtures::buildSetup(2, 42u, 1));

    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(10);

    while(!parked && std::chrono::steady_clock::now() < deadline)
        std::this_thread::sleep_for(std::chrono::milliseconds(1));

    // A `REQUIRE` that threw from inside the loop would unwind `outcome`, `parked` and `prompts`
    // under a game thread still writing to them, so the deadline is a `CHECK` outside the spin.
    CHECK(parked.load());

    if(!parked)
    {
        controller.stop();
        return;
    }

    // The join is the assertion, on another thread: stop() fails here by never returning, and a
    // test that called it inline would hang rather than fail.
    std::atomic<bool> returned{ false };

    std::thread stopper([&controller, &returned]
    {
        controller.stop();
        returned = true;
    });

    const auto stopDeadline = std::chrono::steady_clock::now() + std::chrono::seconds(10);

    while(!returned && std::chrono::steady_clock::now() < stopDeadline)
        std::this_thread::sleep_for(std::chrono::milliseconds(1));

    const bool joined = returned.load();

    // The rescue, and it is what stop() was supposed to do. Without it the
    // stopper thread never finishes, ~thread calls std::terminate, and the
    // failure below is never printed.
    if(!joined)
        controller.provider()->abandon();

    stopper.join();

    REQUIRE(joined);

    // None of the three endings, which says the throw was caught rather than the game finishing on
    // its own while nobody was looking.
    REQUIRE(outcome.overCount == 0);
    REQUIRE(outcome.failedCount == 0);
    REQUIRE(outcome.stoppedCount == 0);
}

TEST_CASE("A stop with no engine to tell is latched and honoured", "[controller]")
{
    // The latch at its simplest, with no threading in the test: stop() before start() finds engine
    // == nullptr, so there is no flag to raise. Guarding the pointer avoids the crash but loses the
    // request, so the controller records it for the run slot to read back.
    GameController controller;
    controller.prepare(std::nullopt, instant());

    Outcome outcome(controller);

    // thread.wait() is on a thread that was never started, so it returns at once and nothing
    // blocks.
    controller.stop();
    controller.start(buildSetup());

    REQUIRE(outcome.await());

    // Which one fired is the test: a spectator game with pacing cancelled finishes either way and
    // quickly, so terminating says nothing. Without the read-back this is a full 20-round game
    // ending in onGameOver.
    REQUIRE(outcome.stoppedCount == 1);
    REQUIRE(outcome.overCount == 0);

    controller.stop();
}

TEST_CASE("A stop landing before the engine is published still ends the game", "[controller]")
{
    // The same latch, racing the game thread, with no test hook: onGameStarted() fires inside
    // GameEngine::start() and publish() emits stateChanged from it, so a direct-connected handler
    // runs on the game thread before the run slot publishes the engine pointer.
    GameController controller;
    controller.prepare(std::nullopt, instant());

    std::mutex mutex;
    std::condition_variable cv;
    bool inTheGap = false;
    bool released = false;

    // Counted at the top, before the released check, so it counts every published snapshot rather
    // than only the parked one.
    std::atomic<int> snapshots{ 0 };

    QObject::connect(controller.bridge(), &GameBridge::stateChanged,
                     [&](std::shared_ptr<const GameSnapshot>)
    {
        snapshots++;

        std::unique_lock lock(mutex);

        if(released)
            return; // only the first snapshot, onGameStarted's

        inTheGap = true;
        cv.notify_all();

        // Bounded, so a lost handshake fails the assertions
        // below rather than hanging the suite.
        cv.wait_for(lock, std::chrono::seconds(10), [&] { return released; });
    });

    Outcome outcome(controller);
    controller.start(buildSetup());

    {
        std::unique_lock lock(mutex);
        REQUIRE(cv.wait_for(lock, std::chrono::seconds(10), [&] { return inTheGap; }));
    }

    // The engine exists but its pointer is not published, so this can only land in the latch.
    // stop() blocks in thread.wait() until the handler lets go, so it runs on another thread:
    // called from here it deadlocks until the handler's own wait times out.
    std::thread stopper([&] { controller.stop(); });

    // Spun on the latch, not on a flag the stopper sets before entering stop(): that store precedes
    // the latch, so the game thread could be released first and run to onGameOver() without
    // exercising the gap. Deadlined, so a broken handshake fails instead of spinning.
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(10);

    while(!controller.isStopRequested() && std::chrono::steady_clock::now() < deadline)
        std::this_thread::sleep_for(std::chrono::milliseconds(1));

    // The handshake, asserted rather than assumed: past this line the game thread is still parked
    // inside onGameStarted() and the latch is set, so the run slot's read-back under engineMutex is
    // the only ordering left to test.
    REQUIRE(controller.isStopRequested());

    {
        std::lock_guard lock(mutex);
        released = true;
    }
    cv.notify_all();

    stopper.join();

    REQUIRE(outcome.await());
    REQUIRE(outcome.stoppedCount == 1);
    REQUIRE(outcome.overCount == 0);

    // One snapshot, onGameStarted's, is the sharper half: playRound() calls honourStopIfRequested()
    // before dealRound() and onGameStopped() publishes nothing, so a game that honoured the latch
    // stopped before the deal. Read after the join, so the game thread is done writing it.
    REQUIRE(snapshots == 1);
}

TEST_CASE("setPaused() on a controller with no game is a no-op", "[controller]")
{
    // The bridge is built by prepare(), and the pause is reached from a menu, which is on screen
    // precisely when no game is running. A null bridge is therefore the ordinary state for the
    // caller, and setPaused() must guard it.
    GameController controller;

    controller.setPaused(true);
    controller.setPaused(false);

    SUCCEED("setPaused() before prepare() did not dereference a null bridge");
}

TEST_CASE("A stop while the game is paused still ends it", "[controller]")
{
    // A pause is an indefinite pace(), and on the close path only cancelPacing() can release it, as
    // requestStop() cannot reach a thread inside pace(). This proves stop() gets there; if it did
    // not, a close would hang in thread.wait().
    GameController controller;

    // A real pacing, not instant(): a paused game has to be held somewhere, and with a zero dwell
    // the engine would race to the end before the pause was asked for. At 30 seconds a game that
    // ignored the stop times out in await() rather than passing quickly for the wrong reason.
    controller.prepare(std::nullopt,
                       Pacing{ std::chrono::milliseconds(30000), std::chrono::milliseconds(30000),
                               std::chrono::milliseconds(30000) });

    Outcome outcome(controller);
    controller.start(buildSetup());

    // Long enough for the run slot to publish the engine and reach its first
    // paced callback, so the pause has something to hold.
    std::this_thread::sleep_for(std::chrono::milliseconds(100));
    controller.setPaused(true);

    // On its own thread, with a deadline and a rescue: stop() joins, so the failure this case
    // catches, a paused wait in pace() that forgot pacingCancelled, makes stop() never return
    // rather than return wrongly. Called inline that is a hung suite printing nothing.
    std::atomic<bool> stopped{ false };
    std::thread stopper([&]
    {
        controller.stop();
        stopped = true;
    });

    // If the bound expires, lift the pause by hand: that releases the game thread, lets stop()
    // finish and the worker join, and turns the hang into a failed assertion.
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(5);
    while(!stopped && std::chrono::steady_clock::now() < deadline)
        std::this_thread::sleep_for(std::chrono::milliseconds(10));

    const bool stopReturnedOnItsOwn = stopped;

    // The rescue has to be setPaused(false), not another cancelPacing(): the failure being caught
    // is a cancel that no longer reaches the paused wait, so cancelling again rescues nothing. A
    // no-op on the passing path, where stop() has already returned.
    if(!stopReturnedOnItsOwn)
        controller.setPaused(false);

    stopper.join();

    // Not resumed first, anywhere above: the window's close path neither knows nor cares whether
    // the game was paused. It calls stop(), and stop() has to be enough.
    REQUIRE(stopReturnedOnItsOwn);
    REQUIRE(outcome.await());
    REQUIRE(outcome.stoppedCount == 1);
    REQUIRE(outcome.overCount == 0);
}

TEST_CASE("prepare() clears the latch, so a second game is not stopped by the first",
          "[controller]")
{
    // A latch is wrong when it is missing, which loses a stop, and wrong when it is left set, which
    // makes the next game deal one round and stop. This case pins the second.
    GameController controller;

    controller.prepare(std::nullopt, instant());
    {
        Outcome first(controller);
        controller.start(buildSetup());
        controller.stop(); // sets stopRequested
        REQUIRE(first.await());
    }

    // Nothing is reset in place: a fresh bridge and provider from prepare(),
    // then reconnect, then start.
    controller.prepare(std::nullopt, instant());

    Outcome second(controller);
    controller.start(buildSetup(7u));

    REQUIRE(second.await());

    // Game two must finish on its own rather than stopping in its first round.
    REQUIRE(second.overCount == 1);
    REQUIRE(second.stoppedCount == 0);

    controller.stop();
}

TEST_CASE("A controller is reused after a game that ended on its own", "[controller]")
{
    // The ordinary play-again path, with no stop() in it: prepare() is all that stands between the
    // standings and two failures. It frees the bridge and provider the game thread may still be
    // using, and start() on a QThread that is still running does nothing, so game two never runs.
    GameController controller;
    controller.prepare(std::nullopt, instant());

    // The window is held open deliberately: await() returns inside the gameOver emission with the
    // run slot still executing, but only for microseconds, and a test that must win a race to fail
    // passes over the bug. The handler below holds that state.
    std::mutex mutex;
    std::condition_variable cv;
    bool released = false;

    QObject holder;

    {
        // Constructed first so its handler runs first: Qt invokes slots in connection order, and
        // the holder below never returns until this thread has been woken by the one Outcome
        // notifies.
        Outcome first(controller);

        QObject::connect(controller.bridge(), &GameBridge::gameOver, &holder,
                         [&](std::vector<Standing>, std::vector<Standing>)
        {
            // Bounded, so a lost handshake fails the assertions
            // below rather than hanging the suite.
            std::unique_lock lock(mutex);
            cv.wait_for(lock, std::chrono::seconds(10), [&] { return released; });
        }, Qt::DirectConnection);

        controller.start(buildSetup());

        REQUIRE(first.await());
        REQUIRE(first.overCount == 1);
    }

    // From another thread, on a timer, because the main thread is about to block in the thread
    // being held: prepare() joins, and a join nothing releases would sit until the holder's own
    // bound expires, a pass that takes ten seconds to arrive.
    std::thread releaser([&]
    {
        std::this_thread::sleep_for(std::chrono::milliseconds(200));

        {
            std::lock_guard lock(mutex);
            released = true;
        }

        cv.notify_all();
    });

    controller.prepare(std::nullopt, instant());

    Outcome second(controller);
    controller.start(buildSetup(7u));

    // After start(), not before: joining earlier would let game one's thread finish on its own
    // while the main thread waited, which is the state this test exists to avoid.
    releaser.join();

    REQUIRE(second.await());
    REQUIRE(second.overCount == 1);
    REQUIRE(second.stoppedCount == 0);
    REQUIRE(second.failedCount == 0);

    controller.stop();
}

TEST_CASE("The provider is attached to the human's seat and no other", "[controller]")
{
    // The seat the player drives has to be the one the snapshot marks as theirs, which GameBridge
    // gets from the same optional. "Fill every seat whose provider is null" agrees with that only
    // while exactly one is.
    GameController controller;
    controller.prepare(Seat{ 1u }, instant());

    REQUIRE(controller.provider() != nullptr);

    Outcome outcome(controller);

    // Two are null: seat 1 is the human's and seat 2 was left empty by mistake. Filling both hands
    // the player two seats and the game plays on silently; filling only seat 1 leaves seat 2 for
    // GameEngine::start() to reject, which is a failure with a name on it.
    GameSetup setup;
    setup.seats.push_back(SeatSetup{
        "Ana", std::make_unique<AiMoveProvider>(std::make_unique<LowRiskStrategy>()) });
    setup.seats.push_back(SeatSetup{ "Bogdan", nullptr });   // the human
    setup.seats.push_back(SeatSetup{ "Cristina", nullptr }); // the caller's mistake
    setup.structure = GameStructure::S_181;
    setup.shuffleSeed = 42u;

    controller.start(std::move(setup));

    REQUIRE(outcome.await());
    REQUIRE(outcome.failedCount == 1);
    REQUIRE(outcome.overCount == 0);

    // Naming the seat is the test. "It failed" would also be true of a game that rejected the
    // human's own seat; this pins that seat 1 was filled and seat 2 was left as the caller left it.
    REQUIRE(outcome.failureMessage() == "GameEngine::start: seat 'Cristina' has no move provider");

    controller.stop();
}

TEST_CASE("An exception out of a provider reaches gameFailed", "[controller]")
{
    // Neither onGameStopped() nor onGameOver() fires on this path, so without gameFailed the GUI
    // never learns the game ended, and an exception escaping the run slot is std::terminate with
    // no message.
    GameController controller;
    controller.prepare(std::nullopt, instant());

    Outcome outcome(controller);

    GameSetup setup;
    setup.seats.push_back(SeatSetup{ "Ana", std::make_unique<ThrowingProvider>() });
    setup.seats.push_back(SeatSetup{ "Bogdan", std::make_unique<ThrowingProvider>() });
    setup.structure = GameStructure::S_181;
    setup.shuffleSeed = 42u;

    controller.start(std::move(setup));

    REQUIRE(outcome.await());
    REQUIRE(outcome.failedCount == 1);
    REQUIRE(outcome.failureMessage() == "bot exploded");
    REQUIRE(outcome.overCount == 0);
    REQUIRE(outcome.stoppedCount == 0);

    controller.stop();
}

TEST_CASE("Snapshots cross the thread boundary as queued events", "[controller]")
{
    // What the whole seam is for: a queued connection into this thread, delivered by its event loop
    // rather than run on the game thread. It also notices a missing metatype, which Qt answers with
    // a line on stderr and no crash.
    GameController controller;
    controller.prepare(std::nullopt, instant());

    // A context object living on this thread, which makes AutoConnection resolve to a queued
    // connection.
    QObject receiver;

    std::vector<std::shared_ptr<const GameSnapshot>> seen;
    QObject::connect(controller.bridge(), &GameBridge::stateChanged, &receiver,
                     [&seen](std::shared_ptr<const GameSnapshot> snapshot)
    { seen.push_back(std::move(snapshot)); });

    Outcome outcome(controller);
    controller.start(buildSetup());

    REQUIRE(outcome.await());
    controller.stop();

    // Nothing has been delivered yet: the events are queued on this thread, which has not run its
    // event loop. If they had arrived, the connection was direct and the snapshots were built and
    // read on two threads at once.
    REQUIRE(seen.empty());

    QCoreApplication::processEvents();

    REQUIRE_FALSE(seen.empty());

    for(const auto& snapshot : seen)
    {
        REQUIRE(snapshot != nullptr);
        REQUIRE(snapshot->seats.size() == 2);
    }

    // The first is onGameStarted's, which fires before the deal.
    REQUIRE(seen.front()->roundNumber == 1);
    REQUIRE_FALSE(seen.front()->hasTrump);
}

TEST_CASE("A second game is not handed the first game's undelivered events", "[controller]")
{
    // The reuse leak, from the GUI's side: Qt purges a posted QMetaCallEvent only when its receiver
    // dies, never its sender, so without the purge in prepare() game one's queued events land after
    // game two starts, painting its final table over game two's deal.
    GameController controller;

    // Connected once, before the first prepare(), to the controller's mirrors, which is their
    // point. A receiver on this thread, so AutoConnection resolves to a queued connection.
    QObject receiver;

    std::vector<std::shared_ptr<const GameSnapshot>> delivered;
    int overCount = 0;

    QObject::connect(&controller, &GameController::stateChanged, &receiver,
                     [&delivered](std::shared_ptr<const GameSnapshot> snapshot)
    { delivered.push_back(std::move(snapshot)); });

    QObject::connect(&controller, &GameController::gameOver, &receiver,
                     [&overCount](std::vector<Standing>, std::vector<Standing>) { overCount++; });

    controller.prepare(std::nullopt, instant());

    // Game one's snapshots, collected direct on the game thread and kept alive so the identity
    // check at the bottom cannot be fooled by a fresh snapshot landing on a recycled allocation.
    // Written on the game thread, read here only after the second prepare() has joined it.
    std::vector<std::shared_ptr<const GameSnapshot>> gameOne;
    QObject::connect(controller.bridge(), &GameBridge::stateChanged,
                     [&gameOne](std::shared_ptr<const GameSnapshot> snapshot)
    { gameOne.push_back(std::move(snapshot)); });

    {
        // Direct, so this knows the game ended without the loop being pumped. This thread never
        // pumps it while game one runs, which is the state a play-again click is handled in, so the
        // backlog is guaranteed.
        Outcome first(controller);
        controller.start(buildSetup());
        REQUIRE(first.await());
        REQUIRE(first.overCount == 1);
    }

    // A whole game is sitting in this thread's queue, undelivered.
    REQUIRE(delivered.empty());
    REQUIRE(gameOne.size() > 1);

    controller.prepare(std::nullopt, instant()); // joins, then purges

    // The assertion the purge exists for: without it the whole of game one arrives here, before
    // game two has emitted a frame.
    QCoreApplication::processEvents();
    REQUIRE(delivered.empty());
    REQUIRE(overCount == 0);

    Outcome second(controller);
    controller.start(buildSetup(7u));
    REQUIRE(second.await());
    controller.stop();

    QCoreApplication::processEvents();

    REQUIRE_FALSE(delivered.empty());

    // Two would re-pop the standings over the new game.
    REQUIRE(overCount == 1);

    // And not one of the delivered snapshots is game one's - by identity, since
    // two spectator games of the same structure look alike frame for frame.
    for(const auto& snapshot : delivered)
        REQUIRE(std::find(gameOne.begin(), gameOne.end(), snapshot) == gameOne.end());
}

TEST_CASE("A second game is not handed the first game's failure", "[controller]")
{
    // gameFailed is raised on the bridge. Emitted by the controller, it would post straight to this
    // receiver instead of into the controller's own queue, out of reach of the purge in prepare(),
    // and game one's "bot exploded" would be reported over game two.
    GameController controller;

    QObject receiver;
    int failedCount = 0;

    QObject::connect(&controller, &GameController::gameFailed, &receiver,
                     [&failedCount](QString) { failedCount++; });

    controller.prepare(std::nullopt, instant());

    {
        Outcome first(controller);

        GameSetup setup;
        setup.seats.push_back(SeatSetup{ "Ana", std::make_unique<ThrowingProvider>() });
        setup.seats.push_back(SeatSetup{ "Bogdan", std::make_unique<ThrowingProvider>() });
        setup.structure = GameStructure::S_181;
        setup.shuffleSeed = 42u;

        controller.start(std::move(setup));

        REQUIRE(first.await());
        REQUIRE(first.failedCount == 1);
    }

    // Queued at the controller and never pumped, exactly as a "play again"
    // pressed on the failure dialog would leave it.
    REQUIRE(failedCount == 0);

    controller.prepare(std::nullopt, instant());

    QCoreApplication::processEvents();
    REQUIRE(failedCount == 0);
}

TEST_CASE("setPacing() on a controller with no game is a no-op", "[controller]")
{
    // Settings is on the menu bar over the menu page too, where there is no game
    // and so no bridge: the next game takes its pacing from prepare().
    GameController controller;

    controller.setPacing(Pacing{});

    SUCCEED("setPacing() before prepare() did not dereference a null bridge");
}

TEST_CASE("releaseStep() on a controller with no game is a no-op", "[controller][step]")
{
    GameController controller;

    REQUIRE_FALSE(controller.releaseStep());

    controller.prepare(std::nullopt, instant());

    // A game prepared and not started has no step held either.
    REQUIRE_FALSE(controller.releaseStep());
}

TEST_CASE("Each game is prepared with the controller's stepped setting of that moment",
          "[controller][step]")
{
    GameController controller;

    // The steps a whole game raised, with every one released inside its own signal.
    const auto play = [&controller](bool stepped)
    {
        controller.setStepped(stepped);
        controller.prepare(std::nullopt, instant());

        StepWatcher watcher(*controller.bridge());
        watcher.releaseAtOnce();

        Outcome outcome(controller);
        controller.start(buildSetup());

        REQUIRE(outcome.await());
        REQUIRE(outcome.overCount == 1);

        controller.stop();

        return watcher.steps();
    };

    // On and then off, on one controller: the setting is read again by each prepare().
    REQUIRE_FALSE(play(true).empty());
    REQUIRE(play(false).empty());
}

TEST_CASE("A stepped game moves one callback on for each release", "[controller][step]")
{
    // Before the controller, so it outlives the game thread.
    CallbackLog log;

    GameController controller;
    controller.setStepped(true);
    controller.prepare(std::nullopt, instant());

    StepWatcher watcher(*controller.bridge());
    Outcome outcome(controller);
    StopOnExit stopOnExit(controller);

    GameDeal deal(buildSetup());
    deal.observers.push_back(&log);
    controller.start(std::move(deal));

    constexpr std::size_t kReleased = 60;

    for(std::size_t reached = 1; reached <= kReleased; reached++)
    {
        REQUIRE(watcher.awaitCount(reached));

        // The game thread is inside the bridge's callback number `reached`: the observer after the
        // bridge has not heard it, and there is no step beyond it. Two releases for one call would
        // show here as a step too many.
        REQUIRE(log.count() == reached - 1);
        REQUIRE(watcher.count() == reached);

        REQUIRE(controller.releaseStep());
    }

    // Held again, one step on, and a stop lands there.
    REQUIRE(watcher.awaitCount(kReleased + 1));
    REQUIRE(log.count() == kReleased);

    std::atomic<bool> returned{ false };

    std::thread stopper([&controller, &returned]
    {
        controller.stop();
        returned = true;
    });

    const auto stopDeadline = std::chrono::steady_clock::now() + std::chrono::seconds(10);

    while(!returned && std::chrono::steady_clock::now() < stopDeadline)
        std::this_thread::sleep_for(std::chrono::milliseconds(1));

    const bool joined = returned.load();

    // The rescue: without it a stop that cannot end the hold leaves the stopper unjoinable.
    if(!joined)
        controller.releaseStep();

    stopper.join();

    REQUIRE(joined);

    // Ended through the engine's own stop, and neither finished nor failed.
    REQUIRE(outcome.stoppedCount == 1);
    REQUIRE(outcome.overCount == 0);
    REQUIRE(outcome.failedCount == 0);

    // The steps are the callbacks the observer heard, one for one, in the engine's order. A stop
    // lets the game run on to its next boundary, which raises none.
    const std::vector<GameStep> steps = watcher.steps();
    const std::vector<StepKind> heard = log.kinds();

    REQUIRE(steps.size() == kReleased + 1);
    REQUIRE(heard.size() >= kReleased);

    for(std::size_t i = 0; i < kReleased; i++)
        REQUIRE(steps[i].kind == heard[i]);

    // Nothing is held now: the game is over, and so is the step.
    REQUIRE_FALSE(controller.releaseStep());
}

TEST_CASE("A stepped game raises a step for every callback, in the engine's order",
          "[controller][step]")
{
    CallbackLog log;

    GameController controller;
    controller.setStepped(true);
    controller.prepare(std::nullopt, instant());

    StepWatcher watcher(*controller.bridge());
    watcher.releaseAtOnce();

    std::vector<Standing> standings;
    QObject context;
    QObject::connect(controller.bridge(), &GameBridge::gameOver, &context,
                     [&standings](std::vector<Standing> result, std::vector<Standing>)
    { standings = std::move(result); }, Qt::DirectConnection);

    Outcome outcome(controller);

    GameDeal deal(buildSetup());
    deal.observers.push_back(&log);
    controller.start(std::move(deal));

    REQUIRE(outcome.await());
    REQUIRE(outcome.overCount == 1);

    controller.stop();

    const std::vector<GameStep> steps = watcher.steps();
    const std::vector<StepKind> heard = log.kinds();

    REQUIRE(steps.size() == heard.size());
    REQUIRE(steps.front().kind == StepKind::GameStarted);
    REQUIRE(steps.back().kind == StepKind::GameOver);

    unsigned int trick = 0;

    for(std::size_t i = 0; i < steps.size(); i++)
    {
        REQUIRE(steps[i].kind == heard[i]);

        // The trick a card callback names is the one the engine began at its TrickStarted.
        switch(steps[i].kind)
        {
        case StepKind::TrickStarted:
            REQUIRE(steps[i].trick == trick + 1);
            trick = steps[i].trick;
            break;
        case StepKind::CardRequested:
        case StepKind::CardPlayed:
        case StepKind::TrickWon:
            REQUIRE(steps[i].trick == trick);
            REQUIRE(steps[i].seat >= 0);
            break;
        case StepKind::BetRequested:
        case StepKind::BetPlaced:
            REQUIRE(steps[i].trick == 0);
            REQUIRE(steps[i].seat >= 0);
            break;
        case StepKind::RoundStarted: trick = 0; [[fallthrough]];
        default:
            REQUIRE(steps[i].trick == 0);
            REQUIRE(steps[i].seat == -1);
            break;
        }
    }

    // Held at every callback and yet the same game: the standings are the unstepped game's.
    GameController plain;
    plain.prepare(std::nullopt, instant());

    std::vector<Standing> plainStandings;
    QObject plainContext;
    QObject::connect(plain.bridge(), &GameBridge::gameOver, &plainContext,
                     [&plainStandings](std::vector<Standing> result, std::vector<Standing>)
    { plainStandings = std::move(result); }, Qt::DirectConnection);

    Outcome plainOutcome(plain);
    plain.start(buildSetup());

    REQUIRE(plainOutcome.await());
    plain.stop();

    REQUIRE_FALSE(standings.empty());
    REQUIRE(standings.size() == plainStandings.size());

    for(std::size_t i = 0; i < standings.size(); i++)
    {
        REQUIRE(standings[i].seat.index == plainStandings[i].seat.index);
        REQUIRE(standings[i].score == plainStandings[i].score);
    }
}

TEST_CASE("A human's prompt is raised only after the step that asks for it is released",
          "[controller][step]")
{
    // The engine tells its observers a seat is asked and only then asks the provider, so the hold
    // lands before the prompt. The coach depends on that: it explains a decision, and the player
    // must not be able to take it first.
    struct Prompts
    {
        std::mutex mutex;
        std::size_t bets = 0;
        std::size_t cards = 0;
        BetPrompt bet;
        PlayPrompt card;

        std::pair<std::size_t, std::size_t> counts()
        {
            std::scoped_lock lock(mutex);
            return { bets, cards };
        }
    } prompts;

    GameController controller;
    controller.setStepped(true);

    constexpr unsigned int kHuman = 1;
    constexpr int kHumanIndex = static_cast<int>(kHuman);
    controller.prepare(Seat{ kHuman }, instant());

    StepWatcher watcher(*controller.bridge());
    StopOnExit stopOnExit(controller);

    QObject context;
    QObject::connect(controller.bridge(), &GameBridge::betRequested, &context,
                     [&prompts](BetPrompt prompt)
    {
        std::scoped_lock lock(prompts.mutex);
        prompts.bet = std::move(prompt);
        prompts.bets++;
    }, Qt::DirectConnection);
    QObject::connect(controller.bridge(), &GameBridge::cardRequested, &context,
                     [&prompts](PlayPrompt prompt)
    {
        std::scoped_lock lock(prompts.mutex);
        prompts.card = std::move(prompt);
        prompts.cards++;
    }, Qt::DirectConnection);

    controller.start(fixtures::buildSetup(2, 42u, kHuman));

    const auto awaitPrompt = [&prompts](bool card)
    {
        const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(10);

        while(std::chrono::steady_clock::now() < deadline)
        {
            const auto [bets, cards] = prompts.counts();

            if(card ? cards == 1 : bets == 1)
                return true;

            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }

        return false;
    };

    bool answeredBet = false;
    bool answeredCard = false;

    for(std::size_t reached = 1; reached < 400 && !answeredCard; reached++)
    {
        REQUIRE(watcher.awaitCount(reached));

        const GameStep step = watcher.steps()[reached - 1];
        const bool humanBet = step.kind == StepKind::BetRequested && step.seat == kHumanIndex;
        const bool humanCard = step.kind == StepKind::CardRequested && step.seat == kHumanIndex;

        if(humanBet || humanCard)
        {
            // Asked for, and the provider not asked yet: held for as long as the test cares to look.
            std::this_thread::sleep_for(fixtures::kStaysBlocked);

            const auto [bets, cards] = prompts.counts();

            REQUIRE(bets == (humanBet ? 0u : 1u));
            REQUIRE(cards == 0);

            REQUIRE(controller.releaseStep());
            REQUIRE(awaitPrompt(humanCard));

            if(humanBet)
            {
                BetPrompt prompt;

                {
                    std::scoped_lock lock(prompts.mutex);
                    prompt = prompts.bet;
                }

                controller.provider()->submit(prompt.promptId, fixtures::lowestLegalBid(prompt));
                answeredBet = true;
            }
            else
            {
                PlayPrompt prompt;

                {
                    std::scoped_lock lock(prompts.mutex);
                    prompt = prompts.card;
                }

                controller.provider()->submit(prompt.promptId,
                                              prompt.handIndex[fixtures::firstLegalSlot(prompt)]);
                answeredCard = true;
            }

            continue;
        }

        REQUIRE(controller.releaseStep());
    }

    REQUIRE(answeredBet);
    REQUIRE(answeredCard);
}

TEST_CASE("A step the dead game raised is not delivered to the next one", "[controller][step]")
{
    // The relay is the controller's own, like every other signal's, so prepare() purges it.
    GameController controller;
    controller.setStepped(true);

    QObject receiver;
    std::vector<GameStep> delivered;
    QObject::connect(&controller, &GameController::stepReached, &receiver,
                     [&delivered](GameStep step) { delivered.push_back(step); });

    controller.prepare(std::nullopt, instant());

    StepWatcher watcher(*controller.bridge());
    controller.start(buildSetup());

    // The first step is held and posted to this thread, whose loop has not run.
    REQUIRE(watcher.awaitCount(1));
    REQUIRE(delivered.empty());

    controller.prepare(std::nullopt, instant());
    QCoreApplication::processEvents();

    REQUIRE(delivered.empty());

    controller.stop();
}

TEST_CASE("A step crosses to this thread as a queued event, and can be released from there",
          "[controller][step]")
{
    // The coach's own path: the signal is delivered by this thread's event loop, and answering it
    // releases the game thread that raised it. Also what notices a missing metatype, which Qt
    // answers with one line on stderr and a game that never moves on.
    GameController controller;
    controller.setStepped(true);
    controller.prepare(std::nullopt, instant());

    QObject receiver;
    std::vector<GameStep> delivered;

    QObject::connect(&controller, &GameController::stepReached, &receiver,
                     [&delivered, &controller](GameStep step)
    {
        delivered.push_back(step);
        controller.releaseStep();
    });

    StopOnExit stopOnExit(controller);
    Outcome outcome(controller);
    controller.start(buildSetup());

    // Each step is released from its own event, so the last one is delivered, and released, last.
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(10);

    while((delivered.empty() || delivered.back().kind != StepKind::GameOver)
          && std::chrono::steady_clock::now() < deadline)
        QCoreApplication::processEvents(QEventLoop::AllEvents, 10);

    REQUIRE_FALSE(delivered.empty());
    REQUIRE(delivered.front().kind == StepKind::GameStarted);
    REQUIRE(delivered.back().kind == StepKind::GameOver);
    REQUIRE(outcome.await());
    REQUIRE(outcome.overCount == 1);
}
