#include <catch2/catch_test_macros.hpp>

#include "RestingMouse.h"

#include "table/ItemCursor.h"

#include <QCursor>
#include <QGraphicsRectItem>
#include <QGraphicsScene>
#include <QVariant>

#include <optional>

// itemcursor::show(): the view shows the cursor at once, and nothing happens when nothing changes.
namespace
{

// Counts its cursor changes: every setCursor() passes through itemChange(), and each one has Qt
// look for the items under the mouse again.
struct Probe : QGraphicsRectItem
{
    int changes = 0;

    Probe() : QGraphicsRectItem(0.0, 0.0, 100.0, 100.0) {}

    QVariant itemChange(GraphicsItemChange change, const QVariant& value) override
    {
        if(change == ItemCursorChange)
            changes++;

        return QGraphicsRectItem::itemChange(change, value);
    }
};

}

TEST_CASE("Asking for the cursor already shown changes nothing", "[cursor]")
{
    Probe probe;

    itemcursor::show(probe, Qt::PointingHandCursor);
    itemcursor::show(probe, Qt::PointingHandCursor);
    REQUIRE(probe.changes == 1);
    REQUIRE(probe.cursor().shape() == Qt::PointingHandCursor);

    itemcursor::show(probe, Qt::ForbiddenCursor);
    REQUIRE(probe.changes == 2);
    REQUIRE(probe.cursor().shape() == Qt::ForbiddenCursor);

    // None: the arrow, set like any other cursor, because unsetting the topmost item's cursor can
    // crash a view under a mouse that has not moved.
    itemcursor::show(probe, std::nullopt);
    REQUIRE(probe.changes == 3);
    REQUIRE(probe.cursor().shape() == Qt::ArrowCursor);

    itemcursor::show(probe, std::nullopt);
    REQUIRE(probe.changes == 3);

    // And an item that never asked for a cursor is left alone: the arrow is what it shows.
    Probe untouched;
    itemcursor::show(untouched, std::nullopt);
    REQUIRE(untouched.changes == 0);
    REQUIRE(untouched.cursor().shape() == Qt::ArrowCursor);
}

// The view's cursor, not only the item's: what QGraphicsItem::unsetCursor() alone gets wrong for an
// item with a child over it.
TEST_CASE("No cursor puts the arrow back at once, even under a child", "[cursor]")
{
    QGraphicsScene scene;

    Probe* parent = new Probe;
    scene.addItem(parent);

    // Over the whole of its parent, as a fan's cards are over the fan.
    new QGraphicsRectItem(0.0, 0.0, 100.0, 100.0, parent);

    RestingMouse mouse(scene, QPointF(50.0, 50.0));

    itemcursor::show(*parent, Qt::PointingHandCursor);
    REQUIRE(mouse.shown() == Qt::PointingHandCursor);

    itemcursor::show(*parent, std::nullopt);
    REQUIRE(mouse.shown() == Qt::ArrowCursor);
    REQUIRE(parent->cursor().shape() == Qt::ArrowCursor);
}

// A view under a mouse that has not moved since it appeared has had no mouse event, and
// unsetCursor() on the item topmost there, if it has a cursor, crashes inside Qt. A corner button
// has a cursor from its constructor, before any mouse event, so "none" must be safe then too.
TEST_CASE("No cursor is safe under a mouse that has not moved", "[cursor]")
{
    QGraphicsScene scene;

    Probe* item = new Probe;
    scene.addItem(item);

    RestingMouse mouse(scene, QPointF(50.0, 50.0), RestingMouse::Arrival::Appeared);

    itemcursor::show(*item, Qt::PointingHandCursor);
    REQUIRE(mouse.shown() == Qt::PointingHandCursor);

    itemcursor::show(*item, std::nullopt);
    REQUIRE(mouse.shown() == Qt::ArrowCursor);
}
