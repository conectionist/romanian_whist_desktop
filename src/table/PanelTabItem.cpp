#include "PanelTabItem.h"

#include "table/ItemCursor.h"

#include <QGraphicsSceneMouseEvent>
#include <QLinearGradient>
#include <QPainter>
#include <QPen>

#include <algorithm>

namespace
{

constexpr qreal cornerRadius = 9.0;
constexpr qreal borderWidth = 1.5;
constexpr int shadowAlpha = 90;
constexpr qreal shadowDrop = 2.0;

// The arrow: its half height and its depth as shares of the tab's width.
constexpr qreal arrowHalf = 0.26;
constexpr qreal arrowDepth = 0.6;
constexpr qreal arrowStroke = 0.1;
constexpr qreal arrowStrokeLeast = 2.0;

}

PanelTabItem::PanelTabItem(Edge _edge, QGraphicsItem* parent) : QGraphicsObject(parent), edge(_edge)
{
    setAcceptHoverEvents(true);
    setAcceptedMouseButtons(Qt::LeftButton);
    itemcursor::show(*this, Qt::PointingHandCursor);
}

void PanelTabItem::setTheme(const Theme& newTheme)
{
    if(theme.table == newTheme.table)
        return;

    theme = newTheme;
    update();
}

void PanelTabItem::setSize(QSizeF size)
{
    if(size == tabSize)
        return;

    prepareGeometryChange();
    tabSize = size;
    update();
}

void PanelTabItem::setOpen(bool isOpen)
{
    if(open == isOpen)
        return;

    open = isOpen;
    update();
}

bool PanelTabItem::pointsRight() const
{
    // Open, toward the window's edge it folds into; folded, back out from it.
    return (edge == Edge::Right) == open;
}

QRectF PanelTabItem::boundingRect() const
{
    return QRectF(QPointF(), tabSize)
        .adjusted(-borderWidth, -borderWidth, borderWidth, borderWidth + shadowDrop);
}

QPainterPath PanelTabItem::shape() const
{
    QPainterPath filled = outline();
    filled.closeSubpath();
    return filled;
}

QPainterPath PanelTabItem::outline() const
{
    const QRectF box(QPointF(), tabSize);
    const qreal r = std::min(box.width() / 2.0, cornerRadius);
    const QSizeF corner(2.0 * r, 2.0 * r);

    QPainterPath path;

    if(edge == Edge::Right)
    {
        path.moveTo(box.topRight());
        path.lineTo(box.left() + r, box.top());
        path.arcTo(QRectF(box.topLeft(), corner), 90.0, 90.0);
        path.lineTo(box.left(), box.bottom() - r);
        path.arcTo(QRectF(QPointF(box.left(), box.bottom() - 2.0 * r), corner), 180.0, 90.0);
        path.lineTo(box.bottomRight());
    }
    else
    {
        path.moveTo(box.topLeft());
        path.lineTo(box.right() - r, box.top());
        path.arcTo(QRectF(QPointF(box.right() - 2.0 * r, box.top()), corner), 90.0, -90.0);
        path.lineTo(box.right(), box.bottom() - r);
        path.arcTo(QRectF(QPointF(box.right() - 2.0 * r, box.bottom() - 2.0 * r), corner), 0.0,
                   -90.0);
        path.lineTo(box.bottomLeft());
    }

    return path;
}

void PanelTabItem::paint(QPainter* painter, const QStyleOptionGraphicsItem*, QWidget*)
{
    if(tabSize.isEmpty())
        return;

    const Theme::TablePalette& palette = theme.table;
    const QRectF box(QPointF(), tabSize);
    const QPainterPath edgeLine = outline();
    const QPainterPath filled = shape();

    painter->setRenderHint(QPainter::Antialiasing);
    painter->setPen(Qt::NoPen);
    painter->setBrush(QColor(0, 0, 0, shadowAlpha));
    painter->drawPath(filled.translated(0.0, shadowDrop));

    QLinearGradient fill(box.topLeft(), box.bottomLeft());
    fill.setColorAt(0.0, palette.panelTop);
    fill.setColorAt(1.0, palette.panelBottom);
    painter->setBrush(fill);
    painter->drawPath(filled);

    painter->setBrush(Qt::NoBrush);
    painter->setPen(QPen(hovered ? palette.goldBright : palette.panelBorder, borderWidth));
    painter->drawPath(edgeLine);

    const QPointF middle = box.center();
    const qreal half = box.width() * arrowHalf;
    const qreal depth = half * arrowDepth * (pointsRight() ? 1.0 : -1.0);

    QPainterPath arrow;
    arrow.moveTo(middle + QPointF(-depth / 2.0, -half));
    arrow.lineTo(middle + QPointF(depth / 2.0, 0.0));
    arrow.lineTo(middle + QPointF(-depth / 2.0, half));

    painter->setPen(QPen(palette.goldBright, std::max(arrowStrokeLeast, box.width() * arrowStroke),
                         Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    painter->drawPath(arrow);
}

void PanelTabItem::hoverEnterEvent(QGraphicsSceneHoverEvent*)
{
    hovered = true;
    update();
}

void PanelTabItem::hoverLeaveEvent(QGraphicsSceneHoverEvent*)
{
    hovered = false;
    update();
}

// Taken, so the release comes here and the press reaches nothing beneath.
void PanelTabItem::mousePressEvent(QGraphicsSceneMouseEvent* event)
{
    event->accept();
}

void PanelTabItem::mouseReleaseEvent(QGraphicsSceneMouseEvent* event)
{
    if(event->button() == Qt::LeftButton && shape().contains(event->pos()))
        emit clicked();
}
