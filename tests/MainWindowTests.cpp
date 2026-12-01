#include <catch2/catch_test_macros.hpp>

#include "MainWindow.h"
#include "RomanianTranslation.h"
#include "WindowDriving.h"
#include "table/BidStripItem.h"
#include "table/HandItem.h"
#include "table/TableButtonItem.h"
#include "table/TableScene.h"
#include "table/TableSpace.h"
#include "table/TableView.h"
#include "ui/GameOverPanel.h"
#include "ui/HistorySheet.h"
#include "ui/LastTrickSheet.h"
#include "ui/DropdownMenu.h"
#include "ui/MenuBar.h"
#include "ui/NewGameDialog.h"
#include "ui/PauseOverlay.h"
#include "ui/RoundSheet.h"
#include "ui/RulesSheet.h"
#include "ui/SettingsSheet.h"

#include <QAction>
#include <QApplication>
#include <QCheckBox>
#include <QDialog>
#include <QDockWidget>
#include <QGraphicsSceneMouseEvent>
#include <QLabel>
#include <QMouseEvent>
#include <QMenuBar>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QRadioButton>
#include <QScrollArea>
#include <QScrollBar>
#include <QSlider>
#include <QSpinBox>
#include <QStackedWidget>
#include <QStatusBar>
#include <QString>
#include <QTimer>

#include <string>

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
// The event-loop helpers and the bid click live in WindowDriving.h, shared with
// tests/ScreenshotTool.cpp.
using driving::clickBid;
using driving::pump;
using driving::pumpUntil;

// Answers the setup dialog FROM INSIDE ITS NESTED EVENT LOOP. QDialog::exec()
// does not return until something answers it, so a test that clicked New Game
// and then looked would never reach the looking - the only way in is a timer
// that fires within that loop.
//
// THE PAUSE MENU NEEDS NONE OF THIS, which is what changed when it stopped
// being a modal dialog: it is a child widget, so its buttons are clicked
// directly and the assertion after the click just runs.
//
// Flips the dialog to "I'm watching" on the way past.
//
// A SPECTATOR GAME, AND THAT IS NOT INCIDENTAL: a seated game CANNOT show the
// pause working. At round 1 the game thread is parked in makeBet() waiting for a
// bid, so nothing advances whether it is paused or not - measured, and it cost
// this file its first run. The pause holds pace(), and only a game with bots to
// pace is ever inside one.
void answerModalWatching(int afterMs)
{
    QTimer::singleShot(afterMs, []
    {
        QDialog* dialog = qobject_cast<QDialog*>(QApplication::activeModalWidget());
        if(!dialog)
            return;

        if(QRadioButton* watch = dialog->findChild<QRadioButton*>("watching"))
            watch->setChecked(true);

        dialog->done(QDialog::Accepted);
    });
}

// THE SHORTEST GAME THIS CLIENT CAN BE ASKED FOR, and the only reason to want
// one: a test about the END of a game has to get there. Watched, so the pause
// and the ending both work without a seat to answer prompts from; two bots,
// which is the smallest table and an 18-round schedule; and the slider at
// FastestSpeed, where pacingFor() scales every beat by zero.
//
// Every control is reached by NAME, which is D1's own finding - a positional
// findChildren<QLineEdit*>() typed a bot name into the seed box and asserted
// nothing, because every QSpinBox owns an editable QLineEdit of its own.
void answerModalShortWatchedGame(int afterMs)
{
    QTimer::singleShot(afterMs, []
    {
        QDialog* dialog = qobject_cast<QDialog*>(QApplication::activeModalWidget());
        if(!dialog)
            return;

        if(QRadioButton* watch = dialog->findChild<QRadioButton*>("watching"))
            watch->setChecked(true);

        // AFTER the radio, which is what moves the spinner's range: a watched
        // game seats two bots at minimum, and setting the value first would set
        // it against the playing bounds.
        if(QSpinBox* opponents = dialog->findChild<QSpinBox*>("opponents"))
            opponents->setValue(2);

        if(QSlider* speed = dialog->findChild<QSlider*>("speed"))
            speed->setValue(newgame::FastestSpeed);

        dialog->done(QDialog::Accepted);
    });
}

// A PLAYED game, dealt as fast as the client can be asked to deal one. The
// dialog's defaults are already a seated game, so this leaves the radio alone
// and moves only the slider - where pacingFor() scales every beat by zero.
//
// THE SPEED IS NOT A CONVENIENCE HERE. With a human seated GameBridge::delayOf() picks 700ms
// rather than the spectator's 250 (section 4.1's split), so three bots bidding
// is some two seconds of a test waiting for nothing before the human is asked
// for a card.
void answerModalFastSeatedGame(int afterMs)
{
    QTimer::singleShot(afterMs, []
    {
        QDialog* dialog = qobject_cast<QDialog*>(QApplication::activeModalWidget());
        if(!dialog)
            return;

        if(QSlider* speed = dialog->findChild<QSlider*>("speed"))
            speed->setValue(newgame::FastestSpeed);

        dialog->done(QDialog::Accepted);
    });
}

// A game that stops at every round sheet, dealt as fast as it can be. Section
// 16.1's dismissal setting, which is off by default - so this is the only
// helper that turns it on.
//
// WATCHED, AND THAT IS NOT A SHORTCUT AROUND THE SEAT. A seated game reaches no
// round sheet without somebody answering both prompts - round 1 is one card, so
// the human bids AND plays before anything is scored - and a case about the
// HOLD would then be half a case about answering prompts. The setting is not
// seated-only; a player watching bots may want to read each round just as much.
void answerModalWaitingWatchedGame(int afterMs)
{
    QTimer::singleShot(afterMs, []
    {
        QDialog* dialog = qobject_cast<QDialog*>(QApplication::activeModalWidget());
        if(!dialog)
            return;

        if(QRadioButton* watch = dialog->findChild<QRadioButton*>("watching"))
            watch->setChecked(true);

        if(QSpinBox* opponents = dialog->findChild<QSpinBox*>("opponents"))
            opponents->setValue(2);

        if(QSlider* speed = dialog->findChild<QSlider*>("speed"))
            speed->setValue(newgame::FastestSpeed);

        if(QCheckBox* wait = dialog->findChild<QCheckBox*>("waitEachRound"))
            wait->setChecked(true);

        dialog->done(QDialog::Accepted);
    });
}

// A PLAYED GAME WITH NOTHING YET PLAYED IN IT, whatever the last game was: seated,
// as fast as it goes, and not waiting after a round - so it parks at your first
// bid, round 1's, with no trick won and no round scored. A new game's round 1 is
// the same number as the last game's, which is what makes it the test of what the
// window clears.
void answerModalFreshSeatedGame(int afterMs)
{
    QTimer::singleShot(afterMs, []
    {
        QDialog* dialog = qobject_cast<QDialog*>(QApplication::activeModalWidget());
        if(!dialog)
            return;

        if(QRadioButton* play = dialog->findChild<QRadioButton*>("playing"))
            play->setChecked(true);

        if(QSlider* speed = dialog->findChild<QSlider*>("speed"))
            speed->setValue(newgame::FastestSpeed);

        if(QCheckBox* wait = dialog->findChild<QCheckBox*>("waitEachRound"))
            wait->setChecked(false);

        dialog->done(QDialog::Accepted);
    });
}

// A CLICK ON ONE OF THE TABLE'S CORNER BUTTONS, through its scene as a player's
// goes: the button has to be shown, enabled and on top there to take it.
void clickCorner(TableButtonItem* button)
{
    QGraphicsScene* scene = button->scene();
    REQUIRE(scene != nullptr);
    REQUIRE(button->isVisible());

    const QPointF middle = button->mapRectToScene(QRectF(QPointF(), button->size())).center();

    QGraphicsSceneMouseEvent down(QEvent::GraphicsSceneMousePress);
    down.setScenePos(middle);
    down.setButton(Qt::LeftButton);
    down.setButtons(Qt::LeftButton);
    QCoreApplication::sendEvent(scene, &down);

    QGraphicsSceneMouseEvent up(QEvent::GraphicsSceneMouseRelease);
    up.setScenePos(middle);
    up.setButton(Qt::LeftButton);
    QCoreApplication::sendEvent(scene, &up);
}

// WHAT Qt DOES IN A LIVE WINDOW when the widget with the keyboard is hidden: it
// hands the keyboard on through the window's own Tab handling, which under a sheet
// lands on the first control of the sheet beneath. The offscreen platform's windows
// are never active, so Qt does nothing there and the window's own restoreFocus()
// looked right in every test - this does what Qt does, at the same moment (found in
// the running app, phase 11).
class KeyboardMovedOnHide : public QObject
{
public:
    explicit KeyboardMovedOnHide(QWidget* to) : to(to) {}

protected:
    bool eventFilter(QObject*, QEvent* event) override
    {
        if(event->type() == QEvent::Hide)
            to->setFocus(Qt::TabFocusReason);

        return false;
    }

private:
    QWidget* to;
};

// The rows under the history's headings, its Total row included.
int historyRows(const HistorySheet* sheet)
{
    SheetTable* rows = sheet->findChild<SheetTable*>("historyRows");
    REQUIRE(rows != nullptr);
    return rows->rowCount();
}

// How many times the scene has been told the cursor left it.
class SceneLeaves : public QObject
{
public:
    int count = 0;

protected:
    bool eventFilter(QObject*, QEvent* event) override
    {
        if(event->type() == QEvent::GraphicsSceneLeave)
            count++;

        return false;
    }
};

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

TEST_CASE("Esc on the menu page does nothing", "[main-window]")
{
    // The pause is bound on the window, so it arrives whichever page is showing
    // - and the menu page is exactly where there is nothing to pause. Without
    // the guard this opens a modal dialog over a window with no game behind it,
    // whose Resume resumes nothing and whose Main menu stops a controller that
    // was never prepared.
    //
    // A HANG IF IT IS WRONG, not a failure: the dialog would exec() and nothing
    // in this test would answer it. That is the honest shape here, and the
    // reason nothing is armed to rescue it - an answerModal() standing by would
    // make the case pass either way.
    MainWindow window;
    window.show();
    pump(100);

    QKeyEvent escape(QEvent::KeyPress, Qt::Key_Escape, Qt::NoModifier);
    QCoreApplication::sendEvent(&window, &escape);

    pump(100);
    SUCCEED("Esc with no game did not open a dialog");
}

TEST_CASE("A game paused from Pause stops, and resumes", "[main-window]")
{
    MainWindow window;
    window.resize(1000, 700);
    window.show();
    pump(200);

    QPlainTextEdit* log = window.findChild<QPlainTextEdit*>();
    QPushButton* newGame = window.findChild<QPushButton*>("newGame");
    REQUIRE(log != nullptr);
    REQUIRE(newGame != nullptr);

    answerModalWatching(300);
    newGame->click();
    pump(3000);

    REQUIRE(log->blockCount() > 1);

    QAction* pauseItem = window.findChild<QAction*>("pauseAction");
    REQUIRE(pauseItem != nullptr);
    REQUIRE(pauseItem->isEnabled());

    // MEASURED ACROSS THE MIDDLE OF THE PAUSE, not from the click. The pause
    // lands at the next pace(), so a frame or two still arrives after the button
    // - what it claims is that the game is stopped THEREAFTER. The gap sampled
    // is 1.8s of a 250ms spectator beat, which is seven frames that must not
    // appear.
    pauseItem->trigger();

    PauseOverlay* overlay = window.findChild<PauseOverlay*>();
    REQUIRE(overlay != nullptr);
    REQUIRE(overlay->isVisible());

    pump(600);
    const int settled = log->blockCount();

    pump(1800);
    const int held = log->blockCount();

    INFO("settled " << settled << ", held " << held);
    REQUIRE(settled > 0);
    REQUIRE(held == settled);

    QPushButton* resume = window.findChild<QPushButton*>("resume");
    REQUIRE(resume != nullptr);
    resume->click();

    REQUIRE_FALSE(overlay->isVisible());
    const int afterResume = log->blockCount();

    // And it is a pause rather than a stop: the game goes on afterwards.
    pump(2000);
    REQUIRE(log->blockCount() > afterResume);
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

    answerModalWatching(300);
    window.findChild<QPushButton*>("newGame")->click();
    pump(2000);

    window.findChild<QAction*>("pauseAction")->trigger();
    pump(200);

    REQUIRE(window.findChild<PauseOverlay*>()->isVisible());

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

    answerModalFastSeatedGame(300);
    window.findChild<QPushButton*>("newGame")->click();

    TableScene* scene = window.findChild<TableScene*>();
    REQUIRE(scene != nullptr);

    BidStripItem* bidStrip = scene->bidStripItem();
    REQUIRE(bidStrip != nullptr);
    REQUIRE(pumpUntil(10000, [bidStrip]{ return bidStrip->isVisible(); }));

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

    REQUIRE(pumpUntil(10000, [scene]{ return scene->handItem()->isPlayable(0); }));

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

    answerModalWatching(300);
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
    REQUIRE_FALSE(window.findChild<PauseOverlay*>()->isVisible());
    REQUIRE_FALSE(pauseItem->isEnabled());
}

TEST_CASE("The window can be closed after abandoning to the menu", "[main-window]")
{
    // The abandon leaves its stop reason set when the menu shows, and the close
    // overwrites it with no game running: it has to complete, not hang or refuse.
    MainWindow window;
    window.resize(1000, 700);
    window.show();
    pump(200);

    QStackedWidget* pages = window.findChild<QStackedWidget*>();
    QPushButton* newGame = window.findChild<QPushButton*>("newGame");
    REQUIRE(pages != nullptr);
    REQUIRE(newGame != nullptr);

    answerModalWatching(300);
    newGame->click();
    pump(2000);
    REQUIRE(pages->currentIndex() == 1);

    window.findChild<QAction*>("pauseAction")->trigger();
    pump(100);
    window.findChild<PauseOverlay*>()->findChild<QPushButton*>("mainMenu")->click();
    pump(500);

    REQUIRE(pages->currentIndex() == 0);
    REQUIRE(window.isVisible());

    REQUIRE(window.close());
    REQUIRE_FALSE(window.isVisible());
}

TEST_CASE("A game dealt after abandoning stops when the window closes", "[main-window]")
{
    // A game dealt after an abandon ends on the close as a first game does: the close
    // returns and the stop is delivered. The reason onGameStopped() reads cannot be
    // seen from here, as its close() on a window already hidden changes nothing.
    MainWindow window;
    window.resize(1000, 700);
    window.show();
    pump(200);

    QStackedWidget* pages = window.findChild<QStackedWidget*>();
    QPlainTextEdit* log = window.findChild<QPlainTextEdit*>();
    QPushButton* newGame = window.findChild<QPushButton*>("newGame");
    REQUIRE(pages != nullptr);
    REQUIRE(log != nullptr);
    REQUIRE(newGame != nullptr);

    answerModalWatching(300);
    newGame->click();
    pump(2000);
    REQUIRE(pages->currentIndex() == 1);

    window.findChild<QAction*>("pauseAction")->trigger();
    pump(100);
    window.findChild<PauseOverlay*>()->findChild<QPushButton*>("mainMenu")->click();
    pump(500);
    REQUIRE(pages->currentIndex() == 0);

    answerModalWatching(300);
    newGame->click();
    pump(800);
    REQUIRE(pages->currentIndex() == 1);

    // Played, not just dealt: its log grows.
    const int before = log->blockCount();
    REQUIRE(pumpUntil(5000, [&]{ return log->blockCount() > before; }));

    // The deal cleared the log, so the line below can only come from the close.
    REQUIRE_FALSE(log->toPlainText().contains(QStringLiteral("-- stopped --")));

    REQUIRE(window.close());
    REQUIRE_FALSE(window.isVisible());

    pump(200);
    REQUIRE(log->toPlainText().contains(QStringLiteral("-- stopped --")));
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

    answerModalWatching(300);
    newGame->click();
    pump(2000);

    const int gameOne = log->blockCount();
    REQUIRE(gameOne > 1);

    window.findChild<QAction*>("pauseAction")->trigger();
    pump(100);
    window.findChild<QPushButton*>("mainMenu")->click();
    pump(500);

    // ---- game two ----
    answerModalWatching(300);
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

    answerModalWatching(300);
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

    answerModalWatching(300);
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
    window.findChild<PauseOverlay*>()->findChild<QPushButton*>("mainMenu")->click();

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

TEST_CASE("Resuming gives the keyboard back to the table and its digits bid", "[main-window]")
{
    // THE PAUSE TAKES FOCUS AND NOTHING GIVES IT BACK. focusDefault() puts the
    // keyboard on the Resume button so that Enter resumes; hiding that button
    // does not return it, so a pause taken while the strip was up left its digit
    // keys dead afterwards - with the buttons still working, which is exactly
    // the shape that looks finished.
    //
    // THE TABLE SINCE THE REDESIGN'S PHASE 10, which put the strip on the felt:
    // its digits are read on the window, as the fan's are, and reach it from the
    // table. Left on the button Qt hands it to next - the menu bar's New Game -
    // Space would open the setup dialog over the game.
    //
    // A SEATED GAME, and the only case in this file that needs one: the strip is
    // shown while the engine is parked in the provider waiting for a bid, which
    // is a state a watched game never has. The pause CANNOT be measured here -
    // the thread is in the provider, not in pace() - and that is fine, because
    // what is being measured is the focus.
    MainWindow window;
    window.resize(1000, 700);
    window.show();
    window.activateWindow();
    pump(200);

    QPushButton* newGame = window.findChild<QPushButton*>("newGame");
    REQUIRE(newGame != nullptr);

    // The dialog's defaults are a played game, so this accepts them unchanged.
    QTimer::singleShot(300, []
    {
        if(QDialog* dialog = qobject_cast<QDialog*>(QApplication::activeModalWidget()))
            dialog->done(QDialog::Accepted);
    });

    newGame->click();

    TableScene* scene = window.findChild<TableScene*>();
    TableView* table = window.findChild<TableView*>();
    REQUIRE(scene != nullptr);
    REQUIRE(table != nullptr);

    BidStripItem* bidStrip = scene->bidStripItem();

    // Round 1 is one card and the human bids first at seat 0, so the strip is up
    // as soon as the deal is.
    REQUIRE(pumpUntil(10000, [bidStrip]{ return bidStrip->isVisible(); }));

    // focusWidget(), NOT hasFocus(). hasFocus() is false for every widget in an
    // inactive window, and the offscreen platform never activates one - so the
    // stronger-looking assertion is the one that cannot be made here. This is
    // the question that is actually being asked anyway: which widget the window
    // would deliver a key press to.
    REQUIRE(window.focusWidget() == table);

    QAction* pauseItem = window.findChild<QAction*>("pauseAction");
    REQUIRE(pauseItem != nullptr);

    pauseItem->trigger();
    pump(100);
    REQUIRE(window.focusWidget() != table);

    window.findChild<PauseOverlay*>()->findChild<QPushButton*>("resume")->click();
    pump(100);

    // The strip is still the thing being waited on, so the keyboard is back where
    // its digits reach it.
    REQUIRE(bidStrip->isVisible());
    REQUIRE(window.focusWidget() == table);

    // And they do: a 0 pressed there, which the opener may always bid, bids it.
    // Sent to the widget with the keyboard, which passes it up to the window.
    QKeyEvent zero(QEvent::KeyPress, Qt::Key_0, Qt::NoModifier);
    QCoreApplication::sendEvent(window.focusWidget(), &zero);

    REQUIRE_FALSE(bidStrip->isVisible());
}

TEST_CASE("Tab stays inside the sheet on top", "[main-window]")
{
    // PR #35's review, finding #4. Tab walked out of a sheet through the menu
    // bar and on to the bid strip's buttons under the dim, and Space then bid
    // while the sheet was holding the game - with a bot's bid following at once,
    // because nothing paces after your own move. Measured in the app: two bids
    // made under Rules.
    MainWindow window;
    window.resize(1000, 700);
    window.show();
    window.activateWindow();
    pump(200);

    // The dialog's defaults are a played game, so this accepts them unchanged.
    QTimer::singleShot(300, []
    {
        if(QDialog* dialog = qobject_cast<QDialog*>(QApplication::activeModalWidget()))
            dialog->done(QDialog::Accepted);
    });

    window.findChild<QPushButton*>("newGame")->click();

    TableScene* scene = window.findChild<TableScene*>();
    QPlainTextEdit* log = window.findChild<QPlainTextEdit*>();
    REQUIRE(scene != nullptr);
    REQUIRE(log != nullptr);

    BidStripItem* bidStrip = scene->bidStripItem();
    REQUIRE(pumpUntil(10000, [bidStrip]{ return bidStrip->isVisible(); }));

    const int lines = log->blockCount();

    // Twelve steps each way, from wherever the keyboard is. focusWidget() rather
    // than hasFocus(), for the reason the resume case above gives.
    const auto tabAround = [&window](QWidget* sheet)
    {
        for(int step = 0 ; step < 24 ; step++)
        {
            const bool forward = step < 12;
            QKeyEvent tab(QEvent::KeyPress, forward ? Qt::Key_Tab : Qt::Key_Backtab,
                          forward ? Qt::NoModifier : Qt::ShiftModifier);

            QWidget* from = window.focusWidget();
            REQUIRE(from != nullptr);
            QCoreApplication::sendEvent(from, &tab);

            INFO("step " << step << ", on " << window.focusWidget()->objectName().toStdString());
            REQUIRE(sheet->isAncestorOf(window.focusWidget()));
        }
    };

    QKeyEvent escape(QEvent::KeyPress, Qt::Key_Escape, Qt::NoModifier);

    window.findChild<QAction*>("rulesAction")->trigger();
    RulesSheet* rules = window.findChild<RulesSheet*>();
    REQUIRE(rules->isVisible());
    tabAround(rules);
    QCoreApplication::sendEvent(&window, &escape);
    REQUIRE_FALSE(rules->isVisible());

    window.findChild<QAction*>("settingsAction")->trigger();
    SettingsSheet* settings = window.findChild<SettingsSheet*>();
    REQUIRE(settings->isVisible());
    tabAround(settings);
    QCoreApplication::sendEvent(&window, &escape);
    REQUIRE_FALSE(settings->isVisible());

    window.findChild<QAction*>("pauseAction")->trigger();
    PauseOverlay* pause = window.findChild<PauseOverlay*>();
    REQUIRE(pause->isVisible());
    tabAround(pause);
    pause->findChild<QPushButton*>("resume")->click();
    pump(100);

    // Nothing was bid underneath, and the table, where the strip's digits are
    // read from, has the keyboard back.
    REQUIRE(bidStrip->isVisible());
    REQUIRE(log->blockCount() == lines);
    REQUIRE(window.focusWidget() == window.findChild<TableView*>());
}

TEST_CASE("Closing a sheet gives the keyboard to the page and not the menu bar", "[main-window]")
{
    // PR #35's review, finding #3. With no bid strip to go back to,
    // restoreFocus() gave the keyboard to nothing, so hiding the sheet's button
    // let Qt hand it to the next widget in the window's Tab order: the menu
    // bar's New Game, made last. In the app it showed as hovered with the mouse
    // far away, and Space opened the setup dialog over the game.
    MainWindow window;
    window.resize(1000, 700);
    window.show();
    window.activateWindow();
    pump(200);

    TableView* table = window.findChild<TableView*>();
    QPushButton* newGame = window.findChild<QPushButton*>("newGame");
    RulesSheet* rules = window.findChild<RulesSheet*>();
    SettingsSheet* settings = window.findChild<SettingsSheet*>();
    PauseOverlay* pause = window.findChild<PauseOverlay*>();
    REQUIRE(table != nullptr);
    REQUIRE(newGame != nullptr);

    // focusWidget(), for the reason "Resuming gives the keyboard back to the bid
    // strip" gives.
    const auto keyboardOn = [&window](QWidget* expected)
    {
        pump(50);

        QWidget* focus = window.focusWidget();
        INFO("on " << (focus ? focus->objectName().toStdString() : std::string("nothing")));
        REQUIRE(qobject_cast<MenuBarButton*>(focus) == nullptr);
        REQUIRE(focus == expected);
    };

    // On the menu page: back to its New Game.
    window.findChild<QAction*>("rulesAction")->trigger();
    rules->findChild<QPushButton*>("rulesClose")->click();
    keyboardOn(newGame);

    answerModalWatching(300);
    newGame->click();
    pump(2000);

    // On a watched game: to the table, whichever way the sheet went.
    window.findChild<QAction*>("rulesAction")->trigger();
    rules->findChild<QPushButton*>("rulesClose")->click();
    keyboardOn(table);

    window.findChild<QAction*>("settingsAction")->trigger();
    settings->findChild<QPushButton*>("settingsDone")->click();
    keyboardOn(table);

    window.findChild<QAction*>("pauseAction")->trigger();
    pause->findChild<QPushButton*>("resume")->click();
    keyboardOn(table);

    // And Space there opens nothing. Armed to close a dialog that does open,
    // so a failure is an assertion rather than a test stuck in exec().
    bool dialogOpened = false;
    QTimer::singleShot(300, [&dialogOpened]
    {
        if(QDialog* dialog = qobject_cast<QDialog*>(QApplication::activeModalWidget()))
        {
            dialogOpened = true;
            dialog->reject();
        }
    });

    QKeyEvent press(QEvent::KeyPress, Qt::Key_Space, Qt::NoModifier);
    QKeyEvent release(QEvent::KeyRelease, Qt::Key_Space, Qt::NoModifier);
    QCoreApplication::sendEvent(window.focusWidget(), &press);
    QCoreApplication::sendEvent(window.focusWidget(), &release);
    pump(500);

    REQUIRE_FALSE(dialogOpened);
}

TEST_CASE("Abandoning while you bid leaves nothing of the bid on the menu page", "[main-window]")
{
    // PR #36's review, findings #1 and #2. The strip is an item in the scene since
    // phase 10, so hiding the table's page no longer hides it - and the one clear
    // on this path, onGameStopped()'s, never ran: abandonToMenu() purges the queued
    // gameStopped with the rest of the abandoned game's signals. The menu page then
    // took bid digits for a game that was gone, and closing Rules there sent the
    // keyboard to the hidden table instead of to New Game.
    MainWindow window;
    window.resize(1000, 700);
    window.show();
    window.activateWindow();
    pump(200);

    QStackedWidget* pages = window.findChild<QStackedWidget*>();
    QPushButton* newGame = window.findChild<QPushButton*>("newGame");
    RulesSheet* rules = window.findChild<RulesSheet*>();
    REQUIRE(pages != nullptr);
    REQUIRE(newGame != nullptr);
    REQUIRE(rules != nullptr);

    // The dialog's defaults are a played game, so this accepts them unchanged.
    QTimer::singleShot(300, []
    {
        if(QDialog* dialog = qobject_cast<QDialog*>(QApplication::activeModalWidget()))
            dialog->done(QDialog::Accepted);
    });

    newGame->click();

    TableScene* scene = window.findChild<TableScene*>();
    REQUIRE(scene != nullptr);

    BidStripItem* bidStrip = scene->bidStripItem();
    REQUIRE(pumpUntil(10000, [bidStrip]{ return bidStrip->isVisible(); }));

    window.findChild<QAction*>("pauseAction")->trigger();
    pump(100);
    window.findChild<QPushButton*>("mainMenu")->click();
    pump(500);

    REQUIRE(pages->currentIndex() == 0);
    REQUIRE_FALSE(bidStrip->isVisible());
    REQUIRE_FALSE(scene->handItem()->isPlayable(0));

    // A digit on the menu page is nobody's bid.
    QKeyEvent zero(QEvent::KeyPress, Qt::Key_0, Qt::NoModifier);
    QCoreApplication::sendEvent(window.focusWidget(), &zero);
    pump(50);

    REQUIRE(pages->currentIndex() == 0);
    REQUIRE_FALSE(bidStrip->isVisible());

    // And a sheet closed there gives the keyboard to New Game, not the menu bar.
    window.findChild<QAction*>("rulesAction")->trigger();
    rules->findChild<QPushButton*>("rulesClose")->click();
    pump(50);

    QWidget* focus = window.focusWidget();
    INFO("on " << (focus ? focus->objectName().toStdString() : std::string("nothing")));
    REQUIRE(qobject_cast<MenuBarButton*>(focus) == nullptr);
    REQUIRE(focus == newGame);
}

TEST_CASE("A held digit bids or plays once and its repeats do nothing", "[main-window]")
{
    // PR #36's review, finding #4. The bid digits and the card digits are read in
    // the same handler, so a 2 held to bid could repeat into the fan once the card
    // prompt arrived - with fast bots, inside the keyboard's repeat delay - and play
    // a card nobody chose. Neither can be taken back.
    MainWindow window;
    window.resize(1000, 700);
    window.show();
    window.activateWindow();
    pump(200);

    QPushButton* newGame = window.findChild<QPushButton*>("newGame");
    REQUIRE(newGame != nullptr);

    answerModalFastSeatedGame(300);
    newGame->click();

    TableScene* scene = window.findChild<TableScene*>();
    REQUIRE(scene != nullptr);

    BidStripItem* bidStrip = scene->bidStripItem();
    HandItem* hand = scene->handItem();

    // Round 1 is one card, and the human bids first and leads.
    REQUIRE(pumpUntil(10000, [bidStrip]{ return bidStrip->isVisible(); }));

    const auto press = [&window](int key, bool repeated)
    {
        QKeyEvent event(QEvent::KeyPress, key, Qt::NoModifier, QString(), repeated);
        QCoreApplication::sendEvent(window.focusWidget(), &event);
    };

    press(Qt::Key_0, true);
    REQUIRE(bidStrip->isVisible());

    press(Qt::Key_0, false);
    REQUIRE_FALSE(bidStrip->isVisible());

    REQUIRE(pumpUntil(10000, [hand]{ return hand->isPlayable(0); }));

    press(Qt::Key_1, true);
    REQUIRE(hand->isPlayable(0));

    press(Qt::Key_1, false);
    REQUIRE_FALSE(hand->isPlayable(0));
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

    answerModalWatching(300);
    newGame->click();
    pump(2000);

    // The player opens it, the way the View menu does.
    logAction->trigger();
    REQUIRE(logDock->isVisible());

    QAction* pauseItem = window.findChild<QAction*>("pauseAction");
    REQUIRE(pauseItem != nullptr);
    pauseItem->trigger();
    pump(100);
    window.findChild<PauseOverlay*>()->findChild<QPushButton*>("mainMenu")->click();
    pump(500);

    // Still open, and still checked - the two are one fact, which is why the
    // action is Qt's own.
    REQUIRE(logAction->isChecked());
    REQUIRE(logDock->isVisible());
}

TEST_CASE("A sheet still covers the page when the log comes and goes", "[main-window]")
{
    // PR #35's review, finding #2. View stays usable over a sheet, and showing
    // or hiding the log changes the page's height. A sheet sized only on the
    // window's resizes was left at the old size: with the log hidden it stopped
    // short of the bottom, and the hand under it took a click while the sheet
    // was holding the game.
    MainWindow window;
    window.resize(1000, 700);
    window.show();
    pump(200);

    QStackedWidget* pages = window.findChild<QStackedWidget*>();
    RulesSheet* rules = window.findChild<RulesSheet*>();
    QDockWidget* logDock = window.findChild<QDockWidget*>("logDock");
    REQUIRE(pages != nullptr);
    REQUIRE(rules != nullptr);
    REQUIRE(logDock != nullptr);

    answerModalWatching(300);
    window.findChild<QPushButton*>("newGame")->click();
    pump(2000);

    window.findChild<QAction*>("rulesAction")->trigger();
    REQUIRE(rules->isVisible());
    REQUIRE(rules->geometry() == pages->rect());

    QAction* logAction = logDock->toggleViewAction();
    const QRect before = pages->rect();

    // The log shown: the page gets shorter.
    logAction->trigger();
    pump(200);
    REQUIRE(logDock->isVisible());
    REQUIRE(pages->height() < before.height());
    REQUIRE(rules->geometry() == pages->rect());

    // And hidden again: taller.
    logAction->trigger();
    pump(200);
    REQUIRE_FALSE(logDock->isVisible());
    REQUIRE(pages->rect() == before);
    REQUIRE(rules->geometry() == pages->rect());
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

    answerModalShortWatchedGame(300);
    newGame->click();

    // 18 rounds of two bots with every beat scaled to zero. The deadline is
    // generous against a loaded machine and is not the measurement - a game that
    // has not ended in thirty seconds has stopped, which is a failure and not a
    // slow pass.
    REQUIRE(pumpUntil(30000, [panel]{ return panel->isVisible(); }));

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
    window.findChild<PauseOverlay*>()->hide();
    QAction* pauseItem = window.findChild<QAction*>("pauseAction");
    REQUIRE(pauseItem != nullptr);
    REQUIRE_FALSE(pauseItem->isEnabled());
    pauseItem->trigger();
    pump(100);
    REQUIRE_FALSE(window.findChild<PauseOverlay*>()->isVisible());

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

TEST_CASE("New Game over a finished game takes the standings down while it is open", "[main-window]")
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

    answerModalShortWatchedGame(300);
    window.findChild<QPushButton*>("newGame")->click();
    REQUIRE(pumpUntil(30000, [panel]{ return panel->isVisible(); }));

    // Looked at while the dialog is up, then cancelled.
    bool sawDialog = false;
    bool panelUnderDialog = true;
    QTimer::singleShot(300, [&sawDialog, &panelUnderDialog, panel]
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

TEST_CASE("A waited round sheet holds the game until Continue", "[main-window]")
{
    // SECTION 16.1's SHEET, and the hold that makes its Continue button mean
    // something. Measured the way D1's pause case is - the log stops appending
    // and starts again - because that is the only thing on screen that says
    // whether the game thread is moving.
    MainWindow window;
    window.resize(1000, 700);
    window.show();
    pump(200);

    QPlainTextEdit* log = window.findChild<QPlainTextEdit*>();
    RoundSheet* sheet = window.findChild<RoundSheet*>();
    REQUIRE(log != nullptr);
    REQUIRE(sheet != nullptr);

    answerModalWaitingWatchedGame(300);
    window.findChild<QPushButton*>("newGame")->click();

    REQUIRE(pumpUntil(20000, [sheet]{ return sheet->isVisible(); }));

    // HELD. At FastestSpeed every beat is zero, so a game that was not held
    // would run to its end inside this window rather than sitting still.
    const int atSheet = log->blockCount();
    pump(1500);

    INFO("log at sheet " << atSheet << ", after waiting " << log->blockCount());
    REQUIRE(log->blockCount() == atSheet);
    REQUIRE(sheet->isVisible());

    // The sheet has the way on, so Pause is greyed while it holds.
    QAction* pauseItem = window.findChild<QAction*>("pauseAction");
    REQUIRE(pauseItem != nullptr);
    REQUIRE_FALSE(pauseItem->isEnabled());

    QPushButton* continueButton = window.findChild<QPushButton*>("continueRound");
    REQUIRE(continueButton != nullptr);
    continueButton->click();

    REQUIRE_FALSE(sheet->isVisible());
    REQUIRE(pauseItem->isEnabled());
    REQUIRE(pumpUntil(10000, [&]{ return log->blockCount() > atSheet; }));
}

TEST_CASE("An unwaited game runs to the end with nobody watching", "[main-window]")
{
    // THE DEFAULT, and the half that matters most: the sheet must not hold a
    // game whose player did not ask it to. A watched game with the box unticked
    // has to reach its own ending untouched, or every spectated game becomes a
    // sequence of clicks.
    MainWindow window;
    window.resize(1000, 700);
    window.show();
    pump(200);

    GameOverPanel* panel = window.findChild<GameOverPanel*>();
    REQUIRE(panel != nullptr);

    answerModalShortWatchedGame(300);
    window.findChild<QPushButton*>("newGame")->click();

    // The whole 18-round schedule, unattended.
    REQUIRE(pumpUntil(60000, [panel]{ return panel->isVisible(); }));

    // AND THE SHEET IS NOT LEFT STANDING UNDER IT. The final round of an
    // unwaited game is skipped outright - its numbers are the ones the panel is
    // about to show in full - so there is nothing there to hide.
    REQUIRE_FALSE(window.findChild<RoundSheet*>()->isVisible());
}

TEST_CASE("The pause menu and the round sheet do not release each other",
          "[main-window]")
{
    // THE HAZARD D2 ADDED, and the reason applyHold() exists. GameController
    // holds ONE flag; the pause menu and the round sheet are two reasons to set
    // it, and a Resume that wrote that flag directly would release a sheet which
    // was holding the game as well as its own menu.
    //
    // The guard is that a HOLDING sheet refuses the pause menu outright - so
    // what this pins is the refusal, and that the game stays held through it.
    MainWindow window;
    window.resize(1000, 700);
    window.show();
    pump(200);

    RoundSheet* sheet = window.findChild<RoundSheet*>();
    PauseOverlay* overlay = window.findChild<PauseOverlay*>();
    QPlainTextEdit* log = window.findChild<QPlainTextEdit*>();
    REQUIRE(sheet != nullptr);
    REQUIRE(overlay != nullptr);
    REQUIRE(log != nullptr);

    answerModalWaitingWatchedGame(300);
    window.findChild<QPushButton*>("newGame")->click();

    REQUIRE(pumpUntil(20000, [sheet]{ return sheet->isVisible(); }));

    // Esc, which reaches setPauseMenuVisible() whichever page is showing.
    QKeyEvent escape(QEvent::KeyPress, Qt::Key_Escape, Qt::NoModifier);
    QCoreApplication::sendEvent(&window, &escape);
    pump(100);

    REQUIRE_FALSE(overlay->isVisible());
    REQUIRE(sheet->isVisible());

    // AND THE MENU ITEM, the other road, is greyed: the same refusal, shown before
    // anyone asks (PR 34's review, #4). It is not triggered here. Qt drops the
    // trigger of a disabled action before it reaches the window, so the refusal
    // would pass whatever setPauseMenuVisible() did; Esc above is what reaches it.
    REQUIRE_FALSE(window.findChild<QAction*>("pauseAction")->isEnabled());

    // THE GAME IS STILL HELD after both attempts, which is what the hazard is
    // actually about: a menu that had opened and closed would have cleared the
    // one flag on its way out.
    const int held = log->blockCount();
    pump(800);
    REQUIRE(log->blockCount() == held);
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

    INFO("table " << table->viewport()->width() << "x" << table->viewport()->height()
                  << ", window " << window.width() << "x" << window.height());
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

    answerModalWatching(300);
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
    answerModalWatching(300);
    newGameItem->trigger();

    REQUIRE(log->blockCount() == 1);
    REQUIRE(log->toPlainText().isEmpty());

    pump(2000);

    REQUIRE(window.isVisible());
    REQUIRE(pages->currentIndex() == 1);
    REQUIRE(log->blockCount() > 1);
    REQUIRE(window.findChild<QAction*>("pauseAction")->isEnabled());
}

// The owner's call of 2026-10-21: the bots wait while the setup dialog is open
// over a running game, and play on if it is cancelled. Measured as the pause case
// measures its hold - the log stops appending, then starts again.
TEST_CASE("A cancelled New Game holds the game while open and leaves it running", "[main-window]")
{
    MainWindow window;
    window.resize(1000, 700);
    window.show();
    pump(200);

    QPlainTextEdit* log = window.findChild<QPlainTextEdit*>();
    QAction* newGameItem = window.findChild<QAction*>("newGameAction");
    REQUIRE(log != nullptr);
    REQUIRE(newGameItem != nullptr);

    answerModalWatching(300);
    newGameItem->trigger();
    pump(2000);

    const int before = log->blockCount();
    REQUIRE(before > 1);

    // INSIDE THE DIALOG'S OWN EVENT LOOP, which is the only place a test can look
    // while it is open. Sampled across the middle of the hold, as the pause case
    // does: the hold lands at the next pace(), so a frame may still arrive just
    // after the dialog opens. 1.8 s of a 250 ms spectator beat is seven frames
    // that must not appear.
    int settled = 0;
    int held = 0;
    bool wasOpen = false;

    QTimer::singleShot(600, [&]{ settled = log->blockCount(); });

    QTimer::singleShot(2400, [&]
    {
        held = log->blockCount();

        QDialog* dialog = qobject_cast<QDialog*>(QApplication::activeModalWidget());
        wasOpen = dialog != nullptr;

        if(dialog)
            dialog->reject();
    });

    newGameItem->trigger();

    INFO("settled " << settled << ", held " << held);
    REQUIRE(wasOpen);
    REQUIRE(settled >= before);
    REQUIRE(held == settled);

    // Cancelled, the same game runs on: nothing cleared the log, and it grows.
    pump(2000);
    REQUIRE(log->blockCount() > held);
    REQUIRE(window.isVisible());
}

// THE MENU BAR'S RULES (the redesign's phase 9): over a running game it holds the
// game, as the pause menu does (the owner's call, 2026-10-21), and Esc closes it -
// the sheet first, before the pause menu Esc otherwise toggles.
TEST_CASE("Rules holds a watched game and Esc closes it", "[main-window]")
{
    MainWindow window;
    window.resize(1000, 700);
    window.show();
    pump(200);

    QPlainTextEdit* log = window.findChild<QPlainTextEdit*>();
    QStackedWidget* pages = window.findChild<QStackedWidget*>();
    RulesSheet* rules = window.findChild<RulesSheet*>();
    PauseOverlay* pause = window.findChild<PauseOverlay*>();
    QAction* rulesItem = window.findChild<QAction*>("rulesAction");
    REQUIRE(log != nullptr);
    REQUIRE(pages != nullptr);
    REQUIRE(rules != nullptr);
    REQUIRE(pause != nullptr);
    REQUIRE(rulesItem != nullptr);

    answerModalWatching(300);
    window.findChild<QPushButton*>("newGame")->click();
    pump(2000);
    REQUIRE(log->blockCount() > 1);

    REQUIRE(rulesItem->isEnabled());
    rulesItem->trigger();

    REQUIRE(rules->isVisible());
    REQUIRE(rules->geometry() == pages->rect());

    // Across the middle of the hold, as the pause case measures it.
    pump(600);
    const int settled = log->blockCount();
    pump(1800);
    const int held = log->blockCount();

    INFO("settled " << settled << ", held " << held);
    REQUIRE(held == settled);

    // Esc closes the sheet, and does not open the pause menu on the way.
    QKeyEvent escape(QEvent::KeyPress, Qt::Key_Escape, Qt::NoModifier);
    QCoreApplication::sendEvent(&window, &escape);

    REQUIRE_FALSE(rules->isVisible());
    REQUIRE_FALSE(pause->isVisible());

    // And the game runs on.
    pump(2000);
    REQUIRE(log->blockCount() > held);
}

TEST_CASE("Moving between Rules and Settings never lets the game go", "[main-window]")
{
    // PR #35's review, finding #1. Opening one of the bar's sheets over the
    // other - or the same one again - closed the first through hideMenuSheets(),
    // which released the game before the new sheet held it. The game thread,
    // parked in pace(), woke into that gap and played on: in the app, 40 presses
    // of Alt+S under Settings let a watched game run a round and a half.
    MainWindow window;
    window.resize(1000, 700);
    window.show();
    pump(200);

    QPlainTextEdit* log = window.findChild<QPlainTextEdit*>();
    QAction* rulesItem = window.findChild<QAction*>("rulesAction");
    QAction* settingsItem = window.findChild<QAction*>("settingsAction");
    REQUIRE(log != nullptr);
    REQUIRE(rulesItem != nullptr);
    REQUIRE(settingsItem != nullptr);

    answerModalWatching(300);
    window.findChild<QPushButton*>("newGame")->click();
    pump(2000);
    REQUIRE(log->blockCount() > 1);

    settingsItem->trigger();

    // Held, as the pause case measures it.
    pump(600);
    const int settled = log->blockCount();

    // Settings again, then Rules twice, and round: each sheet over itself and
    // over the other.
    for(int press = 0 ; press < 40 ; press++)
    {
        (press % 4 < 2 ? settingsItem : rulesItem)->trigger();
        pump(30);
    }

    pump(600);

    INFO("settled " << settled << ", after the switching " << log->blockCount());
    REQUIRE(log->blockCount() == settled);
}

TEST_CASE("Pause over Rules raises the pause menu in its place", "[main-window]")
{
    MainWindow window;
    window.resize(1000, 700);
    window.show();
    pump(200);

    QPlainTextEdit* log = window.findChild<QPlainTextEdit*>();
    RulesSheet* rules = window.findChild<RulesSheet*>();
    PauseOverlay* pause = window.findChild<PauseOverlay*>();
    REQUIRE(log != nullptr);
    REQUIRE(rules != nullptr);
    REQUIRE(pause != nullptr);

    answerModalWatching(300);
    window.findChild<QPushButton*>("newGame")->click();
    pump(2000);

    window.findChild<QAction*>("rulesAction")->trigger();
    REQUIRE(rules->isVisible());

    QAction* pauseItem = window.findChild<QAction*>("pauseAction");
    REQUIRE(pauseItem->isEnabled());
    pauseItem->trigger();

    REQUIRE(pause->isVisible());
    REQUIRE_FALSE(rules->isVisible());

    // STILL HELD, by the pause now: the sheet's hold went only once the pause
    // menu's was taken.
    pump(600);
    const int settled = log->blockCount();
    pump(1800);
    REQUIRE(log->blockCount() == settled);
}

// The digit keys are read on the window, so the sheet covering the fan is not
// what keeps them off it: the guard in keyPressEvent() is.
TEST_CASE("No card is played from the keyboard under Rules", "[main-window]")
{
    MainWindow window;
    window.resize(1000, 700);
    window.show();
    window.activateWindow();
    pump(200);

    answerModalFastSeatedGame(300);
    window.findChild<QPushButton*>("newGame")->click();

    TableScene* scene = window.findChild<TableScene*>();
    REQUIRE(scene != nullptr);

    BidStripItem* bidStrip = scene->bidStripItem();
    REQUIRE(pumpUntil(10000, [bidStrip]{ return bidStrip->isVisible(); }));

    // 0 is always legal for the opener, which seat 0 is.
    REQUIRE(clickBid(*bidStrip, 0u));

    REQUIRE(pumpUntil(10000, [scene]{ return scene->handItem()->isPlayable(0); }));

    window.findChild<QAction*>("rulesAction")->trigger();

    RulesSheet* rules = window.findChild<RulesSheet*>();
    REQUIRE(rules->isVisible());

    QKeyEvent one(QEvent::KeyPress, Qt::Key_1, Qt::NoModifier);
    QCoreApplication::sendEvent(&window, &one);
    pump(200);

    // Still waiting on the card: the 1 under the sheet played nothing.
    REQUIRE(scene->handItem()->isPlayable(0));

    QKeyEvent escape(QEvent::KeyPress, Qt::Key_Escape, Qt::NoModifier);
    QCoreApplication::sendEvent(&window, &escape);
    REQUIRE_FALSE(rules->isVisible());

    // With the sheet gone the same key plays it.
    QCoreApplication::sendEvent(&window, &one);
    pump(200);
    REQUIRE_FALSE(scene->handItem()->isPlayable(0));
}

TEST_CASE("Rules opens on the menu page for the game New Game offers", "[main-window]")
{
    MainWindow window;
    window.resize(1000, 700);
    window.show();
    pump(100);

    QStackedWidget* pages = window.findChild<QStackedWidget*>();
    RulesSheet* rules = window.findChild<RulesSheet*>();
    QAction* rulesItem = window.findChild<QAction*>("rulesAction");
    REQUIRE(pages != nullptr);
    REQUIRE(rules != nullptr);
    REQUIRE(rulesItem != nullptr);

    // Live with no game, unlike Pause.
    REQUIRE(rulesItem->isEnabled());
    REQUIRE_FALSE(window.findChild<QAction*>("pauseAction")->isEnabled());

    rulesItem->trigger();
    REQUIRE(rules->isVisible());
    REQUIRE(pages->currentIndex() == 0);

    // The dialog's defaults are the game it would deal.
    QLabel* text = rules->findChild<QLabel*>("rulesText");
    REQUIRE(text != nullptr);

    const QString first = rulessheet::linesFor(newgame::defaults()).front();
    REQUIRE(text->text().contains(first.toHtmlEscaped()));

    rules->findChild<QPushButton*>("rulesClose")->click();
    REQUIRE_FALSE(rules->isVisible());
    REQUIRE(pages->currentIndex() == 0);
}

// THE MENU BAR'S SETTINGS (the redesign's phase 9, Q4): with no game it sets what
// the next New Game opens on.
TEST_CASE("Settings on the menu page sets the next game's pace", "[main-window]")
{
    MainWindow window;
    window.resize(1000, 700);
    window.show();
    pump(100);

    SettingsSheet* settings = window.findChild<SettingsSheet*>();
    QAction* settingsItem = window.findChild<QAction*>("settingsAction");
    REQUIRE(settings != nullptr);
    REQUIRE(settingsItem != nullptr);
    REQUIRE(settingsItem->isEnabled());

    settingsItem->trigger();
    REQUIRE(settings->isVisible());

    QSlider* speed = settings->findChild<QSlider*>("settingsSpeed");
    QCheckBox* wait = settings->findChild<QCheckBox*>("settingsWait");
    REQUIRE(speed != nullptr);
    REQUIRE(wait != nullptr);

    // Opened on the dialog's defaults, which are the game New Game would deal.
    REQUIRE(speed->value() == newgame::DefaultSpeed);
    REQUIRE_FALSE(wait->isChecked());

    speed->setValue(newgame::FastestSpeed);
    wait->setChecked(true);

    settings->findChild<QPushButton*>("settingsDone")->click();
    REQUIRE_FALSE(settings->isVisible());

    // Read from inside the dialog's own event loop, then cancelled.
    int dialogSpeed = -1;
    bool dialogWait = false;

    QTimer::singleShot(300, [&]
    {
        QDialog* dialog = qobject_cast<QDialog*>(QApplication::activeModalWidget());
        if(!dialog)
            return;

        if(QSlider* slider = dialog->findChild<QSlider*>("speed"))
            dialogSpeed = slider->value();

        if(QCheckBox* box = dialog->findChild<QCheckBox*>("waitEachRound"))
            dialogWait = box->isChecked();

        dialog->reject();
    });

    window.findChild<QAction*>("newGameAction")->trigger();

    REQUIRE(dialogSpeed == newgame::FastestSpeed);
    REQUIRE(dialogWait);
}

// THE CARDS' ANIMATIONS (the redesign's phase 12) are the table's and not a game's:
// the window ships them at the mock-up's pace, and the slider reaches the scene at
// once - with no game, as with one - and is what the sheet opens on next time.
TEST_CASE("Settings' card animations reach the table at once and are remembered", "[main-window]")
{
    MainWindow window;
    window.resize(1000, 700);
    window.show();
    pump(100);

    TableScene* scene = window.findChild<TableScene*>();
    SettingsSheet* settings = window.findChild<SettingsSheet*>();
    QAction* settingsItem = window.findChild<QAction*>("settingsAction");
    REQUIRE(scene != nullptr);
    REQUIRE(settings != nullptr);
    REQUIRE(settingsItem != nullptr);

    // Shipped at Normal, though a scene on its own starts with its motion off.
    REQUIRE(scene->motionPace() == motion::Pace::Normal);

    settingsItem->trigger();
    QSlider* animations = settings->findChild<QSlider*>("settingsAnimations");
    REQUIRE(animations != nullptr);
    REQUIRE(animations->value() == motion::stopOf(motion::Pace::Normal));

    animations->setValue(motion::stopOf(motion::Pace::Off));
    REQUIRE(scene->motionPace() == motion::Pace::Off);

    // Closed and opened again, it opens on what was chosen.
    settings->findChild<QPushButton*>("settingsDone")->click();
    settingsItem->trigger();
    REQUIRE(animations->value() == motion::stopOf(motion::Pace::Off));

    animations->setValue(motion::stopOf(motion::Pace::Slow));
    REQUIRE(scene->motionPace() == motion::Pace::Slow);

    settings->findChild<QPushButton*>("settingsDone")->click();
}

// AND IN PLAY: a watched game running, the slider moved from Settings, reaches the
// scene the game is drawn on, and the game is none the wiser.
TEST_CASE("Settings' card animations change the table of a game in play", "[main-window]")
{
    MainWindow window;
    window.resize(1000, 700);
    window.show();
    pump(200);

    TableScene* scene = window.findChild<TableScene*>();
    SettingsSheet* settings = window.findChild<SettingsSheet*>();
    REQUIRE(scene != nullptr);
    REQUIRE(settings != nullptr);

    QTimer::singleShot(300, []
    {
        QDialog* dialog = qobject_cast<QDialog*>(QApplication::activeModalWidget());
        if(!dialog)
            return;

        if(QRadioButton* watch = dialog->findChild<QRadioButton*>("watching"))
            watch->setChecked(true);

        if(QSpinBox* opponents = dialog->findChild<QSpinBox*>("opponents"))
            opponents->setValue(2);

        dialog->done(QDialog::Accepted);
    });

    window.findChild<QAction*>("newGameAction")->trigger();
    pump(1000);

    REQUIRE(scene->lastSnapshot() != nullptr);
    REQUIRE(scene->motionPace() == motion::Pace::Normal);

    window.findChild<QAction*>("settingsAction")->trigger();
    REQUIRE(settings->isVisible());

    settings->findChild<QSlider*>("settingsAnimations")->setValue(motion::stopOf(motion::Pace::Quick));
    REQUIRE(scene->motionPace() == motion::Pace::Quick);

    settings->findChild<QPushButton*>("settingsDone")->click();
    REQUIRE(scene->motionPace() == motion::Pace::Quick);
}

// AND OVER A GAME IN PLAY IT CHANGES THAT GAME: a watched game dealt at the
// slowest pace, sped to the fastest from Settings, reaches its end inside a
// deadline the slowest pace could not meet. Two bots over 18 rounds at the
// slowest take about four minutes - a 500 ms beat a card and 2.4 s a trick - and
// at the fastest a second or two.
TEST_CASE("Settings speeds up the game in play", "[main-window]")
{
    MainWindow window;
    window.resize(1000, 700);
    window.show();
    pump(200);

    GameOverPanel* panel = window.findChild<GameOverPanel*>();
    SettingsSheet* settings = window.findChild<SettingsSheet*>();
    REQUIRE(panel != nullptr);
    REQUIRE(settings != nullptr);

    QTimer::singleShot(300, []
    {
        QDialog* dialog = qobject_cast<QDialog*>(QApplication::activeModalWidget());
        if(!dialog)
            return;

        if(QRadioButton* watch = dialog->findChild<QRadioButton*>("watching"))
            watch->setChecked(true);

        if(QSpinBox* opponents = dialog->findChild<QSpinBox*>("opponents"))
            opponents->setValue(2);

        if(QSlider* speed = dialog->findChild<QSlider*>("speed"))
            speed->setValue(newgame::SlowestSpeed);

        dialog->done(QDialog::Accepted);
    });

    window.findChild<QAction*>("newGameAction")->trigger();
    pump(1000);

    REQUIRE_FALSE(panel->isVisible());

    window.findChild<QAction*>("settingsAction")->trigger();
    REQUIRE(settings->isVisible());

    QSlider* speed = settings->findChild<QSlider*>("settingsSpeed");
    REQUIRE(speed->value() == newgame::SlowestSpeed);

    speed->setValue(newgame::FastestSpeed);
    settings->findChild<QPushButton*>("settingsDone")->click();

    REQUIRE(pumpUntil(30000, [panel]{ return panel->isVisible(); }));
}

// THE OTHER SIDE OF "Closing a sheet gives the keyboard to the page": only what
// had the keyboard gives it back. A round sheet that does not wait for you never
// takes it, and goes by itself once a round, so when it goes the keyboard stays
// where you put it - here the log, which #3's fix took it from every round.
TEST_CASE("A round sheet that goes by itself leaves the keyboard where it was", "[main-window]")
{
    MainWindow window;
    window.resize(1000, 700);
    window.show();
    window.activateWindow();
    pump(200);

    answerModalWatching(300);
    window.findChild<QPushButton*>("newGame")->click();

    QDockWidget* logDock = window.findChild<QDockWidget*>("logDock");
    QPlainTextEdit* log = window.findChild<QPlainTextEdit*>();
    RoundSheet* sheet = window.findChild<RoundSheet*>();
    REQUIRE(logDock != nullptr);
    REQUIRE(log != nullptr);
    REQUIRE(sheet != nullptr);

    logDock->show();
    log->setFocus();
    pump(100);
    REQUIRE(window.focusWidget() == log);

    // Round 1's sheet, up for the dwell and gone at the next frame.
    REQUIRE(pumpUntil(20000, [sheet]{ return sheet->isVisible(); }));
    REQUIRE(pumpUntil(20000, [sheet]{ return !sheet->isVisible(); }));
    pump(50);

    QWidget* focus = window.focusWidget();
    INFO("on " << (focus ? focus->metaObject()->className() : "nothing"));
    REQUIRE(focus == log);
}

// AND A NEW GAME DEALT FROM THE STANDINGS: Play again's button had the keyboard,
// and the panel goes down while the setup dialog is up, which hands it to the
// next widget in the Tab order - the menu bar's New Game, lit as though hovered,
// where Space opens the dialog again. The new game starts with it on the table.
TEST_CASE("Play again leaves the keyboard on the table and not the menu bar", "[main-window]")
{
    MainWindow window;
    window.resize(1000, 700);
    window.show();
    window.activateWindow();
    pump(200);

    GameOverPanel* panel = window.findChild<GameOverPanel*>();
    TableView* table = window.findChild<TableView*>();
    REQUIRE(panel != nullptr);
    REQUIRE(table != nullptr);

    answerModalShortWatchedGame(300);
    window.findChild<QPushButton*>("newGame")->click();
    REQUIRE(pumpUntil(30000, [panel]{ return panel->isVisible(); }));

    QPushButton* playAgain = panel->findChild<QPushButton*>("playAgain");
    REQUIRE(playAgain != nullptr);
    playAgain->setFocus();
    pump(50);

    // At the default pace, so the new game is still in its first round when this
    // looks: the dialog opens on the last game's, where every beat is zero.
    QTimer::singleShot(300, []
    {
        QDialog* dialog = qobject_cast<QDialog*>(QApplication::activeModalWidget());
        if(!dialog)
            return;

        if(QSlider* speed = dialog->findChild<QSlider*>("speed"))
            speed->setValue(newgame::DefaultSpeed);

        dialog->done(QDialog::Accepted);
    });

    playAgain->click();
    pump(200);

    QWidget* focus = window.focusWidget();
    INFO("on " << (focus ? focus->objectName().toStdString() : std::string("nothing")));
    REQUIRE_FALSE(panel->isVisible());
    REQUIRE(qobject_cast<MenuBarButton*>(focus) == nullptr);
    REQUIRE(focus == table);
}

TEST_CASE("Main menu gives the keyboard to the menu page and not the menu bar", "[main-window]")
{
    // PR #42's review, finding #5. abandonToMenu() hid the button that had the
    // keyboard and gave it back to nothing, so Qt handed it to the next widget in
    // the window's Tab order: the menu bar's New Game, lit as if hovered with the
    // mouse elsewhere. From the standings and from the pause alike.
    MainWindow window;
    window.resize(1000, 700);
    window.show();
    window.activateWindow();
    pump(200);

    GameOverPanel* panel = window.findChild<GameOverPanel*>();
    PauseOverlay* pause = window.findChild<PauseOverlay*>();
    QStackedWidget* pages = window.findChild<QStackedWidget*>();
    QPushButton* newGame = window.findChild<QPushButton*>("newGame");
    REQUIRE(panel != nullptr);
    REQUIRE(pause != nullptr);
    REQUIRE(pages != nullptr);
    REQUIRE(newGame != nullptr);

    const auto keyboardOnNewGame = [&window, pages, newGame]
    {
        pump(50);

        QWidget* focus = window.focusWidget();
        INFO("on " << (focus ? focus->objectName().toStdString() : std::string("nothing")));
        REQUIRE(pages->currentIndex() == 0);
        REQUIRE(qobject_cast<MenuBarButton*>(focus) == nullptr);
        REQUIRE(focus == newGame);
    };

    // FROM THE PAUSE, in a game still being played. First, because the dialog
    // opens on the last game's settings, and the short game below is dealt at the
    // fastest speed: a game after it could end before the pause.
    //
    // A click on the button gives it the keyboard first.
    answerModalWatching(300);
    newGame->click();
    pump(1000);

    window.findChild<QAction*>("pauseAction")->trigger();
    pump(100);

    QPushButton* pauseMenu = pause->findChild<QPushButton*>("mainMenu");
    REQUIRE(pauseMenu != nullptr);
    pauseMenu->setFocus();
    pump(50);

    pauseMenu->click();
    keyboardOnNewGame();

    // AND FROM THE STANDINGS.
    answerModalShortWatchedGame(300);
    newGame->click();
    REQUIRE(pumpUntil(30000, [panel]{ return panel->isVisible(); }));

    QPushButton* standingsMenu = panel->findChild<QPushButton*>("gameOverMainMenu");
    REQUIRE(standingsMenu != nullptr);
    standingsMenu->setFocus();
    pump(50);

    standingsMenu->click();
    keyboardOnNewGame();
}

TEST_CASE("Round history counts the rounds and a new game empties it", "[main-window]")
{
    // The redesign's phase 11. The window keeps every RoundResult as it arrives,
    // and the round sheet's quiet Round history opens them over it - keeping its
    // hold, and closing back to it with the keyboard on Continue.
    MainWindow window;
    window.resize(1000, 700);
    window.show();
    pump(200);

    QPlainTextEdit* log = window.findChild<QPlainTextEdit*>();
    RoundSheet* round = window.findChild<RoundSheet*>();
    HistorySheet* history = window.findChild<HistorySheet*>();
    REQUIRE(log != nullptr);
    REQUIRE(round != nullptr);
    REQUIRE(history != nullptr);

    answerModalWaitingWatchedGame(300);
    window.findChild<QPushButton*>("newGame")->click();

    REQUIRE(pumpUntil(20000, [round]{ return round->isVisible(); }));

    QPushButton* fromRound = round->findChild<QPushButton*>("roundHistory");
    QPushButton* continueButton = round->findChild<QPushButton*>("continueRound");
    QPushButton* close = history->findChild<QPushButton*>("closeHistory");
    REQUIRE(fromRound != nullptr);
    REQUIRE(continueButton != nullptr);
    REQUIRE(close != nullptr);

    fromRound->click();

    REQUIRE(history->isVisible());
    REQUIRE(historyRows(history) == 2);

    // Closed, the round sheet is still up and still holding, and Enter is
    // Continue's again - though Qt hands the keyboard to the round sheet's first
    // button, Round history, as the history goes: Enter there opened it again.
    KeyboardMovedOnHide qtsMove(fromRound);
    history->installEventFilter(&qtsMove);

    const int atSheet = log->blockCount();
    close->click();
    pump(600);

    history->removeEventFilter(&qtsMove);

    REQUIRE_FALSE(history->isVisible());
    REQUIRE(round->isVisible());
    REQUIRE(log->blockCount() == atSheet);
    REQUIRE(window.focusWidget() == continueButton);

    // The next round's sheet: two rounds now.
    continueButton->click();
    REQUIRE(pumpUntil(20000, [&]{ return round->isVisible() && log->blockCount() > atSheet; }));

    fromRound->click();
    REQUIRE(historyRows(history) == 3);
    close->click();

    // A NEW GAME STARTS WITH NO HISTORY: the table's own button finds nothing but
    // the line that says so.
    answerModalFreshSeatedGame(300);
    window.findChild<QAction*>("newGameAction")->trigger();

    TableScene* scene = window.findChild<TableScene*>();
    REQUIRE(scene != nullptr);

    BidStripItem* bidStrip = scene->bidStripItem();
    REQUIRE(pumpUntil(10000, [bidStrip]{ return bidStrip->isVisible(); }));

    clickCorner(scene->historyButton());
    REQUIRE(history->isVisible());

    SheetTable* rows = history->findChild<SheetTable*>("historyRows");
    REQUIRE(rows->cell(0, 0)->text() == QStringLiteral("No rounds finished yet."));
}

TEST_CASE("The table's Round history holds a watched game and Esc closes it", "[main-window]")
{
    // The corner button, as the menu bar's Rules: over the table, holding a game
    // in play while it is up.
    MainWindow window;
    window.resize(1000, 700);
    window.show();
    pump(200);

    QPlainTextEdit* log = window.findChild<QPlainTextEdit*>();
    HistorySheet* history = window.findChild<HistorySheet*>();
    PauseOverlay* pause = window.findChild<PauseOverlay*>();
    TableScene* scene = window.findChild<TableScene*>();
    REQUIRE(log != nullptr);
    REQUIRE(history != nullptr);
    REQUIRE(pause != nullptr);
    REQUIRE(scene != nullptr);

    answerModalWatching(300);
    window.findChild<QPushButton*>("newGame")->click();
    pump(2000);
    REQUIRE(log->blockCount() > 1);

    clickCorner(scene->historyButton());
    REQUIRE(history->isVisible());

    // Across the middle of the hold, as the Rules case measures it.
    pump(600);
    const int settled = log->blockCount();
    pump(1800);
    const int held = log->blockCount();

    INFO("settled " << settled << ", held " << held);
    REQUIRE(held == settled);

    QKeyEvent escape(QEvent::KeyPress, Qt::Key_Escape, Qt::NoModifier);
    QCoreApplication::sendEvent(&window, &escape);

    REQUIRE_FALSE(history->isVisible());
    REQUIRE_FALSE(pause->isVisible());

    pump(2000);
    REQUIRE(log->blockCount() > held);
}

TEST_CASE("The standings open the whole history and its last round", "[main-window]")
{
    // An unattended game's final round gets no round sheet (onRoundScored()), so
    // the standings' Round history is where it is read - and it must be there.
    MainWindow window;
    window.resize(1000, 700);
    window.show();
    pump(200);

    GameOverPanel* panel = window.findChild<GameOverPanel*>();
    HistorySheet* history = window.findChild<HistorySheet*>();
    TableScene* scene = window.findChild<TableScene*>();
    REQUIRE(panel != nullptr);
    REQUIRE(history != nullptr);
    REQUIRE(scene != nullptr);

    answerModalShortWatchedGame(300);
    window.findChild<QPushButton*>("newGame")->click();

    REQUIRE(pumpUntil(60000, [panel]{ return panel->isVisible(); }));

    const unsigned int rounds = scene->lastSnapshot()->roundCount;
    REQUIRE(rounds > 0);

    panel->findChild<QPushButton*>("gameOverHistory")->click();

    REQUIRE(history->isVisible());
    REQUIRE(historyRows(history) == static_cast<int>(rounds) + 1);

    SheetTable* rows = history->findChild<SheetTable*>("historyRows");
    REQUIRE(rows->cell(static_cast<int>(rounds) - 1, 0)->text() == QString::number(rounds));

    // Closed, back to the standings, the keyboard on Play again - not on Main
    // menu, their first button, where Qt hands it as the history goes and where
    // Enter would leave the game.
    KeyboardMovedOnHide qtsMove(panel->findChild<QPushButton*>("gameOverMainMenu"));
    history->installEventFilter(&qtsMove);

    history->findChild<QPushButton*>("closeHistory")->click();
    pump(50);

    history->removeEventFilter(&qtsMove);

    REQUIRE(panel->isVisible());
    REQUIRE(window.focusWidget() == panel->findChild<QPushButton*>("playAgain"));
}

TEST_CASE("Last trick keeps the trick just won and a new game starts with none", "[main-window]")
{
    MainWindow window;
    window.resize(1000, 700);
    window.show();
    pump(200);

    RoundSheet* round = window.findChild<RoundSheet*>();
    LastTrickSheet* last = window.findChild<LastTrickSheet*>();
    TableScene* scene = window.findChild<TableScene*>();
    REQUIRE(round != nullptr);
    REQUIRE(last != nullptr);
    REQUIRE(scene != nullptr);

    // Held at the first round's sheet: its one trick, a card from every seat.
    answerModalWaitingWatchedGame(300);
    window.findChild<QPushButton*>("newGame")->click();

    REQUIRE(pumpUntil(20000, [round]{ return round->isVisible(); }));

    // The sheet's dim covers the corner, so the button's own signal, as a click on
    // it sends.
    emit scene->lastTrickButton()->clicked();

    REQUIRE(last->isVisible());
    REQUIRE(last->shownTrick().has_value());
    REQUIRE(last->shownTrick()->roundNumber == 1);
    REQUIRE(last->shownTrick()->cards.size() == scene->lastSnapshot()->seats.size());

    // Esc closes it, back to the round sheet.
    QKeyEvent escape(QEvent::KeyPress, Qt::Key_Escape, Qt::NoModifier);
    QCoreApplication::sendEvent(&window, &escape);

    REQUIRE_FALSE(last->isVisible());
    REQUIRE(round->isVisible());

    // A NEW GAME'S FIRST ROUND IS ROUND 1 TOO, and the last trick outlasts its
    // round, so only the window's clearing forgets the old game's trick: a seated
    // game, parked at your first bid with nothing played.
    answerModalFreshSeatedGame(300);
    window.findChild<QAction*>("newGameAction")->trigger();

    BidStripItem* bidStrip = scene->bidStripItem();
    REQUIRE(pumpUntil(10000, [bidStrip]{ return bidStrip->isVisible(); }));

    clickCorner(scene->lastTrickButton());

    REQUIRE(last->isVisible());
    REQUIRE_FALSE(last->shownTrick().has_value());
    REQUIRE(last->findChild<QLabel*>("lastTrickMeta")->text()
            == QStringLiteral("No trick has finished yet."));
}

TEST_CASE("At a new round the last trick is the last round's and says so", "[main-window]")
{
    // The owner's call, 2026-10-22: "Last trick" is the last trick played, not
    // this round's. Round 1 of a seated game is one card; you bid and play it, and
    // at round 2's bid the last trick is round 1's, named as such.
    MainWindow window;
    window.resize(1000, 700);
    window.show();
    pump(200);

    LastTrickSheet* last = window.findChild<LastTrickSheet*>();
    TableScene* scene = window.findChild<TableScene*>();
    REQUIRE(last != nullptr);
    REQUIRE(scene != nullptr);

    answerModalFreshSeatedGame(300);
    window.findChild<QPushButton*>("newGame")->click();

    BidStripItem* bidStrip = scene->bidStripItem();
    HandItem* hand = scene->handItem();

    // You bid first in round 1, so any bid stands.
    REQUIRE(pumpUntil(10000, [bidStrip]{ return bidStrip->isVisible(); }));
    REQUIRE(clickBid(*bidStrip, 0));

    REQUIRE(pumpUntil(10000, [hand]{ return hand->isPlayable(0); }));
    hand->activate(0);

    // Round 2, parked at your bid.
    REQUIRE(pumpUntil(10000, [&]
    {
        return bidStrip->isVisible() && scene->lastSnapshot()->roundNumber == 2;
    }));

    clickCorner(scene->lastTrickButton());

    REQUIRE(last->isVisible());
    REQUIRE(last->shownTrick().has_value());
    REQUIRE(last->shownTrick()->roundNumber == 1);
    REQUIRE(last->shownTrick()->cards.size() == scene->lastSnapshot()->seats.size());
    REQUIRE(last->findChild<QLabel*>("lastTrickMeta")->text().endsWith(QStringLiteral("round 1")));
}

TEST_CASE("A corner button goes out under the sheet it opens", "[main-window]")
{
    // The button is lit under the cursor and clicked; its sheet comes up over it
    // with the cursor still resting there. The scene hears of the cursor only from
    // the view, which hears nothing until the mouse moves, so the button stayed lit
    // under the dim (found in the running app, phase 11). As the mock-up's does,
    // it goes out.
    MainWindow window;
    window.resize(1000, 700);
    window.show();
    pump(200);

    LastTrickSheet* last = window.findChild<LastTrickSheet*>();
    TableScene* scene = window.findChild<TableScene*>();
    REQUIRE(last != nullptr);
    REQUIRE(scene != nullptr);

    answerModalWatching(300);
    window.findChild<QPushButton*>("newGame")->click();

    TableButtonItem* button = scene->lastTrickButton();
    REQUIRE(pumpUntil(10000, [button]{ return button->isVisible(); }));

    // A mouse move over it, through the view as a real one comes.
    TableView* view = window.findChild<TableView*>();
    REQUIRE(view != nullptr);

    const QPointF middle = button->mapRectToScene(QRectF(QPointF(), button->size())).center();
    const QPoint at = view->mapFromScene(middle);

    QMouseEvent move(QEvent::MouseMove, QPointF(at), QPointF(view->viewport()->mapToGlobal(at)),
                     Qt::NoButton, Qt::NoButton, Qt::NoModifier);
    QCoreApplication::sendEvent(view->viewport(), &move);

    REQUIRE(button->isHovered());

    clickCorner(button);
    pump(50);

    REQUIRE(last->isVisible());
    REQUIRE_FALSE(button->isHovered());
}

TEST_CASE("A sheet tells the table once and only while it is up", "[main-window]")
{
    // PR #37's review, finding #2. Every leave closes the application's tooltip, so
    // a round sheet coming under the history closed the one that shows a shortened
    // name whole; and an unwaited round sheet at top speed, gone again before its
    // leave was sent, put out a card lit under a cursor that had not moved.
    MainWindow window;
    window.resize(1000, 700);
    window.show();
    pump(200);

    TableScene* scene = window.findChild<TableScene*>();
    RulesSheet* rules = window.findChild<RulesSheet*>();
    SettingsSheet* settings = window.findChild<SettingsSheet*>();
    RoundSheet* round = window.findChild<RoundSheet*>();
    REQUIRE(scene != nullptr);
    REQUIRE(rules != nullptr);
    REQUIRE(settings != nullptr);
    REQUIRE(round != nullptr);

    SceneLeaves leaves;
    scene->installEventFilter(&leaves);

    // The first sheet over the table: one leave.
    rules->show();
    pump(50);
    REQUIRE(leaves.count == 1);

    // A sheet over a sheet: the table is already covered.
    round->show();
    pump(50);
    REQUIRE(leaves.count == 1);

    round->hide();
    rules->hide();
    pump(50);

    // A sheet gone again before its leave was due: nothing.
    settings->show();
    settings->hide();
    pump(50);
    REQUIRE(leaves.count == 1);

    scene->removeEventFilter(&leaves);
}

TEST_CASE("Rounds scored under the history leave the reader where they were", "[main-window]")
{
    // PR #37's review, finding #4. The hold lands at the game's next pause, so a
    // round can be scored under a history just opened. At its foot, the reader kept
    // reading there while the new rows went out of view below; scrolled up to the
    // first rounds, a round that waited took the keyboard and handed it back, and
    // the history's default threw the reader to its foot.
    //
    // THE ROUNDS ARE DELIVERED AS THE BRIDGE DELIVERS THEM, to onRoundScored(), over
    // a seated game parked at your first bid: nothing else moves while they arrive.
    MainWindow window;
    window.resize(1000, 700);
    window.show();
    pump(200);

    HistorySheet* history = window.findChild<HistorySheet*>();
    RoundSheet* round = window.findChild<RoundSheet*>();
    TableScene* scene = window.findChild<TableScene*>();
    REQUIRE(history != nullptr);
    REQUIRE(round != nullptr);
    REQUIRE(scene != nullptr);

    answerModalFreshSeatedGame(300);
    window.findChild<QPushButton*>("newGame")->click();

    BidStripItem* bidStrip = scene->bidStripItem();
    REQUIRE(pumpUntil(10000, [bidStrip]{ return bidStrip->isVisible(); }));

    clickCorner(scene->historyButton());
    REQUIRE(history->isVisible());

    QPushButton* close = history->findChild<QPushButton*>("closeHistory");
    QPushButton* continueButton = round->findChild<QPushButton*>("continueRound");
    QScrollBar* bar = history->findChild<QScrollArea*>()->verticalScrollBar();
    REQUIRE(close != nullptr);
    REQUIRE(continueButton != nullptr);
    REQUIRE(window.focusWidget() == close);

    const auto score = [&window](unsigned int number, bool held)
    {
        RoundResult result;
        result.roundNumber = number;
        result.roundCount = 40;
        result.trickCount = 1;
        result.held = held;

        REQUIRE(QMetaObject::invokeMethod(&window, "onRoundScored", Qt::DirectConnection,
                                          Q_ARG(RoundResult, result)));
        pump(20);
    };

    // At its foot, it stays there as the rows come.
    for(unsigned int r = 1 ; r <= 30 ; r++)
        score(r, false);

    REQUIRE(bar->maximum() > 0);
    REQUIRE(bar->value() == bar->maximum());

    // Scrolled up to the first rounds, it stays there through a round that waits,
    // and keeps the keyboard; the round sheet waits beneath.
    bar->setValue(0);
    score(31, true);

    REQUIRE(round->isVisible());
    REQUIRE(bar->value() == 0);
    REQUIRE(window.focusWidget() == close);

    // Closed, the keyboard goes to the waiting sheet's Continue - though Qt hands it
    // to that sheet's first button as the history goes.
    KeyboardMovedOnHide qtsMove(round->findChild<QPushButton*>("roundHistory"));
    history->installEventFilter(&qtsMove);

    close->click();
    pump(50);

    history->removeEventFilter(&qtsMove);

    REQUIRE_FALSE(history->isVisible());
    REQUIRE(window.focusWidget() == continueButton);
}

namespace
{

// A key as the player presses it: sent to whatever has the keyboard, which is where Qt
// looks for a shortcut first.
void pressKey(QWidget* to, int key, Qt::KeyboardModifiers modifiers = Qt::NoModifier)
{
    QKeyEvent press(QEvent::KeyPress, key, modifiers);
    QKeyEvent release(QEvent::KeyRelease, key, modifiers);
    QCoreApplication::sendEvent(to, &press);
    QCoreApplication::sendEvent(to, &release);
}

QList<QAction*> rowsOf(const DropdownMenu* menu)
{
    return menu ? menu->actions() : QList<QAction*>();
}

}

TEST_CASE("The menu bar holds File Game and View with their rows in order", "[main-window]")
{
    MainWindow window;
    window.resize(1000, 700);
    window.show();
    pump(100);

    MenuBar* bar = window.findChild<MenuBar*>();
    REQUIRE(bar != nullptr);

    DropdownMenu* file = window.findChild<DropdownMenu*>("fileMenu");
    DropdownMenu* game = window.findChild<DropdownMenu*>("gameMenu");
    DropdownMenu* view = window.findChild<DropdownMenu*>("viewMenu");
    REQUIRE(file != nullptr);
    REQUIRE(game != nullptr);
    REQUIRE(view != nullptr);

    REQUIRE(bar->menu(MenuBar::Menu::File) == file);
    REQUIRE(bar->menu(MenuBar::Menu::Game) == game);
    REQUIRE(bar->menu(MenuBar::Menu::View) == view);

    QAction* newGame = window.findChild<QAction*>("newGameAction");
    QAction* quit = window.findChild<QAction*>("quitAction");
    QAction* pause = window.findChild<QAction*>("pauseAction");
    QAction* settings = window.findChild<QAction*>("settingsAction");
    QAction* rules = window.findChild<QAction*>("rulesAction");
    QAction* log = window.findChild<QDockWidget*>("logDock")->toggleViewAction();

    // File: New Game, Quit.
    REQUIRE(rowsOf(file) == QList<QAction*>({ newGame, quit }));
    REQUIRE(file->iconOf(newGame) == icons::Icon::NewGame);
    REQUIRE(file->iconOf(quit) == icons::Icon::Exit);

    // Game: Pause, Settings, Rules.
    REQUIRE(rowsOf(game) == QList<QAction*>({ pause, settings, rules }));
    REQUIRE(game->iconOf(pause) == icons::Icon::Pause);
    REQUIRE(game->iconOf(settings) == icons::Icon::Settings);
    REQUIRE(game->iconOf(rules) == icons::Icon::Rules);

    // View: Log with its tick, then Card art, a separator between.
    const QList<QAction*> viewRows = rowsOf(view);
    REQUIRE(viewRows.size() == 3);
    REQUIRE(viewRows.at(0) == log);
    REQUIRE(log->isCheckable());
    REQUIRE_FALSE(view->iconOf(log).has_value());
    REQUIRE(viewRows.at(1)->isSeparator());
    REQUIRE(menubar::labelOf(viewRows.at(2)->text()) == QStringLiteral("Card art..."));
    REQUIRE_FALSE(view->iconOf(viewRows.at(2)).has_value());

    REQUIRE(pause->text() == QStringLiteral("Pause"));
    REQUIRE(quit->text() == QStringLiteral("Quit"));
    REQUIRE(pause->shortcut() == QKeySequence(Qt::ALT | Qt::Key_X));
}

TEST_CASE("Pause in Game is greyed with nothing to pause", "[main-window]")
{
    MainWindow window;
    window.resize(1000, 700);
    window.show();
    pump(200);

    MenuBar* bar = window.findChild<MenuBar*>();
    DropdownMenu* game = bar->menu(MenuBar::Menu::Game);
    QAction* pause = window.findChild<QAction*>("pauseAction");
    QAction* settings = window.findChild<QAction*>("settingsAction");

    // On the menu page: greyed, and the keyboard opens Game on Settings past it.
    REQUIRE_FALSE(pause->isEnabled());

    bar->showMenu(MenuBar::Menu::Game);
    pump(20);
    REQUIRE(game->isVisible());
    REQUIRE(game->activeAction() == settings);

    pressKey(game, Qt::Key_Escape);
    pump(50);
    REQUIRE_FALSE(game->isVisible());

    // In a game: live, and chosen from the menu it pauses.
    answerModalWatching(300);
    window.findChild<QPushButton*>("newGame")->click();
    pump(1000);

    REQUIRE(pause->isEnabled());

    bar->showMenu(MenuBar::Menu::Game);
    pump(20);
    REQUIRE(game->activeAction() == pause);

    pressKey(game, Qt::Key_Return);
    pump(100);

    REQUIRE_FALSE(game->isVisible());
    REQUIRE(window.findChild<PauseOverlay*>()->isVisible());
}

TEST_CASE("Quit in File closes the window and stops the game", "[main-window]")
{
    MainWindow window;
    window.resize(1000, 700);
    window.show();
    pump(200);

    answerModalWatching(300);
    window.findChild<QPushButton*>("newGame")->click();
    pump(1000);

    QStackedWidget* pages = window.findChild<QStackedWidget*>();
    QPlainTextEdit* log = window.findChild<QPlainTextEdit*>();
    REQUIRE(pages->currentIndex() == 1);

    // A game being played: its log grows.
    const int before = log->blockCount();
    REQUIRE(pumpUntil(5000, [&]{ return log->blockCount() > before; }));

    MenuBar* bar = window.findChild<MenuBar*>();
    DropdownMenu* file = bar->menu(MenuBar::Menu::File);
    QAction* quit = window.findChild<QAction*>("quitAction");
    REQUIRE(quit != nullptr);

    // Down to Quit and Enter, as the player chooses it; no question asked.
    bar->showMenu(MenuBar::Menu::File);
    pump(20);
    pressKey(file, Qt::Key_Down);
    REQUIRE(file->activeAction() == quit);

    pressKey(file, Qt::Key_Return);
    pump(200);

    REQUIRE(QApplication::activeModalWidget() == nullptr);
    REQUIRE_FALSE(file->isVisible());
    REQUIRE_FALSE(window.isVisible());

    // And the game stopped with it: the log has its last line and gets no more.
    REQUIRE(log->toPlainText().contains(QStringLiteral("-- stopped --")));

    const int atClose = log->blockCount();
    pump(1000);
    REQUIRE(log->blockCount() == atClose);
}

TEST_CASE("A closed menu gives the keyboard back to the table", "[main-window]")
{
    MainWindow window;
    window.resize(1000, 700);
    window.show();
    window.activateWindow();
    pump(200);

    answerModalWatching(300);
    window.findChild<QPushButton*>("newGame")->click();
    pump(1000);

    TableView* table = window.findChild<TableView*>();
    MenuBar* bar = window.findChild<MenuBar*>();
    REQUIRE(table != nullptr);

    const auto keyboardOnTable = [&window, table]
    {
        pump(50);

        QWidget* focus = window.focusWidget();
        INFO("on " << (focus ? focus->objectName().toStdString() : std::string("nothing")));
        REQUIRE(qobject_cast<MenuBarButton*>(focus) == nullptr);
        REQUIRE(focus == table);
    };

    table->setFocus(Qt::OtherFocusReason);
    pump(20);

    // Opened by a press on the button and closed with Esc.
    MenuBarButton* view = bar->button(MenuBar::Menu::View);
    QMouseEvent press(QEvent::MouseButtonPress, QPointF(view->rect().center()),
                      QPointF(view->mapToGlobal(view->rect().center())), Qt::LeftButton, Qt::LeftButton,
                      Qt::NoModifier);
    QCoreApplication::sendEvent(view, &press);
    pump(20);
    REQUIRE(bar->openMenu() == bar->menu(MenuBar::Menu::View));

    pressKey(bar->openMenu(), Qt::Key_Escape);
    keyboardOnTable();

    // Opened from the keyboard, switched along the bar, and closed with Esc.
    bar->showMenu(MenuBar::Menu::File);
    pump(20);
    pressKey(bar->openMenu(), Qt::Key_Right);
    pump(20);
    REQUIRE(bar->openMenu() == bar->menu(MenuBar::Menu::Game));

    pressKey(bar->openMenu(), Qt::Key_Escape);
    keyboardOnTable();

    // A bar button Tab put the keyboard on keeps it when Space opened its menu, its first
    // row chosen as Alt+G would.
    MenuBarButton* game = bar->button(MenuBar::Menu::Game);
    game->setFocus(Qt::TabFocusReason);
    pump(20);
    REQUIRE(window.focusWidget() == game);

    pressKey(game, Qt::Key_Space);
    pump(20);
    REQUIRE(bar->openMenu() == bar->menu(MenuBar::Menu::Game));
    REQUIRE(bar->openMenu()->activeAction() == window.findChild<QAction*>("pauseAction"));

    pressKey(bar->openMenu(), Qt::Key_Escape);
    pump(50);
    REQUIRE(window.focusWidget() == game);

    // But a click on it is the mouse's, and the table takes the keyboard back.
    QMouseEvent click(QEvent::MouseButtonPress, QPointF(game->rect().center()),
                      QPointF(game->mapToGlobal(game->rect().center())), Qt::LeftButton, Qt::LeftButton,
                      Qt::NoModifier);
    QCoreApplication::sendEvent(game, &click);
    pump(20);
    REQUIRE(bar->openMenu() == bar->menu(MenuBar::Menu::Game));

    pressKey(bar->openMenu(), Qt::Key_Escape);
    keyboardOnTable();
}

TEST_CASE("Choosing Rules from Game leaves the keyboard on the sheet", "[main-window]")
{
    MainWindow window;
    window.resize(1000, 700);
    window.show();
    window.activateWindow();
    pump(200);

    MenuBar* bar = window.findChild<MenuBar*>();
    RulesSheet* rules = window.findChild<RulesSheet*>();
    QPushButton* newGame = window.findChild<QPushButton*>("newGame");

    bar->showMenu(MenuBar::Menu::Game);
    pump(20);

    DropdownMenu* game = bar->openMenu();
    REQUIRE(game != nullptr);
    pressKey(game, Qt::Key_Down);
    REQUIRE(game->activeAction() == window.findChild<QAction*>("rulesAction"));

    pressKey(game, Qt::Key_Return);
    pump(100);

    REQUIRE(rules->isVisible());

    QWidget* focus = window.focusWidget();
    INFO("on " << (focus ? focus->objectName().toStdString() : std::string("nothing")));
    REQUIRE(qobject_cast<MenuBarButton*>(focus) == nullptr);
    REQUIRE(rules->isAncestorOf(focus));

    // And closed, back to the menu page's New Game.
    rules->findChild<QPushButton*>("rulesClose")->click();
    pump(50);
    REQUIRE(window.focusWidget() == newGame);
}

TEST_CASE("The Alt shortcuts open the sheets and the menus", "[main-window]")
{
    MainWindow window;
    window.resize(1000, 700);
    window.show();
    window.activateWindow();
    pump(200);

    MenuBar* bar = window.findChild<MenuBar*>();
    RulesSheet* rules = window.findChild<RulesSheet*>();
    SettingsSheet* settings = window.findChild<SettingsSheet*>();
    PauseOverlay* pause = window.findChild<PauseOverlay*>();

    const auto keyboard = [&window]
    {
        QWidget* focus = window.focusWidget();
        return focus ? focus : static_cast<QWidget*>(&window);
    };

    // Alt+R and Alt+S, on the menu page.
    pressKey(keyboard(), Qt::Key_R, Qt::AltModifier);
    pump(50);
    REQUIRE(rules->isVisible());

    pressKey(keyboard(), Qt::Key_S, Qt::AltModifier);
    pump(50);
    REQUIRE(settings->isVisible());
    REQUIRE_FALSE(rules->isVisible());

    settings->findChild<QPushButton*>("settingsDone")->click();
    pump(50);

    // Alt+X with nothing to pause does nothing.
    pressKey(keyboard(), Qt::Key_X, Qt::AltModifier);
    pump(50);
    REQUIRE_FALSE(pause->isVisible());

    // Alt+F, Alt+G and Alt+V open their menus, the first row chosen.
    const std::pair<Qt::Key, MenuBar::Menu> openers[] = { { Qt::Key_F, MenuBar::Menu::File },
                                                           { Qt::Key_G, MenuBar::Menu::Game },
                                                           { Qt::Key_V, MenuBar::Menu::View } };

    for(const auto& [key, which] : openers)
    {
        CAPTURE(static_cast<int>(which));

        pressKey(keyboard(), key, Qt::AltModifier);
        pump(20);

        DropdownMenu* menu = bar->menu(which);
        REQUIRE(bar->openMenu() == menu);
        REQUIRE(menu->activeAction() != nullptr);

        pressKey(menu, Qt::Key_Escape);
        pump(50);
        REQUIRE(bar->openMenu() == nullptr);

        // The offscreen platform gives an open menu the focus and does not hand it back. On
        // macOS the window stops being the active one with it, and a window shortcut needs one.
        window.activateWindow();
        pump(50);
    }

    // Alt+N opens the setup dialog, and Alt+X pauses the game it deals.
    bool dialogOpened = false;
    QTimer::singleShot(300, [&dialogOpened]
    {
        if(QDialog* dialog = qobject_cast<QDialog*>(QApplication::activeModalWidget()))
        {
            dialogOpened = true;

            if(QRadioButton* watch = dialog->findChild<QRadioButton*>("watching"))
                watch->setChecked(true);

            dialog->done(QDialog::Accepted);
        }
    });

    pressKey(keyboard(), Qt::Key_N, Qt::AltModifier);
    pump(1000);
    REQUIRE(dialogOpened);
    REQUIRE(window.findChild<QAction*>("pauseAction")->isEnabled());

    // The offscreen platform does not hand activation back when the dialog goes, as a
    // window manager does, and a window shortcut needs an active window.
    window.activateWindow();
    pump(50);

    pressKey(keyboard(), Qt::Key_X, Qt::AltModifier);
    pump(50);
    REQUIRE(pause->isVisible());
}

TEST_CASE("The menu bar's menus and rows read in Romanian", "[main-window][language]")
{
    const RomanianTranslation romanian;

    MainWindow window;
    window.resize(1000, 700);
    window.show();
    pump(100);

    MenuBar* bar = window.findChild<MenuBar*>();
    REQUIRE(bar->button(MenuBar::Menu::File)->label() == QStringLiteral("Fișier"));
    REQUIRE(bar->button(MenuBar::Menu::Game)->label() == QStringLiteral("Joc"));
    REQUIRE(bar->button(MenuBar::Menu::View)->label() == QStringLiteral("Vizualizare"));

    REQUIRE(window.findChild<QAction*>("pauseAction")->text() == QStringLiteral("Pauză"));
    REQUIRE(window.findChild<QAction*>("quitAction")->text() == QStringLiteral("Ieșire"));
}
