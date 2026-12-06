#include "RackItem.h"

#include "paint/CardRenderer.h"
#include "paint/DevicePixels.h"
#include "paint/Paths.h"
#include "paint/Shadows.h"
#include "table/TableSpace.h"

#include <QBrush>
#include <QLinearGradient>
#include <QMarginsF>
#include <QPainter>
#include <QPainterPath>
#include <QtMath>

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>

namespace
{

// page.html's .fan and .fan .back, and table.js renderFans(), in table units.
// The row: each card 26 along from the last, and turned 2 degrees the other way
// about its own top-centre, so the row fans open toward its owner.
constexpr qreal cardSpacing = 26.0;
constexpr qreal fanStep = -2.0 * std::numbers::pi / 180.0;

// A card's top edge sits 4 past the rack's origin, and the card stands 50 degrees
// up out of the table about that edge.
constexpr qreal cardTop = 4.0;
constexpr qreal tilt = 50.0 * std::numbers::pi / 180.0;

// The camera: perspective: 300px, perspective-origin: 0 40px.
constexpr qreal perspective = 300.0;
constexpr qreal perspectiveOriginY = 40.0;

// The cards' rounded corners, and the hairline round each one's edge.
constexpr qreal cardRadius = 4.0;
constexpr qreal cardEdge = 1.0;

// .fan .ledge: 16 wider than the row (78 - 62), from 9 toward the table to 7 past
// the cards' top edge, radius 3, raised 8 toward the viewer by translateZ(8px).
constexpr qreal railOverhang = 16.0;
constexpr qreal railTop = -9.0;
constexpr qreal railHeight = 16.0;
constexpr qreal railRadius = 3.0;
constexpr qreal railRaise = 8.0;
constexpr qreal railEdge = 1.0;

// The shadows: the row's drop-shadow(0 5px 5px), and the rail's own box-shadow,
// 0 2px 3px - both toward the owner, in the rack's frame.
constexpr QPointF rowShadowOffset(0.0, 5.0);
constexpr qreal rowShadowBlur = 5.0;
constexpr QPointF railShadowOffset(0.0, 2.0);
constexpr qreal railShadowBlur = 3.0;

// How far past extent() the picture reaches: the row's shadow where its offset
// carries it, and a unit more for the anti-aliased edge. No further: every picture's
// transparent margin is blended on every frame of a drag.
constexpr QMarginsF shadowMargins(shadows::reach(rowShadowBlur) + 1.0,
                                  shadows::reach(rowShadowBlur) - rowShadowOffset.y() + 1.0,
                                  shadows::reach(rowShadowBlur) + 1.0,
                                  shadows::reach(rowShadowBlur) + rowShadowOffset.y() + 1.0);

// A point in the .fan's own 3D space, through its perspective. z is toward the
// viewer, as CSS's is, so a point raised off the table is magnified about the
// perspective's origin.
QPointF project(qreal x, qreal y, qreal z)
{
    const qreal k = perspective / (perspective - z);

    return QPointF(x * k, perspectiveOriginY + (y - perspectiveOriginY) * k);
}

// A RackItem's rect for a hand of `count`: a full rack's at least.
QRectF rackBounds(std::size_t count)
{
    return rackitem::extent(std::max(count, rackitem::mostCards)).marginsAdded(shadowMargins);
}

}

QSizeF rackitem::cardSize()
{
    return QSizeF(62.0, tablespace::rackCardHeight);
}

QPolygonF rackitem::cardQuad(std::size_t count, std::size_t index)
{
    if(index >= count)
        return QPolygonF();

    const qreal along = static_cast<qreal>(index) - (static_cast<qreal>(count) - 1.0) / 2.0;
    const qreal shift = along * cardSpacing;
    const qreal turn = along * fanStep;

    const QSizeF size = cardSize();
    const qreal half = size.width() / 2.0;

    // The flat card's corners about its top-centre, which is the transform origin:
    // top-left, top-right, bottom-right, bottom-left.
    const std::array<QPointF, 4> flat = {
        { { -half, 0.0 }, { half, 0.0 }, { half, size.height() }, { -half, size.height() } }
    };

    QPolygonF quad;

    for(const QPointF& corner : flat)
    {
        // rotateX(50deg): the card's length stands up out of the table.
        const qreal down = corner.y() * std::cos(tilt);
        const qreal up = corner.y() * std::sin(tilt);

        // rotate(theta), in the table's plane.
        const qreal x = corner.x() * std::cos(turn) - down * std::sin(turn);
        const qreal y = corner.x() * std::sin(turn) + down * std::cos(turn);

        // translateX(t), back to the .fan's origin, and only then the perspective.
        quad << project(x + shift, y + cardTop, up);
    }

    return quad;
}

QTransform rackitem::cardTransform(std::size_t count, std::size_t index)
{
    const QPolygonF quad = cardQuad(count, index);

    if(quad.size() != 4)
        return QTransform();

    const QSizeF size = cardSize();
    const QPolygonF flat({ QPointF(0.0, 0.0), QPointF(size.width(), 0.0),
                           QPointF(size.width(), size.height()), QPointF(0.0, size.height()) });

    QTransform transform;
    QTransform::quadToQuad(flat, quad, transform);

    return transform;
}

QTransform rackitem::artTransform(QSizeF art, bool face)
{
    if(art.isEmpty())
        return QTransform();

    const QSizeF size = cardSize();
    const QTransform scale = QTransform::fromScale(size.width() / art.width(),
                                                   size.height() / art.height());

    if(!face)
        return scale;

    // Half round about the flat card's middle: its top-left to its bottom-right.
    return scale * QTransform(-1.0, 0.0, 0.0, -1.0, size.width(), size.height());
}

qreal rackitem::farMagnification()
{
    return perspective / (perspective - cardSize().height() * std::sin(tilt));
}

QRectF rackitem::railRect(std::size_t count)
{
    if(count == 0)
        return QRectF();

    const qreal width = (static_cast<qreal>(count) - 1.0) * cardSpacing + cardSize().width()
                      + railOverhang;

    return QRectF(project(-width / 2.0, railTop, railRaise),
                  project(width / 2.0, railTop + railHeight, railRaise));
}

QRectF rackitem::extent(std::size_t count)
{
    QRectF all = railRect(count);

    for(std::size_t i = 0; i < count; i++)
        all = all.united(cardQuad(count, i).boundingRect());

    return all;
}

qreal rackitem::frameRotation(qreal angle)
{
    // The frame's +y is at a quarter turn past its +x, so the frame is turned a
    // quarter turn short of the rack's angle.
    qreal turn = std::remainder(qRadiansToDegrees(angle) - 90.0, 360.0);

    // A quarter turn exactly, not the 89.99999999999999 a right angle can come back
    // from radians as, so the four-player racks take QTransform's exact path - and
    // so sit square on the pixel grid paint() snaps them to.
    const qreal quarters = std::round(turn / 90.0) * 90.0;

    if(std::abs(turn - quarters) < 1e-9)
        turn = quarters;

    // Then (-180, 180]: QTransform::rotate() turns 180 exactly and -180 not. After
    // the snap, so a turn a hair above -180 - which snaps to -180 - comes out 180.
    if(turn <= -180.0)
        turn += 360.0;

    return turn;
}

rackitem::Shown rackitem::shownFor(const SeatView& seat)
{
    Shown shown;

    if(!seat.hand.empty())
    {
        for(const HandEntry& entry : seat.hand)
            shown.faces.push_back(entry.card);

        shown.count = shown.faces.size();
        return shown;
    }

    shown.count = seat.cardsLeft;
    return shown;
}

rackitem::Picture rackitem::render(const Shown& shown, const Theme::TablePalette& palette,
                                   qreal ratio, const CardRenderer& renderer)
{
    const std::size_t count = shown.count;

    // No cards, nothing: no rail either, as table.js draws none for an empty hand.
    if(count == 0 || ratio <= 0.0)
        return {};

    // The picture's corner on a whole pixel at this ratio, so the cards and the rail
    // are laid on its grid as they were drawn.
    devicepixels::Canvas canvas = devicepixels::canvas(extent(count).marginsAdded(shadowMargins),
                                                       ratio);
    const QPointF corner = canvas.offset;

    if(canvas.pixmap.isNull())
        return {};

    QPainter painter(&canvas.pixmap);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setRenderHint(QPainter::SmoothPixmapTransform);
    painter.translate(-corner);

    const QSizeF size = cardSize();
    const QRectF flat(QPointF(0.0, 0.0), size);
    const QPainterPath body = paths::rounded(flat, cardRadius);

    const qreal railScale = perspective / (perspective - railRaise);
    const QRectF rail = railRect(count);
    const QPainterPath railBody = paths::rounded(rail, railRadius * railScale);

    // Each card's art first, so the shadow is cast by the cards that are drawn. Made
    // at the pixels its magnified far end covers, and at a ratio of 1 so a brush can
    // turn it half round. A face that will not load stands in the rack as a back.
    const qreal artRatio = ratio * farMagnification();
    const QSize artSize(std::max(1, qRound(size.width() * artRatio)),
                        std::max(1, qRound(size.height() * artRatio)));

    // Each card's art and whether it is a face, which is laid the other way up.
    struct Art
    {
        QPixmap pixmap;
        bool face = false;
    };

    std::vector<Art> arts;
    arts.reserve(count);

    for(std::size_t i = 0; i < count; i++)
    {
        Art art;
        art.pixmap = i < shown.faces.size() ? renderer.face(shown.faces[i], artSize, 1.0)
                                            : QPixmap();
        art.face = !art.pixmap.isNull();

        if(!art.face)
            art.pixmap = renderer.back(artSize, 1.0);

        arts.push_back(art);
    }

    // The row's shadow, under everything: the .fan's drop-shadow is of the whole row,
    // the cards and the rail as one silhouette.
    QPainterPath silhouette;

    for(std::size_t i = 0; i < count; i++)
    {
        if(!arts[i].pixmap.isNull())
            silhouette.addPath(cardTransform(count, i).map(body));
    }

    silhouette.addPath(railBody);
    silhouette.setFillRule(Qt::WindingFill);

    // Beneath, not cut away: CSS's drop-shadow filter composites the row's shadow
    // under it, and the opaque cards and rail are painted over it. Cut out, it
    // leaves a light seam round every card. The rail's own box-shadow is cut.
    shadows::drawShapeShadow(painter, silhouette, rowShadowOffset, rowShadowBlur,
                             palette.rackShadow, shadows::Side::Beneath);

    // Each card, later ones over earlier, as the mock-up's DOM order stacks them.

    // .back's gradient: light at the far end, which is the flat card's bottom,
    // clear by 45% of the way, and dark at the rail.
    QLinearGradient light(QPointF(0.0, size.height()), QPointF(0.0, 0.0));
    light.setColorAt(0.0, palette.rackCardLight);
    light.setColorAt(0.45, Qt::transparent);
    light.setColorAt(1.0, palette.rackCardDark);

    const QPainterPath edge = paths::roundedBand(flat, cardRadius,
                                                 flat.adjusted(cardEdge, cardEdge, -cardEdge,
                                                               -cardEdge),
                                                 cardRadius - cardEdge);

    for(std::size_t i = 0; i < count; i++)
    {
        const QPixmap& art = arts[i].pixmap;

        if(art.isNull())
            continue;

        // A brush over the card's rounded rect, not a blit: a fill keeps the edge
        // anti-aliased under the projective transform, and a clip would not.
        QBrush brush(art);
        brush.setTransform(artTransform(QSizeF(art.size()), arts[i].face));

        painter.save();
        painter.setTransform(cardTransform(count, i), true);
        painter.fillPath(body, brush);
        painter.fillPath(body, light);
        painter.fillPath(edge, palette.rackCardEdge);
        painter.restore();
    }

    // The rail, over the cards' near edges: raised 8 toward the viewer, so it is in
    // front of them, and its own shadow falls on them.
    shadows::drawShapeShadow(painter, railBody, railShadowOffset * railScale,
                             railShadowBlur * railScale, palette.railShadow);

    painter.fillPath(railBody, palette.railBase);

    QLinearGradient shade(rail.topLeft(), rail.bottomLeft());
    shade.setColorAt(0.0, palette.railLight);
    shade.setColorAt(0.3, Qt::transparent);
    shade.setColorAt(1.0, palette.railDark);
    painter.fillPath(railBody, shade);

    const qreal inset = railEdge * railScale;
    painter.fillPath(paths::roundedBand(rail, railRadius * railScale,
                                        rail.adjusted(inset, inset, -inset, -inset),
                                        std::max(0.0, (railRadius - railEdge) * railScale)),
                     palette.railEdge);

    painter.end();

    return { canvas.pixmap, corner };
}

rackitem::Picture rackitem::Cache::picture(const Shown& shown, const Theme::TablePalette& palette,
                                           qreal ratio, const CardRenderer& renderer)
{
    if(shown.count == 0 || ratio <= 0.0)
        return {};

    return pictures.picture(shown, palette, ratio,
                            [&] { return render(shown, palette, ratio, renderer); });
}

RackItem::RackItem(const CardRenderer* _renderer, rackitem::Cache* _racks, QGraphicsItem* parent)
    : QGraphicsObject(parent),
      renderer(_renderer),
      racks(_racks ? _racks : &ownRacks),
      bounds(rackBounds(0))
{
    // Nothing here takes the mouse. A rack stands on the rim, where nothing beneath
    // it can be clicked either.
    setAcceptedMouseButtons(Qt::NoButton);
}

void RackItem::setRack(const SeatView& seat, const Theme& theme)
{
    const rackitem::Shown now = rackitem::shownFor(seat);

    if(now == showing && theme.table == palette)
        return;

    // Only a hand larger than a full rack - which no round deals - changes the rect.
    if(std::max(now.count, rackitem::mostCards) != std::max(showing.count, rackitem::mostCards))
    {
        prepareGeometryChange();
        bounds = rackBounds(now.count);
    }

    // A rack of backs has nothing to show larger.
    setAcceptHoverEvents(!now.faces.empty());

    if(now.faces.empty() && hovered)
    {
        hovered = false;
        emit pointed(false);
    }

    if(now.count != showing.count)
        prepareGeometryChange();

    showing = now;
    palette = theme.table;
    memo.invalidate();
    update();
}

QRectF RackItem::boundingRect() const
{
    return bounds;
}

QPainterPath RackItem::shape() const
{
    QPainterPath cards;

    for(std::size_t i = 0; i < showing.count; i++)
    {
        cards.addPolygon(rackitem::cardQuad(showing.count, i));
        cards.closeSubpath();
    }

    return cards;
}

void RackItem::hoverEnterEvent(QGraphicsSceneHoverEvent*)
{
    hovered = true;
    emit pointed(true);
}

void RackItem::hoverLeaveEvent(QGraphicsSceneHoverEvent*)
{
    hovered = false;
    emit pointed(false);
}

void RackItem::paint(QPainter* painter, const QStyleOptionGraphicsItem*, QWidget*)
{
    // At the pixels it lands on - or, while a resize settles, the rack it has, drawn
    // scaled rather than composed again.
    const rackitem::Picture& rack = composedAt(devicepixels::effectiveRatio(*painter),
                                               devicepixels::frozen(*painter));

    if(rack.pixmap.isNull())
        return;

    // On a whole device pixel, snapped where it lands: the rack's origin on the rim
    // is not on one. A quarter-turned rack then lies pixel on pixel; turned any other
    // way it is filtered, as every played card is.
    painter->setRenderHint(QPainter::SmoothPixmapTransform);
    painter->drawPixmap(devicepixels::snapped(*painter, rack.offset), rack.pixmap);
}

QPixmap RackItem::picture(qreal ratio) const
{
    return composedAt(ratio).pixmap;
}

const rackitem::Picture& RackItem::composedAt(qreal ratio, bool frozen) const
{
    static const rackitem::Picture none;

    if(ratio <= 0.0 || !renderer)
        return none;

    // A rack with no cards is a null picture, which the memo keeps asking for - at
    // the cost of the cache's first line, which returns it at once.
    return memo.picture(ratio, frozen,
                        [&] { return racks->picture(showing, palette, ratio, *renderer); });
}
