#include "ScriptedMoveProvider.h"

#include <algorithm>
#include <stdexcept>
#include <utility>

using romanian_whist::BetContext;
using romanian_whist::Card;
using romanian_whist::PlayContext;

namespace tutorial
{
ScriptedMoveProvider::ScriptedMoveProvider(unsigned int _seat, std::string _name,
                                           std::vector<unsigned int> _bids,
                                           std::vector<Card> _plays)
    : seat(_seat), name(std::move(_name)), bids(std::move(_bids)), plays(std::move(_plays))
{
}

std::string ScriptedMoveProvider::who() const
{
    return "seat " + std::to_string(seat) + " (" + name + ")";
}

unsigned int ScriptedMoveProvider::makeBet(const BetContext&)
{
    if(betsMade >= bids.size())
        throw std::logic_error(who() + " is asked to bid and the script has no bid left");

    return bids[betsMade++];
}

std::optional<std::size_t> ScriptedMoveProvider::playCard(const PlayContext& context)
{
    if(cardsPlayed >= plays.size())
        throw std::logic_error(who() + " is asked for a card and the script has none left");

    const Card& card = plays[cardsPlayed++];
    const auto found = std::ranges::find(context.hand, card);

    if(found == context.hand.end())
    {
        throw std::logic_error(who() + " is to play " + card.toString()
                               + ", which is not in its hand");
    }

    return static_cast<std::size_t>(found - context.hand.begin());
}
}
