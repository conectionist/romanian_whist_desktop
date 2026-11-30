#ifndef PROMPTS_H
#define PROMPTS_H

// What a parked QtMoveProvider asks the GUI. Queued signal payloads, so plain
// copyable data with nothing pointing into the engine. In a header of their own so
// that GameBridge.h and QtMoveProvider.h need not include each other.

#include "core/GameSnapshot.h"

#include <romanian_whist/RoundType.h>

#include <QMetaType>

#include <cstddef>
#include <optional>
#include <vector>

struct BetPrompt
{
    // The generation this answers: QtMoveProvider::submit() drops any other.
    unsigned int promptId = 0;

    // The round's trick count, and so the highest legal bid.
    std::size_t handSize = 0;

    std::optional<unsigned int> forbiddenBet;
    romanian_whist::RoundType roundType = romanian_whist::RoundType::Normal;
    bool isFirstPlayer = false;

    // The hand in display order, with nothing greyed out. Empty in a Forehead or
    // Hidden round: a prompt that never carries the hidden hand cannot leak it.
    std::vector<HandEntry> hand;
};

struct PlayPrompt
{
    unsigned int promptId = 0;

    // The whole hand in display order, with the legality no snapshot has. Empty in
    // a blind round.
    std::vector<HandEntry> entries;

    // handIndex[i] is the position in the engine's hand of display slot i: the
    // click handler's way back. Carried in a blind round too, where it names no
    // card and its size is how many backs to draw.
    std::vector<std::size_t> handIndex;

    // Forehead or Hidden: one card, a forced play, and the player may not see it.
    bool blind = false;
};

// Beside the structs, not in GameBridge.h: a file that included only this header
// would otherwise use the primary QMetaTypeId template while the rest used the
// specialization, an ODR violation that shows as a dropped signal.
Q_DECLARE_METATYPE(BetPrompt)
Q_DECLARE_METATYPE(PlayPrompt)

#endif
