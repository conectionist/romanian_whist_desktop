#include <catch2/catch_test_macros.hpp>

#include "GameFixtures.h"

#include "paint/Theme.h"
#include "table/RoundText.h"
#include "ui/RoundSheet.h"

#include <QCoreApplication>
#include <QLabel>
#include <QPalette>
#include <QPushButton>
#include <QStringList>

#include <string>

// The half with a right answer is tested without a window, then the widget.
namespace
{
RoundSeatResult seatResult(const std::string& name, int roundScore, int totalScore,
                           unsigned int winStreak = 0, unsigned int lossStreak = 0)
{
    RoundSeatResult seat;
    seat.name = name;
    seat.hasBet = true;
    seat.bet = 2;
    seat.tricksWon = 2;
    seat.roundScore = roundScore;
    seat.totalScore = totalScore;
    seat.winStreak = winStreak;
    seat.lossStreak = lossStreak;
    return seat;
}

// A round whose next round counts for streaks, the ordinary case: only the one-card case below
// turns it off.
RoundResult roundResult(std::vector<RoundSeatResult> seats)
{
    RoundResult result;
    result.roundNumber = 7;
    result.roundCount = 26;
    result.trickCount = 6;
    result.roundType = romanian_whist::RoundType::Normal;
    result.nextRoundCountsForStreaks = true;
    result.seats = std::move(seats);
    return result;
}
}

TEST_CASE("The sheet's title names the round it reports", "[round-sheet]")
{
    const RoundResult result = roundResult({ seatResult("Ana", 7, 34) });

    const QString title = roundsheet::titleFor(result);

    REQUIRE(title.contains(QStringLiteral("7")));

    // The card count in the info strip's own words, so the sheet cannot grow a second spelling: a
    // copy that built "%1 cards" would draw "1 cards" directly beneath a strip that says "1 card".
    REQUIRE(title.contains(infostrip::cardsText(6)));

    RoundResult oneCard = result;
    oneCard.trickCount = 1;

    REQUIRE(roundsheet::titleFor(oneCard).contains(infostrip::cardsText(1)));
    REQUIRE_FALSE(roundsheet::titleFor(oneCard).contains(QStringLiteral("1 cards")));

    // The round type in the info strip's own words, not a second spelling: two switches over
    // RoundType would be two sources for the same words, free to drift apart.
    REQUIRE(title.contains(infostrip::roundTypeText(romanian_whist::RoundType::Normal)));

    RoundResult forehead = result;
    forehead.roundType = romanian_whist::RoundType::Forehead;

    REQUIRE(roundsheet::titleFor(forehead).contains(
        infostrip::roundTypeText(romanian_whist::RoundType::Forehead)));
}

TEST_CASE("The result shows the total before and after this round", "[round-sheet]")
{
    // "34 +7 → 41" rather than one number: inside onRoundScored() the total does not include this
    // round yet, so either number alone reads differently on the two sides of the commit.
    const roundsheet::Result up = roundsheet::resultFor(seatResult("Ana", 7, 34));
    REQUIRE(up.before == QStringLiteral("34"));
    REQUIRE(up.score == QStringLiteral("+7"));
    REQUIRE(up.after == QStringLiteral("41"));

    // A losing round goes down, which a sum that ignored the score's sign would get wrong: 34 and a
    // round of -1 read 33, not 35.
    REQUIRE(roundsheet::resultFor(seatResult("Ana", -1, 34)).after == QStringLiteral("33"));
}

TEST_CASE("The round score carries its own sign", "[round-sheet]")
{
    // No cue is colour alone: the widget colours this column as well, and the sign is what survives
    // a player who cannot tell the two colours apart.
    REQUIRE(roundsheet::roundScoreFor(seatResult("Ana", 7, 0)) == QStringLiteral("+7"));

    // The minus sign is U+2212, not a hyphen: it is as wide as the plus in tabular figures, so the
    // column of scores lines up.
    REQUIRE(roundsheet::roundScoreFor(seatResult("Ana", -1, 0)) == QStringLiteral("\u22121"));

    // Zero went neither way and takes neither sign.
    REQUIRE(roundsheet::roundScoreFor(seatResult("Ana", 0, 0)) == QStringLiteral("0"));
}

TEST_CASE("A negative total takes the round score's minus sign", "[round-sheet]")
{
    // The totals and the round's score write the same minus sign, U+2212: a hyphen in one would
    // put two minus signs of different glyph and width beside each other in one cell.
    REQUIRE(roundsheet::resultFor(seatResult("Ana", 5, -3)).before == QStringLiteral("\u22123"));
    REQUIRE(roundsheet::resultFor(seatResult("Ana", -4, 1)).after == QStringLiteral("\u22123"));
}

TEST_CASE("The sheet's table has four headings, and only the score is toned", "[round-sheet]")
{
    RoundSheet sheet;
    sheet.showResult(roundResult({ seatResult("Ana", 7, 34) }));

    QStringList headings;

    for(const QLabel* label : sheet.findChildren<QLabel*>())
    {
        for(const char* word : { "Player", "Bid", "Taken", "Result", "Round", "Total" })
        {
            if(label->text() == QString::fromUtf8(word))
                headings << label->text();
        }
    }

    REQUIRE(headings == QStringList{ "Player", "Bid", "Taken", "Result" });

    // The result reads whole, the totals either side of the round's score.
    const SheetTable* rows = sheet.findChild<SheetTable*>(QStringLiteral("roundRows"));
    REQUIRE(rows != nullptr);
    REQUIRE(rows->words(0, 3) == QStringLiteral("34 +7 \u2192 41"));

    // The sign in red and green as well as in the text: the row's round score.
    const QLabel* score = nullptr;

    for(const QLabel* label : sheet.findChildren<QLabel*>())
    {
        if(label->text() == QStringLiteral("+7"))
            score = label;
    }

    REQUIRE(score != nullptr);
    REQUIRE(score->palette().color(QPalette::WindowText) == Theme::dark().table.good);
}

TEST_CASE("The streak warning fires on four, and only on four", "[round-sheet]")
{
    // The engine pays out on the fifth, so four is the round at which a player can still do
    // something about it. The counts already include the round being reported, because
    // calculateScores() updates them before onRoundScored() fires.
    const auto warnsAtLoss = [](unsigned int streak)
    {
        return !roundsheet::streakWarnings(roundResult({ seatResult("Ana", -1, 30, 0, streak) }))
                    .isEmpty();
    };

    REQUIRE_FALSE(warnsAtLoss(0));
    REQUIRE_FALSE(warnsAtLoss(3));
    REQUIRE(warnsAtLoss(4));

    // Five has already paid out: a warning there would tell the player about something that has
    // happened, not something coming.
    REQUIRE_FALSE(warnsAtLoss(5));
}

TEST_CASE("The streak warning names the seat and both directions", "[round-sheet]")
{
    const QStringList missing =
        roundsheet::streakWarnings(roundResult({ seatResult("Ana", -1, 30, 0, 4) }));

    REQUIRE(missing.size() == 1);
    REQUIRE(missing.at(0).contains(QStringLiteral("Ana")));
    REQUIRE(missing.at(0).contains(QStringLiteral("10")));

    const QStringList hitting =
        roundsheet::streakWarnings(roundResult({ seatResult("Bogdan", 7, 30, 4, 0) }));

    REQUIRE(hitting.size() == 1);
    REQUIRE(hitting.at(0).contains(QStringLiteral("Bogdan")));

    // The two are different sentences: one is a cost and the other a reward, and
    // a warning that read the same either way would be worse than none.
    REQUIRE(missing.at(0) != hitting.at(0));
}

TEST_CASE("Every seat on four is warned, not just the first", "[round-sheet]")
{
    // A loop that returned at the first seat on four would leave the other of two such players
    // never learning that their fifth costs or earns 10. One of each direction also catches an
    // earlier win streak silencing a later loss streak, and one sentence reused for both.
    const QStringList lines = roundsheet::streakWarnings(
        roundResult({ seatResult("Ana", 7, 30, 4, 0), seatResult("Bogdan", 3, 30), // on neither
                      seatResult("Cristina", -1, 30, 0, 4) }));

    REQUIRE(lines.size() == 2);

    REQUIRE(lines.at(0).contains(QStringLiteral("Ana")));
    REQUIRE(lines.at(1).contains(QStringLiteral("Cristina")));

    // The seat on neither is not named anywhere in either line.
    REQUIRE_FALSE(lines.join(QLatin1Char('\n')).contains(QStringLiteral("Bogdan")));

    // Ana is up and Cristina is down, so these are two different sentences, not one sentence with
    // two names in it.
    REQUIRE(lines.at(0) != lines.at(1));
}

TEST_CASE("The streak warning is silent when the next round deals one card", "[round-sheet]")
{
    // One-card rounds count for neither direction of a streak, so "a fifth costs 10" is false when
    // the next round is one, in a way no eye would catch. The flag is the only way to know: no
    // snapshot carries a fact about the next round, and the GUI thread may not ask the engine.
    RoundResult result = roundResult({ seatResult("Ana", -1, 30, 0, 4) });

    REQUIRE_FALSE(roundsheet::streakWarnings(result).isEmpty());

    result.nextRoundCountsForStreaks = false;
    REQUIRE(roundsheet::streakWarnings(result).isEmpty());
}

TEST_CASE("A long name is shortened in the names' column and kept whole as its tooltip",
          "[round-sheet]")
{
    RoundSheet sheet;
    sheet.showResult(roundResult({ seatResult("Bartholomew Fairbanks", 7, 34),
                                   seatResult("Ana", -1, 20) }));

    const SheetTable* rows = sheet.findChild<SheetTable*>(QStringLiteral("roundRows"));
    REQUIRE(rows != nullptr);

    const QLabel* longName = rows->cell(0, 0);
    REQUIRE(longName->text().endsWith(QChar(0x2026)));
    REQUIRE(longName->toolTip() == QStringLiteral("Bartholomew Fairbanks"));

    const QLabel* shortName = rows->cell(1, 0);
    REQUIRE(shortName->text() == QStringLiteral("Ana"));
    REQUIRE(shortName->toolTip().isEmpty());
}

TEST_CASE("The sheet draws a row for every seat, and rebuilds between rounds", "[round-sheet]")
{
    // The widget half, constructible because TestApp is a QApplication on the
    // offscreen platform.
    RoundSheet sheet;

    sheet.showResult(roundResult({ seatResult("Ana", 7, 34), seatResult("Bogdan", -1, 34),
                                   seatResult("Cristina", 5, 23) }));

    const auto labelsSaying = [&sheet](const QString& text)
    {
        int found = 0;
        for(const QLabel* label : sheet.findChildren<QLabel*>())
            if(label->text() == text)
                found++;
        return found;
    };

    REQUIRE(labelsSaying(QStringLiteral("Ana")) == 1);
    REQUIRE(labelsSaying(QStringLiteral("Cristina")) == 1);

    // A second round replaces the first rather than appending to it: the grid is reused across
    // every round of a game, and QGridLayout::rowCount() never shrinks, which is the trap
    // SheetTable::addRow() counts its own rows to avoid.
    sheet.showResult(roundResult({ seatResult("Ana", 2, 41), seatResult("Bogdan", -3, 33),
                                   seatResult("Cristina", 5, 28) }));

    REQUIRE(labelsSaying(QStringLiteral("Ana")) == 1);

    // And a game with fewer seats after one with more, which is what a second game through the same
    // window can be.
    sheet.showResult(roundResult({ seatResult("Ana", 1, 43) }));

    REQUIRE(labelsSaying(QStringLiteral("Ana")) == 1);
    REQUIRE(labelsSaying(QStringLiteral("Cristina")) == 0);
}

TEST_CASE("The sheet shows the streak warning only when there is one", "[round-sheet]")
{
    RoundSheet sheet;

    const auto warningLabel = [&sheet]
    {
        return sheet.findChild<QLabel*>(QStringLiteral("streakWarning"));
    };

    sheet.showResult(roundResult({ seatResult("Ana", 7, 34) }));
    REQUIRE(warningLabel() != nullptr);
    REQUIRE_FALSE(warningLabel()->isVisible());

    sheet.showResult(roundResult({ seatResult("Ana", -1, 34, 0, 4) }));
    REQUIRE(warningLabel()->text().contains(QStringLiteral("Ana")));

    // Two seats on four both go in the label, joined rather than one of them dropped.
    sheet.showResult(roundResult({ seatResult("Ana", -1, 34, 0, 4),
                                   seatResult("Bogdan", 7, 34, 4, 0) }));

    REQUIRE(warningLabel()->text().contains(QStringLiteral("Ana")));
    REQUIRE(warningLabel()->text().contains(QStringLiteral("Bogdan")));

    // The warning goes away again: one left standing from the round before is worse than none,
    // since it names a streak that has just been broken.
    sheet.showResult(roundResult({ seatResult("Ana", 7, 33) }));
    REQUIRE(warningLabel()->text().isEmpty());
}

TEST_CASE("The round sheet's quiet Round history sits before Continue", "[round-sheet]")
{
    // The mock-up's [Round history] beside its deal button: the whole game so far, without taking
    // Enter from Continue.
    RoundSheet sheet;
    sheet.showResult(roundResult({ seatResult("Ana", 7, 34) }));

    QPushButton* history = sheet.findChild<QPushButton*>("roundHistory");
    QPushButton* continueButton = sheet.findChild<QPushButton*>("continueRound");
    REQUIRE(history != nullptr);
    REQUIRE(continueButton != nullptr);

    REQUIRE(static_cast<SheetButton*>(history)->kind() == SheetButton::Kind::Quiet);
    REQUIRE(continueButton->isDefault());
    REQUIRE_FALSE(history->isDefault());
    REQUIRE_FALSE(history->autoDefault());

    sheet.resize(1280, 754);
    sheet.show();
    QCoreApplication::processEvents();

    REQUIRE(history->geometry().right() < continueButton->geometry().left());

    int asked = 0;
    QObject::connect(&sheet, &RoundSheet::historyRequested, [&asked] { asked++; });

    history->click();
    REQUIRE(asked == 1);
}
