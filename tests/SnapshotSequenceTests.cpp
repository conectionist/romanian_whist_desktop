#include <catch2/catch_test_macros.hpp>

#include "CardStringMaker.h"
#include "GameFixtures.h"

#include "core/GameSnapshot.h"
#include "engine/GameBridge.h"

#include <romanian_whist/GameEngine.h>
#include <romanian_whist/Seat.h>

#include <algorithm>
#include <cstddef>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <utility>
#include <vector>

using namespace romanian_whist;

// What must be true of the sequence of snapshots a real game produces, rather than of any one of
// them. Not a re-test of the engine: a projection that drops a card or names the wrong seat fails
// here while the engine stays correct. Why not a diff against the terminal: docs/DECISIONS.md.

// An invariant below names the mutation that must make it fail, and each was checked by applying
// it: a test nobody has watched fail can pass for the wrong reason, as a 0 == 0 comparison does.

namespace
{
constexpr std::size_t kSeats = 4;

// Every snapshot the bridge publishes over a whole game, in order. Collected through the bridge,
// not refreshFromEngine, so publish()'s own humanSeat is under test too and this is the stream
// the window sees. activeSeat is asserted in GameBridgeTests instead.
std::vector<GameSnapshot> playAndCollect(std::optional<Seat> humanSeat = std::nullopt)
{
    // No thread: the engine runs on this one and the bridge is an observer like any other.
    GameBridge bridge(humanSeat, fixtures::instant());

    std::vector<GameSnapshot> frames;

    QObject::connect(&bridge, &GameBridge::stateChanged,
                     [&frames](std::shared_ptr<const GameSnapshot> snapshot)
    { frames.push_back(*snapshot); });

    GameEngine engine;
    engine.addObserver(&bridge);
    engine.start(fixtures::buildSetup(kSeats));
    engine.run();

    // The floor every case stands on. They index frames.front(), scored.back() and seats[seat]
    // directly, so an empty or short stream has to fail with a message rather than read off the
    // end, also when one case runs alone or under --order rand.
    REQUIRE(frames.size() > 500);
    REQUIRE(std::all_of(frames.begin(), frames.end(),
                        [](const GameSnapshot& frame) { return frame.seats.size() == kSeats; }));

    return frames;
}

// The last frame carrying each round number: the onRoundScored frame for rounds 1..n-1, because
// onRoundComplete publishes the advanced index. The final round's last frame is after the commit
// (roundScore 0, total includes it), so use scoredFrameOfEachRound() for anything about scores.
std::vector<GameSnapshot> lastFrameOfEachRound(const std::vector<GameSnapshot>& frames)
{
    std::vector<GameSnapshot> ends;

    for(std::size_t i = 0; i < frames.size(); i++)
    {
        const bool last = (i + 1 == frames.size())
                       || frames[i + 1].roundNumber != frames[i].roundNumber;

        if(last)
            ends.push_back(frames[i]);
    }

    return ends;
}

// The onRoundScored frame of each round: Scoreboard::calculateRoundScore gives 5 + bid or a
// negative number, never zero, and commitRoundScores() resets it. So "roundScore != 0" picks the
// frame exactly, and also on the final round, where the last frame is committed.
std::vector<GameSnapshot> scoredFrameOfEachRound(const std::vector<GameSnapshot>& frames)
{
    std::map<unsigned int, GameSnapshot> scored;

    for(const GameSnapshot& frame : frames)
    {
        if(frame.seats.front().roundScore != 0)
            scored.insert_or_assign(frame.roundNumber, frame);
    }

    std::vector<GameSnapshot> ordered;
    for(auto& [round, frame] : scored)
        ordered.push_back(frame);

    return ordered;
}

bool tableIsComplete(const GameSnapshot& frame)
{
    return frame.table.size() == frame.seats.size();
}
}

TEST_CASE("A game publishes a stream at all", "[sequence]")
{
    // The floor every case below stands on. If the stream were empty or a
    // handful of frames, every "for every frame ..." assertion in this file
    // would pass by iterating nothing - which is exactly the failure mode this
    // suite exists to avoid.
    //
    // playAndCollect() now enforces the same floor for every case, so no case
    // depends on this one having run first. It is restated here because this is
    // where a reader looks for it, and because the full-schedule check below
    // belongs nowhere else.
    const std::vector<GameSnapshot> frames = playAndCollect();

    REQUIRE(frames.size() > 500);

    for(const GameSnapshot& frame : frames)
        REQUIRE(frame.seats.size() == kSeats);

    // And it really did play a whole schedule rather than stopping early.
    REQUIRE(frames.back().roundNumber == frames.back().roundCount);
}

TEST_CASE("The lead seat never drifts to the winner", "[sequence]")
{
    // Mutation: rebuildTable() using getTrickLeaderSeat().index unconditionally instead of
    // played.front().seat.index. Checking leadSeat == table.front().seatIndex would only repeat the
    // assignment, so the property is constancy across the frames of a trick.
    const std::vector<GameSnapshot> frames = playAndCollect();

    unsigned int tricksSeen = 0;
    unsigned int completedFramesSeen = 0;

    std::optional<unsigned int> leadThisTrick;
    unsigned int currentRound = 0;
    unsigned int currentTrick = 0;

    for(const GameSnapshot& frame : frames)
    {
        if(frame.roundNumber != currentRound || frame.trickNumber != currentTrick)
        {
            currentRound = frame.roundNumber;
            currentTrick = frame.trickNumber;
            leadThisTrick.reset();
        }

        // Only frames that carry a trick. With an empty table leadSeat falls back to
        // getTrickLeaderSeat(), which after a win is the winner, correctly: no trick is led yet.
        if(frame.table.empty())
            continue;

        if(!leadThisTrick)
        {
            leadThisTrick = frame.leadSeat;
            tricksSeen++;
        }

        // The engine moves getTrickLeaderSeat() to the winner as a trick is decided, while
        // onTrickWon still carries the full table, so a leader read from it is wrong on one frame.
        REQUIRE(frame.leadSeat == *leadThisTrick);

        if(tableIsComplete(frame))
            completedFramesSeen++;
    }

    // A 4-seat S_181 schedule with the two appended rounds plays 96 tricks.
    REQUIRE(tricksSeen == 96);

    // Spelled out, not a lower bound, so a change in the stream's shape is noticed: 2 frames per
    // trick (last card, onTrickWon), 1 per round (onRoundScored, as the table stays until the next
    // deal), and 2 for the final round (onRoundComplete, onGameOver: the index does not advance).
    REQUIRE(completedFramesSeen == 96 * 2 + 26 + 2);
}

TEST_CASE("Exactly one card on the table is winning", "[sequence]")
{
    // Mutation: in rebuildTable(), set isWinning on none of the entries, or on all of them.
    // isWinning is the engine's own ranking, asked once per card so a partly played trick is
    // answered too; none marked, or two, lets the highlight disagree with the awarded trick.
    const std::vector<GameSnapshot> frames = playAndCollect();

    unsigned int tablesChecked = 0;

    for(const GameSnapshot& frame : frames)
    {
        if(frame.table.empty())
            continue;

        const auto winners = std::count_if(frame.table.begin(), frame.table.end(),
                                           [](const PlayedCardView& c) { return c.isWinning; });

        REQUIRE(winners == 1);
        tablesChecked++;
    }

    REQUIRE(tablesChecked > 300);
}

TEST_CASE("A completed trick holds one card per seat, each seat once", "[sequence]")
{
    // Mutation: push a constant seat index in rebuildTable() rather than entry.seat.index. Seats
    // are read off the engine's trick, not recomputed as (leader + i) % count, which the engine's
    // own header warns against, so this pins that the reading is faithful.
    const std::vector<GameSnapshot> frames = playAndCollect();

    unsigned int completed = 0;

    for(const GameSnapshot& frame : frames)
    {
        if(!tableIsComplete(frame))
            continue;

        std::set<unsigned int> seatsOnTable;
        for(const PlayedCardView& played : frame.table)
            seatsOnTable.insert(played.seatIndex);

        // Every seat exactly once: a set of the same size as the table.
        REQUIRE(seatsOnTable.size() == frame.table.size());

        for(unsigned int seat = 0; seat < kSeats; seat++)
            REQUIRE(seatsOnTable.count(seat) == 1);

        completed++;
    }

    // Same arithmetic as the lead-seat case above, which explains it.
    REQUIRE(completed == 96 * 2 + 26 + 2);
}

TEST_CASE("Tricks won over a round sum to the round's trick count", "[sequence]")
{
    // Mutation: seat.tricksWon = 0 in refreshFromEngine().
    const std::vector<GameSnapshot> frames = playAndCollect();
    const std::vector<GameSnapshot> ends = lastFrameOfEachRound(frames);

    REQUIRE(ends.size() == frames.front().roundCount);

    for(const GameSnapshot& end : ends)
    {
        unsigned int won = 0;
        for(const SeatView& seat : end.seats)
            won += seat.tricksWon;

        REQUIRE(won == end.trickCount);
    }
}

TEST_CASE("Totals accumulate across the round boundary", "[sequence]")
{
    // Mutation: seat.totalScore = game.getRoundScore(...) in refreshFromEngine(). At onRoundScored
    // the round is calculated but not committed, so a scored frame's total is the previous scored
    // frame's total plus its roundScore. Asserted, so a changed commit order shows as off by one.
    const std::vector<GameSnapshot> frames = playAndCollect();
    // Not lastFrameOfEachRound(): the final round's last frame is committed, as the index does not
    // advance there.
    const std::vector<GameSnapshot> scored = scoredFrameOfEachRound(frames);

    REQUIRE(scored.size() == frames.front().roundCount);

    unsigned int comparisons = 0;

    for(std::size_t i = 1; i < scored.size(); i++)
    {
        const GameSnapshot& previous = scored[i - 1];
        const GameSnapshot& current = scored[i];

        for(std::size_t seat = 0; seat < kSeats; seat++)
        {
            REQUIRE(current.seats[seat].totalScore
                    == previous.seats[seat].totalScore + previous.seats[seat].roundScore);
            comparisons++;
        }
    }

    // Not a vacuous walk: 25 boundaries across four seats.
    REQUIRE(comparisons == (frames.front().roundCount - 1) * kSeats);

    // And the scores actually moved, or every addition above is zero plus zero
    // and would survive a mutation that also returned zero.
    REQUIRE(scored.back().seats[0].totalScore != 0);
}

TEST_CASE("The final round is committed by the time the game is over", "[sequence]")
{
    // The other half of the invariant above: on the last round completeCurrentRound() leaves the
    // index, so onRoundComplete and onGameOver publish that round after commitRoundScores() folded
    // it into the total. A window drawing final standings reads this frame, so it is pinned.
    const std::vector<GameSnapshot> frames = playAndCollect();
    const std::vector<GameSnapshot> scored = scoredFrameOfEachRound(frames);
    const GameSnapshot& last = frames.back();

    REQUIRE(last.roundNumber == last.roundCount);

    for(std::size_t seat = 0; seat < kSeats; seat++)
    {
        // Committed: nothing left uncounted.
        REQUIRE(last.seats[seat].roundScore == 0);

        // And the final round's points are in the total: that is "committed", not "never scored".
        REQUIRE(last.seats[seat].totalScore
                == scored.back().seats[seat].totalScore + scored.back().seats[seat].roundScore);
    }
}

TEST_CASE("Cards leave a hand exactly as they reach the table", "[sequence]")
{
    // Mutation: seat.cardsLeft = frame.trickCount (a constant) in refreshFromEngine(). Per round
    // every seat is dealt trickCount cards, loses one each time it appears on the table and ends
    // empty. A spectator game fills no hand, so the seated-player case below checks the cards.
    const std::vector<GameSnapshot> frames = playAndCollect();

    unsigned int roundsChecked = 0;
    unsigned int currentRound = 0;

    std::vector<unsigned int> playedBySeat(kSeats, 0);
    // A value and a flag, not an optional: g++ warns that the optional's payload is
    // maybe-uninitialized in optimised builds, though every read is guarded.
    unsigned int dealt = 0;
    bool dealtKnown = false;
    std::set<std::pair<unsigned int, unsigned int>> countedThisRound; // (trick, seat)

    const auto closeRound = [&](const GameSnapshot& last)
    {
        if(!dealtKnown)
            return;

        for(std::size_t seat = 0; seat < kSeats; seat++)
        {
            REQUIRE(last.seats[seat].cardsLeft == 0);
            REQUIRE(playedBySeat[seat] == dealt);
        }

        roundsChecked++;
    };

    const GameSnapshot* previous = nullptr;

    for(const GameSnapshot& frame : frames)
    {
        if(frame.roundNumber != currentRound)
        {
            if(previous)
                closeRound(*previous);

            currentRound = frame.roundNumber;
            dealtKnown = false;
            countedThisRound.clear();
            std::fill(playedBySeat.begin(), playedBySeat.end(), 0);
        }

        // The deal: the first frame of the round on which anyone holds a card.
        if(!dealtKnown && frame.seats[0].cardsLeft > 0)
        {
            dealt = frame.trickCount;
            dealtKnown = true;

            for(const SeatView& seat : frame.seats)
                REQUIRE(seat.cardsLeft == frame.trickCount);
        }

        // Count each (trick, seat) card once, however many frames carry it.
        for(const PlayedCardView& played : frame.table)
        {
            if(countedThisRound.insert({ frame.trickNumber, played.seatIndex }).second)
                playedBySeat[played.seatIndex]++;
        }

        if(dealtKnown)
        {
            for(std::size_t seat = 0; seat < kSeats; seat++)
                REQUIRE(frame.seats[seat].cardsLeft + playedBySeat[seat] == dealt);
        }

        previous = &frame;
    }

    if(previous)
        closeRound(*previous);

    REQUIRE(roundsChecked == frames.front().roundCount);
}

TEST_CASE("The schedule runs 1..roundCount and ends Forehead then Hidden", "[sequence]")
{
    // Mutation: drop the + 1 in roundNumber = getCurrentRoundIndex() + 1.
    const std::vector<GameSnapshot> frames = playAndCollect();
    const std::vector<GameSnapshot> ends = lastFrameOfEachRound(frames);

    const unsigned int count = frames.front().roundCount;
    REQUIRE(count == 26);
    REQUIRE(ends.size() == count);

    for(std::size_t i = 0; i < ends.size(); i++)
        REQUIRE(ends[i].roundNumber == static_cast<unsigned int>(i) + 1);

    // endWithForeheadAndHidden appends one of each, in that order. Those are the rounds where a
    // hand drawn from snapshots stalls the game, because the snapshot's hand is empty there.
    REQUIRE(ends[count - 2].roundType == RoundType::Forehead);
    REQUIRE(ends[count - 1].roundType == RoundType::Hidden);

    // Every other round is Normal, so the two above are not just the tail of a
    // schedule that is Forehead throughout.
    for(std::size_t i = 0; i + 2 < ends.size(); i++)
        REQUIRE(ends[i].roundType == RoundType::Normal);
}

TEST_CASE("The bids never sum to the trick count", "[sequence]")
{
    // Mutation: seat.bet = game.getTricksWon(...) in refreshFromEngine(). This is the engine's
    // forbidden-bet rule cross-checked through the projection: comparing betSum with the per-seat
    // bets would only repeat Snapshot.cpp's loop, while wrongly sourced bets break the rule.
    const std::vector<GameSnapshot> frames = playAndCollect();

    unsigned int fullyBidFrames = 0;

    for(const GameSnapshot& frame : frames)
    {
        if(frame.betsPlaced != frame.seats.size())
            continue;

        // One-sided, so most wrong answers pass: bidOrder as the bet sums to 10 over four seats,
        // above any trick count (8 at most). Tricks won fails: a played round sums to the count.
        // It guards narrowly, and is kept because the rule is real.
        REQUIRE(frame.betSum != frame.trickCount);
        fullyBidFrames++;
    }

    REQUIRE(fullyBidFrames > 100);
}

TEST_CASE("A seated player's hand and their played cards partition the deal", "[sequence]")
{
    // Mutation: in refreshFromEngine(), lay out a different seat's hand than the human's. A
    // spectator game fills no hand, so every hand assertion above would be vacuous; here `hand`
    // and the played cards come from different code, so their agreeing is a real cross-check.

    // Seat 0 is still driven by an AiMoveProvider: humanSeat only decides whose hand the snapshot
    // is built for.
    const std::vector<GameSnapshot> frames = playAndCollect(Seat{ 0 });

    unsigned int roundsChecked = 0;
    unsigned int currentRound = 0;
    std::set<std::string> playedBySeatZero;
    std::set<std::pair<unsigned int, unsigned int>> counted;
    std::optional<std::set<std::string>> dealtToSeatZero;

    // Closed on the round's last frame, when the hand is empty and every card dealt to seat 0 has
    // been played. Counting per round is the point: an increment inside the loop below fires on
    // every frame after seat 0's last card, turning the tally into a frame count.
    const auto closeRound = [&](const GameSnapshot& last)
    {
        // A blind round, or one whose hand never came into view: nothing was
        // dealt to partition, and there is nothing to close.
        if(!dealtToSeatZero)
            return;

        REQUIRE(last.hand.empty());
        REQUIRE(playedBySeatZero.size() == dealtToSeatZero->size());

        roundsChecked++;
    };

    const GameSnapshot* previous = nullptr;

    for(const GameSnapshot& frame : frames)
    {
        if(frame.roundNumber != currentRound)
        {
            if(previous)
                closeRound(*previous);

            currentRound = frame.roundNumber;
            playedBySeatZero.clear();
            counted.clear();
            dealtToSeatZero.reset();
        }

        // Recorded here rather than at the end of the body, because the blind
        // round below continues past it.
        previous = &frame;

        REQUIRE(frame.humanSeat == 0);

        // Blind rounds: canSeeHand(human, human) is false in both, so there is nothing to
        // partition and nothing to assert beyond the emptiness SnapshotTests already pins.
        if(frame.roundType != RoundType::Normal)
        {
            REQUIRE(frame.hand.empty());
            continue;
        }

        // The dealt hand, taken once, on the first frame that carries one.
        if(!dealtToSeatZero && !frame.hand.empty())
        {
            std::set<std::string> dealt;
            for(const HandEntry& entry : frame.hand)
                dealt.insert(entry.card.toString());

            REQUIRE(dealt.size() == frame.trickCount);
            dealtToSeatZero = dealt;
        }

        for(const PlayedCardView& played : frame.table)
        {
            if(played.seatIndex == 0
               && counted.insert({ frame.trickNumber, played.seatIndex }).second)
                playedBySeatZero.insert(played.card.toString());
        }

        if(!dealtToSeatZero)
            continue;

        std::set<std::string> inHand;
        for(const HandEntry& entry : frame.hand)
            inHand.insert(entry.card.toString());

        // No card in both: a card on the table is gone from the hand.
        for(const std::string& card : playedBySeatZero)
            REQUIRE(inHand.count(card) == 0);

        // And none missing: hand + played is exactly what was dealt.
        std::set<std::string> union_ = inHand;
        union_.insert(playedBySeatZero.begin(), playedBySeatZero.end());

        REQUIRE(union_ == *dealtToSeatZero);
    }

    if(previous)
        closeRound(*previous);

    // Every normal round reached that point: 26 rounds less the two appended blind ones, which
    // carry no visible hand. Exact rather than "> 0": a lower bound would pass on a projection
    // that broke 23 of the 24.
    REQUIRE(roundsChecked == 24);
}
