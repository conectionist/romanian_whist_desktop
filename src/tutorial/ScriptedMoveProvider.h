#ifndef SCRIPTED_MOVE_PROVIDER_H
#define SCRIPTED_MOVE_PROVIDER_H

#include <romanian_whist/BetContext.h>
#include <romanian_whist/Card.h>
#include <romanian_whist/IMoveProvider.h>
#include <romanian_whist/PlayContext.h>

#include <cstddef>
#include <optional>
#include <string>
#include <vector>

namespace tutorial
{
// Answers for one bot from a script: its bids in the order asked and its cards in the order
// played. It never picks for itself: a script that has run out, or names a card the seat does
// not hold, throws std::logic_error naming the seat, rather than let the lesson drift.
class ScriptedMoveProvider : public romanian_whist::IMoveProvider
{
public:
    ScriptedMoveProvider(unsigned int _seat, std::string _name, std::vector<unsigned int> _bids,
                         std::vector<romanian_whist::Card> _plays);

    unsigned int makeBet(const romanian_whist::BetContext& context) override;
    std::optional<std::size_t> playCard(const romanian_whist::PlayContext& context) override;

private:
    // "seat 1 (Carol)", for the messages.
    [[nodiscard]] std::string who() const;

    unsigned int seat;
    std::string name;
    std::vector<unsigned int> bids;
    std::vector<romanian_whist::Card> plays;
    std::size_t betsMade = 0;
    std::size_t cardsPlayed = 0;
};
}

#endif
