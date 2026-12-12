#include "Snapshot.h"

#include "HandLayout.h"

#include <cstddef>
#include <optional>
#include <utility>

using romanian_whist::GameEngine;

namespace
{
// The engine holds the trick, and every entry carries the seat that played it,
// so the table is read off it.
void rebuildTable(GameSnapshot& snapshot, const GameEngine& game)
{
    const romanian_whist::Trick& trick = game.getCurrentTrick();
    const std::vector<romanian_whist::PlayedCard>& played = trick.getPlayedCards();

    snapshot.table.clear();

    for(const romanian_whist::PlayedCard& entry : played)
        snapshot.table.push_back({ entry.seat.index, entry.card, false });

    // Asked once per card: the engine copes with a partly played trick.
    if(const std::optional<romanian_whist::Seat> leading = game.getCurrentTrickLeader())
    {
        for(PlayedCardView& entry : snapshot.table)
            entry.isWinning = entry.seatIndex == leading->index;
    }

    snapshot.hasLeadSuit = trick.hasLeadSuit();

    if(snapshot.hasLeadSuit)
        snapshot.leadSuit = trick.getLeadSuit();

    // Whoever led this trick: its first entry. getTrickLeaderSeat() has moved on to
    // the winner by the time the trick-end frame is drawn, so it serves only while
    // nothing has been played.
    snapshot.leadSeat = played.empty() ? game.getTrickLeaderSeat().index
                                       : played.front().seat.index;
}
}

void refreshFromEngine(GameSnapshot& snapshot, const GameEngine& game)
{
    const auto& players = game.getPlayers();
    const unsigned int playerCount = game.getPlayerCount();

    // getCurrentRoundIndex() is 0-based; roundNumber is 1-based.
    snapshot.roundNumber = game.getCurrentRoundIndex() + 1;
    snapshot.roundCount = game.getRoundCount();
    snapshot.trickCount = game.getCurrentRoundTrickCount();
    snapshot.trickNumber = game.getCurrentTrickNumber();
    snapshot.roundType = game.getCurrentRoundType();
    snapshot.phase = game.getPhase();

    const std::optional<romanian_whist::Card> trump = game.getCurrentTrumpCard();
    snapshot.hasTrump = trump.has_value();
    if(trump)
        snapshot.trump = *trump;

    snapshot.seats.resize(playerCount);
    snapshot.betsPlaced = 0;
    snapshot.betSum = 0;

    for(unsigned int i = 0; i < playerCount; i++)
    {
        const romanian_whist::Player& player = players.at(i);
        SeatView& seat = snapshot.seats[i];

        seat.name = player.getName();
        seat.seatIndex = i;
        seat.isHuman = snapshot.isHumanSeat(i);

        // The engine works out the bidding order: turn-order rules do not belong
        // in a client.
        seat.bidOrder = game.getBiddingOrder(romanian_whist::Seat{ i });

        const std::optional<unsigned int> bet = game.getBet(romanian_whist::Seat{ i });

        seat.hasBet = bet.has_value();
        seat.bet = bet.value_or(0);
        seat.tricksWon = game.getTricksWon(romanian_whist::Seat{ i });

        if(seat.hasBet)
        {
            snapshot.betsPlaced++;
            snapshot.betSum += seat.bet;
        }

        seat.cardsLeft = static_cast<unsigned int>(player.getHand().size());
        seat.roundScore = game.getRoundScore(romanian_whist::Seat{ i });
        seat.totalScore = game.getTotalScore(romanian_whist::Seat{ i });
        seat.winStreak = player.getConsecutiveWins();
        seat.lossStreak = player.getConsecutiveLosses();

        // Rebuilt every frame: cleared, then filled only for another seat whose
        // hand the human can see. Never in a spectator game.
        seat.hand.clear();

        if(snapshot.humanSeat >= 0 && std::cmp_not_equal(i, snapshot.humanSeat))
        {
            const romanian_whist::Seat viewer{ static_cast<unsigned int>(snapshot.humanSeat) };

            if(game.canSeeHand(viewer, romanian_whist::Seat{ i }))
                seat.hand = layOutHand(player.getHand(), {}, trump).entries;
        }

        // Not through canSeeHand(): the tutorial shows every hand, and the rack does not
        // read this. The human's own cards are snapshot.hand.
        seat.openHand.clear();

        if(snapshot.openHands && !seat.isHuman)
            seat.openHand = layOutHand(player.getHand(), {}, trump).entries;
    }

    rebuildTable(snapshot, game);

    // Rebuilt every frame: a hand held over from the previous round is worse than
    // none.
    snapshot.hand.clear();

    if(snapshot.humanSeat < 0)
        return;

    const romanian_whist::Seat humanSeat{ static_cast<unsigned int>(snapshot.humanSeat) };

    // In a Forehead or Hidden round the human cannot see their own hand.
    if(!game.canSeeHand(humanSeat, humanSeat))
        return;

    snapshot.hand = layOutHand(players.at(static_cast<std::size_t>(snapshot.humanSeat)).getHand(),
                               {}, trump)
                        .entries;
}
