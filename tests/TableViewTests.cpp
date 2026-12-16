#include <catch2/catch_test_macros.hpp>

#include "TableFixtures.h"

#include "engine/Prompts.h"
#include "paint/CardRenderer.h"
#include "paint/Theme.h"
#include "table/BidStripItem.h"
#include "table/HandItem.h"
#include "table/LeadMarkItem.h"
#include "table/RackItem.h"
#include "table/RoundPanelItem.h"
#include "table/ScoreboardItem.h"
#include "table/SeatItem.h"
#include "table/SeatLayout.h"
#include "table/TableButtonItem.h"
#include "table/TableLayout.h"
#include "table/TableScene.h"
#include "table/TableSpace.h"
#include "table/TableTopItem.h"
#include "table/TableView.h"
#include "table/TrickPanelItem.h"

#include <romanian_whist/Card.h>

#include <QCoreApplication>
#include <QEventLoop>
#include <QGraphicsItem>
#include <QImage>
#include <QLineF>
#include <QPainter>
#include <QPoint>
#include <QPointF>
#include <QRect>
#include <QRectF>
#include <QSize>
#include <QTimer>
#include <QTransform>
#include <QtMath>

#include <cmath>
#include <cstddef>
#include <map>
#include <memory>

using romanian_whist::Card;
using romanian_whist::Rank;
using romanian_whist::Suit;

// The scale itself: the view draws a fixed table at the scale its layout gives, and a resize
// changes that scale and nothing on the table.

namespace
{

GameSnapshot seatedTable(unsigned int seats, int humanSeat)
{
    GameSnapshot snapshot;

    snapshot.humanSeat = humanSeat;
    snapshot.roundNumber = 1;
    snapshot.roundCount = 26;
    snapshot.trickCount = 8;
    snapshot.seats.resize(seats);

    for(unsigned int i = 0; i < seats; i++)
        snapshot.seats[i].seatIndex = i;

    return snapshot;
}

// Windows of every shape the scale has to handle: the screenshot size, a laptop, the size the suite
// plays at, an ultra-wide, one taller than it is wide, 16:10 at 1920 and 2560 x 1440. `shapes[0]`,
// the screenshot size, is where a case below starts.
const QSize shapes[] = { QSize(1920, 1080), QSize(1440, 900),  QSize(1000, 700), QSize(2560, 1080),
                         QSize(800, 1200),  QSize(1920, 1200), QSize(2560, 1440) };

}

// The view draws table space as the layout says: the table's centre where the layout puts it, at
// the layout's scale. Asked of the view through its own mapping, so it is what is drawn and not
// what the layout returns.
TEST_CASE("The table is drawn where its layout puts it, at its scale", "[table]")
{
    TableScene scene;

    scene.setTheme(Theme::light());
    scene.setSnapshot(std::make_shared<const GameSnapshot>(seatedTable(4, 1)));

    TableView view(&scene);
    view.show();

    for(const QSize& size : shapes)
    {
        INFO("window " << size.width() << "x" << size.height());

        view.resize(size);
        view.finishResize();

        REQUIRE(scene.layout().has_value());

        const tablelayout::Layout& layout = *scene.layout();
        const QTransform drawn = view.viewportTransform();
        const QPointF centre = drawn.map(tablespace::centre);

        REQUIRE(std::abs(centre.x() - layout.centre.x()) <= 1e-6);
        REQUIRE(std::abs(centre.y() - layout.centre.y()) <= 1e-6);
        REQUIRE(std::abs(drawn.m11() - layout.board) <= 1e-9);
        REQUIRE(std::abs(drawn.m22() - layout.board) <= 1e-9);

        // Where the table fits, the wood is wholly in the window.
        if(layout.fits)
        {
            const qreal wood = tablespace::woodRadius * layout.board;
            const QSize viewport = view.viewport()->size();

            REQUIRE(centre.x() - wood >= -1e-6);
            REQUIRE(centre.y() - wood >= -1e-6);
            REQUIRE(centre.x() + wood <= viewport.width() + 1e-6);
            REQUIRE(centre.y() + wood <= viewport.height() + 1e-6);
        }
    }
}

TEST_CASE("A watched game after a played one is laid out again, clear of the bottom rack",
          "[table]")
{
    TableScene scene;

    GameSnapshot played = seatedTable(3, 0);
    GameSnapshot watched = seatedTable(3, -1);

    for(GameSnapshot* game : { &played, &watched })
    {
        for(SeatView& seat : game->seats)
            seat.cardsLeft = rackitem::mostCards;
    }

    scene.setSnapshot(std::make_shared<const GameSnapshot>(played));

    TableView view(&scene);
    view.resize(1920, 904);
    view.show();

    REQUIRE(scene.layout().has_value());
    const qreal yours = scene.layout()->board;

    // As many players and the same names: only who plays has changed.
    scene.setSnapshot(std::make_shared<const GameSnapshot>(watched));

    const QPointF bottom = seatlayout::rackOrigin(*seatlayout::rackAngle(tablespace::bottomPanel));
    const RackItem* rack = nullptr;

    for(QGraphicsItem* item : scene.items())
    {
        const auto* found = dynamic_cast<const RackItem*>(item);

        if(found && found->isVisible() && QLineF(found->pos(), bottom).length() < 1e-9)
            rack = found;
    }

    REQUIRE(rack != nullptr);
    REQUIRE(rack->shown().count == rackitem::mostCards);

    const SeatItem* seat = scene.seatItem(0);
    const QRectF cards = rack->mapRectToScene(rackitem::extent(rackitem::mostCards));
    const QRectF panel = seat->mapRectToScene(seat->layoutFor().panel);

    REQUIRE(cards.bottom() <= panel.top());

    // And back: your card is on your hand again, at the table's size before.
    scene.setSnapshot(std::make_shared<const GameSnapshot>(played));

    REQUIRE(scene.layout()->board == yours);
    REQUIRE(scene.layout()->seats[0].intersects(scene.layout()->fan));
}

// A resize scales the table and moves nothing on it: the table, the racks, the trick and the rhombus
// are table space and only the view's transform changes, so a window dragged a few pixels cannot
// reflow them. Every item under your hand, asked for where it is, before and after.
TEST_CASE("A resize moves nothing on the table", "[table]")
{
    GameSnapshot snapshot = seatedTable(6, 1);

    snapshot.hand = { HandEntry{}, HandEntry{} };
    snapshot.table = { PlayedCardView{ 2 }, PlayedCardView{ 3 } };

    TableScene scene;

    scene.setTheme(Theme::light());
    scene.setSnapshot(std::make_shared<const GameSnapshot>(snapshot));

    TableView view(&scene);
    view.show();
    view.resize(shapes[0]);

    std::map<const QGraphicsItem*, QRectF> before;

    for(const QGraphicsItem* item : scene.items())
        before[item] = item->sceneBoundingRect();

    REQUIRE(before.size() > 6);

    for(const QSize& size : shapes)
    {
        INFO("window " << size.width() << "x" << size.height());

        view.resize(size);

        REQUIRE(scene.items().size() == static_cast<qsizetype>(before.size()));

        // Your hand and everything over it are placed for the window and are meant to move:
        // TableLayoutTests and HudTests hold them to their places.
        for(const QGraphicsItem* item : scene.items())
        {
            if(item->topLevelItem()->zValue() < tablespace::z::hand)
                REQUIRE(item->sceneBoundingRect() == before.at(item));
        }
    }
}

// ---- the room, which the view draws ----

// The room is the viewport's background, not the table's, so the view draws it: it knows its own
// viewport.
namespace
{

const QSize roomView(320, 200);

// A ratio of 2, where the blit can go wrong: drawPixmap's target rect is logical but its source
// rect is in the pixmap's own pixels, so one rect for both samples the top-left quarter of the
// room over the whole viewport. A ratio of 1, which is where the suite runs, hides it.
constexpr qreal roomRatio = 2.0;

// A ratio-2 canvas the size of the viewport: 640 x 400 physical pixels laid out
// over 320 x 200 logical ones, which is what a viewport on a retina screen is.
QImage roomCanvas()
{
    QImage image(roomView * roomRatio, QImage::Format_ARGB32);

    image.setDevicePixelRatio(roomRatio);
    image.fill(Qt::transparent);

    return image;
}

QImage expectedRoom(QSize size, qreal ratio)
{
    return Theme::light().room(size, ratio).toImage().convertToFormat(QImage::Format_ARGB32);
}

// A view of an empty table with the table itself hidden, so the room is the only thing drawn: these
// cases are about the room and how it is blitted, and the table lies over it and would be all they
// compared.
struct RoomView
{
    TableScene scene;
    TableView view{ &scene };

    RoomView()
    {
        scene.setTheme(Theme::light());

        for(QGraphicsItem* item : scene.items())
        {
            if(dynamic_cast<TableTopItem*>(item))
                item->hide();
        }

        view.resize(roomView);
        view.show();
    }
};

// Part of the viewport, rendered onto the same part of the canvas: source and
// target are one logical rect, so the canvas's ratio is the only scale between
// them - which is what painting the viewport on screen is.
void renderRegion(TableView& view, QImage& canvas, const QRect& region)
{
    QPainter painter(&canvas);

    view.render(&painter, QRectF(region), region);
}

}

TEST_CASE("The room is blitted 1:1 at a device pixel ratio of 2", "[table]")
{
    RoomView table;

    REQUIRE(table.view.viewport()->size() == roomView);

    QImage rendered = roomCanvas();
    renderRegion(table.view, rendered, QRect(QPoint(0, 0), roomView));

    // Painted at 640 x 400, drawn over 320 x 200 logical pixels: one pixmap pixel
    // per canvas pixel, and no trace of the table's transform, because the room
    // belongs to the viewport.
    REQUIRE(rendered == expectedRoom(roomView, roomRatio));
}

// The source rect is also offset by the exposed rect, so a partial repaint, which is every repaint
// once a card is moving over the table, reads from the wrong place as well as the wrong size. A fix
// that scaled the size but not the origin would pass a whole-viewport repaint and fail every frame.
TEST_CASE("A partial repaint samples its own region of the room", "[table]")
{
    RoomView table;

    const QRect exposed(160, 0, 160, 200);

    QImage rendered = roomCanvas();
    renderRegion(table.view, rendered, exposed);

    // The same region, in the physical pixels both images are addressed in.
    const QRect physical(exposed.topLeft() * roomRatio, exposed.size() * roomRatio);

    REQUIRE(rendered.copy(physical) == expectedRoom(roomView, roomRatio).copy(physical));

    // And nothing outside it was touched, which is what the exposed rect is for.
    REQUIRE(rendered.pixelColor(0, 0).alpha() == 0);
}

// The corner of the viewport is outside the table as it is drawn, and a room drawn into the scene
// rect would leave it unpainted: on a wide screen, two black strips down the sides of the table.
TEST_CASE("The room covers the viewport, not just the table", "[table]")
{
    RoomView table;

    QImage rendered = roomCanvas();
    renderRegion(table.view, rendered, QRect(QPoint(0, 0), roomView));

    // The premise: the corner is outside the table.
    REQUIRE_FALSE(
        table.view.mapFromScene(table.scene.sceneRect()).boundingRect().contains(QPoint(0, 0)));

    REQUIRE(rendered.pixelColor(0, 0).alpha() == 255);
    REQUIRE(rendered.pixelColor(0, 0) == expectedRoom(roomView, roomRatio).pixelColor(0, 0));
}

// Rendered into one corner of a larger image, the room is the viewport's, its gradient centred on
// the view, and not a corner cut from a room the size of the whole image, which is what a scene
// taking the device it paints on for the viewport would draw.
TEST_CASE("Rendered into part of a larger image, the room is still the view's", "[table]")
{
    RoomView table;

    QImage rendered(roomView * 2, QImage::Format_ARGB32);
    rendered.fill(Qt::transparent);

    const QRect corner(QPoint(roomView.width(), roomView.height()), roomView);

    {
        QPainter painter(&rendered);
        table.view.render(&painter, QRectF(corner), QRect(QPoint(0, 0), roomView));
    }

    REQUIRE(rendered.copy(corner) == expectedRoom(roomView, 1.0));
}

// ---- settling a resize ----

// Every step of a window drag changes the scale, and every pixmap on the table is rasterized at the
// screen's ratio times the scale, so a drag drawn honestly redoes every card and the table on every
// frame. The view freezes a scale the drag has painted at and draws the pixmaps it has, scaled.
namespace
{

// fullTable() (TableFixtures.h), in the dark theme.
void dealFullTable(TableScene& scene)
{
    scene.setTheme(Theme::dark());
    scene.setSnapshot(std::make_shared<const GameSnapshot>(fullTable()));
}

// Shown at `size` and painted once, so every pixmap it needs is in its cache.
void showAndPaint(TableView& view, QSize size)
{
    view.resize(size);
    view.show();
    QCoreApplication::processEvents();

    view.viewport()->grab();
}

// The ratio a pixmap drawn in `view` now, at its live scale, is made at.
qreal liveRatio(const TableView& view)
{
    return view.viewport()->devicePixelRatioF() * view.transform().m11();
}

// Whether the table's picture and a card from your hand - fullTable()'s Ace of
// Spades - are both cached at `ratio`: asked for there, neither count moves. The
// hand is drawn at a scale of its own, which its card's ratio takes in.
bool cachedAt(const TableScene& scene, qreal ratio)
{
    const std::size_t tables = scene.tableTop()->renders();
    const CardRenderer& cards = scene.cardRenderer();
    const std::size_t rasterized = cards.rasterizations();

    // Asked for only so the counts below show whether either had to be made.
    static_cast<void>(scene.tableTop()->picture(ratio));
    static_cast<void>(cards.face(Card(Rank::Ace, Suit::Spades),
                                 cards.sizeForHeight(tablespace::handCardHeight),
                                 ratio * scene.handItem()->scale()));

    return scene.tableTop()->renders() == tables && cards.rasterizations() == rasterized;
}

// A view of fullTable(), shown, fitted, and painted once at its settled scale -
// so every pixmap it needs is in its cache before a case begins.
struct ShownTable
{
    TableScene scene;
    TableView view{ &scene };

    explicit ShownTable(QSize size = QSize(1600, 900))
    {
        dealFullTable(scene);
        showAndPaint(view, size);
    }

    // One frame, painted now: what a screen refresh during the drag would do.
    void paint() { view.viewport()->grab(); }

    // Step `at` of a drag outward from 1600 x 900, and its frame.
    void step(int at)
    {
        view.resize(1600 + 7 * at, 900 + 3 * at);
        paint();
    }

    // Counted rather than timed, through the read-only counts the renderer and the table keep: a
    // timing would be a fact about the machine.
    std::size_t rasterizedCards() const { return scene.cardRenderer().rasterizations(); }

    std::size_t paintedTables() const { return scene.tableTop()->renders(); }
};

// Waits on the event loop, which is where the settle timer runs.
void wait(int milliseconds)
{
    QEventLoop loop;
    QTimer::singleShot(milliseconds, &loop, &QEventLoop::quit);
    loop.exec();
}

}

TEST_CASE("A new view is drawn sharp from its first frame", "[table]")
{
    // Nothing is frozen at the first fit: there is nothing drawn yet to scale, and
    // a first frame drawn soft would be soft for no reason.
    ShownTable table;

    REQUIRE_FALSE(table.view.isSettling());
    REQUIRE(cachedAt(table.scene, liveRatio(table.view)));
}

TEST_CASE("A single resize is drawn sharp at once and not painted again", "[table]")
{
    // Maximizing, restoring, a dock shown or hidden: one resize, and the table
    // redrawn at its new scale in the very next frame. Frozen, it would be soft
    // for 150 ms and then rasterized a second time.
    ShownTable table;

    const std::size_t tables = table.paintedTables();

    table.view.resize(1800, 1000);
    table.paint();

    REQUIRE_FALSE(table.view.isSettling());
    REQUIRE(table.paintedTables() == tables + 1);
    REQUIRE(cachedAt(table.scene, liveRatio(table.view)));

    // And when the timer ends the burst, nothing is left to redo.
    const std::size_t cards = table.rasterizedCards();
    const std::size_t settled = table.paintedTables();

    wait(400);
    table.paint();

    REQUIRE(table.rasterizedCards() == cards);
    REQUIRE(table.paintedTables() == settled);
}

TEST_CASE("While a drag settles no card is rasterized again and the table is not repainted",
          "[table]")
{
    ShownTable table;

    // The drag's first step is drawn sharp, at full cost.
    table.step(1);
    REQUIRE_FALSE(table.view.isSettling());

    const std::size_t cards = table.rasterizedCards();
    const std::size_t tables = table.paintedTables();

    // The premise: the frames did rasterize, so the counts below are counts of
    // something.
    REQUIRE(cards > 0);
    REQUIRE(tables > 0);

    for(int step = 2; step <= 6; step++)
    {
        INFO("step " << step);

        table.step(step);

        REQUIRE(table.view.isSettling());
        REQUIRE(table.rasterizedCards() == cards);
        REQUIRE(table.paintedTables() == tables);
    }
}

// Each name panel is one picture, its shadows blurred and its text laid out once, and a drag only
// scales what is there.
TEST_CASE("While a drag settles no panel is composed again", "[table]")
{
    ShownTable table;

    // The bid strip up, as it is while you bid: one more panel on the table, and
    // the one with the most shadows in it.
    BetPrompt prompt;
    prompt.handSize = 8;
    prompt.forbiddenBet = 3u;
    table.scene.bidStripItem()->setPrompt(prompt);

    const auto composed = [&]
    {
        std::size_t total = 0;

        for(QGraphicsItem* item : table.scene.items())
        {
            if(const auto* seat = dynamic_cast<const SeatItem*>(item))
                total += seat->compositions();

            // And the corner panels, which a drag moves but must not compose
            // again either.
            if(const auto* button = dynamic_cast<const TableButtonItem*>(item))
                total += button->compositions();

            if(const auto* round = dynamic_cast<const RoundPanelItem*>(item))
                total += round->compositions();

            if(const auto* scoreboard = dynamic_cast<const ScoreboardItem*>(item))
                total += scoreboard->compositions();

            if(const auto* trickPanel = dynamic_cast<const TrickPanelItem*>(item))
                total += trickPanel->compositions();

            if(const auto* strip = dynamic_cast<const BidStripItem*>(item))
                total += strip->compositions();
        }

        return total;
    };

    table.step(1);

    const std::size_t panels = composed();

    // The premise: the panels were painted, so the count below counts something.
    REQUIRE(panels > 0);

    for(int step = 2; step <= 6; step++)
    {
        INFO("step " << step);

        table.step(step);

        REQUIRE(table.view.isSettling());
        REQUIRE(composed() == panels);
    }

    // And once it settles, every panel is composed again at the new scale.
    table.view.finishResize();
    table.paint();

    REQUIRE(composed() > panels);
}

// Each rack is one picture of tilted cards and a blurred shadow: a drag scales what it holds, and
// composes it once it settles.
TEST_CASE("While a drag settles no rack is composed again", "[table]")
{
    ShownTable table;

    const auto composed = [&]
    {
        std::size_t total = 0;

        for(QGraphicsItem* item : table.scene.items())
        {
            if(const auto* rack = dynamic_cast<const RackItem*>(item))
                total += rack->compositions();
        }

        return total;
    };

    table.step(1);

    const std::size_t racks = composed();

    // The premise: fullTable() gives every opponent eight cards, so five racks were
    // painted and the count below counts something.
    REQUIRE(racks >= 5);

    for(int step = 2; step <= 6; step++)
    {
        INFO("step " << step);

        table.step(step);

        REQUIRE(table.view.isSettling());
        REQUIRE(composed() == racks);
    }

    table.view.finishResize();
    table.paint();

    REQUIRE(composed() > racks);
}

TEST_CASE("While a drag settles no card's shadow is drawn again", "[table]")
{
    ShownTable table;

    table.step(1);

    const std::size_t shadows = table.scene.cardShadows().renders();

    // The premise: fullTable() has five cards down and one of them winning, and
    // eight in your hand, so the plain shadow, the winner's - the largest picture -
    // and the hand's were all drawn, and the count below counts something.
    REQUIRE(shadows >= 3);

    for(int step = 2; step <= 6; step++)
    {
        INFO("step " << step);

        table.step(step);

        REQUIRE(table.view.isSettling());
        REQUIRE(table.scene.cardShadows().renders() == shadows);
    }

    table.view.finishResize();
    table.paint();

    REQUIRE(table.scene.cardShadows().renders() > shadows);
}

TEST_CASE("While a drag settles the lead rhombus is not drawn again", "[table]")
{
    ShownTable table;

    table.step(1);

    const LeadMarkItem* mark = table.scene.leadMarkItem();
    REQUIRE(mark != nullptr);

    // The premise: fullTable() is mid-trick, so the rhombus is on the felt and was
    // drawn once at the settled scale.
    REQUIRE(mark->isVisible());

    const std::size_t drawn = mark->renders();
    REQUIRE(drawn >= 1);

    for(int step = 2; step <= 6; step++)
    {
        INFO("step " << step);

        table.step(step);

        REQUIRE(table.view.isSettling());
        REQUIRE(mark->renders() == drawn);
    }

    table.view.finishResize();
    table.paint();

    REQUIRE(mark->renders() > drawn);
}

TEST_CASE("Once a drag settles everything is rasterized at the new scale", "[table]")
{
    ShownTable table;

    table.step(1);
    table.step(2);
    REQUIRE(table.view.isSettling());

    const std::size_t cards = table.rasterizedCards();
    const std::size_t tables = table.paintedTables();

    table.view.finishResize();
    table.paint();

    REQUIRE_FALSE(table.view.isSettling());

    // Painted again, once, at the scale the window stopped at.
    REQUIRE(table.rasterizedCards() > cards);
    REQUIRE(table.paintedTables() == tables + 1);

    // At the live scale, which is the point: asked for again at it, the table's picture and a card
    // from your hand are both already there.
    REQUIRE(cachedAt(table.scene, liveRatio(table.view)));
}

TEST_CASE("A drag settles by itself once the window stops changing size", "[table]")
{
    ShownTable table;

    table.step(1);
    table.step(2);
    REQUIRE(table.view.isSettling());

    // The timer's 150 ms, with room to spare.
    wait(400);

    REQUIRE_FALSE(table.view.isSettling());
}

TEST_CASE("A drag that leaves the scale alone still settles", "[table]")
{
    // A wide window is fitted by its height, so dragging its side edge keeps the scale and still
    // asks for a room the new size at every step, unless the drag is frozen like any other.
    // Frozen at the same scale, the cards and the table are drawn exactly as they were.
    ShownTable table(QSize(1800, 700));

    const qreal scale = table.view.transform().m11();

    table.view.resize(1810, 700);
    table.paint();

    const std::size_t cards = table.rasterizedCards();
    const std::size_t tables = table.paintedTables();

    table.view.resize(1820, 700);
    table.paint();

    // The premise: the width did not move the scale.
    REQUIRE(table.view.transform().m11() == scale);

    REQUIRE(table.view.isSettling());
    REQUIRE(table.rasterizedCards() == cards);
    REQUIRE(table.paintedTables() == tables);
}

TEST_CASE("Two resizes with no frame between them freeze nothing", "[table]")
{
    // A window manager's double configure, or a relayout before the first paint:
    // the scale the second resize found was never drawn, so there is nothing to
    // freeze at - only a frame that would be soft, and everything rasterized twice.
    ShownTable table;

    table.view.resize(1650, 930);
    table.view.resize(1700, 960);

    REQUIRE_FALSE(table.view.isSettling());

    // Once a frame of the burst is painted, the next resize freezes at its scale -
    // whose pixmaps are the ones in the caches, so the frame after rasterizes
    // nothing.
    table.paint();
    table.view.resize(1710, 965);
    REQUIRE(table.view.isSettling());

    const std::size_t cards = table.rasterizedCards();
    const std::size_t tables = table.paintedTables();

    table.paint();

    REQUIRE(table.rasterizedCards() == cards);
    REQUIRE(table.paintedTables() == tables);
}

TEST_CASE("A scene rendered into an image while its view settles is drawn at the image's ratio",
          "[table]")
{
    // The freeze is the view's viewport's. Rendered anywhere else - an export, a
    // thumbnail - the scene is drawn at the pixels of what it is rendered into.
    ShownTable table;

    table.step(1);
    table.step(2);
    REQUIRE(table.view.isSettling());

    // The fit box, one image pixel per table unit.
    const QRectF box = tablespace::fitBox;
    QImage image(QSize(qCeil(box.width()), qCeil(box.height())),
                 QImage::Format_ARGB32_Premultiplied);
    image.fill(Qt::transparent);

    {
        QPainter painter(&image);
        table.scene.render(&painter, QRectF(QPointF(0.0, 0.0), box.size()), box);
    }

    REQUIRE(cachedAt(table.scene, 1.0));
}

TEST_CASE("A view destroyed while it settles leaves the next view sharp", "[table]")
{
    // The freeze dies with the view. Kept on the scene, it would outlive a view
    // closed mid-drag, and every view after it would draw the table soft.
    TableScene scene;
    dealFullTable(scene);

    {
        TableView first(&scene);
        showAndPaint(first, QSize(1600, 900));

        first.resize(1610, 905);
        first.viewport()->grab();
        first.resize(1620, 910);

        REQUIRE(first.isSettling());
    }

    TableView second(&scene);
    showAndPaint(second, QSize(1500, 850));

    REQUIRE_FALSE(second.isSettling());
    REQUIRE(cachedAt(scene, liveRatio(second)));
}

TEST_CASE("A view whose scene is destroyed while it settles settles safely", "[table]")
{
    // Qt drops a destroyed scene from its views, and the view asks for its scene
    // each time rather than keeping a pointer that the settle timer would then
    // reach through.
    auto scene = std::make_unique<TableScene>();
    dealFullTable(*scene);

    TableView view(scene.get());
    showAndPaint(view, QSize(1000, 700));

    view.resize(1010, 705);
    view.viewport()->grab();
    view.resize(1020, 710);
    REQUIRE(view.isSettling());

    scene.reset();
    REQUIRE(view.scene() == nullptr);

    wait(400);
    view.viewport()->grab();

    REQUIRE_FALSE(view.isSettling());
}

TEST_CASE("A settling view still paints the room into its corners", "[table]")
{
    // The room is painted at every size, settling or not - only the pixmaps on the
    // table wait - so a window grown by a drag shows no bare viewport at its new
    // edges.
    ShownTable table;

    table.step(1);
    table.view.resize(1900, 1000);
    REQUIRE(table.view.isSettling());

    const QImage frame = table.view.viewport()->grab().toImage();

    for(const QPoint corner : { QPoint(0, 0), QPoint(frame.width() - 1, frame.height() - 1) })
    {
        INFO("corner " << corner.x() << ", " << corner.y());
        REQUIRE(frame.pixelColor(corner).alpha() == 255);

        // The room's edge colour, near black - not the viewport's default grey.
        REQUIRE(frame.pixelColor(corner).lightness() < 40);
    }
}

TEST_CASE("The view says when the table was laid out again", "[table][tutorial]")
{
    TableScene scene;
    scene.setTheme(Theme::light());
    scene.setSnapshot(std::make_shared<const GameSnapshot>(seatedTable(4, 1)));

    TableView view(&scene);
    view.show();
    view.resize(shapes[0]);

    int fits = 0;
    QObject::connect(&view, &TableView::fitted, [&fits] { fits++; });

    view.resize(shapes[1]);
    CHECK(fits >= 1);

    const int before = fits;
    view.resize(shapes[2]);
    CHECK(fits > before);
}
