#include "GameController.h"

#include "GameAbandoned.h"

#include <QCoreApplication>
#include <QEvent>
#include <QtGlobal>

#include <exception>
#include <memory>
#include <mutex>
#include <utility>

using romanian_whist::GameEngine;
using romanian_whist::Seat;

GameController::GameController(QObject* parent) : QObject(parent)
{
}

GameController::~GameController()
{
    // In the body, so the thread is joined before any member is destroyed:
    // gameBridge has the game thread's affinity, and destroying it from the GUI
    // thread is defined only after the join.
    stop();
}

void GameController::prepare(std::optional<Seat> humanSeat, Pacing pacing)
{
    // First, before any member is replaced: assigning over gameBridge and movePlayer
    // while the game thread uses them is a use-after-free, and QThread::start() on a
    // running thread returns without doing anything, so the next game would never run.
    stop();

    {
        // After stop(), which sets stopRequested.
        std::scoped_lock lock(engineMutex);
        stopRequested = false;
        engine = nullptr;
    }

    discardQueuedSignals();

    humanPlayerSeat = humanSeat;

    gameBridge = std::make_unique<GameBridge>(humanSeat, pacing);
    gameBridge->setHoldsForeheadRounds(holdsForehead);
    gameBridge->setOpenHands(openHands);
    gameBridge->setStepped(stepped);

    // The relay: every signal the game thread raises crosses into this object,
    // which outlives the game and so can purge what it left queued. Never
    // disconnected: the bridge is the sender, and the next prepare() destroys it.
    connect(gameBridge.get(), &GameBridge::stateChanged, this, &GameController::stateChanged);
    connect(gameBridge.get(), &GameBridge::turnChanged, this, &GameController::turnChanged);
    connect(gameBridge.get(), &GameBridge::betPlaced, this, &GameController::betPlaced);
    connect(gameBridge.get(), &GameBridge::trickStarted, this, &GameController::trickStarted);
    connect(gameBridge.get(), &GameBridge::cardPlayed, this, &GameController::cardPlayed);
    connect(gameBridge.get(), &GameBridge::trickWon, this, &GameController::trickWon);
    connect(gameBridge.get(), &GameBridge::roundScored, this, &GameController::roundScored);
    connect(gameBridge.get(), &GameBridge::gameOver, this, &GameController::gameOver);
    connect(gameBridge.get(), &GameBridge::gameStopped, this, &GameController::gameStopped);
    connect(gameBridge.get(), &GameBridge::betRequested, this, &GameController::betRequested);
    connect(gameBridge.get(), &GameBridge::cardRequested, this, &GameController::cardRequested);
    connect(gameBridge.get(), &GameBridge::gameFailed, this, &GameController::gameFailed);
    connect(gameBridge.get(), &GameBridge::foreheadRoundHeld, this,
            &GameController::foreheadRoundHeld);
    connect(gameBridge.get(), &GameBridge::stepReached, this, &GameController::stepReached);

    // A spectator game has no human seat, so it gets no provider.
    movePlayer = humanSeat ? std::make_unique<QtMoveProvider>(gameBridge.get()) : nullptr;
}

void GameController::start(GameDeal deal)
{
    Q_ASSERT_X(gameBridge != nullptr, "GameController::start", "prepare() must be called first");

    // prepare() is the join, so a running thread means start() was called twice
    // without one. Ending that game here would make stop()'s decision for the caller.
    Q_ASSERT_X(!thread.isRunning(), "GameController::start",
               "prepare() joins the previous game; a second start() without it is a silent no-op");

    Q_ASSERT_X((movePlayer != nullptr) == humanPlayerSeat.has_value(), "GameController::start",
               "prepare() makes the provider exactly when there is a human seat");

    if(movePlayer && humanPlayerSeat)
    {
        // By seat, not "whichever slot is empty": with two empty slots the player
        // would drive a seat that is drawn as a bot's. at(), so a seat past the end
        // of the table throws here, on the GUI thread.
        romanian_whist::SeatSetup& seat = deal.setup.seats.at(humanPlayerSeat->index);

        Q_ASSERT_X(seat.moveProvider == nullptr, "GameController::start",
                   "the human seat's provider is left null by the caller");

        seat.moveProvider = std::make_unique<SeatProvider>(movePlayer.get());
    }

    // Any other seat without a provider is left for the engine to reject by name,
    // which reaches the caller as gameFailed.

    gameBridge->setProfiles(deal.profiles);

    // From here the bridge's signals are queued for a receiver on the GUI thread.
    gameBridge->moveToThread(&thread);

    QObject::disconnect(runConnection);

    // No context object, so the connection is direct: the lambda runs on the new
    // thread, before its event loop, which puts the engine's whole life there. The
    // deal is move-only, so it travels in the captures, not as a signal's argument.
    runConnection = QObject::connect(&thread, &QThread::started,
                                     [this, deal = std::move(deal)]() mutable
    { runGame(std::move(deal)); });

    thread.start();
}

void GameController::runGame(GameDeal deal)
{
    // A local, so the engine is born and destroyed on this thread.
    GameEngine game;

    try
    {
        // Before start(), which fires onGameStarted() as its last act.
        game.addObserver(gameBridge.get());

        // The strategies that watch, on this thread and also before start():
        // ReckonerStrategy and CyborgStrategy find their own seat in onGameStarted(),
        // and one added later plays the whole game as seat 0.
        for(romanian_whist::IGameObserver* observer : deal.observers)
        {
            Q_ASSERT_X(observer != nullptr, "GameController::runGame",
                       "newgame::buildDeal() never pushes a null observer");
            game.addObserver(observer);
        }

        game.start(std::move(deal.setup));

        {
            // Published and read back under one lock: a stop() before it sets the
            // flag read below, and one after it finds the pointer and calls
            // requestStop() itself.
            std::scoped_lock lock(engineMutex);
            engine = &game;

            if(stopRequested)
                game.requestStop(); // honoured at the first boundary run() reaches
        }

        game.run();
    }
    catch(const GameAbandoned&)
    {
        // Expected: abandon() woke the provider because the game was given up.
        // Nobody is left to tell.
    }
    catch(const std::exception& e)
    {
        // Anything else thrown out of start() or run(): escaping this slot, it
        // would be std::terminate.
        gameBridge->raiseGameFailed(QString::fromUtf8(e.what()));
    }
    catch(...)
    {
        gameBridge->raiseGameFailed(QStringLiteral("the game thread failed"));
    }

    // Withdrawn before the local dies, and outside the try, so on every path out:
    // the GUI thread must not find a pointer to an engine being destroyed.
    {
        std::scoped_lock lock(engineMutex);
        engine = nullptr;
    }

    // Ends the thread with the game: QThread::run() enters its event loop when this
    // slot returns, and nothing would post to it. quit() latches, so it is safe
    // before exec() is entered.
    thread.quit();
}

void GameController::discardQueuedSignals()
{
    // Qt purges a posted call when its receiver is destroyed, never its sender,
    // so this object purges for the bridge, and only after stop() has joined.
    // MetaCall only: DeferredDelete is another event type and must survive.
    QCoreApplication::removePostedEvents(this, QEvent::MetaCall);
}

void GameController::stop()
{
    {
        // Null-checked under the lock: the run slot builds the engine on the other
        // thread, and withdraws the pointer when the game ends.
        std::scoped_lock lock(engineMutex);

        // Set even with no engine yet: the run slot honours it when it publishes
        // the pointer. Dropped, a window closed that early lets the game play out.
        stopRequested = true;

        if(engine != nullptr)
            engine->requestStop(); // ends cleanly at the next round, bid or trick boundary
    }

    // Null in a spectator game.
    if(movePlayer)
        movePlayer->abandon(); // unblocks a provider parked mid-prompt

    // Null before the first prepare().
    if(gameBridge)
        gameBridge->cancelPacing(); // unblocks pace(), which returns

    // quit() cannot interrupt the run slot: the calls above end the game, and this
    // pair joins the thread once the slot has returned.
    thread.quit();
    thread.wait(); // join before anything else is destroyed

    // No `stopped` guard: every call above is safe to repeat.
}

void GameController::setPaused(bool paused)
{
    if(gameBridge)
        gameBridge->setPaused(paused);
}

void GameController::releaseForeheadRound()
{
    if(gameBridge)
        gameBridge->releaseForeheadRound();
}

bool GameController::releaseStep()
{
    return gameBridge && gameBridge->releaseStep();
}

void GameController::setPacing(Pacing pacing)
{
    if(gameBridge)
        gameBridge->setPacing(pacing);
}

bool GameController::isStopRequested() const
{
    std::scoped_lock lock(engineMutex);
    return stopRequested;
}
