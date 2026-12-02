#ifndef HAND_LAYOUT_H
#define HAND_LAYOUT_H

// How a hand is presented, and the way back from what the player picked to what
// the engine holds. Display order (trump first, high rank first) is not deal
// order, so positions are carried: a wrong one plays a card that was not clicked.

#include "GameSnapshot.h"

#include <romanian_whist/Card.h>

#include <cstddef>
#include <optional>
#include <vector>

struct HandLayout
{
    // Every card of the hand in display order. An illegal card is shown too, greyed.
    std::vector<HandEntry> entries;

    // positions[i] is the index in the engine's hand of the card at display slot i.
    std::vector<std::size_t> positions;
};

// An empty `legalCards` means nothing is being chosen, so every card reads as
// legal. `trump` is empty in an 8-card round.
[[nodiscard]] HandLayout layOutHand(const std::vector<romanian_whist::Card>& hand,
                                    const std::vector<romanian_whist::Card>& legalCards,
                                    const std::optional<romanian_whist::Card>& trump);

#endif
