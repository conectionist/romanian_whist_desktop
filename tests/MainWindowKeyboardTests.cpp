#include <catch2/catch_test_macros.hpp>

#include "MainWindow.h"
#include "WindowDriving.h"
#include "table/BidStripItem.h"
#include "table/HandItem.h"
#include "table/TableScene.h"
#include "table/TableView.h"
#include "ui/GameOverPanel.h"
#include "ui/MenuBar.h"
#include "ui/NewGameDialog.h"
#include "ui/PauseOverlay.h"
#include "ui/RoundSheet.h"
#include "ui/RulesSheet.h"
#include "ui/SettingsSheet.h"

#include <QAction>
#include <QApplication>
#include <QDialog>
#include <QDockWidget>
#include <QKeyEvent>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSlider>
#include <QStackedWidget>
#include <QString>
#include <QTimer>

#include <string>

// Where the keyboard goes when a sheet, a menu or the pause closes, and which keys reach the table.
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

TEST_CASE("Esc on the menu page does nothing", "[main-window]")
{
    // Esc is read on the window, so it arrives whichever page is showing, and the menu page has no
    // game to pause.
    MainWindow window;
    window.show();
    pump(100);

    QStackedWidget* pages = requireChild<QStackedWidget>(window);
    PauseOverlay* pause = requireChild<PauseOverlay>(window);

    QKeyEvent escape(QEvent::KeyPress, Qt::Key_Escape, Qt::NoModifier);
    QCoreApplication::sendEvent(&window, &escape);

    pump(100);
    REQUIRE_FALSE(pause->isVisible());
    REQUIRE(pages->currentIndex() == 0);
    REQUIRE(QApplication::activeModalWidget() == nullptr);
}

TEST_CASE("Resuming gives the keyboard back to the table and its digits bid", "[main-window]")
{
    // focusDefault() puts the keyboard on Resume and hiding that button does not return it, which
    // would leave the strip's digits dead with its buttons still working. They reach the window
    // from the table; on the menu bar's File, where Qt hands it next, Space would open its menu.
    MainWindow window;
    window.resize(1000, 700);
    window.show();
    window.activateWindow();
    pump(200);

    QPushButton* newGame = window.findChild<QPushButton*>("newGame");
    REQUIRE(newGame != nullptr);

    // The dialog's defaults are a played game, so this accepts them unchanged. That is a seated
    // game, which the strip needs: it is shown while the engine is parked in the provider waiting
    // for a bid, which never happens in a watched game.
    QTimer::singleShot(300, &window, []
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
    REQUIRE(pumpUntil(10000, [bidStrip] { return bidStrip->isVisible(); }));

    // focusWidget(), not hasFocus(): hasFocus() is false for every widget in an inactive window,
    // and the offscreen platform never activates one. focusWidget() is the question actually being
    // asked anyway: which widget the window would deliver a key press to.
    REQUIRE(window.focusWidget() == table);

    QAction* pauseItem = window.findChild<QAction*>("pauseAction");
    REQUIRE(pauseItem != nullptr);

    // The pause cannot be measured here, the thread being in the provider and not in pace(); what
    // is measured is the focus.
    pauseItem->trigger();
    pump(100);
    REQUIRE(window.focusWidget() != table);

    requireChild<QPushButton>(*requireChild<PauseOverlay>(window), "resume")->click();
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
    // Tab walking out of a sheet through the menu bar to the bid strip's buttons under the dim
    // would let Space bid while the sheet holds the game, with a bot's bid following at once
    // because nothing paces after your own move.
    MainWindow window;
    window.resize(1000, 700);
    window.show();
    window.activateWindow();
    pump(200);

    // The dialog's defaults are a played game, so this accepts them unchanged.
    QTimer::singleShot(300, &window, []
    {
        if(QDialog* dialog = qobject_cast<QDialog*>(QApplication::activeModalWidget()))
            dialog->done(QDialog::Accepted);
    });

    requireChild<QPushButton>(window, "newGame")->click();

    TableScene* scene = window.findChild<TableScene*>();
    QPlainTextEdit* log = window.findChild<QPlainTextEdit*>();
    REQUIRE(scene != nullptr);
    REQUIRE(log != nullptr);

    BidStripItem* bidStrip = scene->bidStripItem();
    REQUIRE(pumpUntil(10000, [bidStrip] { return bidStrip->isVisible(); }));

    const int lines = log->blockCount();

    // Twelve steps each way, from wherever the keyboard is. focusWidget() rather than hasFocus(),
    // which is false in the offscreen platform's never-active window.
    const auto tabAround = [&window](QWidget* sheet)
    {
        for(int step = 0; step < 24; step++)
        {
            const bool forward = step < 12;
            QKeyEvent tab(QEvent::KeyPress, forward ? Qt::Key_Tab : Qt::Key_Backtab,
                          forward ? Qt::NoModifier : Qt::ShiftModifier);

            QWidget* from = window.focusWidget();
            REQUIRE(from != nullptr);
            QCoreApplication::sendEvent(from, &tab);

            QWidget* now = window.focusWidget();
            INFO("step " << step << ", on "
                         << (now ? now->objectName().toStdString() : std::string("nothing")));
            REQUIRE(sheet->isAncestorOf(now));
        }
    };

    QKeyEvent escape(QEvent::KeyPress, Qt::Key_Escape, Qt::NoModifier);

    requireChild<QAction>(window, "rulesAction")->trigger();
    RulesSheet* rules = requireChild<RulesSheet>(window);
    REQUIRE(rules->isVisible());
    tabAround(rules);
    QCoreApplication::sendEvent(&window, &escape);
    REQUIRE_FALSE(rules->isVisible());

    requireChild<QAction>(window, "settingsAction")->trigger();
    SettingsSheet* settings = requireChild<SettingsSheet>(window);
    REQUIRE(settings->isVisible());
    tabAround(settings);
    QCoreApplication::sendEvent(&window, &escape);
    REQUIRE_FALSE(settings->isVisible());

    requireChild<QAction>(window, "pauseAction")->trigger();
    PauseOverlay* pause = requireChild<PauseOverlay>(window);
    REQUIRE(pause->isVisible());
    tabAround(pause);
    requireChild<QPushButton>(*pause, "resume")->click();
    pump(100);

    // Nothing was bid underneath, and the table, where the strip's digits are
    // read from, has the keyboard back.
    REQUIRE(bidStrip->isVisible());
    REQUIRE(log->blockCount() == lines);
    REQUIRE(window.focusWidget() == window.findChild<TableView*>());
}

TEST_CASE("Closing a sheet gives the keyboard to the page and not the menu bar", "[main-window]")
{
    // Without a bid strip to go back to, a restoreFocus() that gave the keyboard to nothing would
    // let Qt hand it, when the sheet's button hides, to the menu bar's File, next in the Tab order:
    // lit as if hovered, and Space would open its menu over the game.
    MainWindow window;
    window.resize(1000, 700);
    window.show();
    window.activateWindow();
    pump(200);

    TableView* table = window.findChild<TableView*>();
    QPushButton* newGame = window.findChild<QPushButton*>("newGame");
    RulesSheet* rules = requireChild<RulesSheet>(window);
    SettingsSheet* settings = requireChild<SettingsSheet>(window);
    PauseOverlay* pause = requireChild<PauseOverlay>(window);
    REQUIRE(table != nullptr);
    REQUIRE(newGame != nullptr);

    // focusWidget(), not hasFocus(), which is false in the offscreen platform's never-active
    // window.
    const auto keyboardOn = [&window](QWidget* expected)
    {
        pump(50);

        QWidget* focus = window.focusWidget();
        INFO("on " << (focus ? focus->objectName().toStdString() : std::string("nothing")));
        REQUIRE(qobject_cast<MenuBarButton*>(focus) == nullptr);
        REQUIRE(focus == expected);
    };

    // On the menu page: back to its New Game.
    requireChild<QAction>(window, "rulesAction")->trigger();
    requireChild<QPushButton>(*rules, "rulesClose")->click();
    keyboardOn(newGame);

    answerModalWatching(window, 300);
    newGame->click();
    pump(2000);

    // On a watched game: to the table, whichever way the sheet went.
    requireChild<QAction>(window, "rulesAction")->trigger();
    requireChild<QPushButton>(*rules, "rulesClose")->click();
    keyboardOn(table);

    requireChild<QAction>(window, "settingsAction")->trigger();
    requireChild<QPushButton>(*settings, "settingsDone")->click();
    keyboardOn(table);

    requireChild<QAction>(window, "pauseAction")->trigger();
    requireChild<QPushButton>(*pause, "resume")->click();
    keyboardOn(table);

    // And Space there opens nothing. Armed to close a dialog that does open,
    // so a failure is an assertion rather than a test stuck in exec().
    bool dialogOpened = false;
    QTimer::singleShot(300, &window, [&dialogOpened]
    {
        if(QDialog* dialog = qobject_cast<QDialog*>(QApplication::activeModalWidget()))
        {
            dialogOpened = true;
            dialog->reject();
        }
    });

    QKeyEvent press(QEvent::KeyPress, Qt::Key_Space, Qt::NoModifier);
    QKeyEvent release(QEvent::KeyRelease, Qt::Key_Space, Qt::NoModifier);
    QWidget* focus = window.focusWidget();
    REQUIRE(focus != nullptr);
    QCoreApplication::sendEvent(focus, &press);
    QCoreApplication::sendEvent(focus, &release);
    pump(500);

    REQUIRE_FALSE(dialogOpened);
}

TEST_CASE("Abandoning while you bid leaves nothing of the bid on the menu page", "[main-window]")
{
    // The strip is a scene item, so hiding the table's page does not hide it, and abandonToMenu()
    // purges the gameStopped that would clear it. Left up, the menu page would take bid digits for
    // a game that is gone, and closing Rules would send the keyboard to the hidden table.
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
    QTimer::singleShot(300, &window, []
    {
        if(QDialog* dialog = qobject_cast<QDialog*>(QApplication::activeModalWidget()))
            dialog->done(QDialog::Accepted);
    });

    newGame->click();

    TableScene* scene = window.findChild<TableScene*>();
    REQUIRE(scene != nullptr);

    BidStripItem* bidStrip = scene->bidStripItem();
    REQUIRE(pumpUntil(10000, [bidStrip] { return bidStrip->isVisible(); }));

    requireChild<QAction>(window, "pauseAction")->trigger();
    pump(100);
    requireChild<QPushButton>(window, "mainMenu")->click();
    pump(500);

    REQUIRE(pages->currentIndex() == 0);
    REQUIRE_FALSE(bidStrip->isVisible());
    REQUIRE_FALSE(scene->handItem()->isPlayable(0));

    // A digit on the menu page is nobody's bid.
    QKeyEvent zero(QEvent::KeyPress, Qt::Key_0, Qt::NoModifier);
    QWidget* target = window.focusWidget();
    REQUIRE(target != nullptr);
    QCoreApplication::sendEvent(target, &zero);
    pump(50);

    REQUIRE(pages->currentIndex() == 0);
    REQUIRE_FALSE(bidStrip->isVisible());

    // And a sheet closed there gives the keyboard to New Game, not the menu bar.
    requireChild<QAction>(window, "rulesAction")->trigger();
    requireChild<QPushButton>(*rules, "rulesClose")->click();
    pump(50);

    QWidget* focus = window.focusWidget();
    INFO("on " << (focus ? focus->objectName().toStdString() : std::string("nothing")));
    REQUIRE(qobject_cast<MenuBarButton*>(focus) == nullptr);
    REQUIRE(focus == newGame);
}

TEST_CASE("A held digit bids or plays once and its repeats do nothing", "[main-window]")
{
    // The bid digits and the card digits are read in the same handler, so a 2 held to bid would
    // repeat into the fan once the card prompt arrived, with fast bots inside the keyboard's repeat
    // delay, and play a card nobody chose. Neither a bid nor a card can be taken back.
    MainWindow window;
    window.resize(1000, 700);
    window.show();
    window.activateWindow();
    pump(200);

    QPushButton* newGame = window.findChild<QPushButton*>("newGame");
    REQUIRE(newGame != nullptr);

    answerModalFastSeatedGame(window, 300);
    newGame->click();

    TableScene* scene = window.findChild<TableScene*>();
    REQUIRE(scene != nullptr);

    BidStripItem* bidStrip = scene->bidStripItem();
    HandItem* hand = scene->handItem();

    // Round 1 is one card, and the human bids first and leads.
    REQUIRE(pumpUntil(10000, [bidStrip] { return bidStrip->isVisible(); }));

    const auto press = [&window](int key, bool repeated)
    {
        QKeyEvent event(QEvent::KeyPress, key, Qt::NoModifier, QString(), repeated);
        QWidget* focus = window.focusWidget();
        REQUIRE(focus != nullptr);
        QCoreApplication::sendEvent(focus, &event);
    };

    press(Qt::Key_0, true);
    REQUIRE(bidStrip->isVisible());

    press(Qt::Key_0, false);
    REQUIRE_FALSE(bidStrip->isVisible());

    REQUIRE(pumpUntil(10000, [hand] { return hand->isPlayable(0); }));

    press(Qt::Key_1, true);
    REQUIRE(hand->isPlayable(0));

    press(Qt::Key_1, false);
    REQUIRE_FALSE(hand->isPlayable(0));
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

    answerModalFastSeatedGame(window, 300);
    requireChild<QPushButton>(window, "newGame")->click();

    TableScene* scene = window.findChild<TableScene*>();
    REQUIRE(scene != nullptr);

    BidStripItem* bidStrip = scene->bidStripItem();
    REQUIRE(pumpUntil(10000, [bidStrip] { return bidStrip->isVisible(); }));

    // 0 is always legal for the opener, which seat 0 is.
    REQUIRE(clickBid(*bidStrip, 0u));

    REQUIRE(pumpUntil(10000, [scene] { return scene->handItem()->isPlayable(0); }));

    requireChild<QAction>(window, "rulesAction")->trigger();

    RulesSheet* rules = requireChild<RulesSheet>(window);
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

// Only what had the keyboard gives it back. A round sheet that does not wait for you never takes it
// and goes by itself once a round, so the keyboard stays where you put it, here the log; a
// restoreFocus() that moved it to the page regardless would take it from the log every round.
TEST_CASE("A round sheet that goes by itself leaves the keyboard where it was", "[main-window]")
{
    MainWindow window;
    window.resize(1000, 700);
    window.show();
    window.activateWindow();
    pump(200);

    answerModalWatching(window, 300);
    requireChild<QPushButton>(window, "newGame")->click();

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
    REQUIRE(pumpUntil(20000, [sheet] { return sheet->isVisible(); }));
    REQUIRE(pumpUntil(20000, [sheet] { return !sheet->isVisible(); }));
    pump(50);

    QWidget* focus = window.focusWidget();
    INFO("on " << (focus ? focus->metaObject()->className() : "nothing"));
    REQUIRE(focus == log);
}

// A new game dealt from the standings: Play again's button has the keyboard, and the panel goes
// down while the setup dialog is up, which hands it to the menu bar's File, next in the Tab order
// and lit as though hovered. The new game starts with the keyboard on the table.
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

    answerModalShortWatchedGame(window, 300);
    requireChild<QPushButton>(window, "newGame")->click();
    REQUIRE(pumpUntil(30000, [panel] { return panel->isVisible(); }));

    QPushButton* playAgain = panel->findChild<QPushButton*>("playAgain");
    REQUIRE(playAgain != nullptr);
    playAgain->setFocus();
    pump(50);

    // At the default pace, so the new game is still in its first round when this
    // looks: the dialog opens on the last game's, where every beat is zero.
    QTimer::singleShot(300, &window, []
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
    // abandonToMenu() hides the button that has the keyboard, and Qt hands it to the next widget in
    // the window's Tab order, the menu bar's File, lit as if hovered with the mouse elsewhere,
    // unless it is given to the menu page. From the standings and from the pause alike.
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

    // From the pause, in a game still being played. First, because the dialog opens on the last
    // game's settings and the short game below is dealt at the fastest speed, so a game after it
    // could end before the pause.
    answerModalWatching(window, 300);
    newGame->click();
    pump(1000);

    requireChild<QAction>(window, "pauseAction")->trigger();
    pump(100);

    QPushButton* pauseMenu = pause->findChild<QPushButton*>("mainMenu");
    REQUIRE(pauseMenu != nullptr);
    // A click on the button gives it the keyboard first, so it is given here too.
    pauseMenu->setFocus();
    pump(50);

    pauseMenu->click();
    keyboardOnNewGame();

    // The same from the standings, where the Main menu button is on the game-over panel.
    answerModalShortWatchedGame(window, 300);
    newGame->click();
    REQUIRE(pumpUntil(30000, [panel] { return panel->isVisible(); }));

    QPushButton* standingsMenu = panel->findChild<QPushButton*>("gameOverMainMenu");
    REQUIRE(standingsMenu != nullptr);
    standingsMenu->setFocus();
    pump(50);

    standingsMenu->click();
    keyboardOnNewGame();
}
