#ifndef GAME_OVER_PANEL_H
#define GAME_OVER_PANEL_H

#include "ui/Overlay.h"

#include <romanian_whist/GameEngine.h>

#include <QCoreApplication>
#include <QString>

#include <optional>
#include <vector>

QT_BEGIN_NAMESPACE
class QLabel;
QT_END_NAMESPACE

// The end of the game: the final standings, who won, and the two ways on, with a look back at the
// rounds beside them.
namespace gameover
{

// Translated through QCoreApplication::translate() with an explicit context:
// Q_DECLARE_TR_FUNCTIONS is class-only, and a tr() wrapper of our own would hide
// every string from lupdate.

// The terminal client's wording: "Ana wins with 47 points.", "Ana and Bogdan tie
// for first with 47 points.". Takes the winners, not the standings: standings.front()
// names one winner of a drawn game. A lone winner who is `you` is told "You win".
QString winnerAnnouncement(const std::vector<romanian_whist::Standing>& winners,
                           std::optional<romanian_whist::Seat> you = std::nullopt);

} // namespace gameover

// The panel itself. An Overlay: it is drawn over the final table, and nothing
// application-modal may stand over a window whose close button must keep working.
class GameOverPanel : public Overlay
{
    Q_OBJECT

public:
    explicit GameOverPanel(QWidget* parent = nullptr);

    // The ordinary ending. Both vectors come straight off the gameOver signal. After the
    // tutorial the green button says New Game, which is what it does there, and the winner, who
    // is you at the lesson's seat, is told "You win".
    void showResult(const std::vector<romanian_whist::Standing>& standings,
                    const std::vector<romanian_whist::Standing>& winners, bool lesson = false);

    // The other ending: the run slot caught something, so there are no standings to
    // show and nothing to play again from. The error takes the announcement's place
    // and Main menu, the green one now, goes last.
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

    // The quiet Replay the scores after it: the game's scores from zero as a bar chart race, opened
    // over this panel as the history is. Offered only after a game of rounds, so not on the failure
    // face and not after the tutorial.
    void raceRequested();

private:
    // One standing: place, name, score, and the star every winner takes. The place
    // is Standing::place, never a row counter: seats level on points share a place,
    // so 47, 47, 31, 28 reads 1, 1, 3, 4.
    void addRow(const romanian_whist::Standing& standing, bool isWinner);

    // Main menu before Round history, or - on the failure face, where it is the
    // green one - after it. The Tab order moves with it.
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
    SheetButton* race = nullptr;
    SheetButton* mainMenu = nullptr;

    // The buttons' row, which placeMainMenu() reorders.
    QHBoxLayout* actions = nullptr;
};

#endif
