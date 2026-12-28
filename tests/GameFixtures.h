#ifndef GAME_FIXTURES_H
#define GAME_FIXTURES_H

#include "TestTiming.h"

#include "engine/GameBridge.h"
#include "engine/GameController.h"
#include "engine/GameStep.h"

#include <romanian_whist/AiMoveProvider.h>
#include <romanian_whist/GameEngine.h>
#include <romanian_whist/IGameObserver.h>
#include <romanian_whist/strategies/DuckingStrategy.h>
#include <romanian_whist/strategies/FirstCardStrategy.h>
#include <romanian_whist/strategies/LowRiskStrategy.h>
#include <romanian_whist/strategies/reckoner/ReckonerKnobs.h>

#include <QObject>
#include <QString>

#include <array>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <vector>

// What every test that drives a real game needs, in one place.

namespace fixtures
{

// Zero pacing, so a whole 26-round game takes only its bots' thinking, a second or two at
// most with a Reckoner. Every publish is followed by one of these waits, and at 250ms a
// card a full schedule would be several minutes per test case.
inline Pacing instant()
{
    return Pacing{ std::chrono::milliseconds(0), std::chrono::milliseconds(0),
                   std::chrono::milliseconds(0) };
}

// Two seats by default, the fewest that make a game and what the shutdown and bridge suites want;
// four give a table with a real trick in it. `humanSeat` is a plain parameter, so a test can pass
// one without prepare() for that seat and get a setup the engine rejects by name.
inline romanian_whist::GameSetup buildSetup(std::size_t seatCount = 2,
                                            std::optional<std::uint32_t> seed = 42u,
                                            std::optional<std::size_t> humanSeat = std::nullopt)
{
    using namespace romanian_whist;

    // Six, the most seats the engine accepts.
    static const std::array<std::string, 6> names = { "Ana", "Bogdan", "Cristina",
                                                      "Dan", "Elena",  "Florin" };

    GameSetup setup;

    for(std::size_t i = 0; i < seatCount; i++)
    {
        // A caller asking for more seats than names is a test bug, and the fallback lets the engine
        // say so: indexing past the end would be undefined behaviour reached before
        // GameEngine::start() validates the count.
        const std::string name = i < names.size() ? names[i] : "Seat " + std::to_string(i + 1);

        // That seat's provider stays null, as a caller of GameController::start() is contracted to
        // leave it: start() fills that one seat, and only that one, with a SeatProvider forwarding
        // to the QtMoveProvider the controller owns.
        if(humanSeat && *humanSeat == i)
        {
            setup.seats.push_back(SeatSetup{ name, nullptr });
            continue;
        }

        // Deterministic strategies only, never RandomCardStrategy even seeded: its draw count
        // depends on what every other seat bids, so any behavioural change desyncs its stream and
        // hides where the difference is. The engine's golden suite excludes it too.
        std::unique_ptr<IStrategy> strategy;

        switch(i % 3)
        {
        case 0:  strategy = std::make_unique<LowRiskStrategy>(); break;
        case 1:  strategy = std::make_unique<DuckingStrategy>(); break;
        default: strategy = std::make_unique<FirstCardStrategy>(); break;
        }

        setup.seats.push_back(SeatSetup{ name,
                                         std::make_unique<AiMoveProvider>(std::move(strategy)) });
    }

    setup.structure = GameStructure::S_181;

    // Stated although it is the engine's default: it appends a Forehead round and then a Hidden
    // one, and HumanSeatTests asserts on both.
    setup.endWithForeheadAndHidden = true;

    setup.shuffleSeed = seed;

    return setup;
}

// The lowest bid a prompt permits: 0, or 1 where 0 is the forbidden one.
inline unsigned int lowestLegalBid(const BetPrompt& prompt)
{
    // Walked rather than written as `forbidden == 0 ? 1 : 0`, which is the same answer everywhere
    // it is defined and undefined in the one place it is not: a 0-card round would have that bid 1
    // against a hand of none.
    for(std::size_t bet = 0; bet <= prompt.handSize; bet++)
    {
        const unsigned int candidate = static_cast<unsigned int>(bet);

        // Never `prompt.forbiddenBet`: QtMoveProvider::makeBet() re-prompts rather than hand the
        // engine an illegal bet, so the game loops on the prompt and every assertion after it is
        // unreachable. HumanSeatTests' kPromptCeiling ends that loop.
        if(!prompt.forbiddenBet || candidate != *prompt.forbiddenBet)
            return candidate;
    }

    // Unreachable: forbiddenBet is one value and the range holds at least one
    // more, every round the engine schedules having at least one card.
    return 0;
}

// The first legal slot in a play prompt, and 0 in a blind round where every slot
// is playable and there are no entries to walk.
inline std::size_t firstLegalSlot(const PlayPrompt& prompt)
{
    for(std::size_t slot = 0; slot < prompt.entries.size(); slot++)
    {
        // First legal, not slot 0 regardless: playCard() re-prompts rather than hand the engine an
        // illegal card, so the game loops on the prompt and every assertion after it is
        // unreachable. HumanSeatTests' kPromptCeiling ends that loop.
        if(prompt.entries[slot].legal)
            return slot;
    }

    // Two ways here, and both mean 0: a blind round, where entries is empty and
    // handIndex still carries the one position; and a hand with entries but
    // nothing legal, which playCard() never raises a prompt for at all.
    return 0;
}

// Records which of the three terminal signals fired, and lets the test thread wait for any of them.
// Never destroy one mid-emit: a slot already entered runs to completion, so let it go out of scope
// only after await() has returned and the game has been stopped or has ended.
class Outcome
{
public:
    explicit Outcome(GameController& controller)
    {
        // On the bridge, which reaches the game thread, and direct, so a handler runs as the signal
        // is emitted. A queued connection or the controller's mirrors of these signals would need
        // the event loop pumped to see anything, and await() would time out.
        QObject::connect(controller.bridge(), &GameBridge::gameOver, &context,
                         [this](std::vector<romanian_whist::Standing>,
                                std::vector<romanian_whist::Standing>) { record(overCount); },
                         Qt::DirectConnection);

        QObject::connect(controller.bridge(), &GameBridge::gameStopped, &context,
                         [this] { record(stoppedCount); }, Qt::DirectConnection);

        QObject::connect(controller.bridge(), &GameBridge::gameFailed, &context,
                         [this](QString what)
        {
            {
                std::lock_guard lock(mutex);
                failure = what.toStdString();
            }
            record(failedCount);
        }, Qt::DirectConnection);
    }

    // Returns false on timeout rather than hanging.
    bool await(std::chrono::milliseconds within = std::chrono::seconds(10))
    {
        std::unique_lock lock(mutex);
        return cv.wait_for(lock, within, [this] { return finished; });
    }

    std::atomic<int> overCount{ 0 };
    std::atomic<int> stoppedCount{ 0 };
    std::atomic<int> failedCount{ 0 };

    std::string failureMessage()
    {
        std::lock_guard lock(mutex);
        return failure;
    }

private:
    void record(std::atomic<int>& counter)
    {
        counter++;

        {
            std::lock_guard lock(mutex);
            finished = true;

            // Notified under the lock, so the test cannot destroy this Outcome while this thread is
            // inside notify_all(), since the waiter cannot leave wait_for() without the mutex.
            // ThreadSanitizer reports that as pthread_cond_destroy racing pthread_cond_broadcast.
            cv.notify_all();
        }
    }

    std::mutex mutex;
    std::condition_variable cv;
    bool finished = false;
    std::string failure;

    // The connections' context, so Qt drops them when the Outcome dies: an Outcome is often a
    // scoped local and its controller is not, so a context-free lambda would leave a dangling
    // `this` connected. Last, so it is destroyed first, before what the handlers touch.
    QObject context;
};

// Every step a stepped bridge raises, in order, recorded on the game thread where it is raised.
// Direct, so a test thread can wait on one without pumping an event loop. Never destroy one while
// its game thread can still raise a step: stop the game first.
class StepWatcher
{
public:
    explicit StepWatcher(GameBridge& _bridge) : bridge(_bridge)
    {
        QObject::connect(&bridge, &GameBridge::stepReached, &context, [this](GameStep step)
        {
            {
                std::lock_guard lock(mutex);
                reached.push_back(step);
                cv.notify_all();
            }

            // Outside the lock: the release is the game thread's own, and the test thread may be
            // reading the list meanwhile.
            if(releasingAtOnce)
                bridge.releaseStep();
        }, Qt::DirectConnection);
    }

    // Releases each step from inside the signal, as it is raised. Set it before the game starts.
    void releaseAtOnce() { releasingAtOnce = true; }

    // Returns false on timeout rather than hanging.
    bool awaitCount(std::size_t count, std::chrono::milliseconds within = std::chrono::seconds(10))
    {
        std::unique_lock lock(mutex);
        return cv.wait_for(lock, within, [this, count] { return reached.size() >= count; });
    }

    std::vector<GameStep> steps()
    {
        std::lock_guard lock(mutex);
        return reached;
    }

    std::size_t count()
    {
        std::lock_guard lock(mutex);
        return reached.size();
    }

private:
    GameBridge& bridge;
    std::mutex mutex;
    std::condition_variable cv;
    std::vector<GameStep> reached;
    std::atomic<bool> releasingAtOnce{ false };

    // Last, so it is destroyed first and drops the connection before the members it touches.
    QObject context;
};

// The engine's own callbacks as a game observer sees them, in the order they fire. Added after the
// bridge, so it is called only once the bridge has returned from the same callback: at a held step
// its log is one short of the steps reached.
class CallbackLog : public romanian_whist::IGameObserver
{
public:
    std::vector<StepKind> kinds()
    {
        std::lock_guard lock(mutex);
        return log;
    }

    std::size_t count()
    {
        std::lock_guard lock(mutex);
        return log.size();
    }

    void onGameStarted(const romanian_whist::GameEngine&) override { add(StepKind::GameStarted); }
    void onRoundStarted(const romanian_whist::GameEngine&) override { add(StepKind::RoundStarted); }

    void onBetRequested(const romanian_whist::GameEngine&, romanian_whist::Seat) override
    {
        add(StepKind::BetRequested);
    }

    void onBetPlaced(const romanian_whist::GameEngine&, romanian_whist::Seat, unsigned int) override
    {
        add(StepKind::BetPlaced);
    }

    void onBettingComplete(const romanian_whist::GameEngine&) override
    {
        add(StepKind::BettingComplete);
    }

    void onTrickStarted(const romanian_whist::GameEngine&, unsigned int,
                        romanian_whist::Seat) override
    {
        add(StepKind::TrickStarted);
    }

    void onCardRequested(const romanian_whist::GameEngine&, romanian_whist::Seat) override
    {
        add(StepKind::CardRequested);
    }

    void onCardPlayed(const romanian_whist::GameEngine&, romanian_whist::Seat,
                      const romanian_whist::Card&) override
    {
        add(StepKind::CardPlayed);
    }

    void onTrickWon(const romanian_whist::GameEngine&, romanian_whist::Seat, unsigned int) override
    {
        add(StepKind::TrickWon);
    }

    void onRoundScored(const romanian_whist::GameEngine&) override { add(StepKind::RoundScored); }
    void onRoundComplete(const romanian_whist::GameEngine&) override
    {
        add(StepKind::RoundComplete);
    }
    void onGameOver(const romanian_whist::GameEngine&) override { add(StepKind::GameOver); }
    void onGameStopped(const romanian_whist::GameEngine&) override { add(StepKind::GameStopped); }

private:
    void add(StepKind kind)
    {
        std::lock_guard lock(mutex);
        log.push_back(kind);
    }

    std::mutex mutex;
    std::vector<StepKind> log;
};

// Stops a controller's game when it goes out of scope. Declare it after what the game thread
// writes to, so a failed check that unwinds ends the game before those die.
class StopOnExit
{
public:
    explicit StopOnExit(GameController& _controller) : controller(_controller) {}
    ~StopOnExit() { controller.stop(); }

    StopOnExit(const StopOnExit&) = delete;
    StopOnExit& operator=(const StopOnExit&) = delete;

private:
    GameController& controller;
};

// Whether Alpha samples no more deals than any other Reckoner preset, and looks no further ahead,
// so that a test that plays a whole game with a Reckoner can seat Alpha for all four at the least
// cost.
constexpr bool alphaIsCheapestReckoner()
{
    using Knobs = romanian_whist::reckoner::ReckonerKnobs;
    constexpr Knobs alpha = Knobs::alpha();

    for(const Knobs& other : { Knobs::beta(), Knobs::gamma(), Knobs::delta() })
        if(other.K_play < alpha.K_play || other.K_bid < alpha.K_bid
           || other.bidLookAheadBids < alpha.bidLookAheadBids
           || other.bidLookAheadDeals < alpha.bidLookAheadDeals
           || other.ownLookAheadTricks < alpha.ownLookAheadTricks
           || other.ownLookAheadDeals < alpha.ownLookAheadDeals)
            return false;

    return true;
}

} // namespace fixtures

#endif
