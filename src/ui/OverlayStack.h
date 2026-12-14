#ifndef OVERLAY_STACK_H
#define OVERLAY_STACK_H

#include "core/GameSnapshot.h"
#include "engine/GameHolds.h"
#include "engine/RoundResult.h"
#include "paint/Theme.h"
#include "table/Motion.h"
#include "ui/LastTrick.h"

#include <romanian_whist/GameEngine.h>

#include <QObject>
#include <QString>

#include <functional>
#include <vector>

QT_BEGIN_NAMESPACE
class QEvent;
class QStackedWidget;
class QWidget;
QT_END_NAMESPACE

class BidStripItem;
class GameOverPanel;
class HistorySheet;
class LastTrickSheet;
class MainMenuPage;
class Overlay;
class PauseOverlay;
class RoundSheet;
class RulesSheet;
class ScoreRaceSheet;
class SettingsSheet;
class TableScene;
class TableView;

namespace newgame
{
struct Config;
}

namespace tutorial
{
enum class Ending;
}

// The eight sheets over the window's pages: creating them, raising one over another,
// holding the game while one is open, and giving the keyboard back when one closes.
// The window says what the table shows, and hears what the sheets ask of it in signals.
class OverlayStack : public QObject
{
    Q_OBJECT

public:
    // What the table is showing. "Is there a game to hold" and "has a game ended"
    // are different questions: Playing answers the first, Finished the second,
    // and NoGame is the menu page. The pause menu asks for Playing exactly.
    enum class TableState
    {
        NoGame,
        Playing,
        Finished
    };

    // The sheets are children of `pages`, which they cover, and start hidden. The table is
    // where the keyboard goes back to, and the last trick is drawn from the scene's card art.
    OverlayStack(QStackedWidget* pages, MainMenuPage* menuPage, TableView* table, TableScene* scene,
                 const Theme& theme, QObject* parent);

    // Moves the table's state, and with it whether Pause may be used.
    void setTableState(TableState next);
    [[nodiscard]] TableState tableState() const { return state; }

    // Whether the pause menu may go up now: a game playing, and no round sheet holding it.
    // Pause is greyed while it may not.
    [[nodiscard]] bool canPause() const;

    // Takes down every sheet and drops every hold and record of the game that ended.
    void clearForNewGame();

    // The Forehead notice is up on the table, or has gone: the game is held while it is up.
    void setForeheadNotice(bool up);

    // Whether the keyboard is on the pause menu, the game-over panel, an open menu bar
    // sheet, or the page showing.
    [[nodiscard]] bool hasKeyboard() const;

    // Takes down every sheet that can stand over the main menu, and drops their holds
    // without telling the game: the caller stops it, or it stays held with nothing up.
    void closeForMenu();

    // The round sheet and its hold go together.
    void hideRoundSheet();

    // Called before a frame is drawn: the round sheet goes when the game moves on, for a
    // player who did not ask to be waited for. A waited sheet survives whatever else is published.
    void dropUnwaitedRoundSheet();

    // Keeps the last trick from each frame the table draws, and refreshes the Last trick
    // sheet if it is up.
    void trickObserved(const GameSnapshot& snapshot);

    // The two endings: the game-over panel, over the table it was filled from. `lesson` is for the
    // end of the tutorial.
    void showStandings(const std::vector<romanian_whist::Standing>& standings,
                       const std::vector<romanian_whist::Standing>& winners, bool lesson = false);
    void showFailure(const QString& what);

    // The setup dialog is about to open, and has closed. A running game is held while it
    // is up; cancelled, it runs on, and the standings come back over a finished one.
    void openingDialog();
    void dialogClosed(bool accepted);

    // The menu bar's Rules and Settings, over whatever is showing, holding a running game
    // while they are up.
    void showRules(const newgame::Config& config);
    void showSettings(int botSpeed, bool waitAfterEachRound, motion::Pace animations);

    // The tutorial is running, or is not (an empty gate). The gate is asked before a press the
    // lesson may ask for is acted on, and says whether the lesson wants it now. The sheets the
    // lesson never opens stay shut.
    using Gate = std::function<bool(tutorial::Ending)>;
    void setLesson(Gate gate);

    // Esc: closes the menu bar's sheet that is on top, or else raises the pause menu and
    // dismisses it again.
    void escape();

    // Whether the pause menu or a menu bar sheet is up, and so covers the table's keys.
    [[nodiscard]] bool coversTable() const;

    // Tab stays inside the sheet on top that takes the keyboard. False when there is none,
    // which includes a round sheet that does not wait for the player.
    bool focusNextInside(bool next);

    // Gives the keyboard to what is now on top: a sheet's default button, the table
    // while the bid strip asks, or else the page if what went had the keyboard.
    // Whether it did is read before the hide, which is when Qt moves it on.
    void restoreFocus(bool hadKeyboard);

public slots:
    // The round sheet, from the round's result, and the history it joins.
    void roundScored(RoundResult result);

    // Raises the pause menu: a slot of its own because the menu bar's Pause connects to it.
    void showPauseMenu();

    // The table's corner buttons, as the menu bar's sheets: over whatever is
    // showing, holding a game in play while up. Round history also opens from the
    // round sheet and the standings, over them.
    void showHistory();
    void showLastTrick();

signals:
    // The Last trick sheet has come up.
    void lastTrickShown();

    // Whether any reason holds the game now. Emitted by every applyHold(), whether it
    // changed the answer or not: the one route to GameController::setPaused().
    void holdChanged(bool held);

    // Whether the pause menu may go up now, wherever either of canPause()'s two facts
    // may have changed.
    void canPauseChanged(bool allowed);

    // The Main menu button on the pause menu and on the game-over panel.
    void mainMenuRequested();

    // Play again, on the game-over panel.
    void playAgainRequested();

    // A control on the Settings sheet moved.
    void settingsChanged(int botSpeed, bool waitAfterEachRound, motion::Pace animations);

protected:
    // A sheet's showing, for leaveTable(): when it covers a table no other sheet
    // already covers.
    bool eventFilter(QObject* watched, QEvent* event) override;

private:
    // Shows the pause menu and holds the game, or neither: set together here, so a
    // caller cannot put them out of step. clearForNewGame() alone clears both itself.
    void setPauseMenuVisible(bool visible);

    void updatePauseAction();

    // Holds the game while any reason to stands. The only emitter of holdChanged().
    void applyHold();

    void showRoundSheet(const RoundResult& result);

    // Fills the history sheet from roundHistory and the table's names, without
    // opening it: showHistory() opens it, and a round scored under it refills it.
    void fillHistory();

    // Opens the score race over the standings, from the game's rounds and the faces at the
    // table, and starts it. Never in the lesson, whose rounds are not a game to look back on.
    void showRace();

    // The menu bar's sheet that is up, one of menuSheets, or null. They open over
    // everything else, so whatever raises itself while one is up puts it back on top.
    [[nodiscard]] Overlay* openMenuSheet() const;
    void keepMenuSheetOnTop();

    // Shows one of menuSheets over everything else, in place of any other, and
    // holds a game in play while it is up. Opening one over another, or over
    // itself, never lets the game go in between.
    void showMenuSheet(Overlay* sheet);

    // Closes the menu sheet that is up, releasing its hold and giving the
    // keyboard back to what is beneath.
    void hideMenuSheets();

    // Hides every menu sheet and drops their hold, without releasing the game:
    // the caller decides that - hideMenuSheets() by applyHold(), a stop by
    // ending the game.
    void dropMenuSheets();

    // The table lets go of the cursor when a sheet comes over it: the scene is
    // told the cursor has left, so nothing stays lit under the dim. Sent by
    // eventFilter(), once, and not for a sheet over another.
    void leaveTable();

    // Whether the keyboard is on `widget` or inside it. Null holds nothing.
    [[nodiscard]] bool holdsKeyboard(const QWidget* widget) const;

    // The sheet the keyboard belongs to, top first: a sheet in menuSheets, the
    // pause menu, the game-over panel, or a round sheet that is holding the
    // game. Null when none is up - an unwaited round sheet asks for nothing.
    [[nodiscard]] Overlay* activeOverlay() const;

    // Raises the game-over panel over the table it was filled from: for the two
    // endings, and after a New Game dialog the player cancelled. Fills nothing:
    // the panel keeps its face between a hide and a show.
    void showGameOverPanel();

    // The window's pages, which every sheet covers, and what the keyboard goes back to.
    QStackedWidget* pages = nullptr;
    MainMenuPage* menuPage = nullptr;
    TableView* table = nullptr;
    TableScene* scene = nullptr;

    // The bid strip, owned by the scene: the keyboard stays on the table while it asks.
    BidStripItem* bidStrip = nullptr;

    // The pause menu, a child of the pages: it covers whichever page is showing and
    // dims it. Its visibility and its hold on the game are set together, by
    // setPauseMenuVisible().
    PauseOverlay* pauseOverlay = nullptr;

    // The round sheet, raised over the round it reports.
    RoundSheet* roundSheet = nullptr;

    // The game-over panel, drawn over the final state: the last snapshot is published
    // before gameOver is emitted.
    GameOverPanel* gameOverPanel = nullptr;

    // The menu bar's Rules and Settings.
    RulesSheet* rulesSheet = nullptr;
    SettingsSheet* settingsSheet = nullptr;

    // The table's Round history and Last trick, opened from its corner buttons, and
    // the history from the round sheet and the standings too.
    HistorySheet* historySheet = nullptr;
    LastTrickSheet* lastTrickSheet = nullptr;

    // The standings' Replay the scores.
    ScoreRaceSheet* raceSheet = nullptr;

    // Every sheet the menu bar, the corner buttons and the standings open, in one
    // list, so that one more is added here and nowhere else: showMenuSheet(),
    // dropMenuSheets() and openMenuSheet() all go through it.
    std::vector<Overlay*> menuSheets;

    // And every sheet at all, those and the pause menu, the round sheet and the
    // standings: the eight whose showing covers the table (eventFilter()).
    std::vector<Overlay*> sheets;

    Gate lesson;

    // The game's rounds so far, as roundScored() delivers them; the engine keeps none.
    // Kept here and not on the bridge, which would write it on the game thread while
    // this one reads it. Emptied by clearForNewGame().
    std::vector<RoundResult> roundHistory;

    // The last trick finished in the game, in whichever round, read off the frames
    // trickObserved() is given. Emptied by clearForNewGame(), and by nothing else: a
    // new game's round 1 has the old one's number.
    lasttrick::Tracker lastTrick;

    // applyHold() turns these into the single flag GameBridge owns.
    GameHolds holds;

    TableState state = TableState::NoGame;
};

#endif // OVERLAY_STACK_H
