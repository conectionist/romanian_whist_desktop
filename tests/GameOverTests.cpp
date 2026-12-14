#include <catch2/catch_test_macros.hpp>

#include "RomanianTranslation.h"

#include "tutorial/Lesson.h"
#include "ui/GameOverPanel.h"

#include <QCoreApplication>
#include <QLabel>
#include <QPushButton>
#include <QString>
#include <QStringList>
#include <QWidget>

#include <optional>
#include <string>
#include <vector>

using romanian_whist::Seat;
using romanian_whist::Standing;

// What the panel says, then what it shows. The announcement is the terminal client's wording, so
// the two clients say the same, except for a negative score, which reads "a score of -12" here
// where the terminal says "-12 points".
namespace
{
// Built whole, so a field added to it later raises a missing-initializer warning instead of
// silently defaulting.
Standing standing(unsigned int seat, const std::string& name, int score, unsigned int place)
{
    return Standing{ Seat{ seat }, name, score, place };
}

// One row of the panel's standings, left to right: place, name, score, star. Read through the
// table, not findChildren<QLabel*>(), which would also return the title, the announcement and the
// headings, in construction order rather than the order shown.
QStringList rowTexts(const GameOverPanel& panel, int row)
{
    SheetTable* rows = panel.findChild<SheetTable*>("standings");
    REQUIRE(rows);

    QStringList cells;

    for(int column = 0; column < 4; column++)
    {
        QLabel* label = rows->cell(row, column);
        REQUIRE(label);

        cells << label->text();
    }

    return cells;
}

int rowCount(const GameOverPanel& panel)
{
    SheetTable* rows = panel.findChild<SheetTable*>("standings");
    REQUIRE(rows);

    return rows->rowCount();
}
}

TEST_CASE("one winner is announced as a win", "[game-over]")
{
    const std::vector<Standing> winners{ standing(2, "Cristi", 47, 1) };

    REQUIRE(gameover::winnerAnnouncement(winners) == "Cristi wins with 47 points.");
}

TEST_CASE("a draw names every winner", "[game-over]")
{
    SECTION("two seats are joined with and, not a comma")
    {
        const std::vector<Standing> winners{ standing(0, "Ana", 47, 1),
                                             standing(1, "Bogdan", 47, 1) };

        REQUIRE(gameover::winnerAnnouncement(winners)
                == "Ana and Bogdan tie for first with 47 points.");
    }

    SECTION("three seats take commas until the last, which takes the and")
    {
        const std::vector<Standing> winners{ standing(0, "Ana", 47, 1),
                                             standing(1, "Bogdan", 47, 1),
                                             standing(3, "Dan", 47, 1) };

        REQUIRE(gameover::winnerAnnouncement(winners)
                == "Ana, Bogdan and Dan tie for first with 47 points.");
    }

    SECTION("a table that draws outright is still one sentence")
    {
        // Every seat level, which is the state the game starts in and one a short game can end in.
        // The loop that joins the names has to hold when every seat ties.
        const std::vector<Standing> winners{ standing(0, "Ana", 0, 1), standing(1, "Bogdan", 0, 1),
                                             standing(2, "Cristi", 0, 1),
                                             standing(3, "Dan", 0, 1) };

        REQUIRE(gameover::winnerAnnouncement(winners)
                == "Ana, Bogdan, Cristi and Dan tie for first with 0 points.");
    }
}

TEST_CASE("a negative winning score keeps its sign", "[game-over]")
{
    // A whole table can finish below zero (missed bids score negative and nothing floors the
    // total). Then the line says "a score of -12", not "-12 points": the points take Qt's %n so a
    // translation can choose the plural, and Qt fills %n in only for a count of zero or more.
    const std::vector<Standing> winners{ standing(1, "Bogdan", -12, 1) };

    REQUIRE(gameover::winnerAnnouncement(winners) == "Bogdan wins with a score of -12.");

    const std::vector<Standing> tied{ standing(0, "Ana", -3, 1), standing(1, "Bogdan", -3, 1) };

    REQUIRE(gameover::winnerAnnouncement(tied)
            == "Ana and Bogdan tie for first with a score of -3.");
}

TEST_CASE("no winners is no announcement", "[game-over]")
{
    // getWinners() is never empty for a started game, so this is the defensive
    // branch rather than a state the app reaches. It earns its place by saying
    // what happens instead of leaving a bare "wins with" line to be discovered.
    REQUIRE(gameover::winnerAnnouncement({}).isEmpty());
}

// ---- the panel itself, offscreen ----

TEST_CASE("A winner who is you is told you win, and any other winner is named", "[game-over]")
{
    const Seat you{ 2 };
    const std::vector<Standing> yours{ standing(2, "You", 5, 1) };

    REQUIRE(gameover::winnerAnnouncement(yours, you) == "You win with 5 points.");
    REQUIRE(gameover::winnerAnnouncement(yours, std::nullopt) == "You wins with 5 points.");

    // Another seat's win, a draw and a score below zero.
    const std::vector<Standing> theirs{ standing(1, "Carol", 5, 1) };
    REQUIRE(gameover::winnerAnnouncement(theirs, you) == "Carol wins with 5 points.");

    const std::vector<Standing> tied{ standing(2, "You", 5, 1), standing(1, "Carol", 5, 1) };
    REQUIRE(gameover::winnerAnnouncement(tied, you)
            == "You and Carol tie for first with 5 points.");

    const std::vector<Standing> below{ standing(2, "You", -3, 1) };
    REQUIRE(gameover::winnerAnnouncement(below, you) == "You win with a score of -3.");
}

TEST_CASE("You win is said in Romanian with the plural the number takes", "[game-over]")
{
    const RomanianTranslation romanian;
    const Seat you{ 2 };

    const auto said = [&](int score)
    {
        return gameover::winnerAnnouncement({ standing(2, "Tu", score, 1) }, you);
    };

    REQUIRE(said(1) == QString::fromUtf8("Câștigi cu 1 punct."));
    REQUIRE(said(5) == QString::fromUtf8("Câștigi cu 5 puncte."));
    REQUIRE(said(20) == QString::fromUtf8("Câștigi cu 20 de puncte."));
    REQUIRE(said(-3) == QString::fromUtf8("Câștigi cu scorul -3."));
}

TEST_CASE("After the lesson the panel tells you that you win, and a game that is not one does not",
          "[game-over]")
{
    const std::vector<Standing> standings{ standing(tutorial::kHumanSeat, "You", 5, 1),
                                           standing(0, "John", -1, 2) };

    GameOverPanel panel;
    QLabel* announcement = panel.findChild<QLabel*>("announcement");
    REQUIRE(announcement);

    panel.showResult(standings, { standings[0] }, true);
    CHECK(announcement->text() == "You win with 5 points.");

    panel.showResult(standings, { standings[0] });
    CHECK(announcement->text() == "You wins with 5 points.");
}

TEST_CASE("The panel ranks by the engine's places, not by row", "[game-over]")
{
    // 47, 47, 31, 28 reads 1, 1, 3, 4. A row counter would number it 1, 2, 3, 4 and quietly rank
    // two seats the engine ranked equal, which is why Standing carries a place.
    const std::vector<Standing> standings{ standing(0, "You", 47, 1), standing(1, "Ana", 47, 1),
                                           standing(2, "Bogdan", 31, 3),
                                           standing(3, "Carmen", 28, 4) };

    const std::vector<Standing> winners{ standings[0], standings[1] };

    GameOverPanel panel;
    panel.showResult(standings, winners);

    REQUIRE(rowCount(panel) == 4);

    REQUIRE(rowTexts(panel, 0) == QStringList{ "1.", "You", "47", QString::fromUtf8("★") });
    REQUIRE(rowTexts(panel, 1) == QStringList{ "1.", "Ana", "47", QString::fromUtf8("★") });

    // The row after a two-way tie for first is third, and neither of the two
    // below the tie is starred.
    REQUIRE(rowTexts(panel, 2) == QStringList{ "3.", "Bogdan", "31", "" });
    REQUIRE(rowTexts(panel, 3) == QStringList{ "4.", "Carmen", "28", "" });
}

TEST_CASE("Every winner is starred, from getWinners()", "[game-over]")
{
    // The winners list names Bogdan, who is placed second, so a panel that starred `place == 1`
    // would star Ana. The star has to follow the list, which is where the engine says who won.
    const std::vector<Standing> standings{ standing(0, "Ana", 47, 1),
                                           standing(1, "Bogdan", 31, 2) };

    GameOverPanel panel;
    panel.showResult(standings, { standings[1] });

    REQUIRE(rowTexts(panel, 0).at(3) == "");
    REQUIRE(rowTexts(panel, 1).at(3) == QString::fromUtf8("★"));
}

TEST_CASE("A negative standing takes the sheets' minus sign", "[game-over]")
{
    // The round sheet's figures write a minus as U+2212, as wide as a digit in tabular figures, and
    // the standings are the same kind of table.
    const std::vector<Standing> standings{ standing(0, "Ana", 7, 1),
                                           standing(1, "Bogdan", -12, 2) };

    GameOverPanel panel;
    panel.showResult(standings, { standings[0] });

    REQUIRE(rowTexts(panel, 0).at(2) == QStringLiteral("7"));
    REQUIRE(rowTexts(panel, 1).at(2) == QStringLiteral("\u221212"));
}

TEST_CASE("A second game over replaces the first one's table", "[game-over]")
{
    // The panel outlives every game in it, as a child of the stack built once, so game one's rows
    // must not still be there under game two's. QGridLayout's rowCount() never shrinks, so a panel
    // that asked the layout where to write would start below them.
    const std::vector<Standing> first{ standing(0, "Ana", 47, 1), standing(1, "Bogdan", 31, 2),
                                       standing(2, "Cristi", 12, 3) };

    const std::vector<Standing> second{ standing(0, "Dan", 8, 1), standing(1, "Elena", 3, 2) };

    GameOverPanel panel;
    panel.showResult(first, { first[0] });
    panel.showResult(second, { second[0] });

    REQUIRE(rowCount(panel) == 2);
    REQUIRE(rowTexts(panel, 0) == QStringList{ "1.", "Dan", "8", QString::fromUtf8("★") });
}

TEST_CASE("A winner named in markup is announced as typed", "[game-over]")
{
    // The names come from the New Game dialog as the player typed them, and a QLabel reads
    // "<b>Dan</b>" as markup unless it is told the text is plain. The same goes for a failure's
    // message, which is whatever an exception said.
    const std::vector<Standing> standings{ standing(0, "<b>Dan</b>", 63, 1),
                                           standing(1, "Ana", 40, 2) };

    GameOverPanel panel;
    panel.showResult(standings, { standings[0] });

    QLabel* announcement = panel.findChild<QLabel*>("announcement");
    REQUIRE(announcement);
    REQUIRE(announcement->textFormat() == Qt::PlainText);
    REQUIRE(announcement->text().startsWith(QStringLiteral("<b>Dan</b>")));

    panel.showFailure(QStringLiteral("<i>bad</i> state"));
    REQUIRE(announcement->textFormat() == Qt::PlainText);
}

TEST_CASE("The failure face shows no standings and no Play again", "[game-over]")
{
    // The panel's second face: the run slot caught something, so there is no final table to draw
    // and nothing to repeat, but there still has to be a way off this screen.
    GameOverPanel panel;
    panel.showResult({ standing(0, "Ana", 47, 1) }, { standing(0, "Ana", 47, 1) });
    panel.showFailure("the deck ran out");

    REQUIRE(rowCount(panel) == 0);

    QPushButton* playAgain = panel.findChild<QPushButton*>("playAgain");
    QPushButton* mainMenu = panel.findChild<QPushButton*>("gameOverMainMenu");

    REQUIRE(playAgain);
    REQUIRE(mainMenu);

    // isVisible() is false for every widget on a panel that was never shown, so
    // the question has to be the one that is answerable here: isHidden() is the
    // explicit hide, independent of whether an ancestor is up.
    REQUIRE(playAgain->isHidden());
    REQUIRE_FALSE(mainMenu->isHidden());

    QLabel* announcement = panel.findChild<QLabel*>("announcement");
    REQUIRE(announcement);
    REQUIRE(announcement->text() == "the deck ran out");
}

TEST_CASE("The standings offer the round history between their two ways on", "[game-over]")
{
    // The standings' dim covers the table's own Round history button, so the panel carries one:
    // quiet, between Main menu and Play again, and on the failure face too, since a game that
    // failed still played the rounds it scored.
    GameOverPanel panel;
    panel.showResult({ standing(0, "Ana", 47, 1) }, { standing(0, "Ana", 47, 1) });

    QPushButton* history = panel.findChild<QPushButton*>("gameOverHistory");
    QPushButton* mainMenu = panel.findChild<QPushButton*>("gameOverMainMenu");
    QPushButton* playAgain = panel.findChild<QPushButton*>("playAgain");
    REQUIRE(history != nullptr);
    REQUIRE(mainMenu != nullptr);
    REQUIRE(playAgain != nullptr);

    REQUIRE(static_cast<SheetButton*>(history)->kind() == SheetButton::Kind::Quiet);
    REQUIRE(playAgain->isDefault());
    REQUIRE_FALSE(history->autoDefault());

    panel.resize(1280, 754);
    panel.show();
    QCoreApplication::processEvents();

    REQUIRE(mainMenu->geometry().right() < history->geometry().left());
    REQUIRE(history->geometry().right() < playAgain->geometry().left());

    int asked = 0;
    QObject::connect(&panel, &GameOverPanel::historyRequested, [&asked] { asked++; });

    history->click();
    REQUIRE(asked == 1);

    panel.showFailure("the deck ran out");
    REQUIRE_FALSE(history->isHidden());

    QCoreApplication::processEvents();

    // On the failure face Main menu is the green one, so it goes after Round history, and Tab
    // follows.
    REQUIRE(static_cast<SheetButton*>(mainMenu)->kind() == SheetButton::Kind::Primary);
    REQUIRE(history->geometry().right() < mainMenu->geometry().left());
    REQUIRE(history->nextInFocusChain() == mainMenu);

    // And back again for a game that ends as games do, on the same panel.
    panel.showResult({ standing(0, "Ana", 47, 1) }, { standing(0, "Ana", 47, 1) });
    QCoreApplication::processEvents();

    REQUIRE(mainMenu->geometry().right() < history->geometry().left());
    REQUIRE(history->geometry().right() < playAgain->geometry().left());
    REQUIRE(mainMenu->nextInFocusChain() == history);

    // Score race stands between Round history and Play again, and Tab goes through it.
    QPushButton* race = panel.findChild<QPushButton*>("gameOverRace");
    REQUIRE(race != nullptr);
    REQUIRE(history->nextInFocusChain() == race);
    REQUIRE(race->nextInFocusChain() == playAgain);
}

TEST_CASE("The standings offer the Score race after a game, and not after a failure or the lesson",
          "[game-over]")
{
    const std::vector<Standing> standings{ standing(0, "Ana", 47, 1) };

    GameOverPanel panel;
    panel.showResult(standings, standings);

    QPushButton* race = panel.findChild<QPushButton*>("gameOverRace");
    QPushButton* history = panel.findChild<QPushButton*>("gameOverHistory");
    QPushButton* playAgain = panel.findChild<QPushButton*>("playAgain");
    REQUIRE(race != nullptr);
    REQUIRE(history != nullptr);
    REQUIRE(playAgain != nullptr);

    // Quiet, and never the one Enter takes.
    REQUIRE(race->text() == "Score race");
    REQUIRE(static_cast<SheetButton*>(race)->kind() == SheetButton::Kind::Quiet);
    REQUIRE_FALSE(race->autoDefault());
    REQUIRE_FALSE(race->isDefault());
    REQUIRE_FALSE(race->isHidden());

    // Between the history and Play again.
    panel.resize(1280, 754);
    panel.show();
    QCoreApplication::processEvents();

    REQUIRE(history->geometry().right() < race->geometry().left());
    REQUIRE(race->geometry().right() < playAgain->geometry().left());
    REQUIRE(history->nextInFocusChain() == race);
    REQUIRE(race->nextInFocusChain() == playAgain);

    int asked = 0;
    QObject::connect(&panel, &GameOverPanel::raceRequested, [&asked] { asked++; });

    race->click();
    REQUIRE(asked == 1);

    // The failure face has no finished game to replay, and the lesson's rounds are not one.
    panel.showFailure("the deck ran out");
    REQUIRE(race->isHidden());

    panel.showResult(standings, standings);
    REQUIRE_FALSE(race->isHidden());

    panel.showResult(standings, standings, true);
    REQUIRE(race->isHidden());

    panel.showResult(standings, standings);
    REQUIRE_FALSE(race->isHidden());
}

TEST_CASE("All four of the standings' buttons fit the sheet, in English and in Romanian",
          "[game-over]")
{
    const std::vector<Standing> standings{ standing(0, "Ana", 47, 1) };

    for(const bool romanian : { false, true })
    {
        INFO("Romanian: " << romanian);

        std::optional<RomanianTranslation> translation;

        if(romanian)
            translation.emplace();

        QWidget page;
        page.resize(1920, 1034);

        GameOverPanel panel(&page);
        panel.showResult(standings, standings);
        page.show();
        QCoreApplication::processEvents();

        const QRect sheet = panel.sheetRect();

        for(const char* name :
            { "gameOverMainMenu", "gameOverHistory", "gameOverRace", "playAgain" })
        {
            QPushButton* button = panel.findChild<QPushButton*>(name);
            REQUIRE(button != nullptr);

            // Its edges in the panel, which is what the sheet's frame is measured in.
            const QRect box(button->mapTo(&panel, QPoint(0, 0)), button->size());

            INFO(name);
            REQUIRE(box.left() > sheet.left());
            REQUIRE(box.right() < sheet.right());
        }

        // The short name, because the whole one is too wide for the row in Romanian.
        REQUIRE(panel.findChild<QPushButton*>("gameOverRace")->text()
                == (romanian ? QStringLiteral("Cursa") : QStringLiteral("Score race")));
    }
}
