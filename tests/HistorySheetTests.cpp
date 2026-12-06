#include <catch2/catch_test_macros.hpp>

#include "WindowDriving.h"
#include "paint/Theme.h"
#include "ui/HistorySheet.h"
#include "ui/NewGameDialog.h"

#include <QCoreApplication>
#include <QLabel>
#include <QPalette>
#include <QPushButton>
#include <QScrollArea>
#include <QScrollBar>
#include <QString>
#include <QWidget>

#include <string>
#include <vector>

// The Round history: the half with a right answer without a window, then the sheet.
namespace
{
RoundSeatResult seatResult(const std::string& name, unsigned int bet, unsigned int taken,
                           int roundScore, int totalScore)
{
    RoundSeatResult seat;
    seat.name = name;
    seat.hasBet = true;
    seat.bet = bet;
    seat.tricksWon = taken;
    seat.roundScore = roundScore;
    seat.totalScore = totalScore;
    return seat;
}

RoundResult roundOf(unsigned int number, unsigned int cards, std::vector<RoundSeatResult> seats)
{
    RoundResult result;
    result.roundNumber = number;
    result.roundCount = 26;
    result.trickCount = cards;
    result.seats = std::move(seats);
    return result;
}

// Three rounds of a three-seat game. Ana hits all three; Bogdan misses the second;
// Cristina misses the first and is paid a streak's ten in the third - which only
// the engine's own total can say.
std::vector<RoundResult> threeRounds()
{
    return { roundOf(1, 1,
                     { seatResult("Ana", 0, 0, 5, 0), seatResult("Bogdan", 1, 1, 6, 0),
                       seatResult("Cristina", 1, 0, -1, 0) }),
             roundOf(2, 1,
                     { seatResult("Ana", 1, 1, 6, 5), seatResult("Bogdan", 0, 1, -1, 6),
                       seatResult("Cristina", 0, 0, 5, -1) }),
             roundOf(3, 2,
                     { seatResult("Ana", 0, 0, 5, 11), seatResult("Bogdan", 1, 1, 6, 5),
                       seatResult("Cristina", 1, 1, 16, 4) }) };
}

const std::vector<QString> threeNames = { QStringLiteral("Ana"), QStringLiteral("Bogdan"),
                                          QStringLiteral("Cristina") };

SheetTable* tableOf(const HistorySheet& sheet)
{
    SheetTable* rows = sheet.findChild<SheetTable*>("historyRows");
    REQUIRE(rows != nullptr);
    return rows;
}
}

TEST_CASE("A history cell's marks are the bid then the taken", "[history]")
{
    // Exact: both green, nothing crossed out.
    const std::vector<SheetTable::Mark> hit = historysheet::marksFor(seatResult("Ana", 1, 1, 6, 0));
    REQUIRE(hit.size() == 2);
    REQUIRE(hit[0].text == QStringLiteral("1"));
    REQUIRE(hit[1].text == QStringLiteral("1"));
    REQUIRE(hit[0].tone == SheetTable::Tone::Good);
    REQUIRE(hit[1].tone == SheetTable::Tone::Good);
    REQUIRE_FALSE(hit[0].struck);

    // A miss: both plain, and only the bid crossed out.
    const std::vector<SheetTable::Mark> miss = historysheet::marksFor(seatResult("Ana", 2, 1, -1,
                                                                                 0));
    REQUIRE(miss[0].text == QStringLiteral("2"));
    REQUIRE(miss[1].text == QStringLiteral("1"));
    REQUIRE(miss[0].tone == SheetTable::Tone::Plain);
    REQUIRE(miss[1].tone == SheetTable::Tone::Plain);
    REQUIRE(miss[0].struck);
    REQUIRE_FALSE(miss[1].struck);

    // A seat that never bid has a dash where the bid goes, not a zero, which is a bid.
    RoundSeatResult none = seatResult("Ana", 0, 0, 0, 0);
    none.hasBet = false;

    REQUIRE(historysheet::marksFor(none)[0].text == QStringLiteral("–"));
    REQUIRE_FALSE(historysheet::marksFor(none)[0].struck);
}

TEST_CASE("A history cell's score is the engine's total after the round", "[history]")
{
    // The committed total plus the round's worth, which carries a streak's ten: a sum of the rows
    // could only agree by accident.
    REQUIRE(historysheet::scoreAfter(seatResult("Ana", 1, 1, 16, 4)) == QStringLiteral("20"));
    REQUIRE(historysheet::scoreAfter(seatResult("Ana", 2, 0, -2, 1)) == QStringLiteral("\u22121"));
}

TEST_CASE("The history has a row per round, and no Total row", "[history]")
{
    HistorySheet sheet;
    sheet.showHistory(threeRounds(), threeNames);

    SheetTable* rows = tableOf(sheet);

    // Three rounds, and nothing after them: the last row's scores are the totals.
    REQUIRE(rows->rowCount() == 3);

    // The columns: Round, Cards, a player each, in seat order.
    QLabel* roundHeading = driving::requireHeading(*rows, 0);
    QLabel* cardsHeading = driving::requireHeading(*rows, 1);
    QLabel* anaHeading = driving::requireHeading(*rows, 2);
    QLabel* cristinaHeading = driving::requireHeading(*rows, 4);

    REQUIRE(roundHeading->text() == QStringLiteral("Round"));
    REQUIRE(cardsHeading->text() == QStringLiteral("Cards"));
    REQUIRE(anaHeading->text() == QStringLiteral("Ana"));
    REQUIRE(cristinaHeading->text() == QStringLiteral("Cristina"));

    // Round 2, of one card, and Bogdan's miss in it: a bid of none, one taken, 5 after it.
    QLabel* roundNumber = driving::requireCell(*rows, 1, 0);
    QLabel* cardCount = driving::requireCell(*rows, 1, 1);

    REQUIRE(roundNumber->text() == QStringLiteral("2"));
    REQUIRE(cardCount->text() == QStringLiteral("1"));

    REQUIRE(rows->words(1, 3) == QStringLiteral("0 1 5"));
    REQUIRE(rows->marks(1, 3)[0].struck);

    // The score is plain whatever the round: the marks say how it went.
    QLabel* score = driving::requireCell(*rows, 1, 3);
    REQUIRE(score->palette().color(QPalette::WindowText) == Theme::dark().table.cream);

    // Cristina's last round, with the streak's ten in it: 4 and 16 is 20.
    REQUIRE(rows->words(2, 4) == QStringLiteral("1 1 20"));

    // The line under the title says how to read a cell.
    QLabel* meta = sheet.findChild<QLabel*>("historyMeta");
    REQUIRE(meta != nullptr);
    REQUIRE(meta->text().contains(QStringLiteral("score after each round")));
}

TEST_CASE("A history with no round finished says so and heads its columns", "[history]")
{
    HistorySheet sheet;
    sheet.showHistory({}, threeNames);

    SheetTable* rows = tableOf(sheet);

    // Who is playing, and a line saying there is nothing yet.
    QLabel* bogdanHeading = driving::requireHeading(*rows, 3);
    REQUIRE(bogdanHeading->text() == QStringLiteral("Bogdan"));
    REQUIRE(rows->rowCount() == 1);

    QLabel* notice = driving::requireCell(*rows, 0, 0);
    REQUIRE(notice->text() == QStringLiteral("No rounds finished yet."));
}

TEST_CASE("The history is rebuilt whole for a smaller game after a larger", "[history]")
{
    // The window keeps one sheet for every game it plays, and a three-seat game can
    // follow a six-seat one.
    HistorySheet sheet;

    std::vector<RoundResult> six = { roundOf(1, 1, {}) };
    std::vector<QString> sixNames;

    for(const char* name : { "Ana", "Bogdan", "Cristina", "Dan", "Elena", "Florin" })
    {
        six.back().seats.push_back(seatResult(name, 0, 0, 5, 0));
        sixNames.push_back(QString::fromUtf8(name));
    }

    sheet.showHistory(six, sixNames);
    REQUIRE(tableOf(sheet)->heading(7) != nullptr);

    sheet.showHistory(threeRounds(), threeNames);

    SheetTable* rows = tableOf(sheet);
    QLabel* cristinaHeading = driving::requireHeading(*rows, 4);
    REQUIRE(cristinaHeading->text() == QStringLiteral("Cristina"));
    REQUIRE(rows->heading(5) == nullptr);
    REQUIRE(rows->rowCount() == 3);
    REQUIRE(rows->cell(0, 5) == nullptr);

    int florins = 0;

    for(const QLabel* label : sheet.findChildren<QLabel*>())
    {
        if(label->text() == QStringLiteral("Florin"))
            florins++;
    }

    REQUIRE(florins == 0);
}

TEST_CASE("Six of the longest names fit the history's sheet", "[history]")
{
    // The sheet never scrolls across, so a six-seat game of names as long as the New Game dialog
    // takes gives way in its headings, and the table still fits the full sheet's width inside its
    // padding.
    const QString longest = QStringLiteral("Bartholomew Fairbank");
    REQUIRE(longest.size() == newgame::MaximumNameLength);

    std::vector<RoundResult> rounds = { roundOf(30, 1, {}) };
    std::vector<QString> names;

    for(int i = 0; i < 6; i++)
    {
        // The widest a cell gets: a miss of eight and a streak's ten.
        rounds.back().seats.push_back(seatResult(longest.toStdString(), 8, 0, -18, -100));
        names.push_back(longest);
    }

    QWidget page;
    page.resize(1920, 1034);

    HistorySheet sheet(&page);
    sheet.showHistory(rounds, names);
    page.show();
    QCoreApplication::processEvents();

    SheetTable* rows = tableOf(sheet);

    REQUIRE(rows->width() <= sheet::contentWidth);
    REQUIRE(rows->sizeHint().width() <= sheet::contentWidth);
    QLabel* firstPlayer = driving::requireHeading(*rows, 2);
    REQUIRE(firstPlayer->toolTip() == longest);
}

TEST_CASE("A long history opens at its foot with Close in view", "[history]")
{
    // A six-seat game deals thirty rounds and more, and about twenty-two rows fit
    // a 1080 window: the sheet opens on the latest round and the totals.
    std::vector<RoundResult> rounds;

    for(unsigned int r = 1; r <= 32; r++)
        rounds.push_back(roundOf(r, 1, threeRounds().front().seats));

    QWidget page;
    page.resize(1920, 1034);

    HistorySheet sheet(&page);
    sheet.hide();
    page.show();
    QCoreApplication::processEvents();

    sheet.showHistory(rounds, threeNames);
    sheet.show();
    sheet.raise();
    sheet.focusDefault();
    QCoreApplication::processEvents();

    QScrollBar* bar = driving::requireChild<QScrollArea>(sheet)->verticalScrollBar();
    REQUIRE(bar->maximum() > 0);
    REQUIRE(bar->value() == bar->maximum());

    // focusWidget(), not hasFocus(), which the offscreen platform's never-active windows answer
    // false.
    QPushButton* close = sheet.findChild<QPushButton*>("closeHistory");
    REQUIRE(close != nullptr);
    REQUIRE(page.focusWidget() == close);
}

TEST_CASE("Six of the longest names fit a long history beside its scroll bar", "[history]")
{
    // A history that scrolls has its body narrowed by the scroll bar, so the headings have to fit
    // that width and not the whole sheet's 658: otherwise the table runs under the bar and the
    // sheet, which never scrolls across, is cut off on the right.
    const QString longest = QStringLiteral("Bartholomew Fairbank");
    REQUIRE(longest.size() == newgame::MaximumNameLength);

    std::vector<RoundSeatResult> seats;
    std::vector<QString> names;

    for(int i = 0; i < 6; i++)
    {
        seats.push_back(seatResult(longest.toStdString(), 8, 0, -18, -100));
        names.push_back(longest);
    }

    std::vector<RoundResult> rounds;

    for(unsigned int r = 1; r <= 32; r++)
        rounds.push_back(roundOf(r, 1, seats));

    QWidget page;
    page.resize(1920, 1034);

    HistorySheet sheet(&page);
    sheet.hide();
    page.show();
    QCoreApplication::processEvents();

    sheet.showHistory(rounds, names);
    sheet.show();
    sheet.raise();

    // A moment, not one pass: the bar's arrival on show refits the headings, and
    // the sheet takes a few passes to be laid out again round them.
    driving::pump(50);

    QScrollArea* scroll = sheet.findChild<QScrollArea*>();
    REQUIRE(scroll != nullptr);
    REQUIRE(scroll->verticalScrollBar()->isVisible());

    const int body = scroll->viewport()->width();
    SheetTable* rows = tableOf(sheet);

    REQUIRE(body < sheet::width);

    QWidget* content = scroll->widget();
    REQUIRE(content != nullptr);
    REQUIRE(content->minimumSizeHint().width() <= body);
    REQUIRE(content->width() == body);
    REQUIRE(rows->width() <= body - 2 * (sheet::border + sheet::paddingX));
    QLabel* firstPlayer = driving::requireHeading(*rows, 2);
    REQUIRE(firstPlayer->toolTip() == longest);
}

// OverlayStack::roundScored() fills an open history again with each round scored under it. At its
// foot the new row and the totals come into view; scrolled up, nothing moves.
TEST_CASE("An open history keeps the reader's place as a round is added", "[history]")
{
    std::vector<RoundResult> rounds;

    for(unsigned int r = 1; r <= 32; r++)
        rounds.push_back(roundOf(r, 1, threeRounds().front().seats));

    QWidget page;
    page.resize(1920, 1034);

    HistorySheet sheet(&page);
    sheet.hide();
    page.show();
    QCoreApplication::processEvents();

    sheet.showHistory(rounds, threeNames);
    sheet.show();
    sheet.raise();
    sheet.focusDefault();
    driving::pump(50);

    QScrollBar* bar = driving::requireChild<QScrollArea>(sheet)->verticalScrollBar();
    REQUIRE(bar->maximum() > 0);
    REQUIRE(bar->value() == bar->maximum());

    SECTION("At its foot, it follows the new row")
    {
        const int before = bar->maximum();

        rounds.push_back(roundOf(33, 1, threeRounds().front().seats));
        sheet.showHistory(rounds, threeNames);
        driving::pump(50);

        REQUIRE(bar->maximum() > before);
        REQUIRE(bar->value() == bar->maximum());
    }

    SECTION("Scrolled up, it stays where it is")
    {
        const int reading = bar->maximum() / 2;
        bar->setValue(reading);

        rounds.push_back(roundOf(33, 1, threeRounds().front().seats));
        sheet.showHistory(rounds, threeNames);
        driving::pump(50);

        REQUIRE(bar->value() == reading);
    }
}

TEST_CASE("The history's Close asks to close", "[history]")
{
    HistorySheet sheet;
    sheet.showHistory(threeRounds(), threeNames);

    int asked = 0;
    QObject::connect(&sheet, &HistorySheet::closeRequested, [&asked] { asked++; });

    QPushButton* close = sheet.findChild<QPushButton*>("closeHistory");
    REQUIRE(close != nullptr);
    REQUIRE(close->isDefault());

    close->click();
    REQUIRE(asked == 1);
}
