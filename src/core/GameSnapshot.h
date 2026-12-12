#ifndef GAME_SNAPSHOT_H
#define GAME_SNAPSHOT_H

// What the screen shows, as plain data. Widgets read this and never the engine,
// which has no locking. It is a queued signal payload, so every member stays
// copyable and default-constructible: no references, no unique_ptr, no Seat.

#include <romanian_whist/Card.h>
#include <romanian_whist/GameEngine.h>
#include <romanian_whist/RoundType.h>

#include "PlayerProfile.h"

#include <string>
#include <utility>
#include <vector>

struct HandEntry
{
    romanian_whist::Card card{};

    // False greys the card out. Always true on a snapshot, whose hand is laid out
    // with no legal set: real legality arrives on PlayPrompt.
    bool legal = true;
};

struct SeatView
{
    std::string name;
    unsigned int seatIndex = 0;

    // From the seat's PlayerProfile, stamped on by GameBridge: the engine knows only
    // the name. Male for a seat without a profile.
    Gender gender = Gender::Male;

    // An avatar id (PlayerProfile::avatar), stamped on the same way. Empty without
    // a profile, which draws the bare box.
    std::string avatar;

    // Position in this round's bidding, 1 for whoever opened it.
    unsigned int bidOrder = 0;

    bool isHuman = false;

    // Tells a genuine bid of 0 from no bid at all.
    bool hasBet = false;
    unsigned int bet = 0;
    unsigned int tricksWon = 0;
    unsigned int cardsLeft = 0;
    int roundScore = 0;
    int totalScore = 0;
    unsigned int winStreak = 0;
    unsigned int lossStreak = 0;

    // This seat's hand in display order. Filled only for a seat other than the
    // human's, and only where canSeeHand() allows: a Forehead round.
    std::vector<HandEntry> hand;

    // The tutorial's open cards: this seat's cards in display order, filled for any seat
    // but the human's when GameSnapshot::openHands is set, whatever canSeeHand() says.
    // Apart from `hand` because a rack draws faces for a non-empty `hand` and no other.
    std::vector<HandEntry> openHand;
};

struct PlayedCardView
{
    unsigned int seatIndex = 0;
    romanian_whist::Card card{};

    // The engine's ranking, so the highlight cannot disagree with the winner.
    bool isWinning = false;
};

struct GameSnapshot
{
    unsigned int roundNumber = 0; // 1-based; the engine's index is 0-based
    unsigned int roundCount = 0;
    unsigned int trickCount = 0;
    unsigned int trickNumber = 0; // 0 between the deal and the first trick
    romanian_whist::RoundType roundType = romanian_whist::RoundType::Normal;

    // GameEngine::getPhase() as it is. Playing from onBettingComplete on, before
    // anyone is asked for a card; the last bidder is still on turn in Betting.
    romanian_whist::GamePhase phase = romanian_whist::GamePhase::NotStarted;

    bool hasTrump = false; // no trump in an 8-card round
    romanian_whist::Card trump{};

    std::vector<SeatView> seats;

    // -1 is "nobody": a spectator game has no human seat, nobody is active between
    // turns, and Seat has no value that says either.
    int humanSeat = -1;
    int activeSeat = -1;
    unsigned int leadSeat = 0; // who led this trick, not who leads next

    bool hasLeadSuit = false;
    romanian_whist::Suit leadSuit{};
    std::vector<PlayedCardView> table;

    // The human's own hand in display order, for looking at: it carries no legality,
    // and it is empty in a Forehead or Hidden round. What a player clicks comes
    // from PlayPrompt.
    std::vector<HandEntry> hand;

    unsigned int betsPlaced = 0;
    unsigned int betSum = 0;

    // Asked for by the caller before the refresh, as humanSeat is: fill every other
    // seat's SeatView::openHand.
    bool openHands = false;

    // Whether `seat` is the human's: never in a spectator game.
    [[nodiscard]] bool isHumanSeat(unsigned int seat) const
    {
        return humanSeat >= 0 && std::cmp_equal(humanSeat, seat);
    }
};

#endif
