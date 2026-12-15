#include "MainWindow.h"
#include "ui_MainWindow.h"

#include "paint/Theme.h"
#include "table/BidStripItem.h"
#include "table/HandItem.h"
#include "table/TableButtonItem.h"
#include "table/TableScene.h"
#include "table/TableView.h"
#include "table/TrickPanelItem.h"
#include "tutorial/Coach.h"
#include "tutorial/Lesson.h"
#include "tutorial/TutorialDeal.h"
#include "ui/CoachLayer.h"
#include "ui/CoachTargets.h"
#include "ui/GameTimer.h"
#include "ui/LogDock.h"
#include "ui/MainMenuPage.h"
#include "ui/NewGameDialog.h"
#include "ui/OverlayStack.h"
#include "ui/WindowMenus.h"

#include <romanian_whist/GameEngine.h>

#include <QCloseEvent>
#include <QGuiApplication>
#include <QKeyEvent>
#include <QPainter>
#include <QStackedWidget>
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

// The window dimmed behind the New Game dialog, as the table is under a sheet, so that
// the dark dialog does not stand on the bright plaque or felt. Over the menu bar too.
class Dim : public QWidget
{
public:
    Dim(QWidget* window, const QColor& _colour) : QWidget(window), colour(_colour)
    {
        setObjectName("newGameDim");
        setGeometry(window->rect());
        window->installEventFilter(this);
        raise();
        show();
    }

protected:
    bool eventFilter(QObject* watched, QEvent* event) override
    {
        if(event->type() == QEvent::Resize)
            setGeometry(parentWidget()->rect());

        return QWidget::eventFilter(watched, event);
    }

    void paintEvent(QPaintEvent*) override
    {
        QPainter painter(this);
        painter.fillRect(rect(), colour);
    }

private:
    QColor colour;
};
}

MainWindow::MainWindow(QWidget* parent) : QMainWindow(parent), ui(new Ui::MainWindow)
{
    ui->setupUi(this);

    // To the controller, never to the bridge, which is per-game: prepare() destroys
    // it. Once, before any game: the first snapshot is published from inside
    // GameEngine::start(), before run() is entered.
    connect(&controller, &GameController::stateChanged, this, &MainWindow::render);
    connect(&controller, &GameController::gameStopped, this, &MainWindow::onGameStopped);
    connect(&controller, &GameController::gameOver, this, &MainWindow::onGameOver);
    connect(&controller, &GameController::gameFailed, this, &MainWindow::showFailure);

    connect(&controller, &GameController::roundScored, this, &MainWindow::onRoundScored);

    // The tutorial's coach hears every step the stepped game holds at.
    connect(&controller, &GameController::stepReached, this, [this](GameStep step)
    {
        if(coach)
            coach->gameStep(step);
    });

    // The game holds at a Forehead round's start until the notice's "OK", and says when, so
    // that the notice is up exactly while the game waits for it.
    controller.setHoldsForeheadRounds(true);
    connect(&controller, &GameController::foreheadRoundHeld, this, &MainWindow::showForeheadNotice);

    // The two prompts. They and the round's result carry types main() registered
    // as metatypes: an unregistered one is dropped with a line on stderr and no
    // crash, which reads as the game hanging on your turn.
    connect(&controller, &GameController::betRequested, this, &MainWindow::onBetRequested);
    connect(&controller, &GameController::cardRequested, this, &MainWindow::onCardRequested);

    // The title lives in MainWindow.ui, not here. Setting it in both puts a
    // string in the translation catalogue that no one can ever see the effect of
    // translating, because whichever runs second wins.

    buildTable();

    log = new LogDock(ui->log, this);

    addDockWidget(Qt::BottomDockWidgetArea, log);

    // Hidden by default: it is a diagnostic, not part of the game's window.
    log->hide();

    menus = new WindowMenus(this, log->toggleViewAction(), theme);

    connect(menus, &WindowMenus::newGameRequested, this, &MainWindow::showNewGameDialog);

    // Through closeEvent(), as the menu page's Quit, so a game in play is stopped first.
    connect(menus, &WindowMenus::quitRequested, this, &MainWindow::close);

    connect(menus, &WindowMenus::pauseRequested, overlays, &OverlayStack::showPauseMenu);
    connect(overlays, &OverlayStack::canPauseChanged, menus, &WindowMenus::setPauseEnabled);

    connect(menus, &WindowMenus::settingsRequested, this, &MainWindow::showSettings);
    connect(menus, &WindowMenus::rulesRequested, this, &MainWindow::showRules);

    connect(menus, &WindowMenus::keyboardLeftBehind, this,
            [this] { overlays->restoreFocus(true); });

    menus->setPauseEnabled(overlays->canPause());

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
    connect(scene, &TableScene::foreheadNoticeAccepted, this,
            &MainWindow::onForeheadNoticeAccepted);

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
    connect(menuPage, &MainMenuPage::tutorialRequested, this, &MainWindow::startTutorial);

    // close() and not qApp->quit(), so Quit goes through closeEvent() and
    // therefore through stop(), as closing the window does. No game is running
    // when this button is reachable, so the stop is a no-op.
    connect(menuPage, &MainMenuPage::quitRequested, this, &MainWindow::close);

    pages = new QStackedWidget(this);
    pages->addWidget(menuPage);
    pages->addWidget(table);

    setCentralWidget(pages);

    overlays = new OverlayStack(pages, menuPage, table, scene, theme, this);

    connect(scene->historyButton(), &TableButtonItem::clicked, overlays,
            &OverlayStack::showHistory);
    connect(scene->lastTrickButton(), &TableButtonItem::clicked, overlays,
            &OverlayStack::showLastTrick);

    connect(overlays, &OverlayStack::lastTrickShown, this, [this]
    {
        if(coach)
            coach->lastTrickShown();
    });

    // The coach's bubble goes where the table now is.
    connect(table, &TableView::fitted, this, [this]
    {
        if(coachLayer)
            coachLayer->relocate();
    });
    connect(scene, &TableScene::motionSettled, this, &MainWindow::onMotionSettled);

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
    // The lesson is the game's to finish: only its last step, a click on New Game, comes here.
    if(coach && !coach->isOver())
        return;

    endTutorial();

    NewGameDialog dialog(lastConfig, this, theme);
    const Dim dim(this, theme.table.scrim);

    // On the menu page it covers the plaque, where the window's centre would leave
    // the plaque's bright green round it.
    if(pages->currentWidget() == menuPage)
        dialog.openAround(menuPage->mapToGlobal(menuPage->logoRect().center()));

    overlays->openingDialog();

    const bool accepted = dialog.exec() == QDialog::Accepted;

    overlays->dialogClosed(accepted);

    if(!accepted)
        return;

    lastConfig = dialog.config();

    // A fresh deal every time, never a stashed one: it is move-only and spent by
    // the move into start().
    startGame(newgame::buildDeal(lastConfig), newgame::humanSeatOf(lastConfig),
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
    // The coach's layer is over the sheets too, so its buttons are asked first and keep the Tab.
    if(coachLayer && coachLayer->focusNextInside(next))
        return true;

    if(overlays->focusNextInside(next))
        return true;

    return QMainWindow::focusNextPrevChild(next);
}

void MainWindow::abandonToMenu()
{
    // The keyboard was on the coach's layer, which goes with the lesson.
    const bool wasLesson = coach != nullptr;

    endTutorial();

    // Whether the keyboard is on what goes, read before anything goes, so it can be given to
    // the menu page: hiding the button that had it would hand it to the next widget in the
    // window's Tab order, the menu bar's File.
    const bool hadKeyboard = overlays->hasKeyboard() || wasLesson;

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
    dropForeheadNotice();
    bidStrip->clearPrompt();
    hand->setPlayable(false);
    trickPanel->clearPrompt();

    overlays->setTableState(OverlayStack::TableState::NoGame);
    menus->gameTimer()->clear();
    showMainMenu();

    overlays->restoreFocus(hadKeyboard);
}

void MainWindow::startGame(GameDeal deal, std::optional<Seat> humanSeat, Pacing pacing,
                           std::vector<QString> lesson)
{
    // A lesson ends with the game it was teaching.
    endTutorial();

    log->newGame();

    // Everything below belongs to the game that ended: the window is reused
    // whole. The cached prompts matter most: their promptId is of a provider
    // prepare() is about to destroy, and the fan would redraw from one.
    activeBetPrompt = BetPrompt{};
    activePrompt = PlayPrompt{};

    dropForeheadNotice();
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

    // Every start says what kind of game it is: the lesson is stepped and shows the others' cards,
    // and no other game does.
    controller.setStepped(!lesson.empty());
    controller.setOpenHands(!lesson.empty());

    // A lesson is not timed.
    if(!lesson.empty())
    {
        beginTutorial(std::move(lesson));
        menus->gameTimer()->clear();
    }
    else
    {
        menus->gameTimer()->start();
    }

    // The seat decides three things at once: GameBridge stamps it onto every
    // snapshot as humanSeat, GameController builds a QtMoveProvider for it, and
    // delayOf() picks the beat by it.
    controller.prepare(humanSeat, pacing);
    // Nothing between prepare() and here may run an event loop that lets input through:
    // a New Game chosen in that gap would prepare() and start() its own game, and this
    // start() would then find the thread running.
    controller.start(std::move(deal));
}

void MainWindow::startTutorial()
{
    // Your gender picks your face, and so does a fixed deal, as it does in any game. Nothing else
    // of lastConfig is read: it is the next real game's and stays as the player left it.
    GameDeal deal = tutorial::buildDeal(lastConfig.human.gender, lastConfig.shuffleSeed);

    std::vector<QString> names;

    for(const PlayerProfile& profile : deal.profiles)
        names.push_back(QString::fromStdString(profile.name));

    // The round sheet waits for Continue whatever Settings say, which is the lesson's last
    // click but one.
    Pacing pacing;
    pacing.waitAfterEachRound = true;

    startGame(std::move(deal), Seat{ tutorial::kHumanSeat }, pacing, std::move(names));
}

void MainWindow::beginTutorial(std::vector<QString> names)
{
    coach = new tutorial::Coach(std::move(names), this);

    coachLayer = new CoachLayer(this);
    coachLayer->setTheme(theme.table);

    const CoachTargets targets(this, table, scene);
    coachLayer->setLocator([targets](const tutorial::Spot& spot) { return targets.locate(spot); },
                           [targets] { return targets.surroundings(); });

    connect(coach, &tutorial::Coach::stepShown, coachLayer, &CoachLayer::showStep);
    connect(coach, &tutorial::Coach::stepHidden, coachLayer, &CoachLayer::clear);
    connect(coach, &tutorial::Coach::releaseRequested, this,
            [this] { static_cast<void>(controller.releaseStep()); });
    connect(coach, &tutorial::Coach::leaveRequested, this, &MainWindow::abandonToMenu);

    connect(coachLayer, &CoachLayer::nextClicked, coach, &tutorial::Coach::next);
    connect(coachLayer, &CoachLayer::leaveClicked, coach, &tutorial::Coach::leave);

    // The sheets ask the coach before acting on a press, so that the one the lesson wants is the
    // only one that does anything.
    overlays->setLesson([this](tutorial::Ending ending) { return coach && coach->take(ending); });
    menus->setLocked(true);

    // The steps that speak of the score table and the trick panel need them open.
    scene->holdPanelsOpen(true);
}

void MainWindow::endTutorial()
{
    if(!coach)
        return;

    overlays->setLesson({});
    menus->setLocked(false);
    scene->holdPanelsOpen(false);

    // Hidden at once, so it takes no more of the mouse; deleted later, because this may be called
    // from its own button's click.
    coachLayer->hide();
    coachLayer->deleteLater();
    coach->deleteLater();

    coachLayer = nullptr;
    coach = nullptr;
}

void MainWindow::onMotionSettled()
{
    if(coach)
        coach->motion(scene->isMoving());
}

MainWindow::~MainWindow()
{
    // Joins the game thread first, before `ui` is deleted and whatever order the members
    // are declared in: no part of the window goes while a game still runs.
    controller.stop();

    delete ui;
}

void MainWindow::render(std::shared_ptr<const GameSnapshot> snapshot)
{
    if(!snapshot)
        return;

    log->frame(*snapshot);

    overlays->dropUnwaitedRoundSheet();

    // The table and the log read the same frame, so a card in the wrong place
    // with the right card in the log is a layout bug. The fan goes with it,
    // disabled: a snapshot's hand has no legality.
    scene->setSnapshot(snapshot);
    hand->setPlayable(false);

    overlays->trickObserved(*snapshot);

    // A card a frame sends flying is in the air from here until it lands.
    if(coach)
        coach->motion(scene->isMoving());
}

void MainWindow::showForeheadNotice()
{
    foreheadNoticeUp = true;
    scene->showForeheadNotice(true);
    overlays->setForeheadNotice(true);
}

void MainWindow::dropForeheadNotice()
{
    if(!foreheadNoticeUp)
        return;

    foreheadNoticeUp = false;
    scene->showForeheadNotice(false);
    overlays->setForeheadNotice(false);
}

void MainWindow::onForeheadNoticeAccepted()
{
    dropForeheadNotice();
    controller.releaseForeheadRound();
}

// The game thread waits in makeBet() from here until onBidChosen(), for as long
// as the player takes. So the strip is a panel and not a QDialog: exec() would
// take the close button for that whole wait, and stop() would never be called.
void MainWindow::onBetRequested(BetPrompt prompt)
{
    log->prompt(prompt);

    activeBetPrompt = prompt;

    // Shown by the strip itself, which holds the prompt until onBidChosen() or the
    // game's end takes it back. No focus to give it: its digit keys are read on
    // this window, as the fan's are, wherever the keyboard is.
    bidStrip->setPrompt(prompt);

    if(coach)
        coach->betPrompted();
}

void MainWindow::onBidChosen(unsigned int bet)
{
    // The lesson wants one bid, and asks for no other.
    if(coach && !coach->takeBid(bet))
        return;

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
    log->prompt(prompt);

    activePrompt = prompt;

    // The second source. Between turns render() draws this fan from the snapshot,
    // disabled; this redraw gives it legality and makes it clickable, and in a
    // blind round the backs are all there is to draw.
    hand->setPrompt(prompt);
    hand->setPlayable(true);

    // And the trick panel, which says why the dimmed cards are out: legality from
    // the prompt, the suit being followed from the frame it already holds.
    trickPanel->setPrompt(prompt);

    if(coach)
        coach->cardPrompted(prompt);
}

void MainWindow::onCardPicked(std::size_t slot)
{
    // The window refuses an illegal slot too, though HandItem already does, so a new
    // road to onCardPicked() cannot skip the rule. `entries` is empty in a blind round,
    // where every slot is playable.
    if(!activePrompt.entries.empty()
       && (slot >= activePrompt.entries.size() || !activePrompt.entries[slot].legal))
    {
        return;
    }

    // Never empty in a raised prompt, a blind round's included. Guarded because an
    // out-of-range read below would play a card nobody clicked.
    if(slot >= activePrompt.handIndex.size())
        return;

    // The lesson wants one card, and asks for no other. A blind round has no entries to name.
    if(coach && (activePrompt.entries.empty() || !coach->takeCard(activePrompt.entries[slot].card)))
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

    // The Forehead notice's "OK", by Enter or Space.
    if(foreheadNoticeUp)
    {
        const int key = event->key();

        if(key == Qt::Key_Return || key == Qt::Key_Enter || key == Qt::Key_Space)
        {
            onForeheadNoticeAccepted();
            return;
        }
    }

    // The bid's digits, while the strip is asking: zero-based, because a bid of
    // zero is a real bid. The strip's own rule decides (bidstrip::answerKey()),
    // modifiers included. The fan is never playable while the strip is up.
    if(bidStrip->isVisible())
    {
        const bidstrip::KeyAnswer answer = bidstrip::answerKey(event->key(), event->modifiers(),
                                                               bidStrip->fields());

        switch(answer.kind)
        {
        case bidstrip::KeyAnswer::Kind::Bid: bidStrip->activate(answer.bet); return;

        // The struck-out bid's digit: ignored.
        case bidstrip::KeyAnswer::Kind::Refuse: return;

        case bidstrip::KeyAnswer::Kind::Pass: break;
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
    dropForeheadNotice();
    bidStrip->clearPrompt();
    hand->setPlayable(false);
    trickPanel->clearPrompt();

    log->stopped();

    switch(stopReason)
    {
    // The close this window started: closeEvent() has already accepted, and
    // calling close() again from here would re-enter it.
    case StopReason::WindowClosing:

    // The second stop this window causes. A backstop: abandonToMenu() purges its
    // gameStopped, and one that got through would otherwise close the application.
    case StopReason::ReturningToMenu: return;

    case StopReason::None: break;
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

    dropForeheadNotice();
    bidStrip->clearPrompt();
    hand->setPlayable(false);
    trickPanel->clearPrompt();

    log->gameOver(standings);

    // The game is over but the table stays up: the final snapshot arrived before
    // this signal, so the game that ended is under the panel. Finished, not
    // NoGame: the pause must not open over it, since there is nothing to hold.
    overlays->setTableState(OverlayStack::TableState::Finished);

    // Frozen at the total, which stays readable above the standings. The lesson never started it.
    menus->gameTimer()->stop();

    overlays->showStandings(standings, winners, coach != nullptr);
}

void MainWindow::showFailure(QString what)
{
    // A lesson that failed is over: the panel must work as after any failed game, and under the
    // coach's layer its buttons are refused and the menus stay locked.
    endTutorial();

    // Neither onGameStopped() nor onGameOver() fires on this path, so the state
    // they move has to be moved here too - otherwise the pause menu is still
    // reachable on a game whose thread has already unwound.
    overlays->setTableState(OverlayStack::TableState::Finished);

    menus->gameTimer()->stop();

    dropForeheadNotice();
    bidStrip->clearPrompt();
    hand->setPlayable(false);
    trickPanel->clearPrompt();

    log->failed(what);

    overlays->showFailure(what);
}

void MainWindow::closeEvent(QCloseEvent* event)
{
    // Set first, before stop(). stop() ends the game, which can produce
    // gameStopped, which reaches onGameStopped() - and that slot has to be able
    // to tell this close from one it should start itself.
    stopReason = StopReason::WindowClosing;

    // Ends the game and joins the thread. Idempotent, so ~MainWindow calling it
    // again costs nothing.
    controller.stop();

    event->accept();
}
