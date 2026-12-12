#include "TableView.h"

#include "paint/DevicePixels.h"
#include "table/TableLayout.h"
#include "table/TableScene.h"

#include <QPainter>
#include <QPixmap>
#include <QRectF>
#include <QResizeEvent>
#include <QTransform>

namespace
{

// How long a resize has to stop before the table is drawn sharp again: long enough
// that a drag does not trip it between two steps, short enough that the cards are
// crisp when the hand stops.
constexpr int settleDelayMs = 150;

}

TableView::TableView(TableScene* scene, QWidget* parent) : QGraphicsView(scene, parent)
{
    // Nothing scrolls: the scaled table always fits inside the viewport. Scrollbars
    // would also change the viewport size when they appeared, which is a resize
    // that rescales the table and can bring them back.
    setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);

    setFrameShape(QFrame::NoFrame);
    setRenderHint(QPainter::Antialiasing);
    setRenderHint(QPainter::SmoothPixmapTransform);

    // The room comes from Theme through drawBackground() below, which covers the
    // whole viewport, so the viewport must not paint its own beneath it.
    setBackgroundBrush(Qt::NoBrush);
    viewport()->setAutoFillBackground(false);

    // A card moving in the middle of the table repaints the table. The default
    // MinimalViewportUpdate leaves seams behind an item whose bounding rect
    // changes, and the table is small enough that the whole viewport is cheap.
    setViewportUpdateMode(QGraphicsView::FullViewportUpdate);

    // Placed by the transform, not the alignment or a scroll: fitTable() makes the
    // scene rect exactly the viewport. QGraphicsView's own centring rounds to whole
    // pixels and ignores the margins, which would put the table a pixel off.
    setAlignment(Qt::AlignLeft | Qt::AlignTop);
    setTransformationAnchor(QGraphicsView::NoAnchor);
    setResizeAnchor(QGraphicsView::NoAnchor);

    // Restarted by every change of size, so it fires once the window has stopped
    // changing size.
    settleTimer.setSingleShot(true);
    settleTimer.setInterval(settleDelayMs);

    connect(&settleTimer, &QTimer::timeout, this, &TableView::finishResize);

    // A new table, a panel grown or a tab clicked: the scene asks to be laid out again.
    if(scene)
        connect(scene, &TableScene::refitNeeded, this, &TableView::fitTable);
}

// The view has no frame and no scrollbars, so its own size is the viewport's.
QSize TableView::minimumSizeHint() const
{
    return tablelayout::leastViewport;
}

// The table and the panels round it laid out for the viewport (TableScene::fitTo()), and
// table space drawn with the layout's scale, the table's centre where it puts it.
void TableView::fitTable()
{
    TableScene* table = tableScene();
    const QSizeF size = viewport()->size();

    // A viewport with no room - a window being created, or one squashed to nothing. The
    // last transform stays rather than a zero one that would make it singular.
    if(!table || size.isEmpty())
        return;

    const tablelayout::Layout layout = table->fitTo(size, settleTimer.isActive());
    const QTransform transform = layout.transform();

    setTransform(transform);

    // This view's scene rect, not the scene's, which stays the fit box: the viewport
    // itself, in table space, so the translation above is the whole of where the
    // table is drawn.
    setSceneRect(transform.inverted().mapRect(QRectF(QPointF(0.0, 0.0), size)));

    emit fitted();
}

// The room, over the whole viewport: a window of another shape than the fit box
// shows bands beside or above the table, and the room fills those too. Drawn here
// and not in the scene, because only the view knows its viewport.
void TableView::drawBackground(QPainter* painter, const QRectF& rect)
{
    const TableScene* table = tableScene();

    if(!table)
        return;

    const QSize view = viewport()->size();

    painter->save();

    // In viewport pixels, not table space: taking this view's transform back out of
    // the painter's leaves the map from viewport pixels to the device, whatever
    // render() put in front.
    painter->setWorldTransform(viewportTransform().inverted() * painter->worldTransform());

    // Only the exposed part, which is what `rect` is for: a card moving in the
    // middle of the table must not repaint the whole room behind it. Clipped to
    // the room itself, so the source rect below never reaches outside the pixmap.
    const QRectF whole(QPointF(0.0, 0.0), QSizeF(view));
    const QRectF exposed = viewportTransform().mapRect(rect).intersected(whole);

    // While a resize settles, straight from the gradient: the size changes on every
    // step, so a cached room would be painted once and thrown away, and stretching
    // the last one costs more than the fill and is not exact.
    if(frozen)
    {
        if(!exposed.isEmpty())
            painter->fillRect(exposed, table->currentTheme().roomBrush(whole));

        painter->restore();
        return;
    }

    // Otherwise the cached room, which a frame that only moved a card blits for less
    // than the fill costs. At the pixels it will cover: the device's ratio, times
    // any scale render() put between.
    const QPixmap room = table->currentTheme().room(view, devicepixels::effectiveRatio(*painter));

    if(!room.isNull() && !exposed.isEmpty())
    {
        // The target rect is logical and the source rect is in the pixmap's own
        // pixels, so it is scaled by the ratio. QRectF throughout: rounding would
        // put a seam in the room at fractional ratios (1.25, 1.5).
        const qreal ratio = room.devicePixelRatio();

        painter->drawPixmap(exposed, room,
                            QRectF(exposed.topLeft() * ratio, exposed.size() * ratio));
    }

    painter->restore();
}

void TableView::finishResize()
{
    const bool burst = settleTimer.isActive() || paintedInBurst || frozen;

    settleTimer.stop();
    paintedInBurst = false;

    // The drag is over: an edge panel it folded opens again if it fits.
    if(burst)
        fitTable();

    if(!frozen)
        return;

    frozen = false;
    devicepixels::setFrozen(*viewport(), false);

    // Everything on the table is repainted at the scale the window stopped at. The
    // one repaint the settling asks for: freezing asked for none, because it only
    // ever happens inside a resize, which repaints the viewport anyway.
    viewport()->update();
}

TableScene* TableView::tableScene() const
{
    return qobject_cast<TableScene*>(scene());
}

void TableView::resizeEvent(QResizeEvent* event)
{
    QGraphicsView::resizeEvent(event);

    // The table's scale, and the panels round it, each at its own size.
    fitTable();

    // The pixmaps wait for the window to stop: each is rasterized at the scale, so a drag would
    // miss every cache. Not a hidden view's, which paints nothing, nor the first fit, which has no
    // old size. On size, not scale: a side edge keeps the scale and still asks for a new room.
    if(isVisible() && event->oldSize().isValid() && event->oldSize() != event->size())
    {
        // Only a second resize in a burst freezes: one alone (maximizing, a dock
        // shown) is drawn sharp. And only once the burst has drawn a frame, whose
        // pictures are the ones the items keep.
        if(!frozen && paintedInBurst)
        {
            frozen = true;
            devicepixels::setFrozen(*viewport(), true);
        }

        settleTimer.start();
    }
}

void TableView::paintEvent(QPaintEvent* event)
{
    QGraphicsView::paintEvent(event);

    // A frame of a burst drawn sharp, so the items hold pictures of this burst: the
    // ones the rest of it may keep.
    if(settleTimer.isActive() && !frozen)
        paintedInBurst = true;
}
