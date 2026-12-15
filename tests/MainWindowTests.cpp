#include <catch2/catch_test_macros.hpp>

#include "MainWindow.h"
#include "WindowDriving.h"
#include "table/BidStripItem.h"
#include "table/HandItem.h"
#include "table/TableLayout.h"
#include "table/TableScene.h"
#include "table/TableView.h"
#include "ui/GameOverPanel.h"
#include "ui/GameTimer.h"
#include "ui/MainMenuPage.h"
#include "ui/MenuBar.h"
#include "ui/PauseOverlay.h"
#include "ui/RoundSheet.h"
#include "ui/RulesSheet.h"
#include "ui/SettingsSheet.h"

#include <QAction>
#include <QApplication>
#include <QDialog>
#include <QDockWidget>
#include <QLabel>
#include <QMenuBar>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QScreen>
#include <QStackedWidget>
#include <QStatusBar>
#include <QTimer>

#include <algorithm>
#include <chrono>
#include <cstdlib>

// The flow through the real window: menu, deal, pause, resume, abandon, a second game. The
// controller, bridge and setup tests cover their parts piecewise, and none would notice a window
// that closed itself on the way back to the menu or started game two without clearing game one.
namespace
{
using namespace std::chrono_literals;
using driving::answerModalFastSeatedGame;
using driving::answerModalShortWatchedGame;
using driving::answerModalWaitingWatchedGame;
using driving::answerModalWatching;
using driving::clickBid;
using driving::FakeClock;
using driving::pump;
using driving::pumpUntil;
using driving::requireChild;

// The clock moved on by `by`, and the timer's tick reading it: true once the timer shows `expected`.
// The deadline is far past the second the tick is away.
bool ticksTo(const GameTimer& timer, FakeClock& clock, std::chrono::milliseconds by,
             const char* expected)
{
    clock.now += by;

    return pumpUntil(10000, [&] { return timer.text() == QString::fromLatin1(expected); });
}
}

TEST_CASE("The client opens on the menu with no game running", "[main-window]")
{
    // At launch there is no game, no thread and nothing on the table: the window opens on the menu
    // and starts a game only from the New Game dialog.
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
    // A test cannot press the X, the window manager's route, so it pins that nothing is
    // application-modal while the pause is up, and that the close itself completes.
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

    // Qt drops window-system events to a window blocked by a modal, so a modal pause menu would
    // leave the title bar's X dead. Nothing is modal here, which is what lets the window manager's
    // close reach closeEvent().
    REQUIRE(QApplication::activeModalWidget() == nullptr);

    // And the close completes rather than hanging on the join: if the paused wait ever stops
    // testing pacingCancelled, an indefinite pace() that cancelPacing() does not reach hangs in
    // thread.wait(), and this does not fail, it never returns.
    REQUIRE(window.close());
    REQUIRE_FALSE(window.isVisible());
}

TEST_CASE("The window can be closed with the hand waiting on a card", "[main-window]")
{
    // A seated game parked in playCard() with the fan lit, woken by abandon(), which throws
    // GameAbandoned: the other half of closing a watched game, where nothing is parked in a
    // provider and the game thread is asleep in pace(), which cancelPacing() returns from.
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

    // A bid of 0, always legal for the opener: the forbidden bet applies to the last bidder only,
    // and the human opens at seat 0. It gets the game past bidding into the play this case is
    // about, clicked through the scene as a player clicks it.
    REQUIRE(clickBid(*bidStrip, 0u));

    // A playable fan is the observable form of "parked in playCard()": nothing else makes the hand
    // clickable, since a snapshot's hand carries no legality and is drawn disabled, so this is true
    // exactly while the engine is waiting on a card.
    REQUIRE(pumpUntil(10000, [scene] { return scene->handItem()->isPlayable(0); }));

    // A failure here is a hang, not a message: if abandon() stops reaching the parked provider,
    // close() blocks in thread.wait() on this thread, and no rescue is reachable, since
    // MainWindow's controller is private and the event loop a timer needs is the one blocked.
    REQUIRE(window.close());
    REQUIRE_FALSE(window.isVisible());
}

TEST_CASE("Abandoning to the main menu does not close the window", "[main-window]")
{
    // onGameStopped() closes the window for any stop it cannot account for, and abandoning must
    // show the menu, not close the application: abandonToMenu() purges its gameStopped, and
    // `StopReason::ReturningToMenu` is the backstop for one that gets through.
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
    // The controller's second game, through the window that starts it. The two latches have their
    // own controller tests; what those cannot see is a window that reuses the controller correctly
    // and then draws game one over it, or one that never reaches start() at all.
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

    // The log is cleared by startGame(), so this is game two's own count from
    // zero - which is also what proves game one's lines went with it.
    const int early = log->blockCount();
    REQUIRE(early < gameOne + 5);

    pump(3000);
    const int later = log->blockCount();
    INFO("game two: " << early << " then " << later);

    // Not stopped after one round, which is GameController::stopRequested left
    // set; and not sprinting to the end, which is QtMoveProvider::abandoned
    // latched and reused.
    REQUIRE(later > early);
    REQUIRE(later < 400);
}

TEST_CASE("A watched game arrives at the scene as one", "[main-window]")
{
    // The chain from the dialog's radio through humanSeatOf() and prepare(std::nullopt) to
    // GameBridge stamping -1 onto every snapshot, which a hand-built snapshot in TableSceneTests
    // cannot see. A link seating somebody anyway leaves the scene right and the game wrong.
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

    // Nobody seated on the frame the scene drew, and so no hand drawn, from the dialog's radio all
    // the way down.
    REQUIRE(scene->lastSnapshot() != nullptr);
    // A stray humanSeat would make a bot play with no beat and ask canSeeHand() about a viewer who
    // is not there.
    REQUIRE(scene->lastSnapshot()->humanSeat == -1);
    REQUIRE_FALSE(scene->handItem()->isVisible());
}

TEST_CASE("An abandoned game does not repaint the menu behind it", "[main-window]")
{
    // stop() joins the game thread, so every frame published between the click and the join is
    // already in this thread's queue, and would be delivered after showMainMenu(), drawing a dead
    // game into the log and onto the table behind the menu page.
    MainWindow window;
    window.resize(1000, 700);
    window.show();
    pump(200);

    QStackedWidget* pages = window.findChild<QStackedWidget*>();
    QPushButton* newGame = window.findChild<QPushButton*>("newGame");
    REQUIRE(pages != nullptr);
    REQUIRE(newGame != nullptr);

    // A watched game, which is what puts frames in the queue at all: a seated one is parked in the
    // provider waiting for a bid and has published everything it is going to.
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

    // Both clicks in one turn of the event loop, which is the whole setup: pausing parks the game
    // thread at the next pace(), and a pump between the clicks would deliver the backlog first and
    // leave nothing to leak. A player clicking Main menu straight after Menu is the ordinary case.
    pauseItem->trigger();
    requireChild<QPushButton>(*requireChild<PauseOverlay>(window), "mainMenu")->click();

    const int atAbandon = log->blockCount();
    const std::shared_ptr<const GameSnapshot> drawn = scene->lastSnapshot();

    // The pump is the measurement: everything the abandon does is synchronous, so an assertion run
    // straight away would pass with the whole backlog still queued behind it. What has to get its
    // chance is the delivery.
    pump(500);

    REQUIRE(pages->currentIndex() == 0);

    // Nothing was drawn from a game that no longer exists: not a line in the
    // log, and not a frame on the table waiting behind the menu page.
    REQUIRE(log->blockCount() == atAbandon);
    REQUIRE(scene->lastSnapshot() == drawn);
}

TEST_CASE("The log dock survives a trip to the menu", "[main-window]")
{
    // QDockWidget::hide() unchecks its own toggleViewAction(), the View menu's Log entry, so a
    // window that hid the dock on the way to the menu would turn View > Log off with nothing to
    // turn it back on.
    MainWindow window;
    window.resize(1000, 700);
    window.show();
    pump(200);

    QDockWidget* logDock = window.findChild<QDockWidget*>("logDock");
    REQUIRE(logDock != nullptr);

    QAction* logAction = logDock->toggleViewAction();
    REQUIRE_FALSE(logAction->isChecked());

    // At the bottom, and only there: docked at the top it sits right under the menu bar, and the
    // bar's shadow lies across its title bar.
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
    // A real game played to its end, not a signal delivered by hand: the state the pause reads, the
    // panel's geometry and the connection to abandonToMenu() could each drop the Main menu button,
    // the only way back to the menu from a finished game.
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

    // 20 rounds of two bots with every beat scaled to zero. The deadline is generous against a
    // loaded machine and is not the measurement: a game not ended in thirty seconds has stopped,
    // which is a failure, not a slow pass.
    REQUIRE(pumpUntil(30000, [panel] { return panel->isVisible(); }));

    // Over the table, not instead of it: the standings are drawn on the final state, which the
    // bridge publishes before it emits gameOver.
    REQUIRE(pages->currentIndex() == 1);
    REQUIRE(panel->geometry() == pages->rect());

    QLabel* announcement = panel->findChild<QLabel*>("announcement");
    REQUIRE(announcement != nullptr);
    REQUIRE_FALSE(announcement->text().isEmpty());

    // The pause stays shut under it: there is nothing left to hold, and a Resume raised over a
    // finished game would promise a game that has ended.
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
    // New Game from the menu bar over a finished game takes the game-over panel down while the
    // setup dialog is open, as Play again does, and puts it back if the dialog is cancelled.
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

TEST_CASE("The window is dimmed while the New Game dialog is up", "[main-window]")
{
    MainWindow window;
    window.resize(1000, 700);
    window.show();
    pump(100);

    bool sawDialog = false;
    bool dimmed = false;
    QTimer::singleShot(300, &window, [&window, &sawDialog, &dimmed]
    {
        if(QDialog* dialog = qobject_cast<QDialog*>(QApplication::activeModalWidget()))
        {
            sawDialog = true;
            const QWidget* dim = window.findChild<QWidget*>("newGameDim");
            dimmed = dim != nullptr && dim->isVisible() && dim->geometry() == window.rect();
            dialog->reject();
        }
    });

    requireChild<QPushButton>(window, "newGame")->click();
    pump(100);

    REQUIRE(sawDialog);
    REQUIRE(dimmed);
    REQUIRE(window.findChild<QWidget*>("newGameDim") == nullptr);
}

TEST_CASE("From the menu page the New Game dialog opens over the plaque", "[main-window]")
{
    MainWindow window;
    window.resize(1000, 700);
    window.show();
    pump(100);

    const MainMenuPage* page = window.findChild<MainMenuPage*>();
    REQUIRE(page != nullptr);
    const QPoint plaque = page->mapToGlobal(page->logoRect().center());

    bool sawDialog = false;
    QRect frame;
    QRect room;
    QTimer::singleShot(300, &window, [&sawDialog, &frame, &room]
    {
        if(QDialog* dialog = qobject_cast<QDialog*>(QApplication::activeModalWidget()))
        {
            sawDialog = true;
            frame = dialog->frameGeometry();
            room = dialog->screen()->availableGeometry();
            dialog->reject();
        }
    });

    requireChild<QPushButton>(window, "newGame")->click();
    pump(100);

    REQUIRE(sawDialog);

    // Centred on the plaque, then moved as far as it must to stay on the screen: the
    // least window is wider than the test's screen.
    QRect expected(QPoint(), frame.size());
    expected.moveCenter(plaque);
    expected.moveRight(std::min(expected.right(), room.right()));
    expected.moveBottom(std::min(expected.bottom(), room.bottom()));
    expected.moveLeft(std::max(expected.left(), room.left()));
    expected.moveTop(std::max(expected.top(), room.top()));

    INFO("frame " << frame.x() << "," << frame.y() << " " << frame.width() << "x" << frame.height()
                  << " room " << room.x() << "," << room.y() << " " << room.width() << "x"
                  << room.height());
    INFO("dialog at " << frame.center().x() << "," << frame.center().y() << ", plaque at "
                      << plaque.x() << "," << plaque.y());
    REQUIRE(std::abs(frame.center().x() - expected.center().x()) <= 1);
    REQUIRE(std::abs(frame.center().y() - expected.center().y()) <= 1);
}

// Below the least viewport the table and its panels no longer fit at a size that can be read. The
// view's minimum size is that floor, and the layouts carry it up to the window, so the window
// refuses the size rather than drawing the table smaller.
TEST_CASE("The window cannot shrink the table below the least viewport", "[main-window]")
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

    // The table page, shown without a game: a stacked page that is not showing is not laid out, and
    // starting a game for this would be three seconds spent on a question about geometry.
    pages->setCurrentWidget(page);

    window.resize(300, 200);
    pump(100);

    const QSize viewport = table->viewport()->size();

    INFO("table " << viewport.width() << "x" << viewport.height() << ", window " << window.width()
                  << "x" << window.height());
    REQUIRE(viewport.width() >= tablelayout::leastViewport.width());
    REQUIRE(viewport.height() >= tablelayout::leastViewport.height());
}

// The table is the page: the scoreboard, the trick panel and the corner buttons are items in its
// corners, drawn by the scene, and the window has no status bar, so it is the menu bar and the
// table, as the mock-up is.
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

    // The bar above it is the mock-up's, not Qt's: the window's menu widget, with no QMenuBar left
    // anywhere, since menuBar() would make one and installing it deletes ours.
    MenuBar* bar = window.findChild<MenuBar*>();
    REQUIRE(bar != nullptr);
    REQUIRE(window.menuWidget() == bar);
    REQUIRE(window.findChild<QMenuBar*>() == nullptr);

    // Its Pause is the pause menu's way in for the mouse.
    REQUIRE(window.findChild<QAction*>("pauseAction") != nullptr);
}

// New Game over a game still running: prepare() stops the game in full flight, and its gameStopped
// must not reach onGameStopped() and close the window, which is what prepare()'s purge is there to
// prevent.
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

    // Game two is dealt over game one. trigger() returns once the dialog is answered and
    // startGame() has run, before any frame of game two is delivered, so an empty log shows
    // startGame() cleared game one's lines.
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

TEST_CASE("The game timer starts with the deal and runs under the pause, the sheets and the New "
          "Game dialog",
          "[main-window]")
{
    // Declared first, so it outlives the window's timer that reads it.
    FakeClock clock;
    MainWindow window;
    window.resize(1000, 700);
    window.show();
    pump(200);

    GameTimer* timer = requireChild<GameTimer>(window);
    clock.installOn(*timer);

    // The menu page has no game to time.
    REQUIRE_FALSE(timer->isVisible());

    // A game you play, parked at your bid, so the table holds still while sheets come and go.
    answerModalFastSeatedGame(window, 300);
    requireChild<QPushButton>(window, "newGame")->click();

    REQUIRE(timer->isVisible());
    REQUIRE(timer->isRunning());
    REQUIRE(timer->text() == QStringLiteral("0:00"));

    // 900 ms into the second, which the clock keeps through the rest of the case: each tick after
    // the first is then a tenth of a second away, and the case does not wait out a second for
    // every sheet.
    REQUIRE(ticksTo(*timer, clock, 12min + 47s + 900ms, "12:47"));

    // Pause.
    requireChild<QAction>(window, "pauseAction")->trigger();
    PauseOverlay* pause = requireChild<PauseOverlay>(window);
    REQUIRE(pause->isVisible());
    REQUIRE(ticksTo(*timer, clock, 1min, "13:47"));
    requireChild<QPushButton>(*pause, "resume")->click();

    // Settings.
    requireChild<QAction>(window, "settingsAction")->trigger();
    SettingsSheet* settings = requireChild<SettingsSheet>(window);
    REQUIRE(settings->isVisible());
    REQUIRE(ticksTo(*timer, clock, 1min, "14:47"));
    requireChild<QPushButton>(*settings, "settingsDone")->click();

    // Rules.
    requireChild<QAction>(window, "rulesAction")->trigger();
    RulesSheet* rules = requireChild<RulesSheet>(window);
    REQUIRE(rules->isVisible());
    REQUIRE(ticksTo(*timer, clock, 1min, "15:47"));
    requireChild<QPushButton>(*rules, "rulesClose")->click();

    // The New Game dialog runs its own event loop, and the timer ticks in it. Cancelled, the game
    // and its time go on.
    bool ticked = false;
    QTimer::singleShot(300, &window, [&]
    {
        QDialog* dialog = qobject_cast<QDialog*>(QApplication::activeModalWidget());
        if(!dialog)
            return;

        ticked = ticksTo(*timer, clock, 1min, "16:47");
        dialog->reject();
    });

    requireChild<QAction>(window, "newGameAction")->trigger();

    REQUIRE(ticked);
    REQUIRE(timer->isRunning());
    REQUIRE(ticksTo(*timer, clock, 1min, "17:47"));
}

TEST_CASE("The game timer runs under a round's results", "[main-window]")
{
    FakeClock clock;
    MainWindow window;
    window.resize(1000, 700);
    window.show();
    pump(200);

    GameTimer* timer = requireChild<GameTimer>(window);
    clock.installOn(*timer);

    RoundSheet* sheet = requireChild<RoundSheet>(window);

    answerModalWaitingWatchedGame(window, 300);
    requireChild<QPushButton>(window, "newGame")->click();

    // The game is held at the sheet until Continue, so the clock is the only thing that moves.
    REQUIRE(pumpUntil(20000, [sheet] { return sheet->isVisible(); }));
    REQUIRE(timer->isRunning());
    REQUIRE(ticksTo(*timer, clock, 90s, "1:30"));
}

TEST_CASE("The game timer freezes at the total when the game ends, and the next game starts it "
          "again from zero",
          "[main-window]")
{
    FakeClock clock;
    MainWindow window;
    window.resize(1000, 700);
    window.show();
    pump(200);

    GameTimer* timer = requireChild<GameTimer>(window);
    clock.installOn(*timer);

    GameOverPanel* panel = requireChild<GameOverPanel>(window);

    answerModalShortWatchedGame(window, 300);
    requireChild<QPushButton>(window, "newGame")->click();

    // Moved before the event loop runs again, so the game's whole length is this one step.
    clock.now += 12min + 47s;

    REQUIRE(pumpUntil(30000, [panel] { return panel->isVisible(); }));

    REQUIRE(timer->isVisible());
    REQUIRE_FALSE(timer->isRunning());
    REQUIRE(timer->text() == QStringLiteral("12:47"));

    // Readable above the final results, not under them.
    const QRect timerArea(timer->mapTo(&window, QPoint()), timer->size());
    const QRect panelArea(panel->mapTo(&window, QPoint()), panel->size());
    REQUIRE_FALSE(timerArea.intersects(panelArea));

    // Frozen: time goes on and the figures do not, through a tick's worth of event loop.
    clock.now += 1h;
    pump(1500);

    REQUIRE(timer->isVisible());
    REQUIRE(timer->text() == QStringLiteral("12:47"));

    // The next game, dealt from the results, counts from zero and not on from the total.
    answerModalFastSeatedGame(window, 300);
    requireChild<QPushButton>(*panel, "playAgain")->click();

    REQUIRE(timer->isVisible());
    REQUIRE(timer->isRunning());
    REQUIRE(timer->text() == QStringLiteral("0:00"));
    REQUIRE(ticksTo(*timer, clock, 5s, "0:05"));
}

TEST_CASE("The game timer freezes when the game fails, and goes with the way back to the menu",
          "[main-window]")
{
    FakeClock clock;
    MainWindow window;
    window.resize(1000, 700);
    window.show();
    pump(200);

    GameTimer* timer = requireChild<GameTimer>(window);
    clock.installOn(*timer);

    answerModalFastSeatedGame(window, 300);
    requireChild<QPushButton>(window, "newGame")->click();
    REQUIRE(timer->isRunning());

    // Delivered by name, as the bridge delivers it, with time that no tick has read yet.
    clock.now += 5min + 3s;
    REQUIRE(QMetaObject::invokeMethod(&window, "showFailure", Qt::DirectConnection,
                                      Q_ARG(QString, QStringLiteral("the game broke"))));

    REQUIRE(timer->isVisible());
    REQUIRE_FALSE(timer->isRunning());
    REQUIRE(timer->text() == QStringLiteral("5:03"));

    clock.now += 1h;
    pump(1500);
    REQUIRE(timer->text() == QStringLiteral("5:03"));

    // Main menu from the panel: the timer is gone, with the game.
    requireChild<QPushButton>(*requireChild<GameOverPanel>(window), "gameOverMainMenu")->click();
    pump(200);

    REQUIRE_FALSE(timer->isVisible());
    REQUIRE_FALSE(timer->isRunning());
    REQUIRE(timer->text().isEmpty());
}

TEST_CASE("The game timer is gone with a game abandoned to the menu", "[main-window]")
{
    FakeClock clock;
    MainWindow window;
    window.resize(1000, 700);
    window.show();
    pump(200);

    GameTimer* timer = requireChild<GameTimer>(window);
    clock.installOn(*timer);

    answerModalFastSeatedGame(window, 300);
    requireChild<QPushButton>(window, "newGame")->click();
    REQUIRE(timer->isVisible());

    clock.now += 2min;

    requireChild<QAction>(window, "pauseAction")->trigger();
    requireChild<QPushButton>(*requireChild<PauseOverlay>(window), "mainMenu")->click();
    pump(200);

    REQUIRE_FALSE(timer->isVisible());
    REQUIRE_FALSE(timer->isRunning());
    REQUIRE(timer->text().isEmpty());
}
