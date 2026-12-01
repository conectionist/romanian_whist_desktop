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
#include "ui/MainMenuPage.h"
#include "ui/DropdownMenu.h"
#include "ui/MenuBar.h"
#include "ui/NewGameDialog.h"
#include "ui/OverlayStack.h"
#include "ui/SnapshotLog.h"

#include <romanian_whist/GameEngine.h>

#include <QCloseEvent>
#include <QKeyEvent>
#include <QDockWidget>
#include <QGuiApplication>
#include <QMenu>
#include <QPlainTextEdit>
#include <QStackedWidget>
#include <QShortcut>
#include <QStyleHints>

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

    overlays = new OverlayStack(pages, menuPage, table, scene, theme, this);

    connect(scene->historyButton(), &TableButtonItem::clicked, overlays, &OverlayStack::showHistory);
    connect(scene->lastTrickButton(), &TableButtonItem::clicked, overlays, &OverlayStack::showLastTrick);

    connect(overlays, &OverlayStack::holdChanged, &controller, &GameController::setPaused);
    connect(overlays, &OverlayStack::settingsChanged, this, &MainWindow::applySettings);

    // The same abandonToMenu() from the pause menu and the standings. A game that finished
    // needs nothing added: stop() is idempotent, and no gameStopped follows a gameOver for
    // `stopReason` to catch.
    connect(overlays, &OverlayStack::mainMenuRequested, this, &MainWindow::abandonToMenu);

    // Play again reopens the setup dialog on lastConfig: showNewGameDialog()
    // takes the standings down while it is open and puts them back if it is cancelled.
    connect(overlays, &OverlayStack::playAgainRequested, this, &MainWindow::showNewGameDialog);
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

    overlays->openingDialog();

    const bool accepted = dialog.exec() == QDialog::Accepted;

    overlays->dialogClosed(accepted);

    if(!accepted)
        return;

    lastConfig = dialog.config();

    // A fresh deal every time, never a stashed one: it is move-only and spent by
    // the move into start().
    startGame(newgame::buildDeal(lastConfig),
              newgame::humanSeatOf(lastConfig),
              pacingOf(lastConfig));
}

void MainWindow::showRules()
{
    overlays->showRules(lastConfig);
}

void MainWindow::showSettings()
{
    // The pace changes the moment the slider moves, so the bots take it up as
    // soon as the sheet is closed.
    overlays->showSettings(lastConfig.botSpeed, lastConfig.waitAfterEachRound, animationPace);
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

    if(overlays->tableState() != OverlayStack::TableState::Playing)
        return;

    // And for this one. The bridge reads the wait as each round is scored, and
    // tells the window what it read (RoundResult::held).
    controller.setPacing(pacingOf(lastConfig));
}

bool MainWindow::focusNextPrevChild(bool next)
{
    if(overlays->focusNextInside(next))
        return true;

    return QMainWindow::focusNextPrevChild(next);
}

void MainWindow::abandonToMenu()
{
    // Whether the keyboard is on what goes, read before anything goes, so it can be given to
    // the menu page: hiding the button that had it would hand it to the next widget in the
    // window's Tab order, the menu bar's File.
    const bool hadKeyboard = overlays->hasKeyboard();

    overlays->closeForMenu();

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

    overlays->setTableState(OverlayStack::TableState::NoGame);
    showMainMenu();

    overlays->restoreFocus(hadKeyboard);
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
    connect(pauseAction, &QAction::triggered, overlays, &OverlayStack::showPauseMenu);
    connect(overlays, &OverlayStack::canPauseChanged, pauseAction, &QAction::setEnabled);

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
            overlays->restoreFocus(true);
    });

    pauseAction->setEnabled(overlays->canPause());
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

    // And every sheet, hold and record of the game that ended.
    overlays->clearForNewGame();

    stopReason = StopReason::None;
    overlays->setTableState(OverlayStack::TableState::Playing);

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

    overlays->dropUnwaitedRoundSheet();

    // The table and the log read the same frame, so a card in the wrong place
    // with the right card in the log is a layout bug. The fan goes with it,
    // disabled: a snapshot's hand has no legality.
    scene->setSnapshot(snapshot);
    hand->setPlayable(false);

    overlays->trickObserved(*snapshot);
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

    // Esc is checked before the modifier guard and the digits: the digit path
    // subtracts Key_1 from whatever arrives.
    if(event->key() == Qt::Key_Escape)
    {
        overlays->escape();
        return;
    }

    // The table's keys are not live under the pause menu or a menu sheet. The sheet
    // takes the mouse by covering the table, but the digits are read here on the
    // window: a 3 pressed over the pause menu would play the third card.
    if(overlays->coversTable())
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
    overlays->roundScored(result);
}

void MainWindow::onGameOver(std::vector<Standing> standings, std::vector<Standing> winners)
{
    // The sheet goes when the game does. On the final round of a waited game the
    // player is still looking at it when Continue releases the thread, and the
    // panel below would otherwise be raised behind it.
    overlays->hideRoundSheet();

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
    overlays->setTableState(OverlayStack::TableState::Finished);

    overlays->showStandings(standings, winners);
}

void MainWindow::showFailure(QString what)
{
    // Neither onGameStopped() nor onGameOver() fires on this path, so the state
    // they move has to be moved here too - otherwise the pause menu is still
    // reachable on a game whose thread has already unwound.
    overlays->setTableState(OverlayStack::TableState::Finished);

    bidStrip->clearPrompt();
    hand->setPlayable(false);
    trickPanel->clearPrompt();

    appendLine(tr("-- the game thread failed: %1 --").arg(what));

    overlays->showFailure(what);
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
