#ifndef ROUND_RESULT_H
#define ROUND_RESULT_H

// What a round was worth: a queued signal payload, so plain copyable data with
// nothing pointing into the engine. A snapshot cannot carry it: the engine keeps
// no per-round score, and onRoundScored() is the only place to read one.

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

    // A round that was stopped mid-bidding has seats with no bet. Reaching the
    // sheet at all means the round was scored, so this is true in practice -
    // carried anyway because SeatView carries it and the two are read together.
    bool hasBet = false;
    unsigned int bet = 0;
    unsigned int tricksWon = 0;

    // Inside onRoundScored() the total does not include this round yet, so the
    // sheet's "34 -> 41" is totalScore -> totalScore + roundScore.
    int roundScore = 0;
    int totalScore = 0;

    // Already including this round, and 0 to 4: the engine starts a run over on
    // the round it pays, because players count towards five and then from scratch.
    // So a four here means the next one is the fifth, which the warning line says.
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

    // THE ONE FIELD NO SNAPSHOT COULD CARRY, and the sharpest reason this type
    // exists. The engine awards +/-10 on the fifth consecutive exact bid or
    // miss, and ONE-CARD ROUNDS COUNT FOR NEITHER, in both directions - they
    // neither advance a streak nor break one (docs/RULES.md, and
    // Scoreboard::shouldCountForStreaks).
    //
    // So "a fifth costs 10" is WRONG when the next round deals one card, and
    // getRound(index + 1).getTrickCount() is the only way to know. The schedule
    // is laid out at start(), so that round exists long before it is played -
    // but only the game thread may ask.
    //
    // False on the final round, where there is no next round to count.
    bool nextRoundCountsForStreaks = false;

    // Whether the bridge held the game for this result, until the window's
    // Continue. The window reads the hold from here and not from its own
    // setting, which Settings could have changed since the game thread read it.
    bool held = false;

    // In seat order, which is the order the scoreboard and the sheet both draw.
    std::vector<RoundSeatResult> seats;
};

// MainWindow keeps one of these per round, for the Round history sheet. The
// bridge does not: it lives on the game thread, and the GUI thread must not
// read state there.

// Beside the struct rather than in GameBridge.h, for the reason Prompts.h gives
// at length: a translation unit that includes only this header must see the same
// specialization the rest of the program does.
Q_DECLARE_METATYPE(RoundResult)

#endif
