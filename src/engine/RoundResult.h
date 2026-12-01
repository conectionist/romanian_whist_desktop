#ifndef ROUND_RESULT_H
#define ROUND_RESULT_H

// What a round was worth: a queued signal payload, so plain copyable data with
// nothing pointing into the engine. It adds nextRoundCountsForStreaks to what a
// snapshot has, and it is kept: the engine stores no past round.

#include <romanian_whist/Card.h>
#include <romanian_whist/RoundType.h>

#include <QMetaType>

#include <string>
#include <vector>

struct RoundSeatResult
{
    std::string name;
    unsigned int seatIndex = 0;
    bool isHuman = false;

    // Always true on a scored round. Carried because SeatView carries it and the
    // two are read together.
    bool hasBet = false;
    unsigned int bet = 0;
    unsigned int tricksWon = 0;

    // Inside onRoundScored() the total does not include this round yet, so the
    // sheet's "34 -> 41" is totalScore -> totalScore + roundScore.
    int roundScore = 0;
    int totalScore = 0;

    // Including this round, and 0 to 4: the engine starts a run over on the round
    // it pays. So a four means the next one is the fifth.
    unsigned int winStreak = 0;
    unsigned int lossStreak = 0;
};

struct RoundResult
{
    unsigned int roundNumber = 0;      // 1-based, the way GameSnapshot counts
    unsigned int roundCount = 0;
    unsigned int trickCount = 0;       // cards dealt this round

    romanian_whist::RoundType roundType = romanian_whist::RoundType::Normal;

    bool hasTrump = false;             // no trump in an 8-card round
    romanian_whist::Card trump{};

    // Whether the next round counts for a streak. A one-card round neither advances
    // nor breaks one (the engine's docs/RULES.md), so "a fifth costs 10" is wrong before it.
    // False on the final round.
    bool nextRoundCountsForStreaks = false;

    // Whether the bridge held the game for this result, until the window's
    // Continue. The window reads the hold from here and not from its own
    // setting, which Settings could have changed since the game thread read it.
    bool held = false;

    // In seat order, as the scoreboard and the sheet draw them.
    std::vector<RoundSeatResult> seats;
};

// Beside the struct, so a file that includes only this header sees the same
// QMetaTypeId specialization as the rest of the program.
Q_DECLARE_METATYPE(RoundResult)

#endif
