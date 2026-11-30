#ifndef QT_MOVE_PROVIDER_H
#define QT_MOVE_PROVIDER_H

#include "Prompts.h"

#include <romanian_whist/CardValidator.h>
#include <romanian_whist/IMoveProvider.h>

#include <condition_variable>
#include <cstddef>
#include <mutex>
#include <optional>

class GameBridge;

// The engine asks this for a move on the game thread, and it parks there until a
// click on the GUI thread answers. Not a QObject: submit() touches only a mutex,
// so the GUI calls it directly and the game thread wakes at once.
class QtMoveProvider : public romanian_whist::IMoveProvider
{
public:
    explicit QtMoveProvider(GameBridge* _bridge);

    // Called on the game thread. Each blocks until the GUI answers.
    unsigned int makeBet(const romanian_whist::BetContext& context) override;
    std::optional<std::size_t> playCard(const romanian_whist::PlayContext& context) override;

    // Called on the GUI thread, from a click handler. `forPrompt` is the generation
    // the prompt carried, and an answer for any other is dropped. Without that, a
    // stray or double click would answer the next prompt, for a different hand.
    void submit(unsigned int forPrompt, std::size_t choice);

    // Wakes a parked provider so it throws GameAbandoned. Safe to call before it
    // has ever parked: this only latches a flag, which the next wait sees.
    void abandon();

private:
    GameBridge* bridge;                       // non-owning; outlives this

    // An object, because getLegalCards() is a non-static member.
    romanian_whist::CardValidator validator;

    std::mutex mutex;
    std::condition_variable cv;

    // One channel for both kinds of answer, a bet and an index into a hand. The
    // engine asks for one at a time, and the generation keeps them apart.
    unsigned int generation = 0;              // bumped per prompt raised
    unsigned int answeredPrompt = 0;          // the generation `answer` answers
    std::optional<std::size_t> answer;
    bool abandoned = false;
};

// What the engine holds. It owns nothing, so the engine, which destroys its seats'
// providers on the game thread, cannot take the QtMoveProvider a click may still
// reach. Not a QObject: this one is destroyed on the game thread.
class SeatProvider : public romanian_whist::IMoveProvider
{
public:
    explicit SeatProvider(QtMoveProvider* _target) : target(_target) {}

    unsigned int makeBet(const romanian_whist::BetContext& context) override
    {
        return target->makeBet(context);
    }

    std::optional<std::size_t> playCard(const romanian_whist::PlayContext& context) override
    {
        return target->playCard(context);
    }

private:
    QtMoveProvider* target;    // owned by GameController; outlives the engine
};

#endif
