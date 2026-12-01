#include "MainWindow.h"
#include "ui_MainWindow.h"

#include "paint/Theme.h"
#include "table/BidStripItem.h"
#include "table/HandItem.h"
#include "table/TableButtonItem.h"
#include "table/TableScene.h"
#include "table/TableView.h"
#include "table/TrickPanelItem.h"
#include "ui/CardArtWindow.h"
#include "ui/GameOverPanel.h"
#include "ui/HistorySheet.h"
#include "ui/LastTrickSheet.h"
#include "ui/MainMenuPage.h"
#include "ui/DropdownMenu.h"
#include "ui/MenuBar.h"
#include "ui/NewGameDialog.h"
#include "ui/PauseOverlay.h"
#include "ui/RoundSheet.h"
#include "ui/RulesSheet.h"
#include "ui/SettingsSheet.h"
#include "ui/SnapshotLog.h"

#include <romanian_whist/GameEngine.h>

#include <QCloseEvent>
#include <QCoreApplication>
#include <QKeyEvent>
#include <QDockWidget>
#include <QGraphicsSceneEvent>
#include <QGuiApplication>
#include <QMenu>
#include <QPlainTextEdit>
#include <QPointer>
#include <QStackedWidget>
#include <QShortcut>
#include <QStyleHints>
#include <QTimer>

#include <algorithm>
#include <cstdint>
#include <memory>
#include <utility>

using namespace romanian_whist;

namespace
{

// The delays a config asks for. The round wait is on the Pacing, with the slider's,
// because the bridge is what holds the game. pacingFor() stays a pure mapping of the
// slider.
Pacing pacingOf(const newgame::Config& config)
{
    Pacing pacing = newgame::pacingFor(config.botSpeed);
    pacing.waitAfterEachRound = config.waitAfterEachRound;
    return pacing;
}
}

MainWindow::MainWindow(QWidget *parent)
    : QMainWindow(parent)
    , ui(new Ui::MainWindow)
{
    ui->setupUi(this);

    // To the controller, never to the bridge, which is per-game: prepare() destroys
    // it. Once, before any game: the first snapshot is published from inside
    // GameEngine::start(), before run() is entered.
    connect(&controller, &GameController::stateChanged, this, &MainWindow::render);
    connect(&controller, &GameController::gameStopped,  this, &MainWindow::onGameStopped);
    connect(&controller, &GameController::gameOver,     this, &MainWindow::onGameOver);
    connect(&controller, &GameController::gameFailed,   this, &MainWindow::showFailure);

    connect(&controller, &GameController::roundScored,   this, &MainWindow::onRoundScored);

    // The two prompts. They and the round's result carry types main() registered
    // as metatypes: an unregistered one is dropped with a line on stderr and no
    // crash, which reads as the game hanging on your turn.
    connect(&controller, &GameController::betRequested,  this, &MainWindow::onBetRequested);
    connect(&controller, &GameController::cardRequested, this, &MainWindow::onCardRequested);

    // No undo history: the log is read-only, and a full game appends over a thousand
    // lines, each recorded as an undo command nothing can replay. Not a block cap,
    // because a whole game has to stay scrollable.
    ui->log->setUndoRedoEnabled(false);

    // The title lives in MainWindow.ui, not here. Setting it in both puts a
    // string in the translation catalogue that no one can ever see the effect of
    // translating, because whichever runs second wins.

    buildTable();
    buildLogDock();
    buildMenuBar();

    // No game at launch: the window opens on the menu page.
    showMainMenu();
}

void MainWindow::buildTable()
{
    theme = Theme::forScheme(QGuiApplication::styleHints()->colorScheme());

    scene = new TableScene(this);
    table = new TableView(scene, this);

    bidStrip = scene->bidStripItem();

    connect(bidStrip, &BidStripItem::bidChosen, this, &MainWindow::onBidChosen);

    hand = scene->handItem();

    connect(hand, &HandItem::cardClicked, this, &MainWindow::onCardPicked);

    trickPanel = scene->trickPanelItem();

    connect(scene->historyButton(), &TableButtonItem::clicked, this, &MainWindow::showHistory);
    connect(scene->lastTrickButton(), &TableButtonItem::clicked, this, &MainWindow::showLastTrick);

    scene->setTheme(theme);

    // The scene starts with its motion off; the player's choice lives here.
    scene->setMotion(animationPace);

    // Two pages, the menu first because the window opens on it. Nothing is destroyed
    // when the pages change, so a second game repaints the same scene.
    menuPage = new MainMenuPage(this);
    menuPage->setTheme(theme);

    connect(menuPage, &MainMenuPage::newGameRequested, this, &MainWindow::showNewGameDialog);

    // close() and not qApp->quit(), so Quit goes through closeEvent() and
    // therefore through stop(), as closing the window does. No game is running
    // when this button is reachable, so the stop is a no-op.
    connect(menuPage, &MainMenuPage::quitRequested, this, &MainWindow::close);

    pages = new QStackedWidget(this);
    pages->addWidget(menuPage);
    pages->addWidget(table);

    setCentralWidget(pages);

    // Hidden until a game is paused.
    pauseOverlay = new PauseOverlay(pages);
    pauseOverlay->setTheme(theme);
    pauseOverlay->hide();

    connect(pauseOverlay, &PauseOverlay::resumeRequested,
            this, [this]{ setPauseMenuVisible(false); });

    connect(pauseOverlay, &PauseOverlay::mainMenuRequested, this, &MainWindow::abandonToMenu);

    roundSheet = new RoundSheet(pages);
    roundSheet->setTheme(theme);
    roundSheet->hide();

    connect(roundSheet, &RoundSheet::continueRequested, this, [this]
    {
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

    connect(rulesSheet, &RulesSheet::closeRequested, this, &MainWindow::hideMenuSheets);

    settingsSheet = new SettingsSheet(pages);
    settingsSheet->setTheme(theme);
    settingsSheet->hide();

    connect(settingsSheet, &SettingsSheet::settingsChanged, this, &MainWindow::applySettings);
    connect(settingsSheet, &SettingsSheet::closeRequested, this, &MainWindow::hideMenuSheets);

    // The corner buttons' two, opened as Rules is. The last trick is drawn from
    // the table's own card art, whose pictures it shares.
    historySheet = new HistorySheet(pages);
    historySheet->setTheme(theme);
    historySheet->hide();

    connect(historySheet, &HistorySheet::closeRequested, this, &MainWindow::hideMenuSheets);

    lastTrickSheet = new LastTrickSheet(pages);
    lastTrickSheet->setTheme(theme);
    lastTrickSheet->setCards(&scene->cardRenderer());
    lastTrickSheet->hide();

    connect(lastTrickSheet, &LastTrickSheet::closeRequested, this, &MainWindow::hideMenuSheets);

    menuSheets = { rulesSheet, settingsSheet, historySheet, lastTrickSheet };

    // Every sheet, as it comes up, lets the table's lit things go out under it.
    sheets = { pauseOverlay, roundSheet, gameOverPanel, rulesSheet, settingsSheet, historySheet,
               lastTrickSheet };

    for(Overlay* sheet : sheets)
        sheet->installEventFilter(this);

    // And the history from the two sheets that report scores: over the round sheet,
    // whose hold it keeps, and over the standings, which otherwise cover the table's
    // own button. Each closes back to the sheet it opened from.
    connect(roundSheet, &RoundSheet::historyRequested, this, &MainWindow::showHistory);
    connect(gameOverPanel, &GameOverPanel::historyRequested, this, &MainWindow::showHistory);

    // The same abandonToMenu() the pause menu uses. A game that finished needs
    // nothing added: stop() is idempotent, and no gameStopped follows a gameOver for
    // `stopReason` to catch.
    connect(gameOverPanel, &GameOverPanel::mainMenuRequested, this, &MainWindow::abandonToMenu);

    // Play again reopens the setup dialog on lastConfig: showNewGameDialog()
    // takes this panel down while it is open and puts it back if it is cancelled.
    connect(gameOverPanel, &GameOverPanel::playAgainRequested, this, &MainWindow::showNewGameDialog);
}

void MainWindow::showMainMenu()
{
    pages->setCurrentWidget(menuPage);

    // The log dock is left as the player left it. Hiding it here would turn View
    // > Log off for good: QDockWidget::hide() unchecks its own
    // toggleViewAction(). startGame() clears the log for the new game.
}

void MainWindow::showTable()
{
    pages->setCurrentWidget(pages->widget(1));
}

void MainWindow::showNewGameDialog()
{
    NewGameDialog dialog(lastConfig, this);

    // The standings come down while it is up, from Play again, the menu bar's New
    // Game and Alt+N alike: left up, the panel would stand over the table behind
    // the dialog.
    gameOverPanel->hide();

    // A running game waits for the answer. Cancelled, the game runs on from where
    // it stood; accepted, startGame() replaces it.
    holds.set(HoldReason::NewGameDialog, tableState == TableState::Playing);
    applyHold();

    const bool accepted = dialog.exec() == QDialog::Accepted;

    holds.set(HoldReason::NewGameDialog, false);

    if(!accepted)
    {
        // The standings go back up if the player cancelled: a dismissed dialog leaves a
        // finished game on the table, with nothing else to press. The state is read,
        // not the answer: startGame() is what moves it on.
        if(tableState == TableState::Finished)
            showGameOverPanel();

        applyHold();

        // The dialog had the keyboard, and Qt gives it back to wherever it was
        // when the dialog closes: only what is on top now may need it.
        restoreFocus(false);
        return;
    }

    lastConfig = dialog.config();

    // A fresh deal every time, never a stashed one: it is move-only and spent by
    // the move into start().
    startGame(newgame::buildDeal(lastConfig),
              newgame::humanSeatOf(lastConfig),
              pacingOf(lastConfig));
}

bool MainWindow::canPause() const
{
    // Only a game being played: there is nothing to pause on the menu page, and a
    // Resume over a finished game would promise one that has ended. Esc is bound
    // on the window, so it arrives here whichever page is showing.
    if(tableState != TableState::Playing)
        return false;

    // Not over a round sheet that is holding the game: that sheet has its own way
    // on and its own hold. Asked of the hold and not of isVisible(): a sheet that
    // only dwells is on screen after every round, and must not refuse the menu.
    return !holds.has(HoldReason::RoundSheet);
}

// Pause is greyed wherever canPause() would refuse it, rather than live and doing nothing.
// Called wherever either of canPause()'s two facts changes.
void MainWindow::updatePauseAction()
{
    if(pauseAction)
        pauseAction->setEnabled(canPause());
}

void MainWindow::setPauseMenuVisible(bool visible)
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

void MainWindow::showPauseMenu()
{
    setPauseMenuVisible(true);

    // Pause over a sheet in menuSheets: the pause menu goes up and the sheet comes down, in
    // that order, so the game is never released between the two holds.
    if(pauseOverlay->isVisible())
        hideMenuSheets();
}

void MainWindow::showRules()
{
    rulesSheet->showRules(lastConfig);
    showMenuSheet(rulesSheet);
}

void MainWindow::showSettings()
{
    // The pace changes the moment the slider moves, so the bots take it up as
    // soon as the sheet is closed.
    settingsSheet->setValues(lastConfig.botSpeed, lastConfig.waitAfterEachRound, animationPace);
    showMenuSheet(settingsSheet);
}

void MainWindow::showMenuSheet(Overlay* sheet)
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
    holds.set(HoldReason::MenuSheet, tableState == TableState::Playing);
    applyHold();

    sheet->focusDefault();
}

void MainWindow::applySettings(int botSpeed, bool wait, motion::Pace animations)
{
    // The table's motion first, and whatever is on screen: it is not part of a game,
    // so it applies on the menu page as well, and to the next game.
    animationPace = animations;
    scene->setMotion(animations);

    // For the next game, whatever is on screen: New Game opens on lastConfig.
    lastConfig.botSpeed = botSpeed;
    lastConfig.waitAfterEachRound = wait;

    if(tableState != TableState::Playing)
        return;

    // And for this one. The bridge reads the wait as each round is scored, and
    // tells the window what it read (RoundResult::held).
    controller.setPacing(pacingOf(lastConfig));
}

void MainWindow::showHistory()
{
    fillHistory();
    showMenuSheet(historySheet);
}

void MainWindow::fillHistory()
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

void MainWindow::showLastTrick()
{
    // The round on the table, which says whether the trick's own needs naming.
    const std::shared_ptr<const GameSnapshot> snapshot = scene->lastSnapshot();

    lastTrickSheet->showTrick(lastTrick.last(), snapshot ? snapshot->roundNumber : 0);
    showMenuSheet(lastTrickSheet);
}

void MainWindow::hideMenuSheets()
{
    if(!openMenuSheet() && !holds.has(HoldReason::MenuSheet))
        return;

    const bool hadKeyboard = holdsKeyboard(openMenuSheet());

    dropMenuSheets();
    applyHold();

    restoreFocus(hadKeyboard);
}

void MainWindow::dropMenuSheets()
{
    for(Overlay* sheet : menuSheets)
        sheet->hide();

    holds.set(HoldReason::MenuSheet, false);
}

Overlay* MainWindow::openMenuSheet() const
{
    for(Overlay* sheet : menuSheets)
    {
        if(sheet->isVisible())
            return sheet;
    }

    return nullptr;
}

void MainWindow::keepMenuSheetOnTop()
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

void MainWindow::applyHold()
{
    controller.setPaused(holds.any());
}

void MainWindow::showRoundSheet(const RoundResult& result)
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

void MainWindow::hideRoundSheet()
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

void MainWindow::restoreFocus(bool hadKeyboard)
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

    // The table while you bid, whose digit keys reach this window and bid, and not the next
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

void MainWindow::leaveTable()
{
    // Naming the view's viewport, which the scene reads the view through: a leave
    // naming no widget crashes it.
    QGraphicsSceneEvent leave(QEvent::GraphicsSceneLeave);
    leave.setWidget(table->viewport());
    QCoreApplication::sendEvent(scene, &leave);
}

bool MainWindow::eventFilter(QObject* watched, QEvent* event)
{
    // Once the event under way is done, not now: a corner button's sheet opens from
    // inside the scene's mouse release, which ends by sending a hover that would
    // light the button again. Only for the sheet that first covers the table.
    Overlay* shown = event->type() == QEvent::Show ? qobject_cast<Overlay*>(watched) : nullptr;

    if(shown)
    {
        const bool alreadyCovered = std::any_of(sheets.begin(), sheets.end(), [shown](const Overlay* sheet)
        {
            return sheet != shown && sheet->isVisible();
        });

        if(!alreadyCovered)
        {
            QTimer::singleShot(0, this, [this, sheet = QPointer<Overlay>(shown)]
            {
                if(sheet && sheet->isVisible())
                    leaveTable();
            });
        }
    }

    return QMainWindow::eventFilter(watched, event);
}

bool MainWindow::holdsKeyboard(const QWidget* widget) const
{
    // The window's focus widget rather than QApplication's, which is null
    // whenever this window is not the active one.
    const QWidget* focus = focusWidget();

    return widget && focus && (focus == widget || widget->isAncestorOf(focus));
}

Overlay* MainWindow::activeOverlay() const
{
    // The menu bar's sheets open over everything else.
    if(Overlay* sheet = openMenuSheet())
        return sheet;

    // Then the rest, top first. The pause menu hides a round sheet on its way up and
    // a finished game has none holding, so the order only says which wins if a later
    // change lets two stand at once.
    if(pauseOverlay && pauseOverlay->isVisible())
        return pauseOverlay;

    if(gameOverPanel && gameOverPanel->isVisible())
        return gameOverPanel;

    if(roundSheet && roundSheet->isVisible() && holds.has(HoldReason::RoundSheet))
        return roundSheet;

    return nullptr;
}

bool MainWindow::focusNextPrevChild(bool next)
{
    // Handled even when the sheet has nothing to stop on: the keyboard stays
    // put rather than leaving for what is under the dim.
    if(Overlay* sheet = activeOverlay())
    {
        sheet->focusNextInside(next);
        return true;
    }

    return QMainWindow::focusNextPrevChild(next);
}

void MainWindow::showGameOverPanel()
{
    gameOverPanel->show();
    gameOverPanel->raise();

    // Not from under an open sheet, as the round sheet (showRoundSheet()).
    if(!openMenuSheet())
        gameOverPanel->focusDefault();

    keepMenuSheetOnTop();
}

void MainWindow::abandonToMenu()
{
    // Whether the keyboard is on what goes, read before anything goes, so it can be given to
    // the menu page: hiding the button that had it would hand it to the next widget in the
    // window's Tab order, the menu bar's File.
    const bool hadKeyboard = holdsKeyboard(pauseOverlay) || holdsKeyboard(gameOverPanel)
                             || holdsKeyboard(openMenuSheet()) || holdsKeyboard(pages->currentWidget());

    setPauseMenuVisible(false);

    // And the game-over panel, because this is the button on both of them. From
    // the pause it is hidden already; from the panel it is what was just
    // clicked, and a panel left up would stand over the menu page.
    gameOverPanel->hide();

    // The sheet cannot be up here - the pause menu is unreachable while it is -
    // but the hold it may have set has to go, and stop() below is what releases
    // the game thread either way.
    roundSheet->hide();
    holds.set(HoldReason::RoundSheet, false);
    updatePauseAction();

    // And the menu bar's sheets, which can stand over the game-over panel.
    dropMenuSheets();

    // Set before the stop: onGameStopped() closes the window for any stop it cannot
    // account for.
    stopReason = StopReason::ReturningToMenu;

    controller.stop();

    // The abandoned game's queued signals, dropped: every frame published between
    // this click and the join above is still in this thread's queue, and would be
    // delivered after showMainMenu() below. After the stop, never before it.
    controller.discardQueuedSignals();

    // The prompts go here, because onGameStopped() never runs on this path: the
    // purge above drops the queued gameStopped. The strip is a scene item, so
    // hiding the table's page does not hide it.
    bidStrip->clearPrompt();
    hand->setPlayable(false);
    trickPanel->clearPrompt();

    tableState = TableState::NoGame;
    updatePauseAction();
    showMainMenu();

    restoreFocus(hadKeyboard);
}

// The log, for when something looks wrong on the table: its elapsed column is the
// only record of the gaps between frames. A QDockWidget, because
// toggleViewAction() is the View menu's Log entry and stays in sync with it.
void MainWindow::buildLogDock()
{
    logDock = new QDockWidget(tr("Log"), this);
    logDock->setObjectName(QStringLiteral("logDock"));
    // At the bottom only: docked at the top it sits right under the menu bar, and
    // the bar's shadow lies across the log's title bar.
    logDock->setAllowedAreas(Qt::BottomDockWidgetArea);

    // Moved out of the .ui's central layout, not replaced, so every `ui->log` call
    // site keeps working.
    logDock->setWidget(ui->log);

    addDockWidget(Qt::BottomDockWidgetArea, logDock);

    // Hidden by default: it is a diagnostic, not part of the game's window.
    logDock->hide();
}

void MainWindow::buildMenuBar()
{
    // A QAction each, so a row's trigger, greyed state and shortcut are Qt's. Alt and a
    // letter is the shortcut: a painted label has no underline to show a mnemonic with.
    newGameAction = new QAction(tr("New Game"), this);
    newGameAction->setObjectName(QStringLiteral("newGameAction"));
    newGameAction->setShortcut(QKeySequence(Qt::ALT | Qt::Key_N));
    connect(newGameAction, &QAction::triggered, this, &MainWindow::showNewGameDialog);

    // Through closeEvent(), as the menu page's Quit, so a game in play is stopped first.
    QAction* quitAction = new QAction(tr("Quit"), this);
    quitAction->setObjectName(QStringLiteral("quitAction"));
    connect(quitAction, &QAction::triggered, this, &MainWindow::close);

    // The pause menu's way in for the mouse; Esc is the keyboard's.
    pauseAction = new QAction(tr("Pause"), this);
    pauseAction->setObjectName(QStringLiteral("pauseAction"));
    pauseAction->setShortcut(QKeySequence(Qt::ALT | Qt::Key_X));
    connect(pauseAction, &QAction::triggered, this, &MainWindow::showPauseMenu);

    // Both live on every page. Settings changes the game in play and the next
    // one; Rules gives the rules for the game on the table, or on the menu page
    // for the one New Game will offer.
    settingsAction = new QAction(tr("Settings"), this);
    settingsAction->setObjectName(QStringLiteral("settingsAction"));
    settingsAction->setShortcut(QKeySequence(Qt::ALT | Qt::Key_S));
    connect(settingsAction, &QAction::triggered, this, &MainWindow::showSettings);

    rulesAction = new QAction(tr("Rules"), this);
    rulesAction->setObjectName(QStringLiteral("rulesAction"));
    rulesAction->setShortcut(QKeySequence(Qt::ALT | Qt::Key_R));
    connect(rulesAction, &QAction::triggered, this, &MainWindow::showRules);

    // On the window too: an action's shortcut works only from a visible widget it is on,
    // and a closed menu is not one.
    addActions({ newGameAction, pauseAction, settingsAction, rulesAction });

    DropdownMenu* file = new DropdownMenu(tr("File"), this);
    file->setObjectName(QStringLiteral("fileMenu"));
    file->addItem(newGameAction, icons::Icon::NewGame);
    file->addItem(quitAction, icons::Icon::Exit);

    DropdownMenu* game = new DropdownMenu(tr("Game"), this);
    game->setObjectName(QStringLiteral("gameMenu"));
    game->addItem(pauseAction, icons::Icon::Pause);
    game->addItem(settingsAction, icons::Icon::Settings);
    game->addItem(rulesAction, icons::Icon::Rules);

    // The developer's menu: the log is the thing to reach for when the table looks wrong.
    DropdownMenu* view = new DropdownMenu(tr("View"), this);
    view->setObjectName(QStringLiteral("viewMenu"));

    // Qt's own action for the dock, not one of ours.
    QAction* logAction = logDock->toggleViewAction();
    logAction->setText(tr("&Log"));
    view->addItem(logAction);

    view->addSeparator();

    QAction* cardArtAction = view->addAction(tr("&Card art..."));
    connect(cardArtAction, &QAction::triggered, this, &MainWindow::showCardArt);

    bar = new MenuBar({ file, game, view }, this);
    bar->setTheme(theme);
    setMenuWidget(bar);

    // A button opens its menu on a press, so a shortcut's click would do nothing.
    const auto opener = [this](Qt::Key key, MenuBar::Menu which)
    {
        QShortcut* shortcut = new QShortcut(QKeySequence(Qt::ALT | key), this);
        connect(shortcut, &QShortcut::activated, bar, [this, which]{ bar->showMenu(which); });
    };

    opener(Qt::Key_F, MenuBar::Menu::File);
    opener(Qt::Key_G, MenuBar::Menu::Game);
    opener(Qt::Key_V, MenuBar::Menu::View);

    // A closed menu gives the keyboard back to the window's focus widget. A bar button keeps
    // it only if the keyboard opened the menu from there; otherwise the page takes it.
    connect(bar, &MenuBar::menuClosed, this, [this](bool keyboardOnBar)
    {
        if(keyboardOnBar)
            return;

        QWidget* focus = focusWidget();

        if(!focus || qobject_cast<MenuBarButton*>(focus))
            restoreFocus(true);
    });

    updatePauseAction();
}

void MainWindow::showCardArt()
{
    if(!cardArt)
        cardArt = new CardArtWindow(this);

    cardArt->show();

    // Both, and in this order: show() on an already-open window that is behind
    // another one does nothing visible, and a minimized one needs the state
    // cleared before raising means anything.
    cardArt->setWindowState(cardArt->windowState() & ~Qt::WindowMinimized);
    cardArt->raise();
    cardArt->activateWindow();
}

void MainWindow::startGame(GameDeal deal, std::optional<Seat> humanSeat, Pacing pacing)
{
    // Re-armed for each game: the log's elapsed column is measured from a game's
    // first snapshot.
    haveStarted = false;

    // And the log, whose clock restarts with it.
    ui->log->clear();

    // Everything below belongs to the game that ended: the window is reused
    // whole. The cached prompts matter most: their promptId is of a provider
    // prepare() is about to destroy, and the fan would redraw from one.
    activeBetPrompt = BetPrompt{};
    activePrompt = PlayPrompt{};

    bidStrip->clearPrompt();
    hand->clear();
    hand->setPlayable(false);
    trickPanel->clearPrompt();

    // And what the table had in motion: the last game's trick, its sweep, and its
    // bid bubbles, which the new game's first frame cannot be told apart from.
    scene->newGame();

    // And the pause with them, before prepare() replaces the bridge the flag lives on: File's
    // New Game stays live while the pause menu is up, so a game can be dealt from under it.
    pauseOverlay->hide();

    // And the panel the last game ended on. showNewGameDialog() takes it down
    // while the dialog is up; this keeps it down for the game the dialog dealt.
    gameOverPanel->hide();

    // And the sheet, with its hold - a game abandoned from a round sheet would
    // otherwise leave that hold set into the next one, where applyHold() would
    // pause a game nobody asked to pause.
    roundSheet->hide();
    holds.set(HoldReason::RoundSheet, false);
    updatePauseAction();
    holds.set(HoldReason::PauseMenu, false);
    holds.set(HoldReason::NewGameDialog, false);

    // And the menu bar's sheets, which can be up over a game New Game replaces.
    dropMenuSheets();

    // And what the corner buttons show: the last game's rounds and its last trick.
    roundHistory.clear();
    lastTrick.clear();

    stopReason = StopReason::None;
    tableState = TableState::Playing;
    updatePauseAction();

    showTable();

    // A new game starts with the keyboard on its table. The standings went down while the
    // setup dialog was up, handing it to the next widget in the Tab order, the menu bar's
    // File, or to nothing at all.
    table->setFocus(Qt::OtherFocusReason);

    // The seat decides three things at once: GameBridge stamps it onto every
    // snapshot as humanSeat, GameController builds a QtMoveProvider for it, and
    // delayOf() picks the beat by it.
    controller.prepare(humanSeat, pacing);
    // Nothing between prepare() and here may run an event loop that lets input through:
    // a New Game chosen in that gap would prepare() and start() its own game, and this
    // start() would then find the thread running.
    controller.start(std::move(deal));
}

MainWindow::~MainWindow()
{
    // Joins the game thread first, before `ui` is deleted and whatever order the members
    // are declared in: no part of the window goes while a game still runs.
    controller.stop();

    delete ui;
}

void MainWindow::appendLine(const QString& line)
{
    // Appended, not set whole: the document grows to over a thousand lines.
    // appendPlainText() follows the tail itself while the log is showing, and only
    // for a reader who was at the bottom, so nothing here scrolls.
    ui->log->appendPlainText(line);
}

void MainWindow::render(std::shared_ptr<const GameSnapshot> snapshot)
{
    if(!snapshot)
        return;

    const auto now = std::chrono::steady_clock::now();

    // From the first snapshot rather than from process start: what is being
    // read off this column is the gap between frames, and a constant offset
    // only makes them harder to subtract by eye.
    if(!haveStarted)
    {
        started = now;
        haveStarted = true;
    }

    const auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(now - started);

    appendLine(snapshotlog::format(*snapshot, elapsed));

    // The sheet goes when the game moves on, for a player who did not ask to be
    // waited for. Guarded on the hold: a waited sheet must survive whatever else is
    // published.
    if(!holds.has(HoldReason::RoundSheet) && roundSheet->isVisible())
        hideRoundSheet();

    // The table and the log read the same frame, so a card in the wrong place
    // with the right card in the log is a layout bug. The fan goes with it,
    // disabled: a snapshot's hand has no legality.
    scene->setSnapshot(snapshot);
    hand->setPlayable(false);

    // The last trick, kept from the frame that finishes it. A hold lands at the
    // game's next pause, so a frame or two can still arrive under an open sheet;
    // it shows the trick they finish rather than one already gone by.
    lastTrick.observe(*snapshot);

    if(lastTrickSheet->isVisible())
        lastTrickSheet->showTrick(lastTrick.last(), snapshot->roundNumber);
}

// The game thread waits in makeBet() from here until onBidChosen(), for as long
// as the player takes. So the strip is a panel and not a QDialog: exec() would
// take the close button for that whole wait, and stop() would never be called.
void MainWindow::onBetRequested(BetPrompt prompt)
{
    appendLine(snapshotlog::format(prompt));

    activeBetPrompt = prompt;

    // Shown by the strip itself, which holds the prompt until onBidChosen() or the
    // game's end takes it back. No focus to give it: its digit keys are read on
    // this window, as the fan's are, wherever the keyboard is.
    bidStrip->setPrompt(prompt);
}

void MainWindow::onBidChosen(unsigned int bet)
{
    bidStrip->clearPrompt();

    // Null in a spectator game. A spectator raises no prompts, so this is
    // unreachable, and checked because the alternative is an unchecked
    // dereference.
    if(!controller.provider())
        return;

    // The promptId is the gate, not the hiding above: submit() drops an answer
    // naming any generation but the live one, so a stray click cannot answer the
    // next prompt.
    controller.provider()->submit(activeBetPrompt.promptId, bet);
}

// The engine waits in playCard() from here until onCardPicked().
void MainWindow::onCardRequested(PlayPrompt prompt)
{
    appendLine(snapshotlog::format(prompt));

    activePrompt = prompt;

    // The second source. Between turns render() draws this fan from the snapshot,
    // disabled; this redraw gives it legality and makes it clickable, and in a
    // blind round the backs are all there is to draw.
    hand->setPrompt(prompt);
    hand->setPlayable(true);

    // And the trick panel, which says why the dimmed cards are out: legality from
    // the prompt, the suit being followed from the frame it already holds.
    trickPanel->setPrompt(prompt);
}

void MainWindow::onCardPicked(std::size_t slot)
{
    // The window refuses an illegal slot too, though HandItem already does, so a new
    // road to onCardPicked() cannot skip the rule. `entries` is empty in a blind round,
    // where every slot is playable.
    if(!activePrompt.entries.empty() &&
       (slot >= activePrompt.entries.size() || !activePrompt.entries[slot].legal))
    {
        return;
    }

    // Never empty in a raised prompt, a blind round's included. Guarded because an
    // out-of-range read below would play a card nobody clicked.
    if(slot >= activePrompt.handIndex.size())
        return;

    hand->setPlayable(false);
    trickPanel->clearPrompt();

    if(!controller.provider())
        return;

    // Through handIndex, never the slot itself: the slot is a position in the fan,
    // and the engine wants one in the hand as it gave it. Submitting the slot would
    // play a different card, legally. submit() needs no signal: it takes only a mutex.
    controller.provider()->submit(activePrompt.promptId, activePrompt.handIndex[slot]);
}

void MainWindow::keyPressEvent(QKeyEvent* event)
{
    // A held key acts once. A bid and a played card are irrevocable, and their
    // digits are read here together: a 2 held to bid would repeat into the fan
    // once the card prompt arrived. Esc too, which would flicker the pause.
    if(event->isAutoRepeat())
    {
        QMainWindow::keyPressEvent(event);
        return;
    }

    // Esc closes the menu bar's sheet on top, or else raises the pause menu and
    // dismisses it again. Checked before the modifier guard and the digits: the
    // digit path subtracts Key_1 from whatever arrives.
    if(event->key() == Qt::Key_Escape)
    {
        if(openMenuSheet())
            hideMenuSheets();
        else
            setPauseMenuVisible(!pauseOverlay->isVisible());

        return;
    }

    // The table's keys are not live under the pause menu or a menu sheet. The sheet
    // takes the mouse by covering the table, but the digits are read here on the
    // window: a 3 pressed over the pause menu would play the third card.
    if(pauseOverlay->isVisible() || openMenuSheet())
    {
        QMainWindow::keyPressEvent(event);
        return;
    }

    // The bid's digits, while the strip is asking: zero-based, because a bid of
    // zero is a real bid. The strip's own rule decides (bidstrip::answerKey()),
    // modifiers included. The fan is never playable while the strip is up.
    if(bidStrip->isVisible())
    {
        const bidstrip::KeyAnswer answer =
            bidstrip::answerKey(event->key(), event->modifiers(), bidStrip->fields());

        switch(answer.kind)
        {
        case bidstrip::KeyAnswer::Kind::Bid:
            bidStrip->activate(answer.bet);
            return;

        // The struck-out bid's digit: ignored.
        case bidstrip::KeyAnswer::Kind::Refuse:
            return;

        case bidstrip::KeyAnswer::Kind::Pass:
            break;
        }
    }

    // Unmodified digits only: a played card is irrevocable, and Ctrl+1 belongs to
    // whatever the window binds it to. The keypad's own modifier is masked back
    // in, because keypad 1 is the same 1 to the person pressing it.
    if((event->modifiers() & ~Qt::KeypadModifier) != Qt::NoModifier)
    {
        QMainWindow::keyPressEvent(event);
        return;
    }

    // One-based: the leftmost card is 1.
    const int typed = event->key() - Qt::Key_1;

    if(typed < 0 || !hand)
    {
        QMainWindow::keyPressEvent(event);
        return;
    }

    // Asked of the fan, not re-decided here. isPlayable() is the rule the mouse
    // goes through, so a key cannot play a card a click would refuse.
    if(!hand->isPlayable(static_cast<std::size_t>(typed)))
    {
        QMainWindow::keyPressEvent(event);
        return;
    }

    // Through activate() rather than straight to onCardPicked(), so both roads
    // run the item's own rule and the fan can never be told about a play it did
    // not make.
    hand->activate(static_cast<std::size_t>(typed));
}

void MainWindow::onGameStopped()
{
    // Every ending clears the strip itself, as none can count on another running
    // after it: a strip left over a finished game is a live button whose click
    // would go to a provider with no engine.
    bidStrip->clearPrompt();
    hand->setPlayable(false);
    trickPanel->clearPrompt();

    appendLine(tr("-- stopped --"));

    switch(stopReason)
    {
    // The close this window started: closeEvent() has already accepted, and
    // calling close() again from here would re-enter it.
    case StopReason::WindowClosing:
        return;

    // The second stop this window causes. A backstop: abandonToMenu() purges its
    // gameStopped, and one that got through would otherwise close the application.
    case StopReason::ReturningToMenu:
        return;

    case StopReason::None:
        break;
    }

    // A stop from somewhere else. No such stop reaches here today, prepare()'s being
    // purged: kept so that the first that does is not left looking like a hang.
    close();
}

void MainWindow::onRoundScored(RoundResult result)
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

void MainWindow::onGameOver(std::vector<Standing> standings, std::vector<Standing> winners)
{
    // The sheet goes when the game does. On the final round of a waited game the
    // player is still looking at it when Continue releases the thread, and the
    // panel below would otherwise be raised behind it.
    hideRoundSheet();

    bidStrip->clearPrompt();
    hand->setPlayable(false);
    trickPanel->clearPrompt();

    appendLine(tr("-- game over --"));

    for(const Standing& row : standings)
    {
        // One arg() taking three, not three chained: a player who names
        // themselves "%3" would otherwise have their own name swallow the score
        // that follows it. Same reason as SnapshotLog.cpp's table entries.
        appendLine(tr("   %1. %2  %3")
                       .arg(QString::number(row.place),
                            QString::fromStdString(row.name),
                            QString::number(row.score)));
    }

    // The game is over but the table stays up: the final snapshot arrived before
    // this signal, so the game that ended is under the panel. Finished, not
    // NoGame: the pause must not open over it, since there is nothing to hold.
    tableState = TableState::Finished;
    updatePauseAction();

    gameOverPanel->showResult(standings, winners);
    showGameOverPanel();
}

void MainWindow::showFailure(QString what)
{
    // Neither onGameStopped() nor onGameOver() fires on this path, so the state
    // they move has to be moved here too - otherwise the pause menu is still
    // reachable on a game whose thread has already unwound.
    tableState = TableState::Finished;
    updatePauseAction();

    bidStrip->clearPrompt();
    hand->setPlayable(false);
    trickPanel->clearPrompt();

    appendLine(tr("-- the game thread failed: %1 --").arg(what));

    // The panel's failure face, so that this ending has a way on too: it is the
    // one a player is least able to guess their way out of. No standings and no
    // Play again, because there is nothing to show or to play again from.
    gameOverPanel->showFailure(what);
    showGameOverPanel();
}

void MainWindow::closeEvent(QCloseEvent* event)
{
    // Set first, before stop(). stop() ends the game, which produces
    // gameStopped, which reaches onGameStopped() - and that slot has to be able
    // to tell this close from one it should start itself.
    stopReason = StopReason::WindowClosing;

    // Ends the game and joins the thread. Idempotent, so ~MainWindow calling it
    // again costs nothing.
    controller.stop();

    event->accept();
}
