#ifndef CARD_ORDER_H
#define CARD_ORDER_H

// Which suit sorts where and which rank sorts first, as in the terminal client,
// so that a card sits in the same slot in both.

#include <romanian_whist/Card.h>

#include <optional>
#include <vector>

namespace cardorder
{

// Where a suit sorts: 0 for the trump suit, then a fixed order that alternates red
// and black, so neighbouring groups do not blur. A hearts or clubs trump, pulled
// to the front, leaves two suits of one colour side by side.
unsigned int suitPosition(romanian_whist::Suit suit,
                          const std::optional<romanian_whist::Card>& trump);

// A strict weak ordering: trump suit first, then the fixed suit order, high rank
// before low. No two cards of a hand compare equivalent, so std::sort gives one
// fixed order.
bool inDisplayOrder(const romanian_whist::Card& left,
                    const romanian_whist::Card& right,
                    const std::optional<romanian_whist::Card>& trump);

void sortForDisplay(std::vector<romanian_whist::Card>& cards,
                    const std::optional<romanian_whist::Card>& trump);

} // namespace cardorder

#endif
