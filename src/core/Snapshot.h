#ifndef SNAPSHOT_H
#define SNAPSHOT_H

// The terminal client keeps its own copy of this (GameView.cpp's
// refreshFromEngine()). tests/SnapshotTests.cpp is what stops the two drifting. The open
// hands are this client's own: with them off, which is the default, the two agree.

#include "GameSnapshot.h"

#include <romanian_whist/GameEngine.h>

// Refills everything read straight from the engine, the trick on the table
// included. humanSeat, activeSeat and openHands are the caller's. Set humanSeat first: with
// it at -1 no hand is filled, and the player never sees a card.
void refreshFromEngine(GameSnapshot& snapshot, const romanian_whist::GameEngine& game);

#endif
