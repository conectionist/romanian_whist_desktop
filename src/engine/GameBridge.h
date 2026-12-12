#ifndef GAME_BRIDGE_H
#define GAME_BRIDGE_H

#include "GameStep.h"
#include "Prompts.h"
#include "RoundResult.h"

#include "core/GameSnapshot.h"

#include <romanian_whist/GameEngine.h>
#include <romanian_whist/IGameObserver.h>
#include <romanian_whist/RoundType.h>
#include <romanian_whist/Seat.h>

#include <QMetaType>
#include <QObject>
#include <QString>

#include <chrono>
#include <condition_variable>
#include <memory>
#include <mutex>
#include <optional>
#include <vector>

// The delays between events. A game with no human seat has its own, shorter
// beat: at 700ms a card, a full schedule is a very long watch.
struct Pacing
{
    std::chrono::milliseconds beat{ 700 };
    std::chrono::milliseconds spectatorBeat{ 250 };
    std::chrono::milliseconds trickDwell{ 1200 };

    // Hold at each round result until the player continues, instead of dwelling.
    bool waitAfterEachRound = false;
};

// The engine's observer. It lives on the game thread: every IGameObserver method
// below runs there, and so does publish().
class GameBridge : public QObject, public romanian_whist::IGameObserver
{
    Q_OBJECT

public:
    // Optional, because a spectator game has no human seat and Seat has no value
    // that says so.
    explicit GameBridge(std::optional<romanian_whist::Seat> _humanSeat, Pacing _pacing);

    // IGameObserver, all called on the game thread. All thirteen callbacks are
    // overridden: they have empty default bodies, so one left out is silent.

    // Fires from the end of GameEngine::start(), before anything is dealt: no trump
    // and no cards yet. A receiver connected after the game thread starts misses it,
    // which is why GameController splits prepare() from start().
    void onGameStarted(const romanian_whist::GameEngine& engine) override;

    void onRoundStarted(const romanian_whist::GameEngine& engine) override;
    void onBetRequested(const romanian_whist::GameEngine& engine,
                        romanian_whist::Seat seat) override;
    void onBetPlaced(const romanian_whist::GameEngine& engine, romanian_whist::Seat seat,
                     unsigned int bet) override;
    void onBettingComplete(const romanian_whist::GameEngine& engine) override;
    void onTrickStarted(const romanian_whist::GameEngine& engine, unsigned int trickNumber,
                        romanian_whist::Seat leader) override;
    void onCardRequested(const romanian_whist::GameEngine& engine,
                         romanian_whist::Seat seat) override;
    void onCardPlayed(const romanian_whist::GameEngine& engine, romanian_whist::Seat seat,
                      const romanian_whist::Card& card) override;
    void onTrickWon(const romanian_whist::GameEngine& engine, romanian_whist::Seat seat,
                    unsigned int trickNumber) override;
    void onRoundScored(const romanian_whist::GameEngine& engine) override;
    void onRoundComplete(const romanian_whist::GameEngine& engine) override;
    void onGameOver(const romanian_whist::GameEngine& engine) override;
    void onGameStopped(const romanian_whist::GameEngine& engine) override;

signals:
    // A shared pointer to const: the queued copy is a refcount bump, and no two
    // threads can hold the same mutable snapshot.
    void stateChanged(std::shared_ptr<const GameSnapshot> snapshot);

    // unsigned int, never Seat: Seat has no default constructor, so it cannot be a
    // queued signal's payload.
    void turnChanged(unsigned int seat);
    void betPlaced(unsigned int seat, unsigned int bet);
    void trickStarted(unsigned int trickNumber, unsigned int leader);
    void cardPlayed(unsigned int seat, romanian_whist::Card card);
    void trickWon(unsigned int seat, unsigned int trickNumber);
    // Carries the round's result: the engine stores no per-round score, and
    // onRoundScored() is the only callback where it can be read for this round.
    void roundScored(RoundResult result);
    void gameOver(std::vector<romanian_whist::Standing> standings,
                  std::vector<romanian_whist::Standing> winners);
    void gameStopped();

    // A Forehead round you play in has started, and the game holds until
    // releaseForeheadRound(). Raised after the round's first frame.
    void foreheadRoundHeld();

    // In a stepped game, raised at the end of every observer callback, after its
    // frame and its own signals. The game thread then holds until releaseStep().
    void stepReached(GameStep step);

    // Raised by QtMoveProvider through the forwarders below: it has no signals.
    void betRequested(BetPrompt prompt);
    void cardRequested(PlayPrompt prompt);

    // The run slot caught an exception. Not an observer callback: GameController's
    // catch-alls raise it, through raiseGameFailed().
    void gameFailed(QString what);

public:
    // QtMoveProvider raises its prompts through these, on the game thread.
    void raiseBetRequested(BetPrompt prompt) { emit betRequested(std::move(prompt)); }
    void raiseCardRequested(PlayPrompt prompt) { emit cardRequested(std::move(prompt)); }

    // For GameController's run slot, also on the game thread. The controller emits
    // nothing from that thread itself: a failure it emitted would go straight to the
    // GUI's receivers, past prepare()'s purge, and be reported over the next game.
    void raiseGameFailed(QString what) { emit gameFailed(std::move(what)); }

    // For QtMoveProvider: PlayContext carries no round type, so onRoundStarted()
    // caches it. Written and read on the game thread, so it needs no lock.
    [[nodiscard]] romanian_whist::RoundType currentRoundType() const { return roundType; }

    // Called on the GUI thread, by GameController::stop(). Safe on an object of
    // another thread because it touches only a mutex and a condition variable.
    void cancelPacing();

    // Holds the game thread in pace() while set. Called from either thread, and
    // not a slot: the game thread never spins its event loop during run().
    // requestStop() cannot end the hold, so stop() must call cancelPacing().
    void setPaused(bool paused);

    // Whether a Forehead round you play in holds at its start, for a notice the window
    // shows. Call it before the bridge moves to the game thread: it takes no lock.
    void setHoldsForeheadRounds(bool holds) { holdsForehead = holds; }

    // Ends that hold. Apart from setPaused(), which the window clears whenever none of
    // its own holds is set, as it may before it has shown the notice.
    void releaseForeheadRound();

    // Whether the game holds at the end of every callback, raising stepReached() each time,
    // and skips its timed beats: the hold is the beat. Call it before the bridge moves to
    // the game thread: it takes no lock.
    void setStepped(bool on) { stepped = on; }

    // Ends the hold at the step the game thread is in, from the GUI thread. A no-op, and
    // false, with none held: a release never waits for a step that has yet to come.
    bool releaseStep();

    // New delays for the game in play. Called on the GUI thread. A beat already
    // under way takes the new length too; the wait after each round is read when
    // the next round is scored.
    void setPacing(Pacing pacing);

    // Whether every snapshot carries every other seat's cards in SeatView::openHand, for the
    // tutorial. Call it before the bridge moves to the game thread: it takes no lock.
    void setOpenHands(bool open) { openHands = open; }

    // Who sits in each seat, in seat order, for publish() to stamp onto each
    // SeatView. Call it before the bridge moves to the game thread: it takes no lock.
    void setProfiles(std::vector<PlayerProfile> seatProfiles);

private:
    // Snapshots the engine on the game thread and emits the result. The GUI thread
    // never reaches into the engine, which has no thread safety.
    void publish(const romanian_whist::GameEngine& engine);

    // The round just scored, read off the engine on the game thread.
    [[nodiscard]] RoundResult buildRoundResult(const romanian_whist::GameEngine& engine) const;

    // In a stepped game: tells the GUI which callback this is, then holds until
    // releaseStep() or cancelPacing(). After a cancel it returns at once, so the game
    // reaches its end without anybody left to release it.
    void step(GameStep reached);

    // Names the delay instead of giving its length: setPacing() can change the
    // lengths mid-game, so pace() reads them under pacingMutex inside the wait.
    enum class Beat
    {
        // A bot's turn: Pacing::beat with a seat to wait for, spectatorBeat
        // without one.
        Bot,

        // A finished trick or a scored round left on screen.
        TrickDwell
    };

    // An interruptible wait that returns on cancellation instead of throwing:
    // the game thread then reaches its next boundary and ends cleanly, through
    // onGameStopped(). After the timed beat it holds while the game is paused.
    void pace(Beat beat);

    // The length of `beat`. Call it with pacingMutex held.
    [[nodiscard]] std::chrono::milliseconds delayOf(Beat beat) const;

    // Whether the game holds at each round's result. Locks pacingMutex.
    bool waitsAfterEachRound();

    // Never true in a spectator game, where humanSeat is empty.
    [[nodiscard]] bool isHuman(romanian_whist::Seat seat) const
    {
        return humanSeat && seat == *humanSeat;
    }

    std::optional<romanian_whist::Seat> humanSeat;
    std::vector<PlayerProfile> profiles;

    // Guarded by pacingMutex, as setPacing() writes it from the GUI thread.
    // Read only through delayOf() and waitsAfterEachRound().
    Pacing pacing;

    romanian_whist::RoundType roundType = romanian_whist::RoundType::Normal;

    // Woken by cancelPacing() so a close does not wait out a trick dwell, and by
    // setPaused() so a resume does not wait out a pause that is already over.
    std::mutex pacingMutex;
    std::condition_variable pacingCv;
    bool pacingCancelled = false;

    // The hold in pace(). Guarded by pacingMutex: never read it without the lock.
    bool pacingPaused = false;

    bool holdsForehead = false;
    bool openHands = false;

    // Read on the game thread, and set before it starts.
    bool stepped = false;

    // The hold at a Forehead round's start. Guarded by pacingMutex.
    bool foreheadHeld = false;

    // The hold in step(). Guarded by pacingMutex.
    bool stepHeld = false;
};

// Qt 6 usually resolves a queued argument without these. Where it does not, the
// signal never arrives and stderr says "cannot queue argument of type X".
// BetPrompt and PlayPrompt are declared in Prompts.h, beside the structs.
Q_DECLARE_METATYPE(std::shared_ptr<const GameSnapshot>)
Q_DECLARE_METATYPE(romanian_whist::Card)

// Easy to miss: an engine type, and inside a std::vector.
Q_DECLARE_METATYPE(std::vector<romanian_whist::Standing>)

#endif
