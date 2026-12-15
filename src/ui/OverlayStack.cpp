#include "ui/OverlayStack.h"

#include "table/BidStripItem.h"
#include "table/TableScene.h"
#include "table/TableView.h"
#include "tutorial/Coach.h"
#include "ui/GameOverPanel.h"
#include "ui/HistorySheet.h"
#include "ui/LastTrickSheet.h"
#include "ui/MainMenuPage.h"
#include "ui/PauseOverlay.h"
#include "ui/RoundSheet.h"
#include "ui/RulesSheet.h"
#include "ui/ScoreRace.h"
#include "ui/ScoreRaceSheet.h"
#include "ui/SettingsSheet.h"

#include <QCoreApplication>
#include <QGraphicsSceneEvent>
#include <QPointer>
#include <QStackedWidget>
#include <QTimer>

#include <algorithm>
#include <memory>
#include <utility>

using namespace romanian_whist;

OverlayStack::OverlayStack(QStackedWidget* pages, MainMenuPage* menuPage, TableView* table,
                           TableScene* scene, const Theme& theme, QObject* parent)
    : QObject(parent),
      pages(pages),
      menuPage(menuPage),
      table(table),
      scene(scene),
      bidStrip(scene->bidStripItem())
{
    // Hidden until a game is paused.
    pauseOverlay = new PauseOverlay(pages);
    pauseOverlay->setTheme(theme);
    pauseOverlay->hide();

    connect(pauseOverlay, &PauseOverlay::resumeRequested, this,
            [this] { setPauseMenuVisible(false); });

    connect(pauseOverlay, &PauseOverlay::mainMenuRequested, this, &OverlayStack::mainMenuRequested);

    roundSheet = new RoundSheet(pages);
    roundSheet->setTheme(theme);
    roundSheet->hide();

    connect(roundSheet, &RoundSheet::continueRequested, this, [this]
    {
        if(lesson && !lesson(tutorial::Ending::Continue))
            return;

        hideRoundSheet();

        // Nothing more for the final round: the game thread was held in the bridge's
        // onRoundScored(), so releasing it runs the game out, and onGameOver() raises
        // the panel.
    });

    gameOverPanel = new GameOverPanel(pages);
    gameOverPanel->setTheme(theme);
    gameOverPanel->hide();

    // The menu bar's Rules opens over any of the three above and closes back to it.
    rulesSheet = new RulesSheet(pages);
    rulesSheet->setTheme(theme);
    rulesSheet->hide();

    connect(rulesSheet, &RulesSheet::closeRequested, this, &OverlayStack::hideMenuSheets);

    settingsSheet = new SettingsSheet(pages);
    settingsSheet->setTheme(theme);
    settingsSheet->hide();

    connect(settingsSheet, &SettingsSheet::settingsChanged, this, &OverlayStack::settingsChanged);
    connect(settingsSheet, &SettingsSheet::closeRequested, this, &OverlayStack::hideMenuSheets);

    // The corner buttons' two, opened as Rules is. The last trick is drawn from
    // the table's own card art, whose pictures it shares.
    historySheet = new HistorySheet(pages);
    historySheet->setTheme(theme);
    historySheet->hide();

    connect(historySheet, &HistorySheet::closeRequested, this, &OverlayStack::hideMenuSheets);

    lastTrickSheet = new LastTrickSheet(pages);
    lastTrickSheet->setTheme(theme);
    lastTrickSheet->setCards(&scene->cardRenderer());
    lastTrickSheet->hide();

    connect(lastTrickSheet, &LastTrickSheet::closeRequested, this, [this]
    {
        if(lesson && !lesson(tutorial::Ending::Close))
            return;

        hideMenuSheets();
    });

    // Opened from the standings and closed back to them, as the history is.
    raceSheet = new ScoreRaceSheet(pages);
    raceSheet->setTheme(theme);
    raceSheet->hide();

    connect(raceSheet, &ScoreRaceSheet::closeRequested, this, &OverlayStack::hideMenuSheets);

    menuSheets = { rulesSheet, settingsSheet, historySheet, lastTrickSheet, raceSheet };

    // Every sheet, as it comes up, lets the table's lit things go out under it.
    sheets = { pauseOverlay,  roundSheet,   gameOverPanel,  rulesSheet,
               settingsSheet, historySheet, lastTrickSheet, raceSheet };

    for(Overlay* sheet : sheets)
        sheet->installEventFilter(this);

    // And the history from the two sheets that report scores: over the round sheet,
    // whose hold it keeps, and over the standings, which otherwise cover the table's
    // own button. Each closes back to the sheet it opened from.
    connect(roundSheet, &RoundSheet::historyRequested, this, &OverlayStack::showHistory);
    connect(gameOverPanel, &GameOverPanel::historyRequested, this, &OverlayStack::showHistory);
    connect(gameOverPanel, &GameOverPanel::raceRequested, this, &OverlayStack::showRace);

    connect(gameOverPanel, &GameOverPanel::mainMenuRequested, this, [this]
    {
        if(!lesson || lesson(tutorial::Ending::Finish))
            emit mainMenuRequested();
    });

    connect(gameOverPanel, &GameOverPanel::playAgainRequested, this, [this]
    {
        if(!lesson || lesson(tutorial::Ending::Finish))
            emit playAgainRequested();
    });
}

void OverlayStack::setTableState(TableState next)
{
    state = next;
    updatePauseAction();
}

bool OverlayStack::canPause() const
{
    // Only a game being played: there is nothing to pause on the menu page, and a
    // Resume over a finished game would promise one that has ended. Esc is bound
    // on the window, so it arrives here whichever page is showing.
    if(state != TableState::Playing)
        return false;

    // Not over a round sheet that is holding the game: that sheet has its own way
    // on and its own hold. Asked of the hold and not of isVisible(): a sheet that
    // only dwells is on screen after every round, and must not refuse the menu.
    return !holds.has(HoldReason::RoundSheet);
}

// Pause is greyed wherever canPause() would refuse it, rather than live and doing nothing.
// Called wherever either of canPause()'s two facts changes.
void OverlayStack::updatePauseAction()
{
    emit canPauseChanged(canPause());
}

void OverlayStack::clearForNewGame()
{
    // The pause, before prepare() replaces the bridge the flag lives on: File's
    // New Game stays live while the pause menu is up, so a game can be dealt from under it.
    pauseOverlay->hide();

    // And the panel the last game ended on. The dialog takes it down while it is
    // up; this keeps it down for the game the dialog dealt.
    gameOverPanel->hide();

    // And the sheet, with its hold - a game abandoned from a round sheet would
    // otherwise leave that hold set into the next one, where applyHold() would
    // pause a game nobody asked to pause.
    roundSheet->hide();
    holds.set(HoldReason::RoundSheet, false);
    updatePauseAction();
    holds.set(HoldReason::PauseMenu, false);
    holds.set(HoldReason::NewGameDialog, false);
    holds.set(HoldReason::ForeheadNotice, false);

    // And the menu bar's sheets, which can be up over a game New Game replaces.
    dropMenuSheets();

    // And what the corner buttons show: the last game's rounds and its last trick.
    roundHistory.clear();
    lastTrick.clear();
}

void OverlayStack::setForeheadNotice(bool up)
{
    holds.set(HoldReason::ForeheadNotice, up);
    applyHold();
}

bool OverlayStack::hasKeyboard() const
{
    return holdsKeyboard(pauseOverlay) || holdsKeyboard(gameOverPanel)
        || holdsKeyboard(openMenuSheet()) || holdsKeyboard(pages->currentWidget());
}

void OverlayStack::closeForMenu()
{
    setPauseMenuVisible(false);

    // And the game-over panel, because Main menu is the button on both of them. From
    // the pause it is hidden already; from the panel it is what was just
    // clicked, and a panel left up would stand over the menu page.
    gameOverPanel->hide();

    // The sheet cannot be up here - the pause menu is unreachable while it is -
    // but the hold it may have set has to go, and the stop that follows is what
    // releases the game thread either way.
    roundSheet->hide();
    holds.set(HoldReason::RoundSheet, false);
    holds.set(HoldReason::ForeheadNotice, false);
    updatePauseAction();

    // And the menu bar's sheets, which can stand over the game-over panel.
    dropMenuSheets();
}

void OverlayStack::setPauseMenuVisible(bool visible)
{
    // Nothing to pause, or a round sheet holding the game: Esc reaches this even while
    // Pause is greyed.
    if(visible && !canPause())
        return;

    if(visible && roundSheet->isVisible())
        hideRoundSheet();

    // A pause left set would hold the game thread in pace() with nothing on screen to
    // release it. So the pause is raised only where it is also shown. Abandoning or
    // replacing a game clears both; a game that ends by itself has no thread left to hold.
    holds.set(HoldReason::PauseMenu, visible);
    applyHold();

    if(!visible)
    {
        const bool hadKeyboard = holdsKeyboard(pauseOverlay);

        pauseOverlay->hide();

        // And the keyboard back where the pause took it from: hiding the Resume
        // button does not give it back. Asked of what is showing, not remembered
        // across the pause.
        restoreFocus(hadKeyboard);

        return;
    }

    pauseOverlay->show();
    pauseOverlay->raise();
    pauseOverlay->focusDefault();
}

void OverlayStack::setLesson(Gate gate)
{
    lesson = std::move(gate);
}

void OverlayStack::showPauseMenu()
{
    if(lesson)
        return;

    setPauseMenuVisible(true);

    // Pause over a sheet in menuSheets: the pause menu goes up and the sheet comes down, in
    // that order, so the game is never released between the two holds.
    if(pauseOverlay->isVisible())
        hideMenuSheets();
}

void OverlayStack::showRules(const newgame::Config& config)
{
    if(lesson)
        return;

    rulesSheet->showRules(config);
    showMenuSheet(rulesSheet);
}

void OverlayStack::showSettings(int botSpeed, bool waitAfterEachRound, motion::Pace animations)
{
    if(lesson)
        return;

    settingsSheet->setValues(botSpeed, waitAfterEachRound, animations);
    showMenuSheet(settingsSheet);
}

void OverlayStack::showMenuSheet(Overlay* sheet)
{
    // The other sheet goes down without a release, and so does this one when it
    // is opened over itself: a release would let the game thread, waiting in
    // pace(), play on before this sheet held it again.
    for(Overlay* other : menuSheets)
    {
        if(other != sheet)
            other->hide();
    }

    sheet->show();
    sheet->raise();

    // Only a game in play is held. Over the menu page there is nothing to hold,
    // and over the game-over panel nothing left to.
    holds.set(HoldReason::MenuSheet, state == TableState::Playing);
    applyHold();

    sheet->focusDefault();
}

void OverlayStack::showHistory()
{
    if(lesson)
        return;

    fillHistory();
    showMenuSheet(historySheet);
}

void OverlayStack::fillHistory()
{
    // The names from the table, in seat order, so the columns are headed before
    // the first round is scored.
    std::vector<QString> names;

    if(const std::shared_ptr<const GameSnapshot> snapshot = scene->lastSnapshot())
    {
        for(const SeatView& seat : snapshot->seats)
            names.push_back(QString::fromStdString(seat.name));
    }

    historySheet->showHistory(roundHistory, names);
}

void OverlayStack::showRace()
{
    if(lesson)
        return;

    // The faces from the table, which a round's result does not carry.
    std::vector<SeatView> seats;

    if(const std::shared_ptr<const GameSnapshot> snapshot = scene->lastSnapshot())
        seats = snapshot->seats;

    // At the pace the table moves at: Off is also reduce motion.
    raceSheet->showRace(scorerace::fromRounds(roundHistory, seats), scene->motionPace());
    showMenuSheet(raceSheet);
}

void OverlayStack::showLastTrick()
{
    if(lesson && !lesson(tutorial::Ending::LastTrick))
        return;

    // The round on the table, which says whether the trick's own needs naming.
    const std::shared_ptr<const GameSnapshot> snapshot = scene->lastSnapshot();

    lastTrickSheet->showTrick(lastTrick.last(), snapshot ? snapshot->roundNumber : 0);
    showMenuSheet(lastTrickSheet);

    emit lastTrickShown();
}

void OverlayStack::hideMenuSheets()
{
    if(!openMenuSheet() && !holds.has(HoldReason::MenuSheet))
        return;

    const bool hadKeyboard = holdsKeyboard(openMenuSheet());

    dropMenuSheets();
    applyHold();

    restoreFocus(hadKeyboard);
}

void OverlayStack::dropMenuSheets()
{
    for(Overlay* sheet : menuSheets)
        sheet->hide();

    holds.set(HoldReason::MenuSheet, false);
}

Overlay* OverlayStack::openMenuSheet() const
{
    for(Overlay* sheet : menuSheets)
    {
        if(sheet->isVisible())
            return sheet;
    }

    return nullptr;
}

void OverlayStack::keepMenuSheetOnTop()
{
    // A round scored or a game ended under Rules: the hold lands at the game's
    // next pause, and the last trick of a round or a game can finish first. The
    // sheet the player is reading stays where it is.
    if(Overlay* sheet = openMenuSheet())
    {
        sheet->raise();

        // Nothing went, so nothing's keyboard needs giving back: the sheet is on
        // top, and keeps it or takes it.
        restoreFocus(false);
    }
}

void OverlayStack::applyHold()
{
    emit holdChanged(holds.any());
}

void OverlayStack::showRoundSheet(const RoundResult& result)
{
    roundSheet->showResult(result);

    roundSheet->show();
    roundSheet->raise();

    // A sheet that waits for you takes the keyboard, but not from under the
    // history or Rules, open over it: the sheet on top keeps it, and closing that
    // sheet gives it to Continue.
    if(holds.has(HoldReason::RoundSheet) && !openMenuSheet())
        roundSheet->focusDefault();

    keepMenuSheetOnTop();
}

void OverlayStack::hideRoundSheet()
{
    // Only a sheet that waits for you takes the keyboard (showRoundSheet()).
    const bool hadKeyboard = holdsKeyboard(roundSheet);

    roundSheet->hide();

    // The hold goes with the sheet, always, and through applyHold() so that a
    // pause menu standing at the same time is not released with it.
    holds.set(HoldReason::RoundSheet, false);
    updatePauseAction();
    applyHold();

    // The keyboard goes to what is on top now: hiding the button does not give it back.
    restoreFocus(hadKeyboard);
}

void OverlayStack::dropUnwaitedRoundSheet()
{
    if(!holds.has(HoldReason::RoundSheet) && roundSheet->isVisible())
        hideRoundSheet();
}

void OverlayStack::trickObserved(const GameSnapshot& snapshot)
{
    // The last trick, kept from the frame that finishes it. A hold lands at the
    // game's next pause, so a frame or two can still arrive under an open sheet;
    // it shows the trick they finish rather than one already gone by.
    lastTrick.observe(snapshot);

    if(lastTrickSheet->isVisible())
        lastTrickSheet->showTrick(lastTrick.last(), snapshot.roundNumber);
}

void OverlayStack::restoreFocus(bool hadKeyboard)
{
    // The sheet on top keeps the keyboard where it already is inside it, and
    // otherwise takes it. When what went had the keyboard, Qt put it on the sheet's
    // first control at the hide, and the sheet takes it at its default.
    if(Overlay* sheet = activeOverlay())
    {
        if(hadKeyboard || !holdsKeyboard(sheet))
            sheet->focusDefault();

        return;
    }

    // The table while you bid, whose digit keys reach the window and bid, and not the next
    // widget in the Tab order, the menu bar's File, where Space would open its menu.
    if(bidStrip->isVisible())
    {
        table->setFocus(Qt::OtherFocusReason);
        return;
    }

    // And otherwise the page, when what went had the keyboard: hiding the button that had
    // it hands it to the next widget in the Tab order, the menu bar's File. Not
    // otherwise: then the keyboard is where the player put it.
    if(!hadKeyboard)
        return;

    if(pages->currentWidget() == menuPage)
        menuPage->focusNewGame();
    else
        table->setFocus(Qt::OtherFocusReason);
}

void OverlayStack::leaveTable()
{
    // Naming the view's viewport, which the scene reads the view through: a leave
    // naming no widget crashes it.
    QGraphicsSceneEvent leave(QEvent::GraphicsSceneLeave);
    leave.setWidget(table->viewport());
    QCoreApplication::sendEvent(scene, &leave);
}

bool OverlayStack::eventFilter(QObject* watched, QEvent* event)
{
    // Once the event under way is done, not now: a corner button's sheet opens from
    // inside the scene's mouse release, which ends by sending a hover that would
    // light the button again. Only for the sheet that first covers the table.
    Overlay* shown = event->type() == QEvent::Show ? qobject_cast<Overlay*>(watched) : nullptr;

    if(shown)
    {
        const bool alreadyCovered = std::ranges::any_of(sheets, [shown](const Overlay* sheet)
        { return sheet != shown && sheet->isVisible(); });

        if(!alreadyCovered)
        {
            QTimer::singleShot(0, this, [this, sheet = QPointer<Overlay>(shown)]
            {
                if(sheet && sheet->isVisible())
                    leaveTable();
            });
        }
    }

    return QObject::eventFilter(watched, event);
}

bool OverlayStack::holdsKeyboard(const QWidget* widget) const
{
    // The window's focus widget rather than QApplication's, which is null
    // whenever the window is not the active one.
    const QWidget* focus = pages->window()->focusWidget();

    return widget && focus && (focus == widget || widget->isAncestorOf(focus));
}

Overlay* OverlayStack::activeOverlay() const
{
    // The menu bar's sheets open over everything else.
    if(Overlay* sheet = openMenuSheet())
        return sheet;

    // Then the rest, top first. The pause menu hides a round sheet on its way up and
    // a finished game has none holding, so the order only says which wins if a later
    // change lets two stand at once.
    if(pauseOverlay->isVisible())
        return pauseOverlay;

    if(gameOverPanel->isVisible())
        return gameOverPanel;

    if(roundSheet->isVisible() && holds.has(HoldReason::RoundSheet))
        return roundSheet;

    return nullptr;
}

bool OverlayStack::focusNextInside(bool next)
{
    // Handled even when the sheet has nothing to stop on: the keyboard stays
    // put rather than leaving for what is under the dim.
    if(Overlay* sheet = activeOverlay())
    {
        sheet->focusNextInside(next);
        return true;
    }

    return false;
}

void OverlayStack::showGameOverPanel()
{
    gameOverPanel->show();
    gameOverPanel->raise();

    // Not from under an open sheet, as the round sheet (showRoundSheet()).
    if(!openMenuSheet())
        gameOverPanel->focusDefault();

    keepMenuSheetOnTop();
}

void OverlayStack::showStandings(const std::vector<Standing>& standings,
                                 const std::vector<Standing>& winners, bool inLesson)
{
    gameOverPanel->showResult(standings, winners, inLesson);
    showGameOverPanel();
}

void OverlayStack::showFailure(const QString& what)
{
    // The panel's failure face, so that this ending has a way on too: it is the
    // one a player is least able to guess their way out of. No standings and no
    // Play again, because there is nothing to show or to play again from.
    gameOverPanel->showFailure(what);
    showGameOverPanel();
}

void OverlayStack::openingDialog()
{
    // The standings come down while it is up, from Play again, the menu bar's New
    // Game and Alt+N alike: left up, the panel would stand over the table behind
    // the dialog.
    gameOverPanel->hide();

    // A running game waits for the answer. Cancelled, the game runs on from where
    // it stood; accepted, the new game replaces it.
    holds.set(HoldReason::NewGameDialog, state == TableState::Playing);
    applyHold();
}

void OverlayStack::dialogClosed(bool accepted)
{
    holds.set(HoldReason::NewGameDialog, false);

    if(accepted)
        return;

    // The standings go back up if the player cancelled: a dismissed dialog leaves a
    // finished game on the table, with nothing else to press. The state is read,
    // not the answer: starting a game is what moves it on.
    if(state == TableState::Finished)
        showGameOverPanel();

    applyHold();

    // The dialog had the keyboard, and Qt gives it back to wherever it was
    // when the dialog closes: only what is on top now may need it.
    restoreFocus(false);
}

void OverlayStack::escape()
{
    if(lesson)
        return;

    if(openMenuSheet())
        hideMenuSheets();
    else
        setPauseMenuVisible(!pauseOverlay->isVisible());
}

bool OverlayStack::coversTable() const
{
    return pauseOverlay->isVisible() || openMenuSheet();
}

void OverlayStack::roundScored(RoundResult result)
{
    // Into the history before anything else, the final round of an unattended game
    // included: it gets no sheet below, and the standings' Round history is where
    // it is read. An open history takes it in, as the hold may land after it.
    roundHistory.push_back(result);

    if(historySheet->isVisible())
        fillHistory();

    // The last round of an unattended game gets no sheet: the game-over panel is
    // about to show its numbers in full. A player who asked to be waited for does
    // get it, and their Continue hands over to the panel.
    const bool finalRound = result.roundNumber >= result.roundCount;

    if(finalRound && !result.held)
        return;

    // The window's record of a hold the bridge has already taken, on the game
    // thread, before it waits. Kept for the release: applyHold() is what clears
    // the bridge's flag. From the result, since Settings can change the wait mid-game.
    holds.set(HoldReason::RoundSheet, result.held);
    updatePauseAction();
    applyHold();

    showRoundSheet(result);
}
