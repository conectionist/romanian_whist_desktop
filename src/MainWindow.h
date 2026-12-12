#ifndef MAIN_WINDOW_H
#define MAIN_WINDOW_H

#include "core/GameSnapshot.h"
#include "engine/GameController.h"
#include "engine/Prompts.h"
#include "engine/RoundResult.h"
#include "paint/Theme.h"
#include "table/Motion.h"
#include "ui/NewGameDialog.h"

#include <QMainWindow>
#include <QString>

#include <cstddef>
#include <memory>
#include <optional>
#include <vector>

QT_BEGIN_NAMESPACE
namespace Ui
{
class MainWindow;
}
QT_END_NAMESPACE

QT_BEGIN_NAMESPACE
class QStackedWidget;
QT_END_NAMESPACE

class BidStripItem;
class CoachLayer;
class HandItem;
class LogDock;
class MainMenuPage;
class OverlayStack;
class TableScene;
class TableView;
class TrickPanelItem;
class WindowMenus;

namespace tutorial
{
class Coach;
}

// The window: the table with its sheets, the menu bar and the log, joined to the game's
// controller. The two prompts are cached, because the engine waits in the provider until a
// click answers. The log and the table read the same snapshot, so the log checks the table.
class MainWindow : public QMainWindow
{
    Q_OBJECT

public:
    explicit MainWindow(QWidget* parent = nullptr);
    ~MainWindow() override;

protected:
    // The digit keys: 1-8 play by position in the fan, as in the terminal client,
    // and 0-8 bid while the strip is up. Read on the window, the one place a play
    // key is read, and forwarded to the item's own rule for what is playable.
    void keyPressEvent(QKeyEvent* event) override;

    // Closing the window ends the game. Sets `stopReason` first, then stops, so that
    // onGameStopped() does not close the window a second time.
    void closeEvent(QCloseEvent* event) override;

    // Tab stays inside the coach's bubble while a lesson runs, else inside the sheet on top.
    // Every widget's Tab comes up to here unless something below takes it, so this also
    // catches Tab from the menu bar and the log.
    bool focusNextPrevChild(bool next) override;

private slots:
    void render(std::shared_ptr<const GameSnapshot> snapshot);

    // Not connected to close() directly: closing the window calls stop(), which can produce
    // gameStopped, and close() from here would re-enter closeEvent(). So it forces the close
    // only when the stop came from elsewhere (`stopReason` is `StopReason::None`).
    void onGameStopped();

    void onGameOver(std::vector<romanian_whist::Standing> standings,
                    std::vector<romanian_whist::Standing> winners);

    // The run slot caught something. Neither onGameStopped() nor onGameOver()
    // fires on that path, so this is the only report the window gets.
    void showFailure(QString what);

    // The round, passed on to the overlays. A slot of this window because a test delivers
    // a round to it by name.
    void onRoundScored(RoundResult result);

    // The engine waits in the provider from either of these until its answer,
    // which is as long as the player takes. Both cache their prompt, because the
    // answer arrives from a click. The cached promptId gates a stale submission.
    void onBetRequested(BetPrompt prompt);
    void onCardRequested(PlayPrompt prompt);

    // A card in the fan was clicked, or a digit was pressed. Answers the prompt
    // cached by onCardRequested(), through the one mapping that decides whether
    // the card played is the card clicked.
    void onCardPicked(std::size_t slot);

    // A bid on the strip was clicked, or its digit was pressed. Answers the
    // prompt cached by onBetRequested().
    void onBidChosen(unsigned int bet);

    // The Forehead notice's "OK": the notice goes and the game, held for it, goes on.
    void onForeheadNoticeAccepted();

    // The menu page's Tutorial: the lesson's one round, played by the coach's rules. It leaves
    // lastConfig as it is.
    void startTutorial();

    // The cards in the air have landed: the coach, which waits for the table, asks again.
    void onMotionSettled();

    // The setup dialog, and the game it starts. From the menu bar that may
    // replace a running game, which prepare() stops and joins. A running game is
    // held while the dialog is up, and runs on if it is cancelled.
    void showNewGameDialog();

    // Abandons the running game and returns to the main menu. The second stop
    // this window produces, and the reason `StopReason::ReturningToMenu` exists.
    void abandonToMenu();

    // The menu bar's Rules: the sheet for the game lastConfig deals, over
    // whatever is showing, holding a running game while it is up.
    void showRules();

    // The menu bar's Settings, the same way, opened on lastConfig's pace.
    void showSettings();

    // A control on the Settings sheet moved. Written into lastConfig, which the
    // next New Game opens on, and into the game in play. The animations' pace
    // goes to the table and is held apart: it is not a property of a game.
    void applySettings(int botSpeed, bool waitAfterEachRound, motion::Pace animations);

private:
    // The table, with the scoreboard, the trick panel and the corner buttons
    // pinned inside it.
    void buildTable();

    // The window's two pages. The menu is what the client opens on and what
    // abandoning a game returns to; the table is kept whole between games, not
    // rebuilt.
    void showMainMenu();
    void showTable();

    // The Forehead notice, at the start of each Forehead round you play in, while the game
    // waits for its "OK"; and taken down, with the window's hold for it.
    void showForeheadNotice();
    void dropForeheadNotice();

    // Prepares the controller and starts a game. The window is reused whole, so it first
    // clears what belongs to the game that ended. `lesson` names the tutorial's seats and is
    // empty for any other game, which is neither stepped nor shows other players' cards.
    void startGame(GameDeal deal, std::optional<romanian_whist::Seat> humanSeat, Pacing pacing,
                   std::vector<QString> lesson = {});

    // The coach and the layer that shows what it says, for the game started as a lesson; and
    // their end, which gives the window back to the player: the sheets, the menu bar and the
    // keyboard. Ending one that is not running does nothing.
    void beginTutorial(std::vector<QString> names);
    void endTutorial();

    Ui::MainWindow* ui;

    // One palette, owned here and handed to everything, so no widget resolves the
    // system scheme for itself.
    Theme theme = Theme::light();

    // The table. Qt owns it through the widget tree, so these are handles. The
    // scoreboard and the trick panel are items in the scene.
    TableScene* scene = nullptr;
    TableView* table = nullptr;

    // The bid strip, owned by the scene: a handle for its second source, the prompt
    // for your bid. Shown only while the engine waits for one.
    BidStripItem* bidStrip = nullptr;

    // The trick panel, owned by the scene: a handle for its second source, the prompt
    // for your card.
    TrickPanelItem* trickPanel = nullptr;

    // The sheets over the pages, with their holds on the game. Qt owns it through the
    // window, so this is a handle.
    OverlayStack* overlays = nullptr;

    // The log, hidden by default, and what builds the menu bar and turns its rows into
    // signals. Qt owns both through the window, so these are handles.
    LogDock* log = nullptr;
    WindowMenus* menus = nullptr;

    // The fan, owned by the scene. A handle for its second source: the snapshot
    // reaches it through TableScene, and the prompt from here.
    HandItem* hand = nullptr;

    // The prompt the strip is currently showing, held by value. The answer comes
    // whenever the player clicks, and its promptId, not the widget being hidden,
    // is what gates a stale submission.
    BetPrompt activeBetPrompt;

    // The play-side twin: the promptId and handIndex have to survive until the
    // player clicks. Never read them from a snapshot, whose hand carries no
    // legality and is empty in a blind round.
    PlayPrompt activePrompt;

    bool foreheadNoticeUp = false;

    // The tutorial, while one is running. Qt owns both through the window.
    tutorial::Coach* coach = nullptr;
    CoachLayer* coachLayer = nullptr;

    // The window's two pages. Page 0 is the menu and page 1 the table composite
    // buildTable() assembles.
    QStackedWidget* pages = nullptr;
    MainMenuPage* menuPage = nullptr;

    // What the last game was dealt from, so New Game pre-fills with it. In memory
    // only. Settings writes its bot speed and round wait here as they change, so
    // the next game opens on them.
    newgame::Config lastConfig = newgame::defaults();

    // How much the table moves: Settings' "Card animations", in memory like the
    // rest. The mock-up's own lengths until a player changes them.
    motion::Pace animationPace = motion::defaultPace;

    // Why the game was last stopped, set before the stop so onGameStopped() can tell
    // a stop this window caused from one it did not. Cleared by startGame().
    enum class StopReason
    {
        None,
        WindowClosing,
        ReturningToMenu
    };

    StopReason stopReason = StopReason::None;

    // Declared last, so it is destroyed first: ~GameController joins the game thread
    // before the widgets its slots write to are gone.
    GameController controller;
};
#endif // MAIN_WINDOW_H
