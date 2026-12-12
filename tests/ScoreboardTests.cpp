#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include "table/ScoreboardItem.h"

#include <QImage>
#include <QPainter>
#include <QString>

#include <algorithm>
#include <cmath>
#include <vector>

using romanian_whist::Card;
using romanian_whist::GamePhase;
using romanian_whist::Rank;
using romanian_whist::Suit;

// What the scoreboard says, tested without a window: the formatter is the only part with a right
// answer, so the only part worth a test. The strings go through QCoreApplication::translate() and
// TestApp installs no translator, so the English source text is safe to assert on.
namespace
{

SeatView seatWith(const char* name, unsigned int bidOrder)
{
    SeatView seat;

    seat.name = name;
    seat.bidOrder = bidOrder;

    return seat;
}

GameSnapshot fourSeats()
{
    GameSnapshot snapshot;

    snapshot.seats.push_back(seatWith("Ana", 1));
    snapshot.seats.push_back(seatWith("Bogdan", 2));
    snapshot.seats.push_back(seatWith("Cristina", 3));
    snapshot.seats.push_back(seatWith("Dan", 4));

    for(unsigned int i = 0; i < 4; i++)
        snapshot.seats[i].seatIndex = i;

    return snapshot;
}

GameSnapshot roundOf(unsigned int number, unsigned int count, unsigned int cards)
{
    GameSnapshot snapshot = fourSeats();

    snapshot.roundNumber = number;
    snapshot.roundCount = count;
    snapshot.trickCount = cards;

    return snapshot;
}

}

// ---- the rows ----

// hasBet is on the snapshot for exactly this, telling a genuine bid of 0 from no bid at all. A
// scoreboard that reads `bet` without it shows four seats bidding nothing and sitting exactly on
// target for the whole of the bidding, which is wrong in the most plausible-looking way.
TEST_CASE("A seat that has not bid shows a dash, not a zero", "[scoreboard]")
{
    GameSnapshot snapshot = fourSeats();

    // Ana has bid nothing - genuinely, deliberately. Bogdan has not bid at all.
    snapshot.seats[0].hasBet = true;
    snapshot.seats[0].bet = 0;

    snapshot.seats[1].hasBet = false;
    snapshot.seats[1].bet = 0;

    const std::vector<scoreboard::Row> rows = scoreboard::rowsFor(snapshot);

    REQUIRE(rows.size() == 4);
    REQUIRE(rows[0].bid == QStringLiteral("0"));
    REQUIRE(rows[1].bid == QStringLiteral("–"));
}

TEST_CASE("Nobody has taken a trick while the round is being bid", "[scoreboard]")
{
    // A column of zeros in the taken column would read as a result.
    GameSnapshot snapshot = fourSeats();

    snapshot.phase = GamePhase::Betting;

    for(const scoreboard::Row& row : scoreboard::rowsFor(snapshot))
        REQUIRE(row.taken == QStringLiteral("–"));

    snapshot.phase = GamePhase::Playing;
    snapshot.seats[2].tricksWon = 2;

    const std::vector<scoreboard::Row> rows = scoreboard::rowsFor(snapshot);

    REQUIRE(rows[0].taken == QStringLiteral("0"));
    REQUIRE(rows[2].taken == QStringLiteral("2"));
}

TEST_CASE("The rows are in bid order", "[scoreboard]")
{
    // Whoever bids first this round is the top row, as the mock-up's are.
    GameSnapshot snapshot = fourSeats();

    snapshot.seats[0].bidOrder = 3;
    snapshot.seats[1].bidOrder = 4;
    snapshot.seats[2].bidOrder = 1;
    snapshot.seats[3].bidOrder = 2;

    const std::vector<scoreboard::Row> rows = scoreboard::rowsFor(snapshot);

    REQUIRE(rows[0].name == QStringLiteral("Cristina"));
    REQUIRE(rows[1].name == QStringLiteral("Dan"));
    REQUIRE(rows[2].name == QStringLiteral("Ana"));
    REQUIRE(rows[3].name == QStringLiteral("Bogdan"));
}

TEST_CASE("A seat whose bid order is not known sorts after the rest by seat", "[scoreboard]")
{
    GameSnapshot snapshot = fourSeats();

    snapshot.seats[0].bidOrder = 0;
    snapshot.seats[1].bidOrder = 2;
    snapshot.seats[2].bidOrder = 0;
    snapshot.seats[3].bidOrder = 1;

    const std::vector<scoreboard::Row> rows = scoreboard::rowsFor(snapshot);

    REQUIRE(rows[0].name == QStringLiteral("Dan"));
    REQUIRE(rows[1].name == QStringLiteral("Bogdan"));
    REQUIRE(rows[2].name == QStringLiteral("Ana"));
    REQUIRE(rows[3].name == QStringLiteral("Cristina"));
}

TEST_CASE("The row on turn is marked and no other", "[scoreboard]")
{
    GameSnapshot snapshot = fourSeats();

    snapshot.activeSeat = 2;

    const std::vector<scoreboard::Row> rows = scoreboard::rowsFor(snapshot);

    REQUIRE(rows[2].turn);
    REQUIRE_FALSE(rows[0].turn);
    REQUIRE_FALSE(rows[1].turn);
    REQUIRE_FALSE(rows[3].turn);

    // -1 is "nobody", between turns: no row is marked.
    snapshot.activeSeat = -1;

    for(const scoreboard::Row& row : scoreboard::rowsFor(snapshot))
        REQUIRE_FALSE(row.turn);
}

// The engine keeps the round score and the committed total apart, and inside onRoundScored() they
// deliberately disagree: the gap the round sheet draws as "34 -> 41". A client that added them
// would be doing the engine's arithmetic, and doing it wrong for one frame a round.
TEST_CASE("The total is the engine's, never the round added to it", "[scoreboard]")
{
    GameSnapshot snapshot = fourSeats();

    snapshot.seats[0].roundScore = 7;
    snapshot.seats[0].totalScore = 34;
    snapshot.seats[1].totalScore = -3;

    const std::vector<scoreboard::Row> rows = scoreboard::rowsFor(snapshot);

    REQUIRE(rows[0].points == QStringLiteral("34"));
    REQUIRE(rows[1].points == QStringLiteral("-3"));
}

// The streak is a W or an L and its length. The letter carries which way it runs, so the colour is
// never the only cue.
TEST_CASE("A run reads as W or L and its length", "[scoreboard]")
{
    GameSnapshot snapshot = fourSeats();

    snapshot.seats[0].winStreak = 2;
    snapshot.seats[1].lossStreak = 3;

    const std::vector<scoreboard::Row> rows = scoreboard::rowsFor(snapshot);

    REQUIRE(rows[0].run == QStringLiteral("W2"));
    REQUIRE(rows[0].streak == scoreboard::Streak::Winning);

    REQUIRE(rows[1].run == QStringLiteral("L3"));
    REQUIRE(rows[1].streak == scoreboard::Streak::Losing);

    // Neither running: nothing at all, not "W0".
    REQUIRE(rows[2].run.isEmpty());
    REQUIRE(rows[2].streak == scoreboard::Streak::None);
}

TEST_CASE("Every row carries its own seat's numbers", "[scoreboard]")
{
    GameSnapshot snapshot = fourSeats();

    snapshot.phase = GamePhase::Playing;
    snapshot.seats[2].tricksWon = 3;
    snapshot.seats[2].winStreak = 4;
    snapshot.seats[2].totalScore = 27;

    snapshot.seats[3].lossStreak = 2;

    const std::vector<scoreboard::Row> rows = scoreboard::rowsFor(snapshot);

    // Order preserved, so a number cannot land on the row above or below - the
    // off-by-one this whole test exists for.
    REQUIRE(rows[0].name == QStringLiteral("Ana"));
    REQUIRE(rows[3].name == QStringLiteral("Dan"));

    REQUIRE(rows[2].taken == QStringLiteral("3"));
    REQUIRE(rows[2].run == QStringLiteral("W4"));
    REQUIRE(rows[2].points == QStringLiteral("27"));

    REQUIRE(rows[3].run == QStringLiteral("L2"));
}

// A panel's first paint, before any frame has arrived.
TEST_CASE("A snapshot with no seats produces no rows", "[scoreboard]")
{
    REQUIRE(scoreboard::rowsFor(GameSnapshot()).empty());
}

// ---- the columns ----

// As wide as its columns, not the mock-up's 236 shared out, so the panel clears the seat beside
// it, the top-right one, in a narrow window.
TEST_CASE("The panel is as wide as its columns", "[scoreboard]")
{
    const scoreboard::Columns columns = scoreboard::columnsFor(scoreboard::rowsFor(fourSeats()));

    REQUIRE(columns.run > 0.0);

    const QSizeF size = scoreboard::sizeFor(scoreboard::shownFor(fourSeats()));

    // The columns, and the border and padding round them - narrower than the
    // mock-up, for names this short.
    REQUIRE(std::abs(size.width() - (columns.sum() + 30.0)) < 1e-6);
    REQUIRE(size.width() < scoreboard::mockupWidth);
}

TEST_CASE("A longer name widens the panel, up to the mock-up's width", "[scoreboard]")
{
    const auto widthWith = [](const char* name)
    {
        GameSnapshot snapshot = fourSeats();
        snapshot.seats[2].name = name;

        return scoreboard::columnsFor(scoreboard::rowsFor(snapshot)).sum() + 30.0;
    };

    const qreal shorter = widthWith("Cris");
    const qreal longer = widthWith("Alexandru");
    const qreal tooLong = widthWith("Alexandrina-Maria Constantinescu");

    REQUIRE(longer > shorter);
    REQUIRE(std::abs(tooLong - scoreboard::mockupWidth) < 1e-6);
}

TEST_CASE("The columns hold still as the turn and the scores move", "[scoreboard]")
{
    // Measured from the names as though each carried the turn's mark, and the
    // numbers at their widest: a turn passing, or a score growing from 9 to 10,
    // moves nothing.
    GameSnapshot snapshot = fourSeats();

    const scoreboard::Columns before = scoreboard::columnsFor(scoreboard::rowsFor(snapshot));

    snapshot.activeSeat = 2;
    snapshot.seats[0].totalScore = 134;
    snapshot.seats[1].winStreak = 4;
    snapshot.seats[3].hasBet = true;
    snapshot.seats[3].bet = 8;

    REQUIRE(scoreboard::columnsFor(scoreboard::rowsFor(snapshot)) == before);

    // Nor do a two-digit run, which the engine never sends but costs nothing to
    // allow for, or a score gone negative.
    snapshot.seats[1].winStreak = 12;
    snapshot.seats[2].lossStreak = 11;
    snapshot.seats[0].totalScore = -134;

    REQUIRE(scoreboard::columnsFor(scoreboard::rowsFor(snapshot)) == before);
}

TEST_CASE("Names too long for the panel are what gives way", "[scoreboard]")
{
    // Every number column keeps its widest content, and the names take what is
    // left - elided when the panel draws them - rather than pushing the panel
    // wider or the numbers together.
    GameSnapshot snapshot = fourSeats();
    snapshot.seats[2].name = "Alexandrina-Maria Constantinescu";

    const scoreboard::Columns plain = scoreboard::columnsFor(scoreboard::rowsFor(fourSeats()));
    const scoreboard::Columns longer = scoreboard::columnsFor(scoreboard::rowsFor(snapshot));

    REQUIRE(longer.player > 0.0);
    REQUIRE(longer.bid <= plain.bid);
    REQUIRE(std::abs(longer.sum() - (scoreboard::mockupWidth - 30.0)) < 1e-6);
}

// Folded at the window's edge, the scoreboard keeps the names, bids and tricks, and the names keep
// the column they have open: folding narrows it by the points and the run whatever the names, so a
// table with long ones still fits the least window.
TEST_CASE("Folded, the panel loses its points and its run and keeps its names", "[scoreboard]")
{
    for(const char* name : { "Cris", "Alexandrina-Maria Constantinescu" })
    {
        INFO(name);

        GameSnapshot snapshot = fourSeats();
        snapshot.seats[2].name = name;

        const std::vector<scoreboard::Row> rows = scoreboard::rowsFor(snapshot);
        const scoreboard::Columns open = scoreboard::columnsFor(rows);
        const scoreboard::Columns folded = scoreboard::columnsFor(rows, true);

        REQUIRE(folded.points == 0.0);
        REQUIRE(folded.run == 0.0);
        REQUIRE(folded.player == open.player);
        REQUIRE(folded.bid == open.bid);
        REQUIRE(folded.taken == open.taken);

        const scoreboard::Shown shown = scoreboard::shownFor(snapshot);
        const QSizeF openSize = scoreboard::sizeFor(shown);
        const QSizeF foldedSize = scoreboard::sizeFor(shown, true);

        REQUIRE(std::abs(openSize.width() - foldedSize.width() - open.points - open.run) < 1e-6);
        REQUIRE(foldedSize.height() == openSize.height());
    }
}

// The round's words have a panel of their own and the trump its tray, so only the seats move the
// scoreboard's height: a row each.
TEST_CASE("The panel's height follows the seat count and nothing else", "[scoreboard]")
{
    GameSnapshot snapshot = roundOf(7, 24, 6);
    snapshot.hasTrump = true;
    snapshot.trump = Card(Rank::Queen, Suit::Clubs);

    const auto height = [&snapshot]
    {
        return scoreboard::sizeFor(scoreboard::shownFor(snapshot)).height();
    };

    const qreal four = height();

    // Another round, no trump, every bid in.
    snapshot.hasTrump = false;
    snapshot.roundNumber = 8;
    snapshot.trickCount = 8;
    snapshot.betsPlaced = 4;
    snapshot.betSum = 9;

    REQUIRE(height() == four);

    snapshot.seats.push_back(seatWith("Elena", 5));
    const qreal five = height();

    snapshot.seats.push_back(seatWith("Florin", 6));
    const qreal six = height();

    REQUIRE(five > four);
    REQUIRE(six - five == Catch::Approx(five - four));
}

// The tutorial rings the run column, so the rectangle has to hold the run's heading and the cell of
// every seat and nothing of the points before it.
TEST_CASE("The run column has a place of its own, as tall as the table", "[scoreboard]")
{
    GameSnapshot snapshot = roundOf(7, 24, 6);

    for(SeatView& seat : snapshot.seats)
        seat.winStreak = 2;

    ScoreboardItem item(nullptr);
    REQUIRE(item.runRect().isEmpty());

    item.setSnapshot(snapshot, Theme::dark());

    const QRectF column = item.runRect();
    const QRectF panel(QPointF(), item.size());

    REQUIRE_FALSE(column.isEmpty());
    REQUIRE(panel.contains(column));

    // From the top of the heading to the foot of the last row: what the panel keeps above and
    // below is its border and padding, 13 each.
    REQUIRE(std::abs(column.top() - 13.0) < 1e-6);
    REQUIRE(std::abs(panel.height() - column.bottom() - 13.0) < 1e-6);

    // The run is the one text in its own colour, so where it is drawn is where that colour is.
    const QRectF box = item.boundingRect();
    QImage image(box.size().toSize(), QImage::Format_ARGB32_Premultiplied);
    image.fill(Qt::transparent);

    {
        QPainter painter(&image);
        painter.translate(-box.topLeft());
        item.paint(&painter, nullptr, nullptr);
    }

    const QColor good = Theme::dark().table.good;
    const auto isRun = [&good](QRgb pixel)
    {
        return std::abs(qRed(pixel) - good.red()) + std::abs(qGreen(pixel) - good.green())
                 + std::abs(qBlue(pixel) - good.blue())
             < 40;
    };

    int first = image.width();
    int last = -1;

    for(int y = 0; y < image.height(); y++)
    {
        for(int x = 0; x < image.width(); x++)
        {
            if(isRun(image.pixel(x, y)))
            {
                first = std::min(first, x);
                last = std::max(last, x);
            }
        }
    }

    REQUIRE(last >= first);

    const qreal runLeft = first + box.left();
    const qreal runRight = last + 1 + box.left();

    CHECK(column.left() <= runLeft);
    CHECK(column.right() >= runRight);

    // Around the run and no wider than its widest wording and a margin.
    CHECK(column.width() < (runRight - runLeft) * 3.0);

    item.setFolded(true);
    CHECK(item.runRect().isEmpty());
}
