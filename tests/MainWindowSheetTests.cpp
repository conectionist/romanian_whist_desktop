#include <catch2/catch_test_macros.hpp>

#include "MainWindow.h"
#include "WindowDriving.h"
#include "table/BidStripItem.h"
#include "table/HandItem.h"
#include "table/TableButtonItem.h"
#include "table/TableScene.h"
#include "table/TableView.h"
#include "ui/GameOverPanel.h"
#include "ui/HistorySheet.h"
#include "ui/LastTrickSheet.h"
#include "ui/NewGameDialog.h"
#include "ui/RoundSheet.h"
#include "ui/RulesSheet.h"
#include "ui/ScoreRaceSheet.h"
#include "ui/SettingsSheet.h"

#include <QAction>
#include <QApplication>
#include <QCheckBox>
#include <QDialog>
#include <QDockWidget>
#include <QKeyEvent>
#include <QLabel>
#include <QMouseEvent>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QRadioButton>
#include <QScrollArea>
#include <QScrollBar>
#include <QSlider>
#include <QSpinBox>
#include <QStackedWidget>
#include <QString>
#include <QTimer>
#include <QVariantAnimation>

#include <cstddef>
#include <memory>

// The Rules, Settings, round history and last trick sheets, and the corner buttons that open them.
namespace
{
using driving::answerModalFreshSeatedGame;
using driving::answerModalShortWatchedGame;
using driving::answerModalWaitingWatchedGame;
using driving::answerModalWatching;
using driving::clickBid;
using driving::clickCorner;
using driving::pump;
using driving::pumpUntil;
using driving::requireChild;

// In a live window Qt hands the keyboard on through the window's Tab handling when its widget is
// hidden, to the first control of the sheet beneath. The offscreen platform's windows are never
// active, so Qt does nothing there and a wrong restoreFocus() would pass; this does it.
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

// The rows under the history's headings: a round each.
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

TEST_CASE("A sheet still covers the page when the log comes and goes", "[main-window]")
{
    // View stays usable over a sheet, and showing or hiding the log changes the page's height. A
    // sheet sized only on the window's resizes would keep the old size and stop short of the
    // bottom, and the hand under it would take a click while the sheet holds the game.
    MainWindow window;

    // Tall enough that the log fits above the table's least height.
    window.resize(1600, 1000);
    window.show();
    pump(200);

    QStackedWidget* pages = window.findChild<QStackedWidget*>();
    RulesSheet* rules = window.findChild<RulesSheet*>();
    QDockWidget* logDock = window.findChild<QDockWidget*>("logDock");
    REQUIRE(pages != nullptr);
    REQUIRE(rules != nullptr);
    REQUIRE(logDock != nullptr);

    answerModalWatching(window, 300);
    requireChild<QPushButton>(window, "newGame")->click();
    pump(2000);

    requireChild<QAction>(window, "rulesAction")->trigger();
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
    QAction* pauseItem = requireChild<QAction>(window, "pauseAction");
    REQUIRE_FALSE(pauseItem->isEnabled());

    rulesItem->trigger();
    REQUIRE(rules->isVisible());
    REQUIRE(pages->currentIndex() == 0);

    // The dialog's defaults are the game it would deal.
    QLabel* text = rules->findChild<QLabel*>("rulesText");
    REQUIRE(text != nullptr);

    const QString first = rulessheet::linesFor(newgame::defaults()).front();
    REQUIRE(text->text().contains(first.toHtmlEscaped()));

    requireChild<QPushButton>(*rules, "rulesClose")->click();
    REQUIRE_FALSE(rules->isVisible());
    REQUIRE(pages->currentIndex() == 0);
}

// The menu bar's Settings, with no game, sets what the next New Game opens on.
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
    REQUIRE(wait->isChecked());

    speed->setValue(newgame::FastestSpeed);
    wait->setChecked(false);

    requireChild<QPushButton>(*settings, "settingsDone")->click();
    REQUIRE_FALSE(settings->isVisible());

    // Read from inside the dialog's own event loop, then cancelled.
    int dialogSpeed = -1;
    bool dialogWait = true;

    QTimer::singleShot(300, &window, [&]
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

    requireChild<QAction>(window, "newGameAction")->trigger();

    REQUIRE(dialogSpeed == newgame::FastestSpeed);
    REQUIRE_FALSE(dialogWait);
}

// The cards' animations belong to the table, not to a game: the window starts them at the mock-up's
// pace, and the slider reaches the scene at once, with no game as with one, and is what the sheet
// opens on next time.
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

    // The window's own pace is Normal, though a scene on its own starts with its motion off.
    REQUIRE(scene->motionPace() == motion::Pace::Normal);

    settingsItem->trigger();
    QSlider* animations = settings->findChild<QSlider*>("settingsAnimations");
    REQUIRE(animations != nullptr);
    REQUIRE(animations->value() == motion::stopOf(motion::Pace::Normal));

    animations->setValue(motion::stopOf(motion::Pace::Off));
    REQUIRE(scene->motionPace() == motion::Pace::Off);

    // Closed and opened again, it opens on what was chosen.
    requireChild<QPushButton>(*settings, "settingsDone")->click();
    settingsItem->trigger();
    REQUIRE(animations->value() == motion::stopOf(motion::Pace::Off));

    animations->setValue(motion::stopOf(motion::Pace::Slow));
    REQUIRE(scene->motionPace() == motion::Pace::Slow);

    requireChild<QPushButton>(*settings, "settingsDone")->click();
}

// With a watched game running, the slider moved from Settings reaches the scene the game is drawn
// on, and the game is none the wiser.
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

    QTimer::singleShot(300, &window, []
    {
        QDialog* dialog = qobject_cast<QDialog*>(QApplication::activeModalWidget());
        if(!dialog)
            return;

        if(QRadioButton* watch = dialog->findChild<QRadioButton*>("watching"))
            watch->setChecked(true);

        if(QSlider* opponents = dialog->findChild<QSlider*>("opponents"))
            opponents->setValue(2);

        dialog->done(QDialog::Accepted);
    });

    requireChild<QAction>(window, "newGameAction")->trigger();
    pump(1000);

    REQUIRE(scene->lastSnapshot() != nullptr);
    REQUIRE(scene->motionPace() == motion::Pace::Normal);

    requireChild<QAction>(window, "settingsAction")->trigger();
    REQUIRE(settings->isVisible());

    requireChild<QSlider>(*settings, "settingsAnimations")
        ->setValue(motion::stopOf(motion::Pace::Quick));
    REQUIRE(scene->motionPace() == motion::Pace::Quick);

    requireChild<QPushButton>(*settings, "settingsDone")->click();
    REQUIRE(scene->motionPace() == motion::Pace::Quick);
}

// A watched game dealt at the slowest pace and sped to the fastest from Settings reaches its end
// inside a deadline the slowest pace could not meet. Two bots over 20 rounds at the slowest take
// about four minutes (a 500 ms beat a card and 2.4 s a trick), and at the fastest a second or two.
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

    QTimer::singleShot(300, &window, []
    {
        QDialog* dialog = qobject_cast<QDialog*>(QApplication::activeModalWidget());
        if(!dialog)
            return;

        if(QRadioButton* watch = dialog->findChild<QRadioButton*>("watching"))
            watch->setChecked(true);

        if(QSlider* opponents = dialog->findChild<QSlider*>("opponents"))
            opponents->setValue(2);

        if(QSlider* speed = dialog->findChild<QSlider*>("speed"))
            speed->setValue(newgame::SlowestSpeed);

        // Not held at each round sheet, so the game runs on to its end by itself.
        if(QCheckBox* wait = dialog->findChild<QCheckBox*>("waitEachRound"))
            wait->setChecked(false);

        dialog->done(QDialog::Accepted);
    });

    requireChild<QAction>(window, "newGameAction")->trigger();
    pump(1000);

    REQUIRE_FALSE(panel->isVisible());

    requireChild<QAction>(window, "settingsAction")->trigger();
    REQUIRE(settings->isVisible());

    QSlider* speed = requireChild<QSlider>(*settings, "settingsSpeed");
    REQUIRE(speed->value() == newgame::SlowestSpeed);

    speed->setValue(newgame::FastestSpeed);
    requireChild<QPushButton>(*settings, "settingsDone")->click();

    REQUIRE(pumpUntil(30000, [panel] { return panel->isVisible(); }));
}

TEST_CASE("Round history counts the rounds and a new game empties it", "[main-window]")
{
    // The window keeps every RoundResult as it arrives, and the round sheet's quiet Round history
    // opens them over it, keeping its hold and closing back to it with the keyboard on Continue.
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

    answerModalWaitingWatchedGame(window, 300);
    requireChild<QPushButton>(window, "newGame")->click();

    REQUIRE(pumpUntil(20000, [round] { return round->isVisible(); }));

    QPushButton* fromRound = round->findChild<QPushButton*>("roundHistory");
    QPushButton* continueButton = round->findChild<QPushButton*>("continueRound");
    QPushButton* close = history->findChild<QPushButton*>("closeHistory");
    REQUIRE(fromRound != nullptr);
    REQUIRE(continueButton != nullptr);
    REQUIRE(close != nullptr);

    fromRound->click();

    REQUIRE(history->isVisible());
    REQUIRE(historyRows(history) == 1);

    // Closed, the round sheet is still up and still holding, and Enter is
    // Continue's again - though Qt hands the keyboard to the round sheet's first
    // button, Round history, as the history goes: Enter there would open it again.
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
    REQUIRE(pumpUntil(20000, [&] { return round->isVisible() && log->blockCount() > atSheet; }));

    fromRound->click();
    REQUIRE(historyRows(history) == 2);
    close->click();

    // A new game starts with no history: the table's own button finds nothing but the line that
    // says so.
    answerModalFreshSeatedGame(window, 300);
    requireChild<QAction>(window, "newGameAction")->trigger();

    TableScene* scene = window.findChild<TableScene*>();
    REQUIRE(scene != nullptr);

    BidStripItem* bidStrip = scene->bidStripItem();
    REQUIRE(pumpUntil(10000, [bidStrip] { return bidStrip->isVisible(); }));

    clickCorner(scene->historyButton());
    REQUIRE(history->isVisible());

    SheetTable* rows = requireChild<SheetTable>(*history, "historyRows");
    QLabel* notice = rows->cell(0, 0);
    REQUIRE(notice != nullptr);
    REQUIRE(notice->text() == QStringLiteral("No rounds finished yet."));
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

    answerModalShortWatchedGame(window, 300);
    requireChild<QPushButton>(window, "newGame")->click();

    REQUIRE(pumpUntil(60000, [panel] { return panel->isVisible(); }));

    const unsigned int rounds = scene->lastSnapshot()->roundCount;
    REQUIRE(rounds > 0);

    requireChild<QPushButton>(*panel, "gameOverHistory")->click();

    REQUIRE(history->isVisible());
    REQUIRE(historyRows(history) == static_cast<int>(rounds));

    SheetTable* rows = requireChild<SheetTable>(*history, "historyRows");
    QLabel* lastRound = rows->cell(static_cast<int>(rounds) - 1, 0);
    REQUIRE(lastRound != nullptr);
    REQUIRE(lastRound->text() == QString::number(rounds));

    // Closed, back to the standings, the keyboard on Play again - not on Main
    // menu, their first button, where Qt hands it as the history goes and where
    // Enter would leave the game.
    KeyboardMovedOnHide qtsMove(requireChild<QPushButton>(*panel, "gameOverMainMenu"));
    history->installEventFilter(&qtsMove);

    requireChild<QPushButton>(*history, "closeHistory")->click();
    pump(50);

    history->removeEventFilter(&qtsMove);

    REQUIRE(panel->isVisible());
    REQUIRE(window.focusWidget() == panel->findChild<QPushButton*>("playAgain"));
}

TEST_CASE("The standings open the score race, and Close and Esc come back to them", "[main-window]")
{
    MainWindow window;
    window.resize(1000, 700);
    window.show();
    pump(200);

    GameOverPanel* panel = window.findChild<GameOverPanel*>();
    ScoreRaceSheet* race = window.findChild<ScoreRaceSheet*>();
    TableScene* scene = window.findChild<TableScene*>();
    REQUIRE(panel != nullptr);
    REQUIRE(race != nullptr);
    REQUIRE(scene != nullptr);

    answerModalShortWatchedGame(window, 300);
    requireChild<QPushButton>(window, "newGame")->click();

    REQUIRE(pumpUntil(60000, [panel] { return panel->isVisible(); }));
    REQUIRE_FALSE(race->isVisible());

    const std::shared_ptr<const GameSnapshot> table = scene->lastSnapshot();
    REQUIRE(table != nullptr);

    const int rounds = static_cast<int>(table->roundCount);
    REQUIRE(rounds > 0);

    requireChild<QPushButton>(*panel, "gameOverRace")->click();

    // Over the standings, which stay up under it, and playing from the first round.
    REQUIRE(race->isVisible());
    REQUIRE(panel->isVisible());
    REQUIRE(race->isPlaying());

    // Every round of the game, and the faces the table has.
    ScoreRaceChart* chart = requireChild<ScoreRaceChart>(*race, "raceChart");
    REQUIRE(chart->series().rounds() == rounds);
    REQUIRE(requireChild<QSlider>(*race, "raceSlider")->maximum() == rounds);
    REQUIRE(chart->series().players.size() == table->seats.size());

    for(std::size_t i = 0; i < table->seats.size(); i++)
    {
        REQUIRE(chart->series().players[i].avatar == table->seats[i].avatar);
        REQUIRE_FALSE(table->seats[i].avatar.empty());
    }

    // The keyboard on Play, so Space pauses.
    QPushButton* play = requireChild<QPushButton>(*race, "racePlay");
    REQUIRE(window.focusWidget() == play);

    // Closed, back to the standings, the keyboard on Play again, and the race stopped.
    KeyboardMovedOnHide qtsMove(requireChild<QPushButton>(*panel, "gameOverMainMenu"));
    race->installEventFilter(&qtsMove);

    requireChild<QPushButton>(*race, "closeRace")->click();
    pump(50);

    race->removeEventFilter(&qtsMove);

    REQUIRE_FALSE(race->isVisible());
    REQUIRE_FALSE(race->isPlaying());
    REQUIRE(panel->isVisible());
    REQUIRE(window.focusWidget() == panel->findChild<QPushButton*>("playAgain"));

    // Opened again it starts from the first round, and Esc closes it as it closes every sheet.
    requireChild<QPushButton>(*panel, "gameOverRace")->click();
    REQUIRE(race->isVisible());
    REQUIRE(race->isPlaying());
    REQUIRE(race->step() == 0);

    QKeyEvent escape(QEvent::KeyPress, Qt::Key_Escape, Qt::NoModifier);
    QCoreApplication::sendEvent(&window, &escape);

    REQUIRE_FALSE(race->isVisible());
    REQUIRE_FALSE(race->isPlaying());
    REQUIRE(panel->isVisible());
    REQUIRE(window.focusWidget() == panel->findChild<QPushButton*>("playAgain"));
}

TEST_CASE("The score race reads the table's card animations when it opens", "[main-window]")
{
    MainWindow window;
    window.resize(1000, 700);
    window.show();
    pump(200);

    GameOverPanel* panel = window.findChild<GameOverPanel*>();
    ScoreRaceSheet* race = window.findChild<ScoreRaceSheet*>();
    TableScene* scene = window.findChild<TableScene*>();
    REQUIRE(panel != nullptr);
    REQUIRE(race != nullptr);
    REQUIRE(scene != nullptr);

    answerModalShortWatchedGame(window, 300);
    requireChild<QPushButton>(window, "newGame")->click();

    REQUIRE(pumpUntil(60000, [panel] { return panel->isVisible(); }));

    const int rounds = static_cast<int>(scene->lastSnapshot()->roundCount);
    QVariantAnimation* clock = requireChild<QVariantAnimation>(*race, "raceClock");

    const auto openedAt = [&](motion::Pace pace)
    {
        scene->setMotion(pace);
        requireChild<QPushButton>(*panel, "gameOverRace")->click();
        REQUIRE(race->isVisible());

        const int length = clock->duration();
        requireChild<QPushButton>(*race, "closeRace")->click();

        return length;
    };

    // The game's own series, which the race is given when it opens.
    requireChild<QPushButton>(*panel, "gameOverRace")->click();
    const scorerace::Series series = requireChild<ScoreRaceChart>(*race, "raceChart")->series();
    requireChild<QPushButton>(*race, "closeRace")->click();

    // With the cards still, the bars do not slide and there is no finale, so the race is the
    // shorter for it.
    const int still = scorerace::scheduleFor(series, motion::Pace::Off).endMs();
    const int moving = scorerace::scheduleFor(series, motion::Pace::Normal).endMs();

    REQUIRE(series.rounds() == rounds);
    REQUIRE(still < moving);

    REQUIRE(openedAt(motion::Pace::Off) == still);
    REQUIRE(openedAt(motion::Pace::Slow) == moving);
    REQUIRE(openedAt(motion::Pace::Quick) == moving);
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
    answerModalWaitingWatchedGame(window, 300);
    requireChild<QPushButton>(window, "newGame")->click();

    REQUIRE(pumpUntil(20000, [round] { return round->isVisible(); }));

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

    // A new game's first round is round 1 too, and the last trick outlasts its round, so only the
    // window's clearing forgets the old game's trick: a seated game, parked at your first bid with
    // nothing played.
    answerModalFreshSeatedGame(window, 300);
    requireChild<QAction>(window, "newGameAction")->trigger();

    BidStripItem* bidStrip = scene->bidStripItem();
    REQUIRE(pumpUntil(10000, [bidStrip] { return bidStrip->isVisible(); }));

    clickCorner(scene->lastTrickButton());

    REQUIRE(last->isVisible());
    REQUIRE_FALSE(last->shownTrick().has_value());

    QLabel* meta = requireChild<QLabel>(*last, "lastTrickMeta");
    REQUIRE(meta->text() == QStringLiteral("No trick has finished yet."));
}

TEST_CASE("At a new round the last trick is the last round's and says so", "[main-window]")
{
    // The last trick is the last one played, not this round's. Round 1 of a seated game is one
    // card; you bid and play it, and at round 2's bid the last trick is round 1's, named as such.
    MainWindow window;
    window.resize(1000, 700);
    window.show();
    pump(200);

    LastTrickSheet* last = window.findChild<LastTrickSheet*>();
    TableScene* scene = window.findChild<TableScene*>();
    REQUIRE(last != nullptr);
    REQUIRE(scene != nullptr);

    answerModalFreshSeatedGame(window, 300);
    requireChild<QPushButton>(window, "newGame")->click();

    BidStripItem* bidStrip = scene->bidStripItem();
    HandItem* hand = scene->handItem();

    // You bid first in round 1, so any bid stands.
    REQUIRE(pumpUntil(10000, [bidStrip] { return bidStrip->isVisible(); }));
    REQUIRE(clickBid(*bidStrip, 0));

    REQUIRE(pumpUntil(10000, [hand] { return hand->isPlayable(0); }));
    hand->activate(0);

    // Round 2, parked at your bid.
    REQUIRE(pumpUntil(10000, [&]
    { return bidStrip->isVisible() && scene->lastSnapshot()->roundNumber == 2; }));

    clickCorner(scene->lastTrickButton());

    REQUIRE(last->isVisible());
    REQUIRE(last->shownTrick().has_value());
    REQUIRE(last->shownTrick()->roundNumber == 1);
    REQUIRE(last->shownTrick()->cards.size() == scene->lastSnapshot()->seats.size());

    QLabel* meta = requireChild<QLabel>(*last, "lastTrickMeta");
    REQUIRE(meta->text().endsWith(QStringLiteral("round 1")));
}

TEST_CASE("A corner button goes out under the sheet it opens", "[main-window]")
{
    // The button is lit under the cursor and clicked, and its sheet comes up over it with the
    // cursor still there. The scene hears of the cursor only from the view, which hears nothing
    // until the mouse moves, so the button would stay lit under the dim; the mock-up's goes out.
    MainWindow window;
    window.resize(1000, 700);
    window.show();
    pump(200);

    LastTrickSheet* last = window.findChild<LastTrickSheet*>();
    TableScene* scene = window.findChild<TableScene*>();
    REQUIRE(last != nullptr);
    REQUIRE(scene != nullptr);

    answerModalWatching(window, 300);
    requireChild<QPushButton>(window, "newGame")->click();

    TableButtonItem* button = scene->lastTrickButton();
    REQUIRE(pumpUntil(10000, [button] { return button->isVisible(); }));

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
    // Every leave closes the application's tooltip, so a round sheet coming under the history would
    // close the one showing a shortened name whole, and an unwaited round sheet at top speed, gone
    // before its leave was sent, would put out a card lit under a cursor that has not moved.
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
    // The hold lands at the game's next pause, so a round can be scored under a history just
    // opened. The reader stays where they were, at the foot or scrolled up, and keeps the keyboard
    // when a waiting round takes it and hands it back; the history's default would move them.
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

    // A seated game parked at your first bid, so nothing else moves while the rounds arrive.
    answerModalFreshSeatedGame(window, 300);
    requireChild<QPushButton>(window, "newGame")->click();

    BidStripItem* bidStrip = scene->bidStripItem();
    REQUIRE(pumpUntil(10000, [bidStrip] { return bidStrip->isVisible(); }));

    clickCorner(scene->historyButton());
    REQUIRE(history->isVisible());

    QPushButton* close = history->findChild<QPushButton*>("closeHistory");
    QPushButton* continueButton = round->findChild<QPushButton*>("continueRound");
    QScrollBar* bar = requireChild<QScrollArea>(*history)->verticalScrollBar();
    REQUIRE(close != nullptr);
    REQUIRE(continueButton != nullptr);
    REQUIRE(window.focusWidget() == close);

    // The rounds are delivered to onRoundScored() as the bridge delivers them.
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
    for(unsigned int r = 1; r <= 30; r++)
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
    KeyboardMovedOnHide qtsMove(requireChild<QPushButton>(*round, "roundHistory"));
    history->installEventFilter(&qtsMove);

    close->click();
    pump(50);

    history->removeEventFilter(&qtsMove);

    REQUIRE_FALSE(history->isVisible());
    REQUIRE(window.focusWidget() == continueButton);
}
