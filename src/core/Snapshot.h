#ifndef SNAPSHOT_H
#define SNAPSHOT_H

// The terminal client keeps its own copy of this (GameView.cpp's
// refreshFromEngine()). tests/SnapshotTests.cpp is what stops the two drifting.

#include "GameSnapshot.h"

#include <romanian_whist/GameEngine.h>

// Refills everything read straight from the engine, the trick on the table
// included. humanSeat and activeSeat are the caller's. Set humanSeat first: with
// it at -1 no hand is filled, and the player never sees a card.
void refreshFromEngine(GameSnapshot& snapshot, const romanian_whist::GameEngine& game);

#endif
