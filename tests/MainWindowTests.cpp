#include <catch2/catch_test_macros.hpp>

#include "MainWindow.h"
#include "WindowDriving.h"
#include "table/BidStripItem.h"
#include "table/HandItem.h"
#include "table/TableScene.h"
#include "table/TableSpace.h"
#include "table/TableView.h"
#include "ui/GameOverPanel.h"
#include "ui/MenuBar.h"
#include "ui/PauseOverlay.h"

#include <QAction>
#include <QApplication>
#include <QDialog>
#include <QDockWidget>
#include <QLabel>
#include <QMenuBar>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QStackedWidget>
#include <QStatusBar>
#include <QTimer>

// D1's flow, driven through the real window: menu, deal, pause, resume, abandon,
// and a second game. Constructible because TestApp is a QApplication on the
// offscreen platform - real widgets, a real scene, a real game thread, and no
// display.
//
// THIS IS THE ONE TEST THAT EXERCISES THE REUSE END TO END. Everything under it
// is covered piecewise - GameControllerTests has the latches, GameBridgeTests
// the pause, NewGameTests the setup - and none of that would notice a window
// that closed itself on the way back to the menu, or one that started game two
// without clearing game one.
//
// AND IT REPLACES THE by-eye PASS FOR THE PARTS THAT HAVE A RIGHT ANSWER, which
// is C3's finding: driving the running client with xdotool sent keystrokes into
// whatever had focus once the app exited, and there is no way to aim them. A
// person still has to look at the table; a person should not have to be the
// thing that notices the log stopped moving.
namespace
{
using driving::answerModalFastSeatedGame;
using driving::answerModalShortWatchedGame;
using driving::answerModalWatching;
using driving::clickBid;
using driving::pump;
using driving::pumpUntil;
using driving::requireChild;
}

TEST_CASE("The client opens on the menu with no game running", "[main-window]")
{
    // Phases A to C dealt a hardcoded game from the constructor. Section 8's
    // phase D is "the app never needs a command line", and this is the half of
    // that which is not the dialog: at launch there is no game, no thread and
    // nothing on the table.
    MainWindow window;
    window.resize(1000, 700);
    window.show();
    pump(200);

    QStackedWidget* pages = window.findChild<QStackedWidget*>();
    REQUIRE(pages != nullptr);
    REQUIRE(pages->currentIndex() == 0);

    REQUIRE(window.findChild<QPushButton*>("newGame") != nullptr);
    REQUIRE(window.findChild<QPushButton*>("quit") != nullptr);

    // Nothing to pause, and Pause says so rather than doing nothing when chosen.
    QAction* pauseItem = window.findChild<QAction*>("pauseAction");
    REQUIRE(pauseItem != nullptr);
    REQUIRE_FALSE(pauseItem->isEnabled());
}

TEST_CASE("The window can be closed while the game is paused", "[main-window]")
{
    // THE DEFECT THAT REPLACED THE MODAL DIALOG. Qt drops window-system events
    // to a window blocked by a modal, so the title bar's X did nothing while the
    // pause menu was up - not a hang, and recoverable by resuming first, but a
    // dead close button all the same.
    //
    // WHAT THIS CAN AND CANNOT SEE. A test cannot press the X: that is the
    // window manager's route, and the very thing Qt was filtering. What it can
    // pin is the half that made the filtering possible - that nothing here is
    // application-modal while the pause is up - and then that the close itself
    // completes, which is section 15.3's hazard from the window's end: an
    // indefinite pace() that cancelPacing() does not reach hangs in
    // thread.wait() forever.
    MainWindow window;
    window.resize(1000, 700);
    window.show();
    pump(200);

    answerModalWatching(window, 300);
    requireChild<QPushButton>(window, "newGame")->click();
    pump(2000);

    requireChild<QAction>(window, "pauseAction")->trigger();
    pump(200);

    PauseOverlay* pause = requireChild<PauseOverlay>(window);
    REQUIRE(pause->isVisible());

    // NOTHING IS MODAL. This is the assertion the dialog would fail, and it is
    // what makes the window manager's close reach closeEvent() at all.
    REQUIRE(QApplication::activeModalWidget() == nullptr);

    // And the close completes rather than hanging on the join. If the paused
    // wait ever stops testing pacingCancelled, this does not fail - it never
    // returns, which is the honest shape and is why the case says so.
    REQUIRE(window.close());
    REQUIRE_FALSE(window.isVisible());
}

TEST_CASE("The window can be closed with the hand waiting on a card", "[main-window]")
{
    // C5'S OWN SENTENCE, at the layer it was written about: "close the window
    // with the panel open". Its sibling above closes a WATCHED game, where
    // nothing is ever parked in a provider - the game thread is asleep in
    // pace(), which cancelPacing() returns from. This one is the other half of
    // section 6, and the only path in the client that should produce
    // GameAbandoned: a seated game parked in playCard() with the fan lit, woken
    // by abandon(), which THROWS.
    //
    // AND IT IS THE ONE PATH NOTHING AUTOMATED HAD EVER TAKEN. C2 measured the
    // bid-strip close by hand at 39 ms and D1 added this file, but every close
    // in it until now was a watched game.
    MainWindow window;
    window.resize(1000, 700);
    window.show();
    window.activateWindow();
    pump(200);

    answerModalFastSeatedGame(window, 300);
    requireChild<QPushButton>(window, "newGame")->click();

    TableScene* scene = window.findChild<TableScene*>();
    REQUIRE(scene != nullptr);

    BidStripItem* bidStrip = scene->bidStripItem();
    REQUIRE(bidStrip != nullptr);
    REQUIRE(pumpUntil(10000, [bidStrip] { return bidStrip->isVisible(); }));

    // A BID OF 0, which is always legal for the opener - getForbiddenBet() is
    // engaged for the LAST bidder only, and the human opens at seat 0. Answering
    // is what gets the game past bidding and into the play the rest of this case
    // is about.
    //
    // CLICKED THROUGH THE SCENE, as a player clicks it: the strip has to be the
    // item that takes the press.
    REQUIRE(clickBid(*bidStrip, 0u));

    // A PLAYABLE FAN IS THE OBSERVABLE FORM OF "parked in playCard()". Nothing
    // else makes the hand clickable - a snapshot's hand carries no legality and
    // is drawn disabled (section 4.4) - so this is true exactly while the engine
    // is waiting on a card.

    REQUIRE(pumpUntil(10000, [scene] { return scene->handItem()->isPlayable(0); }));

    // THE CLOSE. closeEvent() sets `stopReason`, calls stop(), and stop() calls
    // abandon() on a provider that is parked right now.
    //
    // A FAILURE HERE IS A HANG, NOT A MESSAGE, and that is chosen rather than
    // overlooked. If abandon() stops reaching the parked provider, close()
    // blocks in thread.wait() on this very thread, and no rescue is reachable
    // from outside: MainWindow's controller is private, and the event loop that
    // a timer would need is the thing that is blocked. The obvious way in - a
    // test-only accessor on MainWindow - is production API that only tests call,
    // which C2 deliberately moved OUT of src/ when chooseBet() became
    // fixtures::lowestLegalBid().
    //
    // GameControllerTests' "A stop while the game is parked on a CARD ends it"
    // is what turns that same failure into a printed message, with an off-thread
    // stop and a rescue. This case is the layer above it, and inherits its
    // diagnosis rather than repeating its machinery.
    REQUIRE(window.close());
    REQUIRE_FALSE(window.isVisible());
}

TEST_CASE("Abandoning to the main menu does not close the window", "[main-window]")
{
    // THE FLAG D1 HAD TO ADD. onGameStopped() closes the window for any stop it
    // cannot account for, which through phase C was every stop but the window's
    // own - there was no menu and no second game to produce another. Abandoning
    // is the second, and it has to show the menu and not close the application:
    // abandonToMenu() purges its gameStopped, and `StopReason::ReturningToMenu` is
    // the backstop for one that gets through.
    MainWindow window;
    window.resize(1000, 700);
    window.show();
    pump(200);

    QStackedWidget* pages = window.findChild<QStackedWidget*>();
    QPushButton* newGame = window.findChild<QPushButton*>("newGame");
    REQUIRE(pages != nullptr);
    REQUIRE(newGame != nullptr);

    answerModalWatching(window, 300);
    newGame->click();
    pump(2000);
    REQUIRE(pages->currentIndex() == 1);

    QAction* pauseItem = window.findChild<QAction*>("pauseAction");
    REQUIRE(pauseItem != nullptr);

    pauseItem->trigger();
    pump(100);

    QPushButton* mainMenu = window.findChild<QPushButton*>("mainMenu");
    REQUIRE(mainMenu != nullptr);
    mainMenu->click();
    pump(500);

    REQUIRE(pages->currentIndex() == 0);
    REQUIRE(window.isVisible());

    PauseOverlay* pause = requireChild<PauseOverlay>(window);
    REQUIRE_FALSE(pause->isVisible());
    REQUIRE_FALSE(pauseItem->isEnabled());
}

TEST_CASE("A second game is dealt, and is neither stopped nor sprinting", "[main-window]")
{
    // SECTION 4.3's ORDERING RUN AGAIN FROM THE TOP, through the window that
    // does it. The two latches have their own controller tests; what those
    // cannot see is a window that reuses the controller correctly and then draws
    // game one over it, or one that never reaches start() at all.
    MainWindow window;
    window.resize(1000, 700);
    window.show();
    pump(200);

    QPlainTextEdit* log = window.findChild<QPlainTextEdit*>();
    QStackedWidget* pages = window.findChild<QStackedWidget*>();
    QPushButton* newGame = window.findChild<QPushButton*>("newGame");
    REQUIRE(log != nullptr);
    REQUIRE(pages != nullptr);
    REQUIRE(newGame != nullptr);

    answerModalWatching(window, 300);
    newGame->click();
    pump(2000);

    const int gameOne = log->blockCount();
    REQUIRE(gameOne > 1);

    requireChild<QAction>(window, "pauseAction")->trigger();
    pump(100);
    requireChild<QPushButton>(window, "mainMenu")->click();
    pump(500);

    // ---- game two ----
    answerModalWatching(window, 300);
    newGame->click();
    pump(800);

    REQUIRE(pages->currentIndex() == 1);

    // THE LOG IS CLEARED BY startGame(), so this is game two's own count from
    // zero - which is also what proves game one's lines went with it.
    const int early = log->blockCount();
    REQUIRE(early < gameOne + 5);

    pump(3000);
    const int later = log->blockCount();
    INFO("game two: " << early << " then " << later);

    // Not stopped after one round, which is GameController::stopRequested left
    // set; and not sprinting to the end, which is QtMoveProvider::abandoned
    // latched and reused. Both are named in the build order's symptom table.
    REQUIRE(later > early);
    REQUIRE(later < 400);
}

TEST_CASE("A watched game arrives at the scene as one", "[main-window]")
{
    // SPECTATOR MODE IS RE-ENABLED BY D1 AND NOTHING HAS RUN IT SINCE B2 - C2's
    // overlay band, C3's hand strip and C4's plaque cards all landed in between.
    //
    // NOT A SECOND COPY OF TableSceneTests' "A spectated table draws no hand",
    // which asserts the same fact against a hand-built snapshot. What that
    // one cannot see is the CHAIN: the dialog's radio to humanSeatOf() to
    // prepare(std::nullopt) to GameBridge stamping -1 onto every snapshot. Any
    // link seating somebody anyway leaves the scene correct and the game wrong -
    // and section 8 warns that a stray humanSeat makes a bot play with no beat
    // and asks canSeeHand() about a viewer who is not there.
    MainWindow window;
    window.resize(1000, 700);
    window.show();
    pump(200);

    QPushButton* newGame = window.findChild<QPushButton*>("newGame");
    REQUIRE(newGame != nullptr);

    answerModalWatching(window, 300);
    newGame->click();
    pump(2000);

    TableScene* scene = window.findChild<TableScene*>();
    REQUIRE(scene != nullptr);

    // Nobody seated on the frame the scene drew, and so no hand drawn - section
    // 14's "the bottom hand area is not drawn at all", from the dialog's radio
    // all the way down.
    REQUIRE(scene->lastSnapshot() != nullptr);
    REQUIRE(scene->lastSnapshot()->humanSeat == -1);
    REQUIRE_FALSE(scene->handItem()->isVisible());
}

TEST_CASE("An abandoned game does not repaint the menu behind it", "[main-window]")
{
    // THE SECOND MOMENT AN OLD GAME'S QUEUE IS WORTHLESS, and until D1's review
    // only prepare() knew about the first. stop() joins the game thread, so
    // every frame published between the click and the join is already in this
    // thread's queue - and it is delivered AFTER showMainMenu(), drawing a dead
    // game into the log and onto the table behind the menu page. (Into the status
    // bar too, until the table redesign's phase 8 took the status bar away.)
    //
    // A WATCHED GAME, which is what puts frames in the queue at all: a seated one
    // is parked in the provider waiting for a bid and has published everything it
    // is going to.
    MainWindow window;
    window.resize(1000, 700);
    window.show();
    pump(200);

    QStackedWidget* pages = window.findChild<QStackedWidget*>();
    QPushButton* newGame = window.findChild<QPushButton*>("newGame");
    REQUIRE(pages != nullptr);
    REQUIRE(newGame != nullptr);

    answerModalWatching(window, 300);
    newGame->click();
    pump(2000);
    REQUIRE(pages->currentIndex() == 1);

    QPlainTextEdit* log = window.findChild<QPlainTextEdit*>();
    TableScene* scene = window.findChild<TableScene*>();
    REQUIRE(log != nullptr);
    REQUIRE(scene != nullptr);

    // Mid-game, with the bots pacing - so there is a backlog to leak.
    REQUIRE(scene->lastSnapshot() != nullptr);

    QAction* pauseItem = window.findChild<QAction*>("pauseAction");
    REQUIRE(pauseItem != nullptr);

    // BOTH CLICKS IN ONE TURN OF THE EVENT LOOP, and that is the whole setup:
    // pausing parks the game thread at the next pace(), and a pump between the
    // two clicks would deliver the backlog before the abandon and leave nothing
    // to leak. A player clicking Main menu straight after Menu is the ordinary
    // case, not a contrived one - the queue is only ever drained by the window
    // going idle.
    pauseItem->trigger();
    requireChild<QPushButton>(*requireChild<PauseOverlay>(window), "mainMenu")->click();

    // THE PUMP IS THE MEASUREMENT. Everything the abandon does is synchronous,
    // so an assertion that ran straight away would pass with the whole backlog
    // still queued behind it; what has to be given the chance to happen is the
    // delivery.
    const int atAbandon = log->blockCount();
    const std::shared_ptr<const GameSnapshot> drawn = scene->lastSnapshot();

    pump(500);

    REQUIRE(pages->currentIndex() == 0);

    // Nothing was drawn from a game that no longer exists: not a line in the
    // log, and not a frame on the table waiting behind the menu page.
    REQUIRE(log->blockCount() == atAbandon);
    REQUIRE(scene->lastSnapshot() == drawn);
}

TEST_CASE("The log dock survives a trip to the menu", "[main-window]")
{
    // QDockWidget::hide() UNCHECKS ITS OWN toggleViewAction(), and that two-way
    // sync is the whole reason buildLogDock() uses Qt's action rather than one of
    // ours. showMainMenu() hid the dock on the way to the menu and its comment
    // claimed the dock came back with the next game; what actually happened is
    // that View > Log turned itself off and nothing ever turned it back on.
    MainWindow window;
    window.resize(1000, 700);
    window.show();
    pump(200);

    QDockWidget* logDock = window.findChild<QDockWidget*>("logDock");
    REQUIRE(logDock != nullptr);

    QAction* logAction = logDock->toggleViewAction();
    REQUIRE_FALSE(logAction->isChecked());

    // At the bottom, and only there: docked at the top it lay under the menu
    // bar's shadow (PR #35's review, finding #14).
    REQUIRE(window.dockWidgetArea(logDock) == Qt::BottomDockWidgetArea);
    REQUIRE(logDock->allowedAreas() == Qt::BottomDockWidgetArea);

    QPushButton* newGame = window.findChild<QPushButton*>("newGame");
    REQUIRE(newGame != nullptr);

    answerModalWatching(window, 300);
    newGame->click();
    pump(2000);

    // The player opens it, the way the View menu does.
    logAction->trigger();
    REQUIRE(logDock->isVisible());

    QAction* pauseItem = window.findChild<QAction*>("pauseAction");
    REQUIRE(pauseItem != nullptr);
    pauseItem->trigger();
    pump(100);
    requireChild<QPushButton>(*requireChild<PauseOverlay>(window), "mainMenu")->click();
    pump(500);

    // Still open, and still checked - the two are one fact, which is why the
    // action is Qt's own.
    REQUIRE(logAction->isChecked());
    REQUIRE(logDock->isVisible());
}

TEST_CASE("A finished game has a way back to the menu", "[main-window]")
{
    // THE DEAD END D1's REVIEW FOUND, and the one thing under this whole panel
    // that a unit test of the panel cannot see. onGameOver() cleared the flag
    // setPauseMenuVisible() is gated on, so on a finished game the Menu button
    // and Esc were both dead and the menu bar held nothing but View: the only
    // way out of a completed game was closing the window, which also made "play
    // again" - the thing D1 exists to build - unreachable from the ending it
    // exists for.
    //
    // A REAL GAME PLAYED TO ITS END, not a signal delivered by hand. What is
    // being tested is the chain from gameOver through the window to a button
    // that works, and every link that could drop it - the state the pause reads,
    // the panel's geometry, the connection to abandonToMenu() - is in between.
    MainWindow window;
    window.resize(1000, 700);
    window.show();
    pump(200);

    QStackedWidget* pages = window.findChild<QStackedWidget*>();
    QPushButton* newGame = window.findChild<QPushButton*>("newGame");
    GameOverPanel* panel = window.findChild<GameOverPanel*>();
    REQUIRE(pages != nullptr);
    REQUIRE(newGame != nullptr);
    REQUIRE(panel != nullptr);

    REQUIRE_FALSE(panel->isVisible());

    answerModalShortWatchedGame(window, 300);
    newGame->click();

    // 18 rounds of two bots with every beat scaled to zero. The deadline is
    // generous against a loaded machine and is not the measurement - a game that
    // has not ended in thirty seconds has stopped, which is a failure and not a
    // slow pass.
    REQUIRE(pumpUntil(30000, [panel] { return panel->isVisible(); }));

    // Over the table, not instead of it: section 16.2 draws the standings on the
    // final state, which section 4.1 publishes before it emits gameOver.
    REQUIRE(pages->currentIndex() == 1);
    REQUIRE(panel->geometry() == pages->rect());

    QLabel* announcement = panel->findChild<QLabel*>("announcement");
    REQUIRE(announcement != nullptr);
    REQUIRE_FALSE(announcement->text().isEmpty());

    // AND THE PAUSE STAYS SHUT UNDER IT. There is nothing left to hold, and a
    // Resume raised over a finished game would promise a game that has ended -
    // which is what the state this panel reads is for.
    PauseOverlay* pause = requireChild<PauseOverlay>(window);
    pause->hide();
    QAction* pauseItem = window.findChild<QAction*>("pauseAction");
    REQUIRE(pauseItem != nullptr);
    REQUIRE_FALSE(pauseItem->isEnabled());
    pauseItem->trigger();
    pump(100);
    REQUIRE_FALSE(pause->isVisible());

    QPushButton* mainMenu = panel->findChild<QPushButton*>("gameOverMainMenu");
    REQUIRE(mainMenu != nullptr);

    mainMenu->click();
    pump(500);

    // The window is still up - the stop this button causes is the second one
    // onGameStopped() has to account for, and it accounts for it whether the
    // game was abandoned or had already ended.
    REQUIRE(pages->currentIndex() == 0);
    REQUIRE(window.isVisible());
    REQUIRE_FALSE(panel->isVisible());
}

TEST_CASE("New Game over a finished game takes the standings down while it is open",
          "[main-window]")
{
    // PR #35's review, finding #7. Play again hid the game-over panel before
    // opening the setup dialog, and put it back if the dialog was cancelled.
    // New Game from the menu bar, and Alt+N, opened the dialog with the panel
    // still standing behind it.
    MainWindow window;
    window.resize(1000, 700);
    window.show();
    pump(200);

    GameOverPanel* panel = window.findChild<GameOverPanel*>();
    QAction* newGameItem = window.findChild<QAction*>("newGameAction");
    REQUIRE(panel != nullptr);
    REQUIRE(newGameItem != nullptr);

    answerModalShortWatchedGame(window, 300);
    requireChild<QPushButton>(window, "newGame")->click();
    REQUIRE(pumpUntil(30000, [panel] { return panel->isVisible(); }));

    // Looked at while the dialog is up, then cancelled.
    bool sawDialog = false;
    bool panelUnderDialog = true;
    QTimer::singleShot(300, &window, [&sawDialog, &panelUnderDialog, panel]
    {
        if(QDialog* dialog = qobject_cast<QDialog*>(QApplication::activeModalWidget()))
        {
            sawDialog = true;
            panelUnderDialog = panel->isVisible();
            dialog->reject();
        }
    });

    newGameItem->trigger();
    pump(200);

    REQUIRE(sawDialog);
    REQUIRE_FALSE(panelUnderDialog);

    // Cancelled on a finished game: the panel is back, as the way on.
    REQUIRE(panel->isVisible());
    REQUIRE(window.focusWidget() == panel->findChild<QPushButton*>("playAgain"));
}

// A READABLE TABLE AT ANY WINDOW SIZE. The table is a fixed space the view scales
// to fit, and nothing stopped that scale reaching a size nobody can read: a small
// window with the scoreboard beside it put the plaque names at six pixels. The
// view's minimum size is the floor, and the layouts carry it up to the window -
// so the window refuses the size rather than drawing the table smaller.
//
// THE TABLE PAGE, shown without a game: a stacked page that is not showing is not
// laid out, and starting a game for this would be three seconds spent on a
// question about geometry.
TEST_CASE("The window cannot shrink the table below a readable scale", "[main-window]")
{
    MainWindow window;
    window.resize(1000, 700);
    window.show();
    pump(100);

    TableView* table = window.findChild<TableView*>();
    QStackedWidget* pages = window.findChild<QStackedWidget*>();
    REQUIRE(table != nullptr);
    REQUIRE(pages != nullptr);

    QWidget* page = table;
    while(page && page->parentWidget() != pages)
        page = page->parentWidget();

    REQUIRE(page != nullptr);
    pages->setCurrentWidget(page);

    window.resize(300, 200);
    pump(100);

    const qreal scale = tablespace::fitScale(table->viewport()->size());

    INFO("table " << table->viewport()->width() << "x" << table->viewport()->height() << ", window "
                  << window.width() << "x" << window.height());
    REQUIRE(scale >= tablespace::minimumScale - 1e-9);
}

// THE TABLE IS THE PAGE (the table redesign's phase 8). The info strip across its
// top, the scoreboard beside it and the prompt bar beneath it are the panels in
// its corners now, drawn by the scene; and the status bar, which said what the
// scoreboard and the game-over panel say, is gone, so the window is the menu bar
// and the table, as the mock-up is.
TEST_CASE("The table page is the table alone", "[main-window]")
{
    MainWindow window;
    window.resize(1000, 700);
    window.show();
    pump(100);

    QStackedWidget* pages = window.findChild<QStackedWidget*>();
    TableView* table = window.findChild<TableView*>();

    REQUIRE(pages != nullptr);
    REQUIRE(table != nullptr);
    REQUIRE(table->parentWidget() == pages);

    REQUIRE(window.findChild<QStatusBar*>() == nullptr);

    // AND THE BAR ABOVE IT IS SECTION 2.12's, not Qt's (the redesign's phase 9):
    // the window's menu widget, with no QMenuBar left anywhere - menuBar() would
    // have made one, and installing it deletes ours.
    MenuBar* bar = window.findChild<MenuBar*>();
    REQUIRE(bar != nullptr);
    REQUIRE(window.menuWidget() == bar);
    REQUIRE(window.findChild<QMenuBar*>() == nullptr);

    // Its Pause is the pause menu's way in for the mouse.
    REQUIRE(window.findChild<QAction*>("pauseAction") != nullptr);
}

// THE MENU BAR'S NEW GAME, over a game still running (the redesign's phase 9).
// Before it, the setup dialog opened only over the menu page or a game that had
// ended, so this is the first path on which prepare() stops a game in full flight
// from the window - and its gameStopped must not reach onGameStopped() and close
// the window, which is what prepare()'s purge is there to prevent.
TEST_CASE("New Game from the menu bar replaces a running game", "[main-window]")
{
    MainWindow window;
    window.resize(1000, 700);
    window.show();
    pump(200);

    QPlainTextEdit* log = window.findChild<QPlainTextEdit*>();
    QStackedWidget* pages = window.findChild<QStackedWidget*>();
    QAction* newGameItem = window.findChild<QAction*>("newGameAction");
    REQUIRE(log != nullptr);
    REQUIRE(pages != nullptr);
    REQUIRE(newGameItem != nullptr);

    // Live on the menu page as well, where it is the page's own button again.
    REQUIRE(newGameItem->isEnabled());

    answerModalWatching(window, 300);
    newGameItem->trigger();
    pump(2000);

    REQUIRE(pages->currentIndex() == 1);
    const int gameOne = log->blockCount();
    REQUIRE(gameOne > 1);

    // ---- game two, dealt over game one ----
    //
    // trigger() returns once the dialog is answered and startGame() has run, and
    // before any frame of game two has been delivered: so the log is empty here
    // only if game one was replaced rather than left running beside it.
    answerModalWatching(window, 300);
    newGameItem->trigger();

    REQUIRE(log->blockCount() == 1);
    REQUIRE(log->toPlainText().isEmpty());

    pump(2000);

    REQUIRE(window.isVisible());
    REQUIRE(pages->currentIndex() == 1);
    REQUIRE(log->blockCount() > 1);

    QAction* pauseItem = requireChild<QAction>(window, "pauseAction");
    REQUIRE(pauseItem->isEnabled());
}
