#ifndef SNAPSHOT_LOG_H
#define SNAPSHOT_LOG_H

#include "core/GameSnapshot.h"
#include "engine/Prompts.h"

#include <QString>

#include <chrono>

// One line of the log, from one snapshot. A free function, so that it can be
// tested. The timestamp shows where the pacing waits fall: a 1.2s gap sits in the
// text, against the line it followed.
namespace snapshotlog
{

// `elapsed` is measured from the first snapshot, not from process start: what
// matters is the gap between frames, and a constant offset only makes the
// numbers harder to subtract by eye.
QString format(const GameSnapshot& snapshot, std::chrono::milliseconds elapsed);

// What a player was asked, logged from the prompt: only the prompt has the legal
// set and the engine's hand positions, where a snapshot's hand has no legality and
// is empty in a blind round. The snapshot lines either side carry the clock.
QString format(const BetPrompt& prompt);
QString format(const PlayPrompt& prompt);

// Three entry points. They share the spellings of a card and of a round type and
// export neither: log tests assert on this fixed ASCII, which the translated text
// on the table cannot share.

} // namespace snapshotlog

#endif
