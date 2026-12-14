#include "GameOverPanel.h"

#include "tutorial/Lesson.h"

#include <QBoxLayout>
#include <QLabel>

#include <algorithm>

using romanian_whist::Standing;

namespace gameover
{

QString winnerAnnouncement(const std::vector<Standing>& winners,
                           std::optional<romanian_whist::Seat> you)
{
    if(winners.empty())
        return {};

    // Every winner is on the same score, so the sentence names the front one's. %n
    // and not %2: Romanian has three plural forms ("5 puncte", "47 de puncte").
    // Below zero, another sentence: Qt fills %n in only for zero or more.
    const int points = winners.front().score;
    const QString score = QString::number(points);

    if(winners.size() == 1 && you && winners.front().seat == *you)
    {
        return points < 0
                 ? QCoreApplication::translate("gameover", "You win with a score of %1.").arg(score)
                 : QCoreApplication::translate("gameover", "You win with %n points.", nullptr,
                                               points);
    }

    if(winners.size() == 1)
    {
        const QString name = QString::fromStdString(winners.front().name);

        return points < 0 ? QCoreApplication::translate("gameover", "%1 wins with a score of %2.")
                                .arg(name, score)
                          : QCoreApplication::translate("gameover", "%1 wins with %n points.",
                                                        nullptr, points)
                                .arg(name);
    }

    // "Ana and Bogdan", "Ana, Bogdan and Cristi": the last name joined with "and".
    // The separators are translated too: a comma written into the loop would be a
    // string lupdate never sees.
    QString names;

    for(std::size_t i = 0; i < winners.size(); i++)
    {
        if(i > 0)
            names += (i + 1 == winners.size() ? QCoreApplication::translate("gameover", " and ")
                                              : QCoreApplication::translate("gameover", ", "));

        names += QString::fromStdString(winners[i].name);
    }

    return points < 0
             ? QCoreApplication::translate("gameover", "%1 tie for first with a score of %2.")
                   .arg(names, score)
             : QCoreApplication::translate("gameover", "%1 tie for first with %n points.", nullptr,
                                           points)
                   .arg(names);
}

} // namespace gameover

GameOverPanel::GameOverPanel(QWidget* parent) : Overlay(parent)
{
    QWidget* panel = this->panel();
    QVBoxLayout* inside = panelLayout();

    title = new QLabel(panel);
    title->setObjectName("gameOverTitle");
    dress(title, sheet::Role::Title);

    inside->addWidget(title);

    // The one line that has to survive a long name at a six-seat table - it names
    // every winner of a draw, so it can be four names long. dress() wraps it.
    announcement = new QLabel(panel);
    announcement->setObjectName("announcement");
    dress(announcement, sheet::Role::Meta);

    inside->addSpacing(2);
    inside->addWidget(announcement);
    inside->addSpacing(16);

    // The mock-up's standings: Place, Player, Total - and the star, which needs no
    // heading.
    rows = new SheetTable(panel);
    rows->setObjectName("standings");
    rows->setColumns({ { tr("Place"), Qt::AlignLeft },
                       { tr("Player"), Qt::AlignLeft },
                       { tr("Total"), Qt::AlignRight },
                       { QString(), Qt::AlignLeft } });

    inside->addWidget(rows);

    // Not "mainMenu", which is the pause menu's: both panels are children of the
    // same stack, so findChild<QPushButton*>("mainMenu") would answer with
    // whichever comes first.
    mainMenu = new SheetButton(tr("Main menu"), SheetButton::Kind::Quiet, panel);
    mainMenu->setObjectName("gameOverMainMenu");
    mainMenu->setAutoDefault(false);

    // On both faces: a game that ended in an error still played the rounds it
    // scored. Never the default.
    history = new SheetButton(tr("Round history"), SheetButton::Kind::Quiet, panel);
    history->setObjectName("gameOverHistory");
    history->setAutoDefault(false);

    // Made between the history and Play again: Tab takes the buttons in the order they are made.
    race = new SheetButton(tr("Replay the scores"), SheetButton::Kind::Quiet, panel);
    race->setObjectName("gameOverRace");
    race->setAutoDefault(false);

    playAgain = new SheetButton(tr("Play again"), SheetButton::Kind::Primary, panel);
    playAgain->setObjectName("playAgain");
    playAgain->setDefault(true);

    // Side by side at the bottom: two ways on from a game that has ended, the
    // green one last, and two looks back between them. No Close button: the window's
    // close button and the menu page's Quit already end the session.
    actions = addActions({ mainMenu, history, race, playAgain });

    connect(playAgain, &QPushButton::clicked, this, &GameOverPanel::playAgainRequested);
    connect(history, &QPushButton::clicked, this, &GameOverPanel::historyRequested);
    connect(race, &QPushButton::clicked, this, &GameOverPanel::raceRequested);
    connect(mainMenu, &QPushButton::clicked, this, &GameOverPanel::mainMenuRequested);
}

void GameOverPanel::showResult(const std::vector<Standing>& standings,
                               const std::vector<Standing>& winners, bool lesson)
{
    // A second game over must not append to the first one's table.
    rows->clearRows();

    title->setText(tr("Final results"));

    for(const Standing& standing : standings)
    {
        // By seat, against the getWinners() payload, not by asking whether the
        // place is 1 or starring the top row: the engine decides who won.
        const bool isWinner = std::ranges::any_of(winners, [&standing](const Standing& winner)
        { return winner.seat == standing.seat; });

        addRow(standing, isWinner);
    }

    rows->show();
    announcement->setText(gameover::winnerAnnouncement(
        winners,
        lesson ? std::optional(romanian_whist::Seat{ tutorial::kHumanSeat }) : std::nullopt));

    playAgain->setText(lesson ? tr("New Game") : tr("Play again"));
    playAgain->show();
    playAgain->setDefault(true);

    // The lesson's rounds are not a game to look back on.
    race->setVisible(!lesson);

    mainMenu->setKind(SheetButton::Kind::Quiet);
    mainMenu->setDefault(false);
    placeMainMenu(false);

    placeSheet();
}

void GameOverPanel::showFailure(const QString& what)
{
    rows->clearRows();

    // No standings on this face, because there are none: the run slot threw, so
    // the round it landed in is unscored and the engine was never asked for a
    // final table. The message takes the announcement's place.
    rows->hide();

    title->setText(tr("The game ended in an error"));
    announcement->setText(what);

    // And nothing to play again from: a button offering to repeat what just failed,
    // with the same settings, is not the offer to make. Main menu is then the one
    // way on, and the green one.
    playAgain->hide();

    // Nor scores to replay: the game did not finish.
    race->hide();
    mainMenu->setKind(SheetButton::Kind::Primary);
    mainMenu->setDefault(true);
    placeMainMenu(true);

    placeSheet();
}

void GameOverPanel::placeMainMenu(bool last)
{
    // The green one last, as on every sheet: on the failure face Main menu is the
    // green one, so it moves past Round history. The Tab order moves with it.
    actions->removeWidget(mainMenu);

    const int at = actions->indexOf(history);
    actions->insertWidget(last ? at + 1 : at, mainMenu);

    if(last)
        QWidget::setTabOrder(history, mainMenu);
    else
        QWidget::setTabOrder(mainMenu, history);
}

void GameOverPanel::focusDefault()
{
    if(playAgain->isVisible())
        playAgain->setFocus(Qt::OtherFocusReason);
    else
        mainMenu->setFocus(Qt::OtherFocusReason);
}

void GameOverPanel::addRow(const Standing& standing, bool isWinner)
{
    // A glyph and not a colour: no fact is carried by colour alone, and the bold is
    // on top of the star. Not tr()'d: it is a symbol, with nothing for a translator
    // to do.
    const QString star = isWinner ? QStringLiteral("★") : QString();

    rows->addRow({ { tr("%1.").arg(standing.place), SheetTable::Tone::Plain, isWinner },
                   { QString::fromStdString(standing.name), SheetTable::Tone::Plain, isWinner },
                   { sheet::number(standing.score), SheetTable::Tone::Plain, isWinner },
                   { star, SheetTable::Tone::Plain, isWinner } });
}
