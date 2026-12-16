#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

#include "TableFixtures.h"
#include "table/RackItem.h"
#include "table/TableLayout.h"
#include "table/TableScene.h"
#include "table/TableSpace.h"
#include "ui/NewGameDialog.h"

#include <QSizeF>
#include <QString>

#include <algorithm>
#include <memory>
#include <string>
#include <vector>

// Where everything goes in a window: the least and most text sizes, the forms the panels take
// as the window shrinks, the edge panels, and the least window every table fits.

namespace
{

using tablelayout::Layout;

// The panels' sizes for a table of `seats` players, as the scene gives them to the layout.
// `name` is every player's name, which sets the scoreboard's width.
tablelayout::Sizes sizesFor(unsigned int seats, const std::string& name = {})
{
    GameSnapshot snapshot = fullTable();
    snapshot.seats.resize(seats);
    snapshot.betsPlaced = seats;
    std::erase_if(snapshot.table,
                  [seats](const PlayedCardView& played) { return played.seatIndex >= seats; });

    if(!name.empty())
    {
        for(SeatView& seat : snapshot.seats)
            seat.name = name;
    }

    TableScene scene;
    scene.setSnapshot(std::make_shared<const GameSnapshot>(snapshot));

    return scene.layoutSizes();
}

// Every panel the layout placed, but your card, which is on your hand on purpose.
std::vector<QRectF> panelsOf(const Layout& layout)
{
    std::vector<QRectF> rects(layout.seats.begin() + 1, layout.seats.end());

    rects.push_back(layout.history.united(layout.lastTrick));
    rects.push_back(layout.round);
    rects.push_back(layout.scores);
    rects.push_back(layout.scoreTab);
    rects.push_back(layout.trickTab);

    if(layout.trickShown)
        rects.push_back(layout.trick);

    return rects;
}

bool apart(const QRectF& a, const QRectF& b)
{
    return a.right() <= b.left() || b.right() <= a.left() || a.bottom() <= b.top()
        || b.bottom() <= a.top();
}

// As long as New Game allows, in the widest capital: the scoreboard at its widest.
const std::string widestName = std::string(newgame::MaximumNameLength - 1, 'W') + "0";

const std::vector<QSizeF> windows{ { 1366.0, 640.0 },  { 1366.0, 722.0 },  { 1440.0, 810.0 },
                                   { 1536.0, 739.0 },  { 1600.0, 852.0 },  { 1920.0, 1034.0 },
                                   { 2560.0, 1394.0 }, { 3840.0, 2114.0 }, { 1366.0, 1300.0 },
                                   { 2400.0, 640.0 } };

}

TEST_CASE("Every window from the least up fits every table", "[table-layout]")
{
    const unsigned int seats = GENERATE(2u, 3u, 4u, 5u, 6u);
    const std::string name = GENERATE(std::string(), widestName);
    const bool watched = GENERATE(false, true);

    tablelayout::Sizes sizes = sizesFor(seats, name);
    sizes.watched = watched;

    for(const QSizeF& window : windows)
    {
        INFO(seats << " players, names '" << name << "', " << (watched ? "watched, " : "")
                   << window.width() << " x " << window.height());

        const tablelayout::Solved solved = tablelayout::solve(seats, window, sizes);
        INFO("why: " << solved.why.toStdString());
        REQUIRE(solved.layout.has_value());

        const Layout& layout = *solved.layout;
        REQUIRE(layout.fits);

        const QRectF room(QPointF(), window);
        const std::vector<QRectF> panels = panelsOf(layout);

        for(std::size_t i = 0; i < panels.size(); i++)
        {
            REQUIRE(room.contains(panels[i]));

            for(std::size_t j = i + 1; j < panels.size(); j++)
            {
                // A tab overlaps its own panel's edge on purpose.
                const bool ownTab = (panels[i] == layout.scores && panels[j] == layout.scoreTab)
                                 || (panels[i] == layout.trickTab && panels[j] == layout.trick);

                if(!ownTab)
                    REQUIRE(apart(panels[i], panels[j]));
            }
        }
    }
}

TEST_CASE("The least window is the smallest every table fits", "[table-layout]")
{
    const QSizeF least(tablelayout::leastViewport);

    for(unsigned int seats = 2; seats <= 6; seats++)
    {
        INFO(seats << " players");
        REQUIRE(tablelayout::solve(seats, least, sizesFor(seats)).layout.has_value());
        REQUIRE(tablelayout::solve(seats, least, sizesFor(seats, widestName)).layout.has_value());
    }

    // Six players need all of its height.
    REQUIRE_FALSE(tablelayout::solve(6, least - QSizeF(0.0, 12.0), sizesFor(6)).layout);
}

TEST_CASE("Below the least window there is still a layout, though it may overlap", "[table-layout]")
{
    const Layout layout = tablelayout::layOut(6, QSizeF(900.0, 500.0), sizesFor(6));

    REQUIRE_FALSE(layout.fits);
    REQUIRE(layout.board > 0.0);
    REQUIRE(layout.seats.size() == 6);
    REQUIRE_FALSE(layout.scoresOpen);
    REQUIRE_FALSE(layout.trickShown);
}

TEST_CASE("Text keeps between its least and most sizes", "[table-layout]")
{
    const unsigned int seats = GENERATE(2u, 4u, 6u);
    const tablelayout::Sizes sizes = sizesFor(seats);

    for(const QSizeF& window : windows)
    {
        INFO(seats << " players, " << window.width() << " x " << window.height());

        const Layout layout = tablelayout::layOut(seats, window, sizes);
        const tablelayout::Scales& scales = layout.scales;

        // In pixels: the edge panels' body text, the names, the bid question, your cards.
        const qreal body = scales.trick * 17.0;
        const qreal name = scales.seat * 25.0;
        const qreal question = scales.strip * 34.0;
        const qreal hand = scales.hand * 225.0;

        REQUIRE(body >= tablelayout::bodyLeast - 1e-9);
        REQUIRE(body <= tablelayout::bodyMost + 1e-9);
        REQUIRE(name >= tablelayout::nameLeast - 1e-9);
        REQUIRE(name <= tablelayout::nameMost + 1e-9);
        REQUIRE(question >= tablelayout::questionLeast - 1e-9);
        REQUIRE(question <= tablelayout::questionMost + 1e-9);
        REQUIRE(hand >= tablelayout::handLeast - 1e-9);
        REQUIRE(hand <= tablelayout::handMost + 1e-9);
    }
}

TEST_CASE("A smaller window never takes back a smaller form", "[table-layout]")
{
    const unsigned int seats = GENERATE(2u, 3u, 4u, 5u, 6u);
    const tablelayout::Sizes sizes = sizesFor(seats);

    const QSizeF from(1920.0, 1034.0);
    const QSizeF to(tablelayout::leastViewport);
    tablelayout::Forms last;

    for(int step = 0; step <= 40; step++)
    {
        const qreal f = step / 40.0;
        const QSizeF window = from + (to - from) * f;

        INFO(seats << " players, " << window.width() << " x " << window.height());

        const Layout layout = tablelayout::layOut(seats, window, sizes);

        REQUIRE((!last.slimTop || layout.forms.slimTop));
        REQUIRE((!last.slimYou || layout.forms.slimYou));
        REQUIRE((!last.icons || layout.forms.icons));

        last = layout.forms;
    }
}

TEST_CASE("Your card overlaps your hand and every other card is off the table", "[table-layout]")
{
    const unsigned int seats = GENERATE(2u, 3u, 4u, 5u, 6u);
    const Layout layout = tablelayout::layOut(seats, QSizeF(1920.0, 1034.0), sizesFor(seats));

    REQUIRE(layout.seats[0].intersects(layout.fan));

    const qreal wood = 510.0 * layout.board;

    for(unsigned int position = 1; position < seats; position++)
    {
        INFO("position " << position);

        const QRectF card = layout.seats[position];
        const QPointF near(std::clamp(layout.centre.x(), card.left(), card.right()),
                           std::clamp(layout.centre.y(), card.top(), card.bottom()));

        REQUIRE(QLineF(near, layout.centre).length() >= wood);
    }
}

// Nobody plays, so the bottom player's cards stand in a rack on the rim and not in a hand.
TEST_CASE("A watched game's bottom card keeps clear of its rack", "[table-layout]")
{
    const unsigned int seats = GENERATE(2u, 3u, 4u, 5u, 6u);

    tablelayout::Sizes sizes = sizesFor(seats);
    sizes.watched = true;

    const qreal reach = tablespace::rackRadius + rackitem::extent(rackitem::mostCards).bottom();

    for(const QSizeF& window : windows)
    {
        INFO(seats << " players, " << window.width() << " x " << window.height());

        const Layout layout = tablelayout::layOut(seats, window, sizes);

        REQUIRE(layout.seats[0].top() >= layout.centre.y() + reach * layout.board);
    }
}

TEST_CASE("With four or five players the edge panels are under the side players", "[table-layout]")
{
    const unsigned int seats = GENERATE(4u, 5u);
    const Layout layout = tablelayout::layOut(seats, QSizeF(1920.0, 1034.0), sizesFor(seats));

    // The side players' cards lowest on each side, by their bottoms.
    qreal left = 0.0;
    qreal right = 0.0;

    for(unsigned int position = 1; position < seats; position++)
    {
        const QRectF card = layout.seats[position];

        if(card.center().x() < layout.centre.x())
            left = std::max(left, card.bottom());
        else
            right = std::max(right, card.bottom());
    }

    REQUIRE(layout.scores.top() > right);
    REQUIRE(layout.trickTab.top() > left);
}

TEST_CASE("Edge panels open where they fit", "[table-layout]")
{
    const Layout layout = tablelayout::layOut(4, QSizeF(1920.0, 1034.0), sizesFor(4));

    REQUIRE(layout.scoresOpen);
    REQUIRE(layout.trickShown);
    REQUIRE(layout.scores.right() == 1920.0 - tablelayout::inset);
    REQUIRE(layout.trick.left() == tablelayout::inset);
}

TEST_CASE("A drag folds an edge panel but does not open one", "[table-layout]")
{
    const tablelayout::Sizes sizes = sizesFor(4);

    tablelayout::Wanted dragging;
    dragging.mayOpen = false;
    dragging.mayShow = false;

    const Layout during = tablelayout::layOut(4, QSizeF(1920.0, 1034.0), sizes, dragging);

    REQUIRE_FALSE(during.scoresOpen);
    REQUIRE_FALSE(during.trickShown);

    // Let go: both open again.
    const Layout after = tablelayout::layOut(4, QSizeF(1920.0, 1034.0), sizes);

    REQUIRE(after.scoresOpen);
    REQUIRE(after.trickShown);
}

TEST_CASE("The player's choice for an edge panel holds whether or not it fits", "[table-layout]")
{
    const tablelayout::Sizes sizes = sizesFor(6);

    tablelayout::Wanted folded;
    folded.scoresOpen = false;
    folded.trickShown = false;

    const Layout roomy = tablelayout::layOut(6, QSizeF(2560.0, 1394.0), sizes, folded);

    REQUIRE_FALSE(roomy.scoresOpen);
    REQUIRE_FALSE(roomy.trickShown);

    tablelayout::Wanted open;
    open.scoresOpen = true;
    open.trickShown = true;

    const Layout tight = tablelayout::layOut(6, QSizeF(tablelayout::leastViewport), sizes, open);

    REQUIRE(tight.scoresOpen);
    REQUIRE(tight.trickShown);
}

TEST_CASE("The layout's transform puts the table's centre where it says", "[table-layout]")
{
    const Layout layout = tablelayout::layOut(4, QSizeF(1600.0, 900.0), sizesFor(4));

    const QPointF centre = layout.transform().map(QPointF(768.0, 512.0));

    REQUIRE(std::abs(centre.x() - layout.centre.x()) < 1e-9);
    REQUIRE(std::abs(centre.y() - layout.centre.y()) < 1e-9);

    const QPointF corner(100.0, 50.0);
    const QPointF back = layout.transform().map(layout.toTable(corner));

    REQUIRE(std::abs(back.x() - corner.x()) < 1e-9);
    REQUIRE(std::abs(back.y() - corner.y()) < 1e-9);
}
