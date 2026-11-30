#include "HandLayout.h"

#include "CardOrder.h"

#include <algorithm>
#include <utility>

using romanian_whist::Card;

HandLayout layOutHand(const std::vector<Card>& hand,
                      const std::vector<Card>& legalCards,
                      const std::optional<Card>& trump)
{
    // Positions are sorted, not cards: a sorted card could not be turned back into
    // an index for the engine.
    std::vector<std::size_t> ordered(hand.size());
    for(std::size_t i = 0 ; i < hand.size() ; i++)
        ordered[i] = i;

    std::sort(ordered.begin(), ordered.end(),
        [&hand, &trump](std::size_t left, std::size_t right)
        { return cardorder::inDisplayOrder(hand[left], hand[right], trump); });

    HandLayout layout;
    layout.entries.reserve(hand.size());

    const bool choosing = !legalCards.empty();

    for(const std::size_t position : ordered)
    {
        const Card& card = hand[position];

        // By value: a deck holds no duplicates.
        const bool legal = !choosing ||
                           std::find(legalCards.begin(), legalCards.end(), card) != legalCards.end();

        HandEntry entry;
        entry.card = card;
        entry.legal = legal;

        layout.entries.push_back(entry);
    }

    layout.positions = std::move(ordered);

    return layout;
}
