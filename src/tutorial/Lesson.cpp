#include "Lesson.h"

#include <cstddef>
#include <stdexcept>
#include <string>

using romanian_whist::Card;
using romanian_whist::Rank;
using romanian_whist::RoundSetup;
using romanian_whist::Suit;

namespace tutorial
{
RoundSetup Lesson::round() const
{
    RoundSetup setup;
    setup.cards = hands.empty() ? 0u : static_cast<unsigned int>(hands.front().size());
    setup.hands = hands;
    setup.trump = trump;

    return setup;
}

unsigned int Lesson::bidOf(unsigned int seat) const
{
    if(seat >= bids.size())
        throw std::logic_error("the lesson has no bid for seat " + std::to_string(seat));

    return bids[seat];
}

std::vector<Card> Lesson::playsOf(unsigned int seat) const
{
    std::vector<Card> plays;

    for(std::size_t trick = 0; trick < tricks.size(); trick++)
    {
        const ScriptedTrick& scripted = tricks[trick];

        // How far round the table from the leader the seat sits.
        const std::size_t turn = (seat + kSeatCount - scripted.leader) % kSeatCount;

        if(turn >= scripted.cards.size())
        {
            throw std::logic_error("the lesson has no card for seat " + std::to_string(seat)
                                   + " in trick " + std::to_string(trick + 1));
        }

        plays.push_back(scripted.cards[turn]);
    }

    return plays;
}

const Lesson& lesson()
{
    static const Lesson fixed = []
    {
        const Card aceClubs(Rank::Ace, Suit::Clubs);
        const Card kingClubs(Rank::King, Suit::Clubs);
        const Card queenClubs(Rank::Queen, Suit::Clubs);
        const Card jackClubs(Rank::Jack, Suit::Clubs);
        const Card tenClubs(Rank::Ten, Suit::Clubs);
        const Card nineClubs(Rank::Nine, Suit::Clubs);
        const Card aceSpades(Rank::Ace, Suit::Spades);
        const Card nineSpades(Rank::Nine, Suit::Spades);
        const Card sevenDiamonds(Rank::Seven, Suit::Diamonds);
        const Card eightDiamonds(Rank::Eight, Suit::Diamonds);
        const Card nineDiamonds(Rank::Nine, Suit::Diamonds);
        const Card jackHearts(Rank::Jack, Suit::Hearts);
        const Card tenHearts(Rank::Ten, Suit::Hearts);

        Lesson built;

        built.hands = {
            { aceClubs, aceSpades, sevenDiamonds },
            { kingClubs, nineSpades, nineDiamonds },
            { queenClubs, jackClubs, tenClubs },
            { nineClubs, jackHearts, eightDiamonds },
        };
        built.trump = tenHearts;

        // The last bidder may not bid 1: 2 + 0 + 0 + 1 would be the round's three tricks.
        built.bids = { 2, 0, 0, 2 };

        built.tricks = {
            { 0, { aceClubs, kingClubs, queenClubs, nineClubs } },
            { 0, { aceSpades, nineSpades, jackClubs, jackHearts } },
            { 3, { eightDiamonds, sevenDiamonds, nineDiamonds, tenClubs } },
        };

        return built;
    }();

    return fixed;
}
}
