#ifndef LESSON_H
#define LESSON_H

// The tutorial's one round as plain data: what each seat is dealt, what each bids and every
// card played, in play order. The engine decides what is legal and who wins; nothing here
// repeats a rule, so a script that breaks one is the engine's to refuse.

#include <romanian_whist/Card.h>
#include <romanian_whist/RoundSetup.h>

#include <vector>

namespace tutorial
{
inline constexpr unsigned int kSeatCount = 4;

// The seat you play, left without a provider: the controller fills it.
inline constexpr unsigned int kHumanSeat = 2;

struct ScriptedTrick
{
    unsigned int leader = 0;

    // In play order, the leader's first, then the seats after it round the table.
    std::vector<romanian_whist::Card> cards;
};

struct Lesson
{
    // By seat, in the order dealt.
    std::vector<std::vector<romanian_whist::Card>> hands;
    romanian_whist::Card trump;

    // By seat.
    std::vector<unsigned int> bids;

    std::vector<ScriptedTrick> tricks;

    // The round as the engine takes it: the hands, the trump, and as many cards as a hand holds.
    [[nodiscard]] romanian_whist::RoundSetup round() const;

    // What `seat` bids. Throws std::logic_error for a seat the lesson has no bid for.
    [[nodiscard]] unsigned int bidOf(unsigned int seat) const;

    // The card `seat` plays in each trick, by trick. Throws std::logic_error for a trick the
    // seat has no card in.
    [[nodiscard]] std::vector<romanian_whist::Card> playsOf(unsigned int seat) const;

    // What the player is expected to answer, from the same data.
    [[nodiscard]] unsigned int humanBid() const { return bidOf(kHumanSeat); }
    [[nodiscard]] std::vector<romanian_whist::Card> humanPlays() const
    {
        return playsOf(kHumanSeat);
    }
};

// The lesson the tutorial plays.
[[nodiscard]] const Lesson& lesson();
}

#endif
