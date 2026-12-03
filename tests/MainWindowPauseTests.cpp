#include <catch2/catch_test_macros.hpp>

#include "MainWindow.h"
#include "WindowDriving.h"
#include "table/TableScene.h"
#include "ui/GameOverPanel.h"
#include "ui/HistorySheet.h"
#include "ui/PauseOverlay.h"
#include "ui/RoundSheet.h"
#include "ui/RulesSheet.h"

#include <QAction>
#include <QApplication>
#include <QDialog>
#include <QKeyEvent>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QStackedWidget>
#include <QTimer>

// The pause, and the other things that hold a game: a sheet, a dialog, a round that waits.
namespace
{
using driving::answerModalShortWatchedGame;
using driving::answerModalWaitingWatchedGame;
using driving::answerModalWatching;
using driving::clickCorner;
using driving::pump;
using driving::pumpUntil;
using driving::requireChild;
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

    answerModalWatching(window, 300);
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

    answerModalWaitingWatchedGame(window, 300);
    requireChild<QPushButton>(window, "newGame")->click();

    REQUIRE(pumpUntil(20000, [sheet] { return sheet->isVisible(); }));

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
    REQUIRE(pumpUntil(10000, [&] { return log->blockCount() > atSheet; }));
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

    answerModalShortWatchedGame(window, 300);
    requireChild<QPushButton>(window, "newGame")->click();

    // The whole 18-round schedule, unattended.
    REQUIRE(pumpUntil(60000, [panel] { return panel->isVisible(); }));

    // AND THE SHEET IS NOT LEFT STANDING UNDER IT. The final round of an
    // unwaited game is skipped outright - its numbers are the ones the panel is
    // about to show in full - so there is nothing there to hide.
    RoundSheet* sheet = requireChild<RoundSheet>(window);
    REQUIRE_FALSE(sheet->isVisible());
}

TEST_CASE("The pause menu and the round sheet do not release each other", "[main-window]")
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

    answerModalWaitingWatchedGame(window, 300);
    requireChild<QPushButton>(window, "newGame")->click();

    REQUIRE(pumpUntil(20000, [sheet] { return sheet->isVisible(); }));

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
    QAction* pauseItem = requireChild<QAction>(window, "pauseAction");
    REQUIRE_FALSE(pauseItem->isEnabled());

    // THE GAME IS STILL HELD after both attempts, which is what the hazard is
    // actually about: a menu that had opened and closed would have cleared the
    // one flag on its way out.
    const int held = log->blockCount();
    pump(800);
    REQUIRE(log->blockCount() == held);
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

    answerModalWatching(window, 300);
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

    QTimer::singleShot(600, &window, [&] { settled = log->blockCount(); });

    QTimer::singleShot(2400, &window, [&]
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

    answerModalWatching(window, 300);
    requireChild<QPushButton>(window, "newGame")->click();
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

    answerModalWatching(window, 300);
    requireChild<QPushButton>(window, "newGame")->click();
    pump(2000);
    REQUIRE(log->blockCount() > 1);

    settingsItem->trigger();

    // Held, as the pause case measures it.
    pump(600);
    const int settled = log->blockCount();

    // Settings again, then Rules twice, and round: each sheet over itself and
    // over the other.
    for(int press = 0; press < 40; press++)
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

    answerModalWatching(window, 300);
    requireChild<QPushButton>(window, "newGame")->click();
    pump(2000);

    requireChild<QAction>(window, "rulesAction")->trigger();
    REQUIRE(rules->isVisible());

    QAction* pauseItem = requireChild<QAction>(window, "pauseAction");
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

    answerModalWatching(window, 300);
    requireChild<QPushButton>(window, "newGame")->click();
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
