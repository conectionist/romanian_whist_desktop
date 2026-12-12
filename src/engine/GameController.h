#ifndef GAME_CONTROLLER_H
#define GAME_CONTROLLER_H

#include "GameBridge.h"
#include "QtMoveProvider.h"
#include "core/PlayerProfile.h"

#include <romanian_whist/GameEngine.h>
#include <romanian_whist/IGameObserver.h>
#include <romanian_whist/Seat.h>

#include <QObject>
#include <QString>
#include <QThread>

#include <memory>
#include <mutex>
#include <optional>
#include <vector>

// A GameSetup and the observers to add to the engine before it starts. Each pointer
// in `observers` aims at a strategy `setup` owns, so the two travel together. Not a
// GameController member: one left from the last game would dangle in the next.
struct GameDeal
{
    romanian_whist::GameSetup setup;
    std::vector<romanian_whist::IGameObserver*> observers;

    // Profile i is seat i, the engine's seat index. Empty is allowed, and leaves
    // each SeatView at its defaults.
    std::vector<PlayerProfile> profiles;

    // The converting constructor below suppresses the implicit default one, and
    // the tests default-construct.
    GameDeal() = default;

    // Not explicit: a bare GameSetup converts, for a table no strategy watches.
    GameDeal(romanian_whist::GameSetup _setup) : setup(std::move(_setup)) {}
};

// Owns the game thread. The engine is constructed, played and destroyed on it: the
// engine has no locking, and requestStop() is its only member that is safe to call
// from another thread.
class GameController : public QObject
{
    Q_OBJECT

public:
    explicit GameController(QObject* parent = nullptr);

    // Stops any game and joins its thread.
    ~GameController() override;

    // Stops and joins any previous game, then builds the bridge, relays its
    // signals, and builds a provider for a human seat. A call before start(),
    // because the relay must exist when the new thread emits its first signal.
    void prepare(std::optional<romanian_whist::Seat> humanSeat, Pacing pacing);

    // Needs an idle thread, which prepare() gives. Fills the human's seat, left null
    // by the caller, with a non-owning SeatProvider. The deal is spent even if this
    // throws, so a retry needs a new one.
    void start(GameDeal deal);

    // Ends the game and joins the thread. Safe to call before prepare(), on a
    // game that never started, on one that already finished, and twice.
    void stop();

    // Drops the dead game's undelivered signals. Call it only after stop(), whose
    // join means nothing can post behind the purge. Not part of stop(): at a game's
    // ordinary end the queue holds the standings the window has yet to draw.
    void discardQueuedSignals();

    // Holds the game at its next pacing beat. A game waiting in a prompt is paused
    // already, so the hold lands after the answer. A no-op with no game: the caller
    // is a menu, reachable with none running.
    void setPaused(bool paused);

    // Whether each game prepared from now on holds at the start of a Forehead round you play
    // in, raising foreheadRoundHeld(), until releaseForeheadRound(), a no-op with no game.
    void setHoldsForeheadRounds(bool holds) { holdsForehead = holds; }
    void releaseForeheadRound();

    // Whether each game prepared from now on carries every other seat's cards in its
    // snapshots (SeatView::openHand), for the tutorial.
    void setOpenHands(bool open) { openHands = open; }

    // Whether each game prepared from now on holds at the end of every observer callback,
    // raising stepReached(), until releaseStep(). Its timed beats are skipped. Stopping
    // the game ends a hold.
    void setStepped(bool on) { stepped = on; }

    // Ends the hold at the step in progress, one step to a call. False, and nothing done,
    // with no game or no step held. Release only a step stepReached() has reported: a
    // second call before the next one arrives would release a step nobody has seen.
    bool releaseStep();

    // New delays for the game in play. A no-op with no game: the next one takes its
    // pacing from prepare().
    void setPacing(Pacing pacing);

    // Built by prepare(), destroyed by the next one. GUI code connects to this
    // object's mirrored signals, not here: calls queued to a GUI receiver would
    // outlive the bridge. Public for QtMoveProvider and the tests.
    [[nodiscard]] GameBridge* bridge() const { return gameBridge.get(); }

    // Null in a spectator game. Owned here and not by the engine, which destroys
    // what it owns on the game thread when run() returns: a click after the game
    // ended would then reach a destroyed provider.
    [[nodiscard]] QtMoveProvider* provider() const { return movePlayer.get(); }

    // Whether a stop has been asked for in the game set up now. For the test of a
    // stop that lands before the engine is published, where nothing else stop() does
    // can be observed. Neither this nor stop() blocks while holding engineMutex.
    [[nodiscard]] bool isStopRequested() const;

signals:
    // Mirrors of the bridge's signals. The GUI connects to these once, before the
    // first prepare(): this object outlives a game and purges its queued calls.
    // Types are spelled as in GameBridge: a queued relay finds metatypes by name.
    void stateChanged(std::shared_ptr<const GameSnapshot> snapshot);
    void turnChanged(unsigned int seat);
    void betPlaced(unsigned int seat, unsigned int bet);
    void trickStarted(unsigned int trickNumber, unsigned int leader);
    void cardPlayed(unsigned int seat, romanian_whist::Card card);
    void trickWon(unsigned int seat, unsigned int trickNumber);
    void roundScored(RoundResult result);
    void gameOver(std::vector<romanian_whist::Standing> standings,
                  std::vector<romanian_whist::Standing> winners);
    void gameStopped();
    void betRequested(BetPrompt prompt);
    void cardRequested(PlayPrompt prompt);
    void foreheadRoundHeld();
    void stepReached(GameStep step);

    // The run slot caught an exception. Neither gameStopped nor gameOver follows, so
    // this is the only way the GUI learns the game ended. Raised on the bridge and
    // relayed like the rest.
    void gameFailed(QString what);

private:
    // The slot QThread::started runs: the whole game. Takes the deal by value so it
    // outlives the engine local: no observer the engine holds dies before the engine.
    void runGame(GameDeal deal);

    QThread thread;

    // The QThread::started connection, kept so start() can replace it. connect()
    // appends, so a second game would otherwise run two slots on one bridge.
    QMetaObject::Connection runConnection;

    std::unique_ptr<GameBridge> gameBridge;     // built on the GUI thread, then moveToThread()
    std::unique_ptr<QtMoveProvider> movePlayer; // null in a spectator game

    // The seat that provider serves: the same optional GameBridge was handed, so the
    // seat the player drives and the seat a snapshot marks as theirs cannot differ.
    std::optional<romanian_whist::Seat> humanPlayerSeat;

    bool holdsForehead = false;
    bool openHands = false;
    bool stepped = false;

    // The engine lives and dies on the game thread, inside runGame(). The pointer
    // is published and withdrawn under this mutex, and stop() calls requestStop()
    // while holding it. Mutable so that isStopRequested() can be const.
    mutable std::mutex engineMutex;
    romanian_whist::GameEngine* engine = nullptr;

    // A stop that arrived before the engine existed, honoured by the run slot
    // when it publishes the pointer. prepare() clears it: left set, it would stop
    // the next game before the first card is dealt.
    bool stopRequested = false;
};

#endif
