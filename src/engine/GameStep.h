#ifndef GAME_STEP_H
#define GAME_STEP_H

// What a stepped game tells the GUI each time it holds: which observer callback it is in.
// A queued signal's payload, so plain copyable data.

#include <QMetaType>

// One per IGameObserver callback, in the interface's order.
enum class StepKind
{
    GameStarted,
    RoundStarted,
    BetRequested,
    BetPlaced,
    BettingComplete,
    TrickStarted,
    CardRequested,
    CardPlayed,
    TrickWon,
    RoundScored,
    RoundComplete,
    GameOver,
    GameStopped
};

struct GameStep
{
    StepKind kind = StepKind::GameStarted;

    // The seat the callback names: the one asked, the one that played, the trick's
    // leader or its winner. -1 where it names none, as GameSnapshot::activeSeat does.
    int seat = -1;

    // 1-based, as the engine counts. 0 outside a trick.
    unsigned int trick = 0;

    friend bool operator==(const GameStep&, const GameStep&) = default;
};

// Beside the struct, as Prompts.h does.
Q_DECLARE_METATYPE(GameStep)

#endif
