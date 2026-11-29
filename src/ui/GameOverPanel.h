#ifndef GAME_OVER_PANEL_H
#define GAME_OVER_PANEL_H

#include "ui/Overlay.h"

#include <romanian_whist/GameEngine.h>

#include <QCoreApplication>
#include <QString>

#include <vector>

QT_BEGIN_NAMESPACE
class QLabel;
QT_END_NAMESPACE

// The end of the game: the final standings, who won, and the two ways on.
namespace gameover
{

// Translated through QCoreApplication::translate() with an explicit context, for
// the reason table/ScoreboardItem.h gives at length: this is chrome a player
// reads, Q_DECLARE_TR_FUNCTIONS is class-only, and a tr() wrapper of our own
// would hide every string in here from lupdate.

// The terminal client's wording: "Ana wins with 47 points.", "Ana and Bogdan tie
// for first with 47 points.", the last name joined with "and". Takes the winners,
// not the standings: standings.front() names one winner of a drawn game.
QString winnerAnnouncement(const std::vector<romanian_whist::Standing>& winners);

} // namespace gameover

// The panel itself. An Overlay: it is drawn over the final table, and nothing
// application-modal may stand over a window whose close button must keep working.
class GameOverPanel : public Overlay
{
    Q_OBJECT

public:
    explicit GameOverPanel(QWidget* parent = nullptr);

    // The ordinary ending. Both vectors come straight off the gameOver signal.
    void showResult(const std::vector<romanian_whist::Standing>& standings,
                    const std::vector<romanian_whist::Standing>& winners);

    // THE OTHER ENDING, and it is here so that the failure path is not the dead
    // end this class was written to remove. The run slot caught something, so
    // there are no standings to show and nothing to play again from - the error
    // takes the announcement's place and Main menu, the green one now, goes last.
    void showFailure(const QString& what);

    // The button the face on show leads with: Play again on the ordinary
    // ending, Main menu on the failure.
    void focusDefault() override;

signals:
    void playAgainRequested();
    void mainMenuRequested();

    // The quiet Round history between the two: the game's every round, which this
    // panel's dim otherwise keeps the table's own button from. Opened over the
    // panel and closed back to it.
    void historyRequested();

private:
    // One standing, spelled and laid out: place, name, score, and the star every
    // winner takes.
    //
    // THE PLACE COMES FROM Standing::place AND NEVER FROM A ROW COUNTER. Seats
    // level on points share a place and the places they consume are skipped, so
    // 47, 47, 31, 28 reads 1, 1, 3, 4 - a counter would number that table
    // 1, 2, 3, 4 and quietly rank players the engine had ranked equal.
    void addRow(const romanian_whist::Standing& standing, bool isWinner);

    // Main menu before Round history, or - on the failure face, where it is the
    // green one - after it.
    void placeMainMenu(bool last);

    QLabel* title = nullptr;

    // The announcement, under the title where the mock-up's sheets keep their
    // .meta line - or, on the failure face, what went wrong.
    QLabel* announcement = nullptr;

    // The standings table, as labels in a grid. Not painted like the scoreboard: it
    // is built once at the end of a game, and labels keep the text selectable and
    // reachable.
    SheetTable* rows = nullptr;

    SheetButton* playAgain = nullptr;
    SheetButton* history = nullptr;
    SheetButton* mainMenu = nullptr;

    // The buttons' row, which placeMainMenu() reorders.
    QHBoxLayout* actions = nullptr;
};

#endif
