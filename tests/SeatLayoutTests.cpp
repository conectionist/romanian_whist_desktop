#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include "table/SeatLayout.h"
#include "table/TableSpace.h"

#include <QPointF>
#include <QRectF>

#include <string>
#include <vector>

#include <algorithm>
#include <cmath>

// The seat table is asserted in the words it is written in, such as "human bottom; bots left, top,
// right", not in the panels' own coordinates, which would only prove the table equals itself. Each
// panel's centre is classified back into a side and compared with the words.
namespace
{

// The stage, whose centre is the table's: what a panel's side is read against.
const QRectF stage(QPointF(0.0, 0.0), tablespace::stage);

// Which of the eight compass points a centre sits at, relative to the rect's middle. The tolerance
// makes "bottom" mean bottom-centre rather than "somewhere below": a real off-centre panel is
// hundreds of units out, so anything between is a bug to catch.
enum class Side
{
    Bottom,
    BottomLeft,
    Left,
    TopLeft,
    Top,
    TopRight,
    Right,
    BottomRight
};

Side sideOf(QPointF centre, QRectF rect)
{
    const qreal toleranceX = rect.width() * 0.01;
    const qreal toleranceY = rect.height() * 0.01;

    const qreal dx = centre.x() - rect.center().x();
    const qreal dy = centre.y() - rect.center().y();

    const bool centredX = std::abs(dx) < toleranceX;
    const bool centredY = std::abs(dy) < toleranceY;

    if(centredX)
        return dy > 0 ? Side::Bottom : Side::Top;

    if(centredY)
        return dx < 0 ? Side::Left : Side::Right;

    if(dy > 0)
        return dx < 0 ? Side::BottomLeft : Side::BottomRight;

    return dx < 0 ? Side::TopLeft : Side::TopRight;
}

std::vector<QRectF> panelsFor(unsigned int seatCount, int humanSeat)
{
    std::vector<QRectF> panels;

    for(unsigned int seat = 0; seat < seatCount; seat++)
        panels.push_back(seatlayout::panelRect(seatCount, humanSeat, seat));

    return panels;
}

std::vector<Side> sidesFor(unsigned int seatCount, int humanSeat)
{
    std::vector<Side> sides;

    for(const QRectF& panel : panelsFor(seatCount, humanSeat))
        sides.push_back(sideOf(panel.center(), stage));

    return sides;
}

// Each seat count's placement in words, from the bottom seat clockwise.
const std::vector<std::vector<Side>> rows = {
    { Side::Bottom, Side::Top },
    { Side::Bottom, Side::TopLeft, Side::TopRight },
    { Side::Bottom, Side::Left, Side::Top, Side::Right },
    { Side::Bottom, Side::BottomLeft, Side::TopLeft, Side::TopRight, Side::BottomRight },
    { Side::Bottom, Side::BottomLeft, Side::TopLeft, Side::Top, Side::TopRight, Side::BottomRight }
};

// How far the nearest point of `rect` is from the table's centre.
qreal clearance(const QRectF& rect)
{
    const QPointF centre = tablespace::centre;
    const qreal x = std::clamp(centre.x(), rect.left(), rect.right());
    const qreal y = std::clamp(centre.y(), rect.top(), rect.bottom());

    return std::hypot(x - centre.x(), y - centre.y());
}

}

// Each row read off the words. The human is seat 0 here so that the vector reads in the same order
// as the words.
TEST_CASE("Each seat count puts its seats on the sides listed, from the bottom seat clockwise",
          "[seat-layout]")
{
    SECTION("2 - human bottom; bot top")
    {
        REQUIRE(sidesFor(2, 0) == rows[0]);
    }

    SECTION("3 - human bottom; bots top-left, top-right")
    {
        REQUIRE(sidesFor(3, 0) == rows[1]);
    }

    SECTION("4 - human bottom; bots left, top, right")
    {
        REQUIRE(sidesFor(4, 0) == rows[2]);
    }

    SECTION("5 - human bottom; bots bottom-left, top-left, top-right, bottom-right")
    {
        REQUIRE(sidesFor(5, 0) == rows[3]);
    }

    SECTION("6 - human bottom; bots bottom-left, top-left, top, top-right, bottom-right")
    {
        REQUIRE(sidesFor(6, 0) == rows[4]);
    }
}

// The human is always at bottom-centre, the one thing true of every table size. An offset that
// ignored humanSeat would pass wherever the human happens to be seat 0.
TEST_CASE("The human seat is at bottom-centre whichever seat it is", "[seat-layout]")
{
    for(unsigned int seatCount = 2; seatCount <= 6; seatCount++)
    {
        for(unsigned int human = 0; human < seatCount; human++)
        {
            INFO("seatCount " << seatCount << ", human " << human);

            const QRectF panel = seatlayout::panelRect(seatCount, static_cast<int>(human), human);

            REQUIRE(panel == tablespace::bottomPanel);
            REQUIRE(sideOf(panel.center(), stage) == Side::Bottom);
        }
    }
}

// Seats run in seat order, clockwise, so the play order on screen matches the play order in the
// game. A table mirrored left to right keeps the symmetric two-seat placement and reverses the
// rest; this asserts the direction itself.
TEST_CASE("Seats run clockwise from the human", "[seat-layout]")
{
    // The seat that plays after the human is on the left of the table, because bottom -> left is
    // clockwise on a screen whose y runs downward.
    for(unsigned int seatCount = 3; seatCount <= 6; seatCount++)
    {
        INFO("seatCount " << seatCount);

        const std::vector<QRectF> panels = panelsFor(seatCount, 0);

        REQUIRE(panels[1].center().x() < stage.center().x());
        REQUIRE(panels[seatCount - 1].center().x() > stage.center().x());
    }

    // And it is the human's neighbour that goes left, not seat 1 - which is the same assertion once
    // the human is not seat 0.
    const std::vector<Side> rotated = sidesFor(4, 2);

    REQUIRE(rotated[2] == Side::Bottom);
    REQUIRE(rotated[3] == Side::Left);
    REQUIRE(rotated[0] == Side::Top);
    REQUIRE(rotated[1] == Side::Right);
}

// The rows hold whoever sits at the bottom: each seat's panel is on the side its place clockwise
// from the bottom says, for every seat the human can have and in a spectator game.
TEST_CASE("Each seat count keeps its sides in order whoever is at the bottom", "[seat-layout]")
{
    for(unsigned int seatCount = 2; seatCount <= 6; seatCount++)
    {
        for(int humanSeat = -1; humanSeat < static_cast<int>(seatCount); humanSeat++)
        {
            INFO("seatCount " << seatCount << ", humanSeat " << humanSeat);

            const std::vector<Side> sides = sidesFor(seatCount, humanSeat);
            const unsigned int bottom = humanSeat < 0 ? 0 : static_cast<unsigned int>(humanSeat);

            for(unsigned int step = 0; step < seatCount; step++)
            {
                INFO("step " << step);
                REQUIRE(sides[(bottom + step) % seatCount] == rows[seatCount - 2][step]);
            }
        }
    }
}

// A spectator game has no human, and its table is laid out as though seat 0 were the human. One
// code path, and this is what says so.
TEST_CASE("A spectator game lays seats out as though seat 0 were the human", "[seat-layout]")
{
    for(unsigned int seatCount = 2; seatCount <= 6; seatCount++)
    {
        INFO("seatCount " << seatCount);
        REQUIRE(panelsFor(seatCount, -1) == panelsFor(seatCount, 0));
    }

    // A human seat that does not exist at this table is read as "nobody" rather
    // than wrapped into one that does - a rotated table would hide the caller's
    // bug behind a layout that merely looks odd.
    REQUIRE(panelsFor(4, 9) == panelsFor(4, -1));
}

// ---- the name panels ----

// The panels are placed by hand, per player count. The table is copied verbatim and the first case
// checks the copy; the rest check what the hand-tuning was for, clear of the table and of each
// other, so a bad edit to one number fails by name, not by looking off in a screenshot.

TEST_CASE("The panels sit where the mock-up puts them, for every seat count", "[seat-layout]")
{
    // Top-left corners from the first seat clockwise of the bottom one; the bottom seat itself is
    // centred under the table.
    const std::vector<std::vector<QPointF>> corners = {
        { { 628, -140 } },
        { { 96, 49 }, { 1160, 49 } },
        { { -34, 453 }, { 628, -140 }, { 1290, 453 } },
        { { -24, 611 }, { 96, 49 }, { 1160, 49 }, { 1280, 611 } },
        { { 1, 700 }, { 96, 49 }, { 628, -140 }, { 1160, 49 }, { 1255, 700 } }
    };

    for(unsigned int seatCount = 2; seatCount <= 6; seatCount++)
    {
        INFO("seatCount " << seatCount);

        const std::vector<QRectF> panels = panelsFor(seatCount, 0);

        REQUIRE(panels.front().size() == tablespace::panelSize);
        REQUIRE(panels.front().top() == 1046);
        REQUIRE(panels.front().center() == QPointF(768, 1105));

        // Each centred on the mock-up's 280 x 118 at its corner.
        for(unsigned int seat = 1; seat < seatCount; seat++)
        {
            INFO("seat " << seat);
            REQUIRE(panels[seat].size() == tablespace::panelSize);
            REQUIRE(panels[seat].center() == corners[seatCount - 2][seat - 1] + QPointF(140, 59));
        }
    }
}

TEST_CASE("Every panel sits outside the wooden rim", "[seat-layout]")
{
    // The rim is 510, and every panel's nearest point is at least 10 past it, which leaves the
    // opponents' racks their strip of rim.
    for(unsigned int seatCount = 2; seatCount <= 6; seatCount++)
    {
        for(const QRectF& panel : panelsFor(seatCount, 0))
        {
            INFO("seatCount " << seatCount << ", panel at " << panel.x() << ", " << panel.y());
            REQUIRE(clearance(panel) >= tablespace::woodRadius + 10.0);
        }
    }
}

TEST_CASE("No two panels overlap and all fit the box", "[seat-layout]")
{
    for(unsigned int seatCount = 2; seatCount <= 6; seatCount++)
    {
        const std::vector<QRectF> panels = panelsFor(seatCount, 0);

        for(std::size_t left = 0; left < panels.size(); left++)
        {
            INFO("seatCount " << seatCount << ", seat " << left);
            REQUIRE(tablespace::fitBox.contains(panels[left]));

            for(std::size_t right = left + 1; right < panels.size(); right++)
            {
                INFO("and seat " << right);
                REQUIRE_FALSE(panels[left].intersects(panels[right]));
            }
        }
    }
}

TEST_CASE("A table the panels have no row for gets no panels", "[seat-layout]")
{
    // The panels run from two to six seats. Anything else is not a table to invent a layout for,
    // and a seat that is not at the table has no place at it.
    REQUIRE(seatlayout::panelRect(0, 0, 0).isEmpty());
    REQUIRE(seatlayout::panelRect(1, 0, 0).isEmpty());
    REQUIRE(seatlayout::panelRect(7, 0, 0).isEmpty());
    REQUIRE(seatlayout::panelRect(4, 0, 4).isEmpty());
}

TEST_CASE("Somebody is seated only at a seat that is at the table", "[seat-layout]")
{
    REQUIRE(seatlayout::humanSeated(4, 0));
    REQUIRE(seatlayout::humanSeated(4, 3));

    // A spectator game, and an index past the table, read as nobody.
    REQUIRE_FALSE(seatlayout::humanSeated(4, -1));
    REQUIRE_FALSE(seatlayout::humanSeated(4, 4));
}

TEST_CASE("A seat's place is its panel, and its rack's angle unless it is yours", "[seat-layout]")
{
    for(unsigned int seatCount = 2; seatCount <= 6; seatCount++)
    {
        for(const int humanSeat : { -1, 0, 1 })
        {
            const seatlayout::Places all = seatlayout::places(seatCount, humanSeat);
            REQUIRE(all.size() == seatCount);

            for(unsigned int seat = 0; seat < seatCount; seat++)
            {
                INFO("seatCount " << seatCount << ", humanSeat " << humanSeat << ", seat " << seat);

                REQUIRE(all[seat].has_value());

                const seatlayout::Place& place = *all[seat];
                const bool yours = humanSeat == static_cast<int>(seat);

                REQUIRE(place.panel == seatlayout::panelRect(seatCount, humanSeat, seat));
                REQUIRE(place.human() == yours);

                // Yours has no rack, so no angle - not a 0 that is also the right-hand seat's.
                if(yours)
                    REQUIRE_FALSE(place.angle.has_value());
                else
                    REQUIRE(place.angle == seatlayout::rackAngle(place.panel));
            }
        }
    }

    // None for a seat with no panel.
    REQUIRE_FALSE(seatlayout::place(4, 0, 4));
    REQUIRE_FALSE(seatlayout::place(7, 0, 1));
}

// An empty panel's angle must not be 0, the right-hand seat's real one, or no rack would read as a
// rack to the right.
TEST_CASE("An empty panel has no rack angle", "[seat-layout]")
{
    REQUIRE_FALSE(seatlayout::rackAngle(QRectF()).has_value());
    REQUIRE(seatlayout::rackAngle(seatlayout::panelRect(4, 0, 3)).has_value());
}
