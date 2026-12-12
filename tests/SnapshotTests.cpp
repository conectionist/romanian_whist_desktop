#include <catch2/catch_test_macros.hpp>

#include "CardStringMaker.h"

#include "core/HandLayout.h"
#include "core/Snapshot.h"

#include <romanian_whist/AiMoveProvider.h>
#include <romanian_whist/GameEngine.h>
#include <romanian_whist/IGameObserver.h>
#include <romanian_whist/strategies/DuckingStrategy.h>
#include <romanian_whist/strategies/FirstCardStrategy.h>
#include <romanian_whist/strategies/LowRiskStrategy.h>

#include <algorithm>
#include <array>
#include <cstdint>
#include <memory>
#include <optional>
#include <vector>

using namespace romanian_whist;

// refreshFromEngine() is a hand port of the terminal's GameView.cpp. These tests pin this copy
// in literals, as comparing the two would need the terminal: a change made to match a terminal
// fix has to be deliberate, and one made by accident fails (docs/DECISIONS.md).

namespace
{
constexpr std::uint32_t kSeed = 42;

// Four seats, deterministic strategies only. RandomCardStrategy is excluded even seeded: its draw
// count depends on what every other seat bids, so any behavioural change desyncs its stream and
// turns a located failure into "something changed somewhere".
GameSetup buildSpectatorSetup()
{
    GameSetup setup;

    setup.seats.push_back(SeatSetup{
        "Ana", std::make_unique<AiMoveProvider>(std::make_unique<LowRiskStrategy>()) });
    setup.seats.push_back(SeatSetup{
        "Bogdan", std::make_unique<AiMoveProvider>(std::make_unique<DuckingStrategy>()) });
    setup.seats.push_back(SeatSetup{
        "Cristina", std::make_unique<AiMoveProvider>(std::make_unique<FirstCardStrategy>()) });
    setup.seats.push_back(SeatSetup{
        "Dan", std::make_unique<AiMoveProvider>(std::make_unique<LowRiskStrategy>()) });

    setup.structure = GameStructure::S_181;
    setup.endWithForeheadAndHidden = true;
    setup.all1GamesAreForehead = false;
    setup.shuffleSeed = kSeed;

    return setup;
}

// Captures a snapshot at each point the tests read: start, first deal, mid-bidding, mid-trick and
// the last scored round. `humanSeat` is set before the refresh, as publish() does, because with
// -1 no hand is filled.
struct Capture : IGameObserver
{
    int humanSeat = -1;

    std::optional<GameSnapshot> atStart;
    std::optional<GameSnapshot> firstDealt;
    std::optional<GameSnapshot> midBidding;
    std::optional<GameSnapshot> midTrick;
    std::optional<GameSnapshot> lastScored;

    // Every snapshot published in a Forehead or Hidden round, so the blind-hand
    // assertion can be made over all of them rather than one lucky frame.
    std::vector<GameSnapshot> blindRounds;

    GameSnapshot take(const GameEngine& engine)
    {
        GameSnapshot snapshot;
        snapshot.humanSeat = humanSeat;
        refreshFromEngine(snapshot, engine);

        if(snapshot.roundType != RoundType::Normal)
            blindRounds.push_back(snapshot);

        return snapshot;
    }

    void onGameStarted(const GameEngine& engine) override { atStart = take(engine); }

    // onGameStarted fires before the deal, so anything about cards has to be asserted from here:
    // dealt, trump known, no trick played yet.
    void onRoundStarted(const GameEngine& engine) override
    {
        const GameSnapshot snapshot = take(engine);

        if(!firstDealt)
            firstDealt = snapshot;
    }

    void onBetPlaced(const GameEngine& engine, Seat, unsigned int) override
    {
        // The first round in which two seats have bid and two have not, which
        // is what makes hasBet worth asserting.
        const GameSnapshot snapshot = take(engine);

        if(!midBidding && snapshot.betsPlaced == 2)
            midBidding = snapshot;
    }

    void onCardPlayed(const GameEngine& engine, Seat, const Card&) override
    {
        const GameSnapshot snapshot = take(engine);

        // A partly played trick: two cards down, two to come.
        if(!midTrick && snapshot.table.size() == 2)
            midTrick = snapshot;
    }

    void onRoundScored(const GameEngine& engine) override
    {
        // Overwritten each round, so what survives is the last one - the only
        // callback at which the engine still names the round just scored.
        lastScored = take(engine);
    }
};

std::unique_ptr<GameEngine> playFullGame(Capture& capture)
{
    auto engine = std::make_unique<GameEngine>();
    engine->addObserver(&capture);
    engine->start(buildSpectatorSetup());
    engine->run();
    return engine;
}
}

TEST_CASE("A snapshot taken at onGameStarted describes a dealt-but-unplayed round", "[snapshot]")
{
    Capture capture;
    const auto engine = playFullGame(capture);

    REQUIRE(capture.atStart.has_value());
    const GameSnapshot& snapshot = *capture.atStart;

    // roundNumber is 1-based; the engine's getCurrentRoundIndex() is not.
    REQUIRE(snapshot.roundNumber == 1);

    // 1-8-1 over four seats, plus the appended Forehead and Hidden rounds.
    REQUIRE(snapshot.roundCount == 26);
    REQUIRE(snapshot.trickCount == 1);
    REQUIRE(snapshot.roundType == RoundType::Normal);

    // Not dealt yet: onGameStarted fires as the last act of GameEngine::start(), with the engine
    // idle. The schedule exists but there is no trump and no card in any hand, so the first
    // published snapshot is a pre-deal frame and anything drawing cards from it draws nothing.
    REQUIRE_FALSE(snapshot.hasTrump);
    REQUIRE(snapshot.trickNumber == 0);
    REQUIRE(snapshot.table.empty());
    REQUIRE_FALSE(snapshot.hasLeadSuit);
    REQUIRE(snapshot.betsPlaced == 0);
    REQUIRE(snapshot.betSum == 0);

    REQUIRE(snapshot.seats.size() == 4);
    REQUIRE(snapshot.seats[0].name == "Ana");
    REQUIRE(snapshot.seats[3].name == "Dan");

    for(const SeatView& seat : snapshot.seats)
    {
        REQUIRE(seat.cardsLeft == 0);
        REQUIRE_FALSE(seat.hasBet);
        REQUIRE(seat.totalScore == 0);
        REQUIRE(seat.tricksWon == 0);
    }

    // A spectator game has no human seat, so no hand is filled for anyone.
    REQUIRE(snapshot.humanSeat == -1);
    REQUIRE(snapshot.hand.empty());
}

TEST_CASE("Bets in progress are told apart from a genuine bid of zero", "[snapshot]")
{
    Capture capture;
    const auto engine = playFullGame(capture);

    REQUIRE(capture.midBidding.has_value());
    const GameSnapshot& snapshot = *capture.midBidding;

    REQUIRE(snapshot.betsPlaced == 2);

    unsigned int seatsWithBets = 0;
    unsigned int summed = 0;

    for(const SeatView& seat : snapshot.seats)
    {
        if(seat.hasBet)
        {
            seatsWithBets++;
            summed += seat.bet;
        }
        else
        {
            // The field that makes hasBet necessary: a seat that has not bid
            // reads bet == 0, exactly as a seat that bid nothing does.
            REQUIRE(seat.bet == 0);
        }
    }

    REQUIRE(seatsWithBets == snapshot.betsPlaced);
    REQUIRE(summed == snapshot.betSum);

    // Bidding order is a permutation of 1..4, whoever opened the round.
    std::vector<unsigned int> orders;
    for(const SeatView& seat : snapshot.seats)
        orders.push_back(seat.bidOrder);

    std::sort(orders.begin(), orders.end());
    REQUIRE(orders == std::vector<unsigned int>{ 1, 2, 3, 4 });
}

TEST_CASE("A partly played trick reads its seats off the trick, not the leader", "[snapshot]")
{
    Capture capture;
    const auto engine = playFullGame(capture);

    REQUIRE(capture.midTrick.has_value());
    const GameSnapshot& snapshot = *capture.midTrick;

    REQUIRE(snapshot.table.size() == 2);
    REQUIRE(snapshot.hasLeadSuit);

    // leadSeat is whoever led this trick: the seat of its first card. getTrickLeaderSeat() is not
    // that from the moment a trick is won.
    REQUIRE(snapshot.leadSeat == snapshot.table.front().seatIndex);
    REQUIRE(snapshot.table.front().card.suit == snapshot.leadSuit);

    // Exactly one card is winning, and it is the engine's answer rather than
    // anything recomputed here.
    unsigned int winning = 0;
    for(const PlayedCardView& played : snapshot.table)
    {
        if(played.isWinning)
            winning++;
    }

    REQUIRE(winning == 1);
}

TEST_CASE("The last scored round is the last round in the schedule", "[snapshot]")
{
    Capture capture;
    const auto engine = playFullGame(capture);

    REQUIRE(capture.lastScored.has_value());
    const GameSnapshot& snapshot = *capture.lastScored;

    // onRoundScored is the last callback at which the engine still names the
    // round it just scored, which is why the round sheet is drawn from it.
    REQUIRE(snapshot.roundNumber == snapshot.roundCount);
    REQUIRE(snapshot.roundNumber == 26);

    // endWithForeheadAndHidden appends a Forehead round and then a Hidden one.
    REQUIRE(snapshot.roundType == RoundType::Hidden);

    // Scores are calculated but not yet committed at this callback, so the two
    // are readable side by side - which is what the round sheet needs.
    for(const SeatView& seat : snapshot.seats)
        REQUIRE(seat.cardsLeft == 0);
}

TEST_CASE("The human's own hand is empty in a Forehead or Hidden round", "[snapshot]")
{
    // canSeeHand(human, human) is false in both blind round types, so the snapshot hand is empty
    // there. A hand widget driven by it shows nothing while the engine parks on a card it will
    // never be given, and the game stalls in the last two rounds.
    Capture capture;
    capture.humanSeat = 0;

    const auto engine = playFullGame(capture);

    REQUIRE_FALSE(capture.blindRounds.empty());

    bool sawForehead = false;
    bool sawHidden = false;

    for(const GameSnapshot& snapshot : capture.blindRounds)
    {
        REQUIRE(snapshot.humanSeat == 0);
        REQUIRE(snapshot.hand.empty());

        sawForehead = sawForehead || snapshot.roundType == RoundType::Forehead;
        sawHidden = sawHidden || snapshot.roundType == RoundType::Hidden;

        // Forehead is the round where everyone else's hand is visible: the other half of the same
        // canSeeHand() question.
        if(snapshot.roundType == RoundType::Forehead)
        {
            for(const SeatView& seat : snapshot.seats)
            {
                if(seat.seatIndex != 0 && seat.cardsLeft > 0)
                    REQUIRE(seat.hand.size() == seat.cardsLeft);
            }
        }

        // Hidden: nobody's hand is visible, including everyone else's.
        if(snapshot.roundType == RoundType::Hidden)
        {
            for(const SeatView& seat : snapshot.seats)
                REQUIRE(seat.hand.empty());
        }
    }

    REQUIRE(sawForehead);
    REQUIRE(sawHidden);
}

TEST_CASE("A seated human sees their own hand in a normal round", "[snapshot]")
{
    // The counterweight to the test above: if `hand` were empty everywhere, that
    // one would pass for the wrong reason.
    Capture capture;
    capture.humanSeat = 0;

    const auto engine = playFullGame(capture);

    // From onRoundStarted, not onGameStarted: the latter fires before the deal, where every hand is
    // empty and this would pass with 0 == 0.
    REQUIRE(capture.firstDealt.has_value());
    const GameSnapshot& snapshot = *capture.firstDealt;

    REQUIRE(snapshot.humanSeat == 0);
    REQUIRE(snapshot.roundType == RoundType::Normal);
    REQUIRE(snapshot.seats[0].cardsLeft > 0);
    REQUIRE(snapshot.hand.size() == snapshot.seats[0].cardsLeft);

    // A snapshot's hand carries no legality - it is laid out with an empty legal
    // set, which is what says "nothing is being chosen here".
    for(const HandEntry& entry : snapshot.hand)
        REQUIRE(entry.legal);

    // And in a Normal round nobody else's hand is visible.
    for(const SeatView& seat : snapshot.seats)
    {
        if(seat.seatIndex != 0)
            REQUIRE(seat.hand.empty());
    }
}

namespace
{
std::vector<Card> cardsOf(const std::vector<HandEntry>& entries)
{
    std::vector<Card> cards;

    for(const HandEntry& entry : entries)
        cards.push_back(entry.card);

    return cards;
}

// Every callback that publishes a frame, each handed to seen() with the engine. A game played
// under it is read at every point the client reads it.
struct EveryFrame : IGameObserver
{
    virtual void seen(const GameEngine& engine) = 0;

    void onGameStarted(const GameEngine& engine) override { seen(engine); }
    void onRoundStarted(const GameEngine& engine) override { seen(engine); }
    void onBetRequested(const GameEngine& engine, Seat) override { seen(engine); }
    void onBetPlaced(const GameEngine& engine, Seat, unsigned int) override { seen(engine); }
    void onBettingComplete(const GameEngine& engine) override { seen(engine); }
    void onTrickStarted(const GameEngine& engine, unsigned int, Seat) override { seen(engine); }
    void onCardRequested(const GameEngine& engine, Seat) override { seen(engine); }
    void onCardPlayed(const GameEngine& engine, Seat, const Card&) override { seen(engine); }
    void onTrickWon(const GameEngine& engine, Seat, unsigned int) override { seen(engine); }
    void onRoundScored(const GameEngine& engine) override { seen(engine); }
    void onRoundComplete(const GameEngine& engine) override { seen(engine); }
};

// Takes each frame twice, with the open hands off and on, and holds both for the cases below to
// read.
struct OpenHandsFrames : EveryFrame
{
    int humanSeat = -1;

    std::vector<GameSnapshot> plain;
    std::vector<GameSnapshot> open;

    void seen(const GameEngine& engine) override
    {
        for(const bool opened : { false, true })
        {
            GameSnapshot snapshot;
            snapshot.humanSeat = humanSeat;
            snapshot.openHands = opened;
            refreshFromEngine(snapshot, engine);

            (opened ? open : plain).push_back(std::move(snapshot));
        }
    }
};

OpenHandsFrames playForOpenHands(int humanSeat)
{
    OpenHandsFrames frames;
    frames.humanSeat = humanSeat;

    const auto engine = std::make_unique<GameEngine>();
    engine->addObserver(&frames);
    engine->start(buildSpectatorSetup());
    engine->run();

    return frames;
}
}

TEST_CASE("With the open hands off no seat carries open cards", "[snapshot]")
{
    const OpenHandsFrames frames = playForOpenHands(0);

    REQUIRE(frames.plain.size() > 500);

    bool sawForeheadHand = false;

    for(const GameSnapshot& snapshot : frames.plain)
    {
        REQUIRE_FALSE(snapshot.openHands);

        for(const SeatView& seat : snapshot.seats)
        {
            REQUIRE(seat.openHand.empty());

            // The rule the open cards must not weaken: a Forehead round still fills the other
            // seats' hand, and nothing else does.
            if(snapshot.roundType == RoundType::Forehead && seat.seatIndex != 0
               && seat.cardsLeft > 0)
            {
                REQUIRE(seat.hand.size() == seat.cardsLeft);
                sawForeheadHand = true;
            }
        }
    }

    REQUIRE(sawForeheadHand);
}

TEST_CASE("With the open hands on every other seat carries its cards in display order",
          "[snapshot]")
{
    const OpenHandsFrames frames = playForOpenHands(0);

    REQUIRE(frames.open.size() == frames.plain.size());

    unsigned int filled = 0;

    for(const GameSnapshot& snapshot : frames.open)
    {
        REQUIRE(snapshot.openHands);

        for(const SeatView& seat : snapshot.seats)
        {
            // The human's own cards are snapshot.hand, so the seat holds none of these.
            if(seat.isHuman)
            {
                REQUIRE(seat.openHand.empty());
                continue;
            }

            REQUIRE(seat.openHand.size() == seat.cardsLeft);

            for(const HandEntry& entry : seat.openHand)
                REQUIRE(entry.legal);

            if(!seat.openHand.empty())
                filled++;
        }
    }

    REQUIRE(filled > 0);
}

TEST_CASE("The open cards are the engine's hand in the order a hand is laid out", "[snapshot]")
{
    struct Reader : EveryFrame
    {
        unsigned int compared = 0;

        void seen(const GameEngine& engine) override
        {
            GameSnapshot snapshot;
            snapshot.humanSeat = 0;
            snapshot.openHands = true;
            refreshFromEngine(snapshot, engine);

            for(unsigned int i = 1; i < engine.getPlayerCount(); i++)
            {
                const std::vector<HandEntry> expected =
                    layOutHand(engine.getPlayers().at(i).getHand(), {},
                               engine.getCurrentTrumpCard())
                        .entries;

                REQUIRE(cardsOf(snapshot.seats[i].openHand) == cardsOf(expected));
                compared += expected.empty() ? 0u : 1u;
            }
        }
    } reader;

    GameEngine engine;
    engine.addObserver(&reader);
    engine.start(buildSpectatorSetup());
    engine.run();

    REQUIRE(reader.compared > 0);
}

TEST_CASE("The open cards leave what the human and the racks read alone", "[snapshot]")
{
    // Every frame twice, so the open cards are the only difference there can be: `hand` and
    // `snapshot.hand` follow canSeeHand() as they did, which is what a rack draws faces from.
    const OpenHandsFrames frames = playForOpenHands(0);

    REQUIRE(frames.open.size() == frames.plain.size());

    bool sawNormalRound = false;
    bool sawHiddenRound = false;

    for(std::size_t frame = 0; frame < frames.plain.size(); frame++)
    {
        const GameSnapshot& plain = frames.plain[frame];
        const GameSnapshot& open = frames.open[frame];

        REQUIRE(cardsOf(open.hand) == cardsOf(plain.hand));
        REQUIRE(open.seats.size() == plain.seats.size());

        for(std::size_t i = 0; i < plain.seats.size(); i++)
        {
            REQUIRE(cardsOf(open.seats[i].hand) == cardsOf(plain.seats[i].hand));
            REQUIRE(open.seats[i].cardsLeft == plain.seats[i].cardsLeft);

            if(plain.roundType == RoundType::Normal && i != 0 && plain.seats[i].cardsLeft > 0)
            {
                // A Normal round: the rack has nothing to draw faces from, and the open cards
                // are there all the same.
                REQUIRE(open.seats[i].hand.empty());
                REQUIRE_FALSE(open.seats[i].openHand.empty());
                sawNormalRound = true;
            }

            if(plain.roundType == RoundType::Hidden && i != 0 && plain.seats[i].cardsLeft > 0)
            {
                REQUIRE(open.seats[i].hand.empty());
                REQUIRE_FALSE(open.seats[i].openHand.empty());
                sawHiddenRound = true;
            }
        }
    }

    REQUIRE(sawNormalRound);
    REQUIRE(sawHiddenRound);
}

TEST_CASE("A seat's open cards shrink as it plays them", "[snapshot]")
{
    struct Watcher : IGameObserver
    {
        std::array<std::vector<Card>, 4> openAtRequest;
        unsigned int playsChecked = 0;

        static GameSnapshot frame(const GameEngine& engine)
        {
            GameSnapshot snapshot;
            snapshot.humanSeat = 0;
            snapshot.openHands = true;
            refreshFromEngine(snapshot, engine);

            return snapshot;
        }

        void onCardRequested(const GameEngine& engine, Seat seat) override
        {
            openAtRequest[seat.index] = cardsOf(frame(engine).seats[seat.index].openHand);
        }

        void onCardPlayed(const GameEngine& engine, Seat seat, const Card& card) override
        {
            if(seat.index == 0)
                return;

            const std::vector<Card> before = openAtRequest[seat.index];
            const std::vector<Card> after = cardsOf(frame(engine).seats[seat.index].openHand);

            // One card fewer, and the one that went to the table is the one that is gone.
            REQUIRE(before.size() == after.size() + 1);
            REQUIRE(std::find(before.begin(), before.end(), card) != before.end());
            REQUIRE(std::find(after.begin(), after.end(), card) == after.end());

            playsChecked++;
        }
    } watcher;

    GameEngine engine;
    engine.addObserver(&watcher);
    engine.start(buildSpectatorSetup());
    engine.run();

    REQUIRE(watcher.playsChecked > 100);
}

TEST_CASE("In a game nobody plays every seat's cards are open", "[snapshot]")
{
    // No human seat, so there is no seat whose hand is its own snapshot.hand.
    const OpenHandsFrames frames = playForOpenHands(-1);

    for(const GameSnapshot& snapshot : frames.open)
    {
        for(const SeatView& seat : snapshot.seats)
            REQUIRE(seat.openHand.size() == seat.cardsLeft);
    }
}
