#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include "table/TableSpace.h"

#include <QSizeF>

#include <cstddef>

// The table's coordinates, and the two questions about them with a right answer: how much the
// window scales them by, and which card size a seat count plays at. Everything else in
// TableSpace.h is a number copied from the mock-up, and a test repeating it would check the copy.

namespace
{

// The box and its margins at a scale of exactly one: 1880 + 16 + 16 across, and
// 1324 + 10 + 8 down.
const QSizeF unscaled(1912.0, 1342.0);

}

TEST_CASE("The fit scale is one at the box's own size and grows with the window", "[table-space]")
{
    REQUIRE(tablespace::fitScale(unscaled) == Catch::Approx(1.0));

    // Twice the room inside the margins is twice the scale - which is the margins
    // staying in device pixels rather than scaling with the table.
    REQUIRE(tablespace::fitScale(QSizeF(1880.0 * 2.0 + 32.0, 1324.0 * 2.0 + 18.0))
            == Catch::Approx(2.0));
}

// One scale serves both axes, the smaller of the two, so the table stays round and the whole box
// fits. A window much wider than the box's aspect is limited by its height, and one much taller by
// its width; the other axis's scale would push the box off the screen.
TEST_CASE("The fit scale is the tighter of the two axes", "[table-space]")
{
    // Height-limited: wide and short.
    REQUIRE(tablespace::fitScale(QSizeF(4000.0, 1324.0 / 2.0 + 18.0)) == Catch::Approx(0.5));

    // Width-limited: narrow and tall.
    REQUIRE(tablespace::fitScale(QSizeF(1880.0 / 2.0 + 32.0, 4000.0)) == Catch::Approx(0.5));
}

TEST_CASE("A viewport with no room inside its margins has no fit scale", "[table-space]")
{
    // Zero rather than a negative or a division by zero.
    REQUIRE(tablespace::fitScale(QSizeF()) == 0.0);
    REQUIRE(tablespace::fitScale(QSizeF(32.0, 500.0)) == 0.0);
    REQUIRE(tablespace::fitScale(QSizeF(500.0, 18.0)) == 0.0);
}

// The larger card up to four seats, the smaller from five, as table.js's trickSize() has it.
TEST_CASE("Played cards are the larger size up to four seats", "[table-space]")
{
    for(std::size_t seats = 2; seats <= 4; seats++)
        REQUIRE(tablespace::playedCardHeight(seats) == Catch::Approx(205.2));

    for(std::size_t seats = 5; seats <= 6; seats++)
        REQUIRE(tablespace::playedCardHeight(seats) == Catch::Approx(181.2));
}
