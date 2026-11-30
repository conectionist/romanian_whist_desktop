#include "QtMoveProvider.h"

#include "GameAbandoned.h"
#include "GameBridge.h"

#include "core/HandLayout.h"

#include <algorithm>
#include <utility>
#include <vector>

using romanian_whist::BetContext;
using romanian_whist::Card;
using romanian_whist::PlayContext;
using romanian_whist::RoundType;

QtMoveProvider::QtMoveProvider(GameBridge* _bridge) : bridge(_bridge)
{}

unsigned int QtMoveProvider::makeBet(const BetContext& context)
{
    // In a Forehead or Hidden round the bidder may not see their own hand. The
    // engine passes the real one all the same, so the prompt leaves it out.
    const bool blind = context.roundType != RoundType::Normal;

    // Laid out with no legal set: nothing is chosen while bidding, so nothing is
    // greyed out. The same display order as the play prompt's.
    std::vector<HandEntry> shown;
    if(!blind)
        shown = layOutHand(context.hand, {}, context.trump).entries;

    std::unique_lock lock(mutex);

    // Asks again on an illegal bet: the engine would throw out of run(), and the
    // game could not be resumed.
    while(true)
    {
        // Before the prompt too: abandon() may have latched already, and a window
        // that is closing must not be asked for a bid.
        if(abandoned)
            throw GameAbandoned{};

        const unsigned int prompt = ++generation;

        // Unlocked across the emit. With a direct connection the handler runs here
        // and may call submit(), which takes this mutex: a deadlock that abandon()
        // cannot break. An answer or an abandon in the gap is seen by the wait.
        lock.unlock();

        // Copied, not moved: the loop may raise this prompt again.
        bridge->raiseBetRequested(BetPrompt{ prompt,
                                             context.hand.size(),
                                             context.forbiddenBet,
                                             context.roundType,
                                             context.isFirstPlayer,
                                             shown });

        lock.lock();

        cv.wait(lock, [this, prompt]{ return answeredPrompt == prompt || abandoned; });

        // The wait also returns on an abandon, with `answer` empty: never read it
        // after one. No test fails without this line: the garbage read fails the
        // range check below, and the next pass throws GameAbandoned anyway.
        if(abandoned)
            throw GameAbandoned{};

        // Cleared by the exchange, or the next prompt would return this value
        // without waiting. A size_t until it is checked: narrowed first, 2^32+1
        // would pass as a bet of 1.
        const std::size_t submitted = *std::exchange(answer, std::nullopt);

        // GameEngine::isBetLegal()'s two rules, restated because this holds no
        // engine reference. Past them the value fits an unsigned int.
        if(submitted <= context.hand.size() &&
           (!context.forbiddenBet || submitted != *context.forbiddenBet))
            return static_cast<unsigned int>(submitted);
    }
}

std::optional<std::size_t> QtMoveProvider::playCard(const PlayContext& context)
{
    const std::vector<Card> legal =
        validator.getLegalCards(context.hand, context.trump, context.leadSuit);

    // No legal play, so nothing to prompt for. The engine's own strategies return
    // the same.
    if(legal.empty())
        return std::nullopt;

    // Display order, legality and the way back to the engine's indices exist
    // together only here, which is why the prompt carries all three.
    const HandLayout layout = layOutHand(context.hand, legal, context.trump);

    // From the bridge, because the hand's size cannot tell: a Normal one-trick
    // round looks like a Forehead one.
    const bool blind = bridge->currentRoundType() != RoundType::Normal;

    std::unique_lock lock(mutex);

    // Asks again on an illegal card: the engine would throw out of run().
    while(true)
    {
        // A window that is closing must not be asked for a card.
        if(abandoned)
            throw GameAbandoned{};

        const unsigned int prompt = ++generation;

        // Unlocked across the emit: a handler on a direct connection may call
        // submit(), which takes this mutex.
        lock.unlock();

        bridge->raiseCardRequested(PlayPrompt{ prompt,
                                               blind ? std::vector<HandEntry>{}
                                                     : layout.entries,
                                               layout.positions,
                                               blind });

        lock.lock();

        cv.wait(lock, [this, prompt]{ return answeredPrompt == prompt || abandoned; });

        // The wait also returns on an abandon, with `answer` empty: reading it then
        // is undefined behaviour. No test fails without this line.
        if(abandoned)
            throw GameAbandoned{};

        // An index into the hand as the engine gave it: the click handler went
        // through PlayPrompt::handIndex.
        const std::size_t chosen = *std::exchange(answer, std::nullopt);

        // The widget is meant to refuse an illegal card, and this runs when it does
        // not. A stale display slot can also give an index past the end.
        if(chosen < context.hand.size() &&
           std::find(legal.begin(), legal.end(), context.hand[chosen]) != legal.end())
            return chosen;
    }
}

void QtMoveProvider::submit(unsigned int forPrompt, std::size_t choice)
{
    {
        std::lock_guard lock(mutex);

        if(forPrompt != generation || answeredPrompt == generation)
            return;                      // stale, or already answered

        answer = choice;
        answeredPrompt = forPrompt;
    }

    cv.notify_one();
}

void QtMoveProvider::abandon()
{
    {
        std::lock_guard lock(mutex);
        abandoned = true;
    }

    cv.notify_one();
}
