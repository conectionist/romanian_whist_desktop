#ifndef SNAPSHOT_H
#define SNAPSHOT_H

// The terminal client keeps its own copy of this (GameView.cpp's
// refreshFromEngine()). tests/SnapshotTests.cpp is what stops the two drifting.

#include "GameSnapshot.h"

#include <romanian_whist/GameEngine.h>

// Refills everything readable straight from the engine: seats, scores, bets,
// streaks, hand sizes, round and trick counts, trump and round type - and the
// trick on the table, which the engine holds rather than the client
// accumulating it card by card.
//
// A pure function of the engine. What is left to the caller is only what the
// engine does not model: which seat is active, and which seat is the human's.
//
// snapshot.humanSeat MUST BE SET BEFORE THIS IS CALLED. Every canSeeHand()
// question below needs a viewer, and leaving it at its -1 default means no
// hand is ever filled - the table renders correctly and the player never sees
// a card.
void refreshFromEngine(GameSnapshot& snapshot, const romanian_whist::GameEngine& game);

#endif
