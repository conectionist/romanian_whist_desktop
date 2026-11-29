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
    // Every card in the hand, in display order, whether it can be played or
    // not: an illegal card is still shown, just greyed.
    std::vector<HandEntry> entries;

    // positions[i] is the index in the engine's hand of the card at display
    // slot i, so entries and positions are parallel. An unplayable slot has one
    // too: it still has to know which card it is drawing.
    std::vector<std::size_t> positions;
};

// `legalCards` empty means nothing is being chosen - a bidding screen, or the
// hand drawn between turns - so every card reads as legal and nothing is greyed
// out. That is what GameSnapshot asks for; the move provider passes a real
// legal set when it is asking for a card.
//
// `trump` is empty in 8-card rounds, which have no trump.
HandLayout layOutHand(const std::vector<romanian_whist::Card>& hand,
                      const std::vector<romanian_whist::Card>& legalCards,
                      const std::optional<romanian_whist::Card>& trump);

#endif
