#include <catch2/catch_test_macros.hpp>

#include "CardStringMaker.h"
#include "TestTiming.h"

#include "engine/GameAbandoned.h"
#include "engine/GameBridge.h"
#include "engine/QtMoveProvider.h"

#include <romanian_whist/AiMoveProvider.h>
#include <romanian_whist/BetContext.h>
#include <romanian_whist/GameEngine.h>
#include <romanian_whist/PlayContext.h>
#include <romanian_whist/strategies/LowRiskStrategy.h>

#include <atomic>
#include <chrono>
#include <cstddef>
#include <memory>
#include <optional>
#include <thread>
#include <utility>
#include <vector>

using namespace romanian_whist;

// Headless: no QThread, no event loop, no engine. The provider parks on a condition variable and
// submit() answers it on another thread, which is the shape a click has, so two std::threads are
// all the Qt machinery these tests need.

// The bridge is real but inert: its signals have no connections, so raising a prompt through it
// returns at once. A bridge with GUI-thread affinity and a queued connection is not covered here.

namespace
{
// Blocks until the provider has raised a prompt newer than `after`. A fixed sleep cannot do this:
// a submit() that runs before the worker bumps its generation is dropped as stale and the
// provider parks forever, which surfaces as a hang, not a failure, and only on a loaded runner.
unsigned int waitForPrompt(const std::atomic<unsigned int>& promptId, unsigned int after)
{
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(10);

    while(promptId.load() <= after)
    {
        REQUIRE(std::chrono::steady_clock::now() < deadline);
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }

    return promptId.load();
}

// What ParkedPlay's destructor does, for the tests that drive a worker directly
// rather than through the fixture. Same hazard, one step quieter: a bare
// std::thread destroyed while joinable calls std::terminate rather than hanging,
// which still takes the run down mid-report.
//
// The worker lambdas it guards have to swallow GameAbandoned, or the abandon()
// below throws off a std::thread and terminates anyway.
class JoinGuard
{
public:
    JoinGuard(QtMoveProvider& _provider, std::thread _worker)
        : provider(_provider), worker(std::move(_worker))
    {
    }

    ~JoinGuard()
    {
        if(worker.joinable())
        {
            provider.abandon();
            worker.join();
        }
    }

    void join() { worker.join(); }

private:
    QtMoveProvider& provider;
    std::thread worker;
};

const Card SpadesAce(Rank::Ace, Suit::Spades);
const Card HeartsKing(Rank::King, Suit::Hearts);
const Card DiamondsSeven(Rank::Seven, Suit::Diamonds);

const std::vector<Card> Hand{ SpadesAce, HeartsKing, DiamondsSeven };

// Runs playCard() on its own thread and records what came back, so the test
// thread stands in for the GUI and can submit while the provider is parked.
class ParkedPlay
{
public:
    // Watches the bridge so the test can wait for a prompt to actually exist
    // rather than guess at how long raising one takes.
    ParkedPlay(GameBridge& bridge, QtMoveProvider& _provider, const std::vector<Card>& hand)
        : provider(_provider), context{ hand, played, std::nullopt, std::nullopt, 0, 0 }
    {
        // No receiver context, so the lambda runs on the worker thread as the prompt is raised: an
        // exact synchronisation point for waitForPrompt(), not an estimate.
        QObject::connect(&bridge, &GameBridge::cardRequested, [this](PlayPrompt prompt)
        {
            // `raised` crosses from the worker to the test thread with only this atomic between
            // them. Storing the id last releases it and waitForPrompt()'s load acquires it; the
            // other order shows a reader a half-written prompt: a data race ThreadSanitizer finds.
            const unsigned int id = prompt.promptId;
            raised = std::move(prompt);
            lastPrompt.store(id);
        });

        worker = std::thread([this]
        {
            try
            {
                result = provider.playCard(context);
            }
            catch(const GameAbandoned&)
            {
                threw = true;
            }

            done = true;
        });
    }

    // Abandons before it joins: otherwise a failed `REQUIRE` unwinds into a join on a worker that
    // is still parked on the provider's condition variable, and the suite hangs forever, printing
    // nothing.
    ~ParkedPlay()
    {
        if(worker.joinable())
        {
            // Only latches a flag, so it is safe while the worker is parked, parking or finished;
            // the worker lambda catches the GameAbandoned that comes back.
            provider.abandon();
            worker.join();
        }
    }

    void join() { worker.join(); }

    // Waits for the prompt after `after` to be raised, and returns its id.
    unsigned int awaitPrompt(unsigned int after = 0) { return waitForPrompt(lastPrompt, after); }

    void settle() const { std::this_thread::sleep_for(fixtures::kStaysBlocked); }

    std::atomic<bool> done{ false };
    std::atomic<bool> threw{ false };
    std::atomic<unsigned int> lastPrompt{ 0 };
    std::optional<std::size_t> result;
    PlayPrompt raised;

private:
    QtMoveProvider& provider;
    std::vector<Card> played;
    PlayContext context;
    std::thread worker;
};
}

TEST_CASE("A submission for the live prompt is accepted", "[provider]")
{
    GameBridge bridge(Seat{ 0 }, Pacing{});
    QtMoveProvider provider(&bridge);

    ParkedPlay parked(bridge, provider, Hand);
    const unsigned int prompt = parked.awaitPrompt();

    REQUIRE(prompt == 1); // the first prompt this provider ever raised
    REQUIRE_FALSE(parked.done);

    provider.submit(prompt, 0);
    parked.join();

    REQUIRE(parked.done);
    REQUIRE(parked.result.has_value());
    REQUIRE(*parked.result == 0);
}

TEST_CASE("A submission for a stale generation is dropped", "[provider]")
{
    GameBridge bridge(Seat{ 0 }, Pacing{});
    QtMoveProvider provider(&bridge);

    ParkedPlay parked(bridge, provider, Hand);
    const unsigned int prompt = parked.awaitPrompt();

    // Answering a generation that is not the live one - a click from a widget
    // drawn for an older prompt.
    provider.submit(prompt + 6, 0);
    parked.settle();

    REQUIRE_FALSE(parked.done);

    // Still parked, and still answerable by the right generation.
    provider.submit(prompt, 1);
    parked.join();

    REQUIRE(*parked.result == 1);
}

TEST_CASE("A second submission for the same prompt is dropped", "[provider]")
{
    GameBridge bridge(Seat{ 0 }, Pacing{});
    QtMoveProvider provider(&bridge);

    ParkedPlay parked(bridge, provider, Hand);
    const unsigned int prompt = parked.awaitPrompt();

    provider.submit(prompt, 2);
    provider.submit(prompt, 0); // a double click; must not overwrite the first
    parked.join();

    REQUIRE(*parked.result == 2);
}

TEST_CASE("A submission with nothing parked does not answer the next prompt", "[provider]")
{
    // The bug the generation gate exists for. Without it, a stray click during a bot's turn sets
    // the answer, and the next prompt returns from cv.wait() at once with a choice made for a
    // different hand, which reaches a player as "it played a card I did not click".
    GameBridge bridge(Seat{ 0 }, Pacing{});
    QtMoveProvider provider(&bridge);

    // Nothing is parked: no prompt has been raised, so the generation is 0 and
    // there is no live prompt for this to answer.
    provider.submit(1, 2);

    ParkedPlay parked(bridge, provider, Hand);
    const unsigned int prompt = parked.awaitPrompt();

    // The prompt is raised. If the stray click had armed it, the provider would
    // have returned already - so this is the assertion, and the settle only
    // gives a broken implementation time to prove it is broken.
    parked.settle();
    REQUIRE_FALSE(parked.done);

    provider.submit(prompt, 0);
    parked.join();

    REQUIRE(*parked.result == 0);
}

TEST_CASE("An illegal choice re-prompts rather than reaching the engine", "[provider]")
{
    // Following spades: only the ace is legal. The prompt marks the rest
    // unplayable and the widget is meant to refuse them; this is what runs when
    // it does not. Handing the engine an illegal play throws out of run() and
    // ends the game.
    GameBridge bridge(Seat{ 0 }, Pacing{});
    QtMoveProvider provider(&bridge);

    std::vector<Card> played{ Card(Rank::Two, Suit::Spades) };
    PlayContext context{ Hand, played, std::nullopt, Suit::Spades, 0, 0 };

    std::atomic<unsigned int> lastPrompt{ 0 };
    QObject::connect(&bridge, &GameBridge::cardRequested,
                     [&lastPrompt](PlayPrompt prompt) { lastPrompt = prompt.promptId; });

    std::atomic<bool> done{ false };
    std::optional<std::size_t> result;

    JoinGuard worker(provider, std::thread([&]
    {
        try
        {
            result = provider.playCard(context);
        }
        catch(const GameAbandoned&)
        {
            // Only reached when the guard unwinds a failed assertion.
        }

        done = true;
    }));

    const unsigned int first = waitForPrompt(lastPrompt, 0);

    // Hand position 1 is the king of hearts - legal only if spades cannot be
    // followed, and this hand can follow.
    provider.submit(first, 1);

    // Re-prompted rather than returned, which is the assertion.
    const unsigned int second = waitForPrompt(lastPrompt, first);
    REQUIRE_FALSE(done);

    // The ace of spades is hand position 0.
    provider.submit(second, 0);
    worker.join();

    REQUIRE(*result == 0);
}

TEST_CASE("A choice past the end of the hand re-prompts", "[provider]")
{
    // handIndex is the only sanctioned way to produce this number, and a widget
    // indexing it with a stale display slot produces one out of range.
    GameBridge bridge(Seat{ 0 }, Pacing{});
    QtMoveProvider provider(&bridge);

    ParkedPlay parked(bridge, provider, Hand);
    const unsigned int first = parked.awaitPrompt();

    provider.submit(first, 99);

    // Re-prompted rather than returned, so a newer generation appears.
    const unsigned int second = parked.awaitPrompt(first);
    REQUIRE(second > first);
    REQUIRE_FALSE(parked.done);

    provider.submit(second, 0);
    parked.join();

    REQUIRE(*parked.result == 0);
}

TEST_CASE("abandon() throws out of a parked provider", "[provider]")
{
    GameBridge bridge(Seat{ 0 }, Pacing{});
    QtMoveProvider provider(&bridge);

    ParkedPlay parked(bridge, provider, Hand);
    parked.awaitPrompt();

    REQUIRE_FALSE(parked.done);

    provider.abandon();
    parked.join();

    REQUIRE(parked.threw);
    REQUIRE_FALSE(parked.result.has_value());
}

TEST_CASE("abandon() throws out of a provider parked on a BET", "[provider]")
{
    // The case above abandons a provider parked in playCard(); this one covers makeBet() at the
    // same layer. The two share one mutex, condition variable and `abandoned` flag with a symmetric
    // check-and-throw around each wait, so a typo in one of the four lines would survive untested.
    GameBridge bridge(Seat{ 0 }, Pacing{});
    QtMoveProvider provider(&bridge);

    BetContext context{ Hand, std::nullopt, false, std::nullopt, RoundType::Normal };

    std::atomic<unsigned int> lastPrompt{ 0 };
    QObject::connect(&bridge, &GameBridge::betRequested,
                     [&lastPrompt](BetPrompt prompt) { lastPrompt = prompt.promptId; });

    std::atomic<bool> done{ false };
    std::atomic<bool> threw{ false };

    // No ParkedBet class: ParkedPlay exists because the play prompt is read back in several cases
    // and needs its release/acquire handoff, while this needs only a thread and a join.
    JoinGuard worker(provider, std::thread([&]
    {
        try
        {
            provider.makeBet(context);
        }
        catch(const GameAbandoned&)
        {
            threw = true;
        }

        done = true;
    }));

    // Parked for real before the abandon lands, so this is the wait being broken
    // into rather than the flag being seen on the way in - which is the next
    // case's question, not this one's.
    waitForPrompt(lastPrompt, 0);
    REQUIRE_FALSE(done);

    provider.abandon();
    worker.join();

    REQUIRE(threw);
}

TEST_CASE("abandon() before the provider parks still throws, rather than hanging", "[provider]")
{
    // A window closed during setup, or between turns. abandon() only latches a
    // flag, so the next wait sees it already set and never blocks - if it did
    // not, this test would hang rather than fail, which is why it is worth
    // having.
    GameBridge bridge(Seat{ 0 }, Pacing{});
    QtMoveProvider provider(&bridge);

    // Counted on the way past, and the count is the point: a provider that
    // raises before it checks the flag tells a GUI that is tearing down to ask
    // for a card, then throws out from under the prompt it just sent.
    std::atomic<int> prompts{ 0 };
    QObject::connect(&bridge, &GameBridge::cardRequested, [&prompts](PlayPrompt) { prompts++; });

    provider.abandon();

    ParkedPlay parked(bridge, provider, Hand);
    parked.join();

    REQUIRE(parked.threw);
    REQUIRE(prompts.load() == 0);
}

TEST_CASE("A bet outside the legal range re-prompts", "[provider]")
{
    GameBridge bridge(Seat{ 0 }, Pacing{});
    QtMoveProvider provider(&bridge);

    // Bidding last, with 2 forbidden: the two rules GameEngine::isBetLegal()
    // applies, restated here because the provider holds no engine reference.
    BetContext context{ Hand, std::nullopt, false, 2u, RoundType::Normal };

    std::atomic<unsigned int> lastPrompt{ 0 };
    QObject::connect(&bridge, &GameBridge::betRequested,
                     [&lastPrompt](BetPrompt prompt) { lastPrompt = prompt.promptId; });

    std::atomic<bool> done{ false };
    unsigned int result = 0;

    JoinGuard worker(provider, std::thread([&]
    {
        try
        {
            result = provider.makeBet(context);
        }
        catch(const GameAbandoned&)
        {
            // Only reached when the guard unwinds a failed assertion.
        }

        done = true;
    }));

    const unsigned int first = waitForPrompt(lastPrompt, 0);
    provider.submit(first, 9); // more tricks than there are cards

    const unsigned int second = waitForPrompt(lastPrompt, first);
    REQUIRE_FALSE(done);
    provider.submit(second, 2); // the forbidden bet

    const unsigned int third = waitForPrompt(lastPrompt, second);
    REQUIRE_FALSE(done);
    provider.submit(third, 1);

    worker.join();

    REQUIRE(result == 1);
}

TEST_CASE("A bet that wraps on the way to unsigned int re-prompts", "[provider]")
{
    // submit() takes a size_t because the other channel it feeds is a hand index. Narrowing a bet
    // first would turn 2^32+1 into a legal bet of 1: the re-prompt loop would manufacture an answer
    // for a bad widget. playCard() checks the untruncated value too, from the same submit().
    if constexpr(sizeof(std::size_t) > sizeof(unsigned int))
    {
        GameBridge bridge(Seat{ 0 }, Pacing{});
        QtMoveProvider provider(&bridge);

        BetContext context{ Hand, std::nullopt, false, std::nullopt, RoundType::Normal };

        std::atomic<unsigned int> lastPrompt{ 0 };
        QObject::connect(&bridge, &GameBridge::betRequested,
                         [&lastPrompt](BetPrompt prompt) { lastPrompt = prompt.promptId; });

        std::atomic<bool> done{ false };
        unsigned int result = 0;

        JoinGuard worker(provider, std::thread([&]
        {
            try
            {
                result = provider.makeBet(context);
            }
            catch(const GameAbandoned&)
            {
                // Only reached when the guard unwinds a failed assertion.
            }

            done = true;
        }));

        const unsigned int first = waitForPrompt(lastPrompt, 0);

        // Low 32 bits are 1 - a bet this hand can legally make, and the value
        // the old code returned. The whole number is far past three cards.
        provider.submit(first, (std::size_t{ 1 } << 32) + 1);

        const unsigned int second = waitForPrompt(lastPrompt, first);
        REQUIRE_FALSE(done);
        provider.submit(second, 1);

        worker.join();

        // 1 because the second submission asked for it, not because the first one wrapped into it.
        REQUIRE(result == 1);
        REQUIRE(second > first);
    }
}

TEST_CASE("A normal round's prompt carries the cards and the way back", "[provider]")
{
    GameBridge bridge(Seat{ 0 }, Pacing{});
    QtMoveProvider provider(&bridge);

    ParkedPlay parked(bridge, provider, Hand);
    parked.awaitPrompt();

    const PlayPrompt& seen = parked.raised;

    REQUIRE_FALSE(seen.blind);
    REQUIRE(seen.entries.size() == Hand.size());
    REQUIRE(seen.handIndex.size() == Hand.size());

    // Every display slot names the card it is drawing, over the whole hand.
    for(std::size_t i = 0; i < seen.entries.size(); i++)
        REQUIRE(Hand[seen.handIndex[i]] == seen.entries[i].card);

    provider.submit(seen.promptId, seen.handIndex[0]);
    parked.join();

    REQUIRE(*parked.result == seen.handIndex[0]);
}

TEST_CASE("A blind round's prompt carries no cards but still carries the way back", "[provider]")
{
    // The round type reaches the provider only through the bridge's cache, as PlayContext carries
    // none, so this needs a real engine in a blind round: all1GamesAreForehead makes round 1 a
    // Forehead round, far cheaper than playing through to the appended ones.
    GameEngine engine;

    GameSetup setup;
    setup.seats.push_back(SeatSetup{
        "Ana", std::make_unique<AiMoveProvider>(std::make_unique<LowRiskStrategy>()) });
    setup.seats.push_back(SeatSetup{
        "Bogdan", std::make_unique<AiMoveProvider>(std::make_unique<LowRiskStrategy>()) });
    setup.structure = GameStructure::S_181;
    setup.all1GamesAreForehead = true;
    setup.shuffleSeed = 42u;

    engine.start(std::move(setup));

    REQUIRE(engine.getCurrentRoundType() == RoundType::Forehead);

    GameBridge bridge(Seat{ 0 }, Pacing{});
    QtMoveProvider provider(&bridge);

    // What the engine does on its way into a round, and the only route by which
    // the round type reaches the provider.
    bridge.onRoundStarted(engine);

    // One card, as every Forehead and Hidden round has.
    const std::vector<Card> oneCard{ SpadesAce };

    ParkedPlay parked(bridge, provider, oneCard);
    parked.awaitPrompt();

    const PlayPrompt& seen = parked.raised;

    // The engine passes the real hand because it has no other one to give, and the prompt must
    // not send it on. handIndex names positions, not cards, so it leaks nothing and its size is
    // how many face-down backs to draw.
    REQUIRE(seen.blind);

    // The card is not sent...
    REQUIRE(seen.entries.empty());

    // ...but the way back is, so the widget can draw a back and submit a click.
    REQUIRE(seen.handIndex.size() == 1);
    REQUIRE(seen.handIndex[0] == 0);

    provider.submit(seen.promptId, seen.handIndex[0]);
    parked.join();

    REQUIRE(*parked.result == 0);
}

// The failure mode of the next two tests is a hang, not an assertion. The handler answers from
// inside the emission on this one thread, so a makeBet()/playCard() that held its mutex across
// the emit would deadlock in submit(), and nothing can time that out: abandon() needs the mutex.
TEST_CASE("A play prompt may be answered inline, on the emitting thread", "[provider]")
{
    GameBridge bridge(Seat{ 0 }, Pacing{});
    QtMoveProvider provider(&bridge);

    std::vector<Card> played;
    PlayContext context{ Hand, played, std::nullopt, std::nullopt, 0, 0 };

    // Three arguments, so Qt makes this a direct connection by definition: the
    // lambda runs on the thread that emits, which here is this one.
    unsigned int prompts = 0;
    QObject::connect(&bridge, &GameBridge::cardRequested, [&](PlayPrompt prompt)
    {
        ++prompts;

        // Out of range the first time, so the re-prompt runs
        // inline too - the loop raises its second prompt from
        // inside the first one's handler.
        provider.submit(prompt.promptId, prompts == 1 ? 99 : 2);
    });

    const std::optional<std::size_t> chosen = provider.playCard(context);

    REQUIRE(chosen.has_value());
    REQUIRE(*chosen == 2);
    REQUIRE(prompts == 2);
}

TEST_CASE("A bet prompt may be answered inline, on the emitting thread", "[provider]")
{
    GameBridge bridge(Seat{ 0 }, Pacing{});
    QtMoveProvider provider(&bridge);

    BetContext context{ Hand, std::nullopt, false, 2u, RoundType::Normal };

    unsigned int prompts = 0;
    QObject::connect(&bridge, &GameBridge::betRequested, [&](BetPrompt prompt)
    {
        ++prompts;

        // The forbidden bet first, for the reason above.
        provider.submit(prompt.promptId, prompts == 1 ? 2 : 1);
    });

    REQUIRE(provider.makeBet(context) == 1);
    REQUIRE(prompts == 2);
}
