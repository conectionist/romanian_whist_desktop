#ifndef MAIN_WINDOW_H
#define MAIN_WINDOW_H

#include "core/GameSnapshot.h"
#include "engine/GameController.h"
#include "engine/Prompts.h"
#include "engine/RoundResult.h"
#include "paint/Theme.h"
#include "table/Motion.h"
#include "ui/LastTrick.h"
#include "ui/NewGameDialog.h"

#include <QMainWindow>
#include <QString>

#include <chrono>
#include <cstddef>
#include <memory>
#include <optional>
#include <vector>

QT_BEGIN_NAMESPACE
namespace Ui {
class MainWindow;
}
QT_END_NAMESPACE

QT_BEGIN_NAMESPACE
class QAction;
class QDockWidget;
class QStackedWidget;
QT_END_NAMESPACE

class BidStripItem;
class CardArtWindow;
class GameOverPanel;
class HandItem;
class HistorySheet;
class LastTrickSheet;
class MainMenuPage;
class MenuBar;
class Overlay;
class PauseOverlay;
class RoundSheet;
class RulesSheet;
class SettingsSheet;
class TableScene;
class TableView;
class TrickPanelItem;

// The window: the table, and the log behind View > Log. The two prompts are
// cached, because the engine waits in the provider until a click answers. The log
// and the table read the same snapshot in render(), so the log checks the table.
class MainWindow : public QMainWindow
{
    Q_OBJECT

public:
    explicit MainWindow(QWidget *parent = nullptr);
    ~MainWindow() override;

protected:
    // The digit keys: 1-8 play by position in the fan, as in the terminal client,
    // and 0-8 bid while the strip is up. Read on the window, the one place a play
    // key is read, and forwarded to the item's own rule for what is playable.
    void keyPressEvent(QKeyEvent* event) override;

    // Closing the window is what ends the game. Sets `closing` first, then
    // stops - see the flag below for why the order matters.
    void closeEvent(QCloseEvent* event) override;

    // Tab stays inside the sheet on top. Every widget's Tab comes up to here
    // unless something below takes it, so this also catches Tab from the menu bar
    // and the log.
    bool focusNextPrevChild(bool next) override;

    // A sheet's showing, for leaveTable(): when it covers a table no other sheet
    // already covers.
    bool eventFilter(QObject* watched, QEvent* event) override;


private slots:
    void render(std::shared_ptr<const GameSnapshot> snapshot);

    // Not connected to close() directly: closing the window calls stop(), which
    // produces gameStopped, and close() from here would re-enter closeEvent().
    // This forces the close only when the stop came from elsewhere (`closing`).
    void onGameStopped();

    void onGameOver(std::vector<romanian_whist::Standing> standings,
                    std::vector<romanian_whist::Standing> winners);

    // The run slot caught something. Neither onGameStopped() nor onGameOver()
    // fires on that path, so this is the only report the window gets.
    void showFailure(QString what);

    // The round sheet, from the round's result. The only slot in this window that
    // receives a round and not a frame.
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

    // The setup dialog, and the game it starts. From the menu bar that may
    // replace a running game, which prepare() stops and joins. A running game is
    // held while the dialog is up, and runs on if it is cancelled.
    void showNewGameDialog();

    // THE PAUSE, raised. Delegates to setPauseMenuVisible() below; it exists as
    // its own slot because that is what the menu bar's Exit connects to.
    void showPauseMenu();

    // Abandons the running game and returns to the main menu. The second stop
    // this window produces, and the reason `returningToMenu` exists.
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

    // Closes the menu sheet that is up, releasing its hold and giving the
    // keyboard back to what is beneath.
    void hideMenuSheets();

    // The table's corner buttons, as the menu bar's sheets: over whatever is
    // showing, holding a game in play while up. Round history also opens from the
    // round sheet and the standings, over them.
    void showHistory();
    void showLastTrick();

private:
    void appendLine(const QString& line);

    // The table, with the scoreboard, the trick panel and the corner buttons
    // pinned inside it.
    void buildTable();

    // Moves the .ui's log into a dock, hidden by default.
    void buildLogDock();

    // Builds the menu bar and installs it with setMenuWidget(). Must run after
    // buildLogDock(), which owns an action this adds to View. Never call
    // menuBar() after it: QMainWindow would make a QMenuBar and delete this bar.
    void buildMenuBar();

    // Shows the card-art window, creating it the first time. Parented to this
    // window with Qt::Window, so it is a top-level window that still dies with
    // its owner rather than outliving the client.
    void showCardArt();

    // The window's two pages. The menu is what the client opens on and what
    // abandoning a game returns to; the table is kept whole between games, not
    // rebuilt.
    void showMainMenu();
    void showTable();

    // Shows the pause menu and holds the game, or neither. The two are set here
    // together and nowhere else, so no caller can put them out of step.
    void setPauseMenuVisible(bool visible);

    // WHETHER THE PAUSE MENU MAY GO UP NOW: a game playing, and no round sheet
    // holding it. What setPauseMenuVisible() refuses on, and what Exit is greyed
    // by (updatePauseAction()).
    bool canPause() const;
    void updatePauseAction();

    // THE ONLY CALLER OF GameController::setPaused(). Two things can want a game
    // held now - the pause menu and the round sheet - and two callers writing
    // one flag is the defect setPauseMenuVisible() was shaped to prevent. See
    // the body.
    void applyHold();

    void showRoundSheet(const RoundResult& result);
    void hideRoundSheet();

    // Fills the history sheet from roundHistory and the table's names, without
    // opening it: showHistory() opens it, and a round scored under it refills it.
    void fillHistory();

    // THE MENU BAR'S SHEET THAT IS UP, one of menuSheets, or null. They open
    // over everything else and close back to it, as the mock-up's do, so
    // whatever raises itself while one is up puts it back on top
    // (keepMenuSheetOnTop()).
    Overlay* openMenuSheet() const;
    void keepMenuSheetOnTop();

    // Shows one of menuSheets over everything else, in place of any other, and
    // holds a game in play while it is up. Opening one over another, or over
    // itself, never lets the game go in between - see the body.
    void showMenuSheet(Overlay* sheet);

    // Hides every menu sheet and drops their hold, WITHOUT releasing the game:
    // the caller decides that - hideMenuSheets() by applyHold(), a stop by
    // ending the game.
    void dropMenuSheets();

    // Gives the keyboard to what is now on top: a sheet's default button, the table
    // while the bid strip asks, or else the page if what went had the keyboard.
    // Read that with holdsKeyboard() before the hide, which is when Qt moves it on.
    void restoreFocus(bool hadKeyboard);

    // The table lets go of the cursor when a sheet comes over it: the scene is
    // told the cursor has left, so nothing stays lit under the dim. Sent by
    // eventFilter(), once, and not for a sheet over another.
    void leaveTable();

    // Whether the keyboard is on `widget` or inside it. Null holds nothing.
    bool holdsKeyboard(const QWidget* widget) const;

    // THE SHEET THE KEYBOARD BELONGS TO, top first: Rules or Settings, the
    // pause menu, the game-over panel, or a round sheet that is holding the
    // game. Null when none is up - an unwaited round sheet asks for nothing.
    Overlay* activeOverlay() const;

    // Raises the game-over panel over the table it was filled from: for the two
    // endings, and after a New Game dialog the player cancelled. Fills nothing:
    // the panel keeps its face between a hide and a show.
    void showGameOverPanel();

    // Prepares the controller and starts a game. The window is reused whole, so it
    // first clears what belongs to the game that ended: the elapsed origin, the two
    // cached prompts, the bid strip, the fan, and every sheet and hold.
    void startGame(GameDeal deal,
                   std::optional<romanian_whist::Seat> humanSeat,
                   Pacing pacing);

    Ui::MainWindow *ui;

    // One palette, owned here and handed to everything, so no widget resolves the
    // system scheme for itself.
    Theme theme = Theme::light();

    // The table. Qt owns it through the widget tree, so these are handles rather
    // than ownership. The scoreboard and the trick panel are items in the scene.
    TableScene* scene = nullptr;
    TableView* table = nullptr;

    // The bid strip, on the felt and owned by the scene: a handle, as `hand` is,
    // for its second source, the prompt for your bid. Shown only while the engine
    // waits for one.
    BidStripItem* bidStrip = nullptr;

    // The trick panel in the table's top-left corner, where the game talks to
    // you. Owned by the scene; a handle, as `hand` is, for the same second
    // source.
    TrickPanelItem* trickPanel = nullptr;

    // The pause menu, a child of the stack rather than a page in it or a dialog
    // of its own - it covers whichever page is showing and dims it. Its
    // visibility and GameController's pause are one fact; see
    // setPauseMenuVisible().
    PauseOverlay* pauseOverlay = nullptr;

    // The menu bar, installed as the window's menu widget, and its items. Exit
    // raises the pause menu, whose Main menu is the way out.
    MenuBar* bar = nullptr;
    QAction* newGameAction = nullptr;
    QAction* settingsAction = nullptr;
    QAction* rulesAction = nullptr;
    QAction* exitAction = nullptr;

    // The game-over panel, the same shape as the pause menu: drawn over the final
    // state, which is why the last snapshot is published before gameOver is
    // emitted.
    GameOverPanel* gameOverPanel = nullptr;

    // The round sheet, raised over the round it reports.
    RoundSheet* roundSheet = nullptr;

    // The menu bar's Rules and Settings, the same arrangement again.
    RulesSheet* rulesSheet = nullptr;
    SettingsSheet* settingsSheet = nullptr;

    // The table's Round history and Last trick, the same arrangement again:
    // opened from its corner buttons, and the history from the round sheet and
    // the standings too.
    HistorySheet* historySheet = nullptr;
    LastTrickSheet* lastTrickSheet = nullptr;

    // EVERY SHEET THE MENU BAR AND THE CORNER BUTTONS OPEN, in one list, so that
    // one more is added here and nowhere else: showMenuSheet(), dropMenuSheets()
    // and openMenuSheet() all go through it.
    std::vector<Overlay*> menuSheets;

    // AND EVERY SHEET AT ALL, those and the pause menu, the round sheet and the
    // standings: the seven whose showing covers the table (eventFilter()).
    std::vector<Overlay*> sheets;

    // THE GAME'S ROUNDS SO FAR, one RoundResult each, as onRoundScored() delivers
    // them: the only record of what a round was worth, since the engine keeps
    // none (RoundResult.h). Here rather than on the bridge, which would be writing
    // it on the game thread for this one to read. Emptied by startGame().
    std::vector<RoundResult> roundHistory;

    // THE LAST TRICK FINISHED IN THE GAME, in whichever round, read off the frames
    // render() draws. Emptied by startGame(), and by nothing else: a new game's
    // round 1 has the old one's number.
    lasttrick::Tracker lastTrick;

    // THE FAN, owned by the scene rather than by this window - it is a
    // QGraphicsObject in the table, not a widget. Held as a handle because this
    // is what drives its second source: the snapshot reaches it through
    // TableScene, and the PROMPT reaches it from here.
    HandItem* hand = nullptr;

    // The prompt the strip is currently showing, held by value. The answer comes
    // whenever the player clicks, and its promptId, not the widget being hidden,
    // is what gates a stale submission.
    BetPrompt activeBetPrompt;

    // The play-side twin: the promptId and handIndex have to survive until the
    // player clicks. Never read them from a snapshot, whose hand carries no
    // legality and is empty in a blind round.
    PlayPrompt activePrompt;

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

    // Holds the .ui's log widget from buildLogDock() onward.
    QDockWidget* logDock = nullptr;

    // Null until View > Card art is first chosen. Qt owns it through the parent,
    // so this is a handle for raising the existing window rather than opening a
    // second one - not an ownership claim.
    CardArtWindow* cardArt = nullptr;

    // Zero until the first snapshot arrives, which is what the log's elapsed
    // column is measured from. Cleared by startGame() above.
    std::chrono::steady_clock::time_point started;
    bool haveStarted = false;

    // Set by closeEvent() before it stops the game, so onGameStopped() can tell
    // a stop it caused from one it did not.
    bool closing = false;

    // Its twin, set by abandonToMenu() before its stop and read in the same
    // place: without it, abandoning a game to the main menu closes the
    // application. Cleared by startGame(), so it is true for exactly one stop.
    bool returningToMenu = false;

    // THE REASONS A GAME CAN BE HELD, kept apart so that releasing one does not
    // release the other. applyHold() is what turns them into the single flag
    // GameBridge owns.
    bool pauseMenuHolding = false;
    bool roundSheetHolding = false;

    // Two more: the setup dialog, opened from the menu bar over a game still
    // running, and the bar's Rules and Settings sheets. The bots wait while you
    // read.
    bool dialogHolding = false;
    bool sheetHolding = false;

    // What the table is showing. "Is there a game to hold" and "has a game ended"
    // are different questions: Playing answers the first, Finished the second,
    // and NoGame is the menu page. The pause menu asks for Playing exactly.
    enum class TableState
    {
        NoGame,
        Playing,
        Finished
    };

    TableState tableState = TableState::NoGame;

    // DECLARED LAST, so it is destroyed FIRST: ~GameController joins the game
    // thread, and that has to happen before the widgets its slots write to are
    // gone. ~MainWindow stops it explicitly as well, because the destructor
    // BODY runs before any member is destroyed - deleting `ui` there would
    // otherwise outrun the join.
    GameController controller;
};
#endif // MAIN_WINDOW_H
