#include "ForeheadNoticeItem.h"

#include "paint/Fonts.h"
#include "table/ItemCursor.h"

#include <QCoreApplication>
#include <QFontMetricsF>
#include <QGraphicsSceneHoverEvent>
#include <QGraphicsSceneMouseEvent>
#include <QLinearGradient>
#include <QPainter>
#include <QPainterPath>
#include <QPen>

#include <cmath>
#include <optional>

namespace
{

// In shares of the text sizes: the padding and the gaps of the body's, the button's of
// the title's.
constexpr qreal paddingShare = 1.1;
constexpr qreal titleGapShare = 0.5;
constexpr qreal bodyGapShare = 0.9;
constexpr qreal buttonWidthShare = 3.2;
constexpr qreal buttonHeightShare = 1.7;

constexpr qreal cornerRadius = 10.0;
constexpr qreal buttonRadius = 6.0;
constexpr qreal borderWidth = 1.5;

// A faint second gold line inside the border.
constexpr qreal innerInset = 4.0;
constexpr qreal innerRadius = 7.0;
constexpr int innerAlpha = 70;

// A soft shadow from a few rings, and how far it drops.
constexpr int shadowRings = 6;
constexpr int shadowAlpha = 16;
constexpr qreal shadowDrop = 4.0;

// The narrowest it gets on a small felt, and the step it narrows by.
constexpr qreal narrowest = 200.0;
constexpr qreal narrowStep = 4.0;

constexpr int bodyFlags = Qt::TextWordWrap | Qt::AlignHCenter;

}

QString foreheadnotice::title()
{
    return QCoreApplication::translate("ForeheadNotice", "Forehead round");
}

QString foreheadnotice::body()
{
    return QCoreApplication::translate("ForeheadNotice",
                                       "You see everyone's card but your own. Hover over a "
                                       "player, or their card on the table, to see it larger.");
}

QString foreheadnotice::ok()
{
    return QCoreApplication::translate("ForeheadNotice", "OK");
}

ForeheadNoticeItem::ForeheadNoticeItem(QGraphicsItem* parent) : QGraphicsObject(parent)
{
    setAcceptHoverEvents(true);
    setAcceptedMouseButtons(Qt::LeftButton);
}

void ForeheadNoticeItem::setTheme(const Theme& newTheme)
{
    if(theme.table == newTheme.table)
        return;

    theme = newTheme;
    update();
}

QFont ForeheadNoticeItem::titleFont() const
{
    QFont font = fonts::heading();
    font.setPixelSize(qRound(titlePx));
    return font;
}

QFont ForeheadNoticeItem::bodyFont() const
{
    QFont font = fonts::body();
    font.setPixelSize(qRound(bodyPx));
    return font;
}

qreal ForeheadNoticeItem::padding() const
{
    return bodyPx * paddingShare;
}

QSizeF ForeheadNoticeItem::buttonSize() const
{
    return QSizeF(titlePx * buttonWidthShare, titlePx * buttonHeightShare);
}

qreal ForeheadNoticeItem::bodyHeight(qreal width) const
{
    const qreal column = width - 2.0 * padding();

    return QFontMetricsF(bodyFont())
        .boundingRect(QRectF(0.0, 0.0, column, 4000.0), bodyFlags, foreheadnotice::body())
        .height();
}

qreal ForeheadNoticeItem::heightFor(qreal width) const
{
    return padding() + QFontMetricsF(titleFont()).height() + bodyPx * titleGapShare
         + bodyHeight(width) + bodyPx * bodyGapShare + buttonSize().height() + padding();
}

void ForeheadNoticeItem::setMetrics(qreal titlePixels, qreal bodyPixels, qreal widest, qreal reach)
{
    // Measured only when they change: the scene places the notice on every snapshot.
    const Metrics now{ titlePixels, bodyPixels, widest, reach, foreheadnotice::body() };

    if(now == metrics && !noticeSize.isEmpty())
        return;

    metrics = now;
    titlePx = titlePixels;
    bodyPx = bodyPixels;

    qreal width = widest;
    qreal height = heightFor(width);

    while(width > narrowest && std::hypot(width / 2.0, height / 2.0) > reach)
    {
        width -= narrowStep;
        height = heightFor(width);
    }

    const QSizeF size(width, height);

    if(size != noticeSize)
    {
        prepareGeometryChange();
        noticeSize = size;
    }

    update();
}

QRectF ForeheadNoticeItem::okRect() const
{
    const QSizeF button = buttonSize();

    return QRectF(QPointF((noticeSize.width() - button.width()) / 2.0,
                          noticeSize.height() - padding() - button.height()),
                  button);
}

QRectF ForeheadNoticeItem::boundingRect() const
{
    const qreal reach = shadowRings;

    return QRectF(QPointF(), noticeSize).adjusted(-reach, -reach, reach, reach + shadowDrop);
}

QPainterPath ForeheadNoticeItem::shape() const
{
    QPainterPath path;
    path.addRoundedRect(QRectF(QPointF(), noticeSize), cornerRadius, cornerRadius);
    return path;
}

void ForeheadNoticeItem::paint(QPainter* painter, const QStyleOptionGraphicsItem*, QWidget*)
{
    if(noticeSize.isEmpty())
        return;

    const Theme::TablePalette& palette = theme.table;
    const QRectF box(QPointF(), noticeSize);

    painter->setRenderHint(QPainter::Antialiasing);
    painter->setPen(Qt::NoPen);

    for(int ring = shadowRings; ring >= 1; ring--)
    {
        painter->setBrush(QColor(0, 0, 0, shadowAlpha));
        painter->drawRoundedRect(box.adjusted(-ring, -ring + shadowDrop, ring, ring + shadowDrop),
                                 cornerRadius + ring, cornerRadius + ring);
    }

    // Opaque, unlike the other panels: the trump under it would show through the text.
    QColor top = palette.panelTop;
    QColor bottom = palette.panelBottom;
    top.setAlpha(255);
    bottom.setAlpha(255);

    QLinearGradient fill(box.topLeft(), box.bottomLeft());
    fill.setColorAt(0.0, top);
    fill.setColorAt(1.0, bottom);

    const qreal half = borderWidth / 2.0;

    painter->setBrush(fill);
    painter->setPen(QPen(palette.panelBorder, borderWidth));
    painter->drawRoundedRect(box.adjusted(half, half, -half, -half), cornerRadius, cornerRadius);

    QColor inner = palette.gold;
    inner.setAlpha(innerAlpha);
    painter->setPen(QPen(inner, 1.0));
    painter->setBrush(Qt::NoBrush);
    painter->drawRoundedRect(box.adjusted(innerInset, innerInset, -innerInset, -innerInset),
                             innerRadius, innerRadius);

    qreal y = padding();
    const QFontMetricsF titleMetrics(titleFont());

    painter->setFont(titleFont());
    painter->setPen(palette.cream);
    painter->drawText(QRectF(0.0, y, box.width(), titleMetrics.height()), Qt::AlignCenter,
                      foreheadnotice::title());
    y += titleMetrics.height() + bodyPx * titleGapShare;

    const qreal column = box.width() - 2.0 * padding();
    const qreal lines = bodyHeight(box.width());

    painter->setFont(bodyFont());
    painter->drawText(QRectF(padding(), y, column, lines), bodyFlags, foreheadnotice::body());

    const QRectF button = okRect();
    QLinearGradient green(button.topLeft(), button.bottomLeft());
    green.setColorAt(0.0, palette.buttonTop);
    green.setColorAt(1.0, palette.buttonBottom);

    painter->setBrush(green);
    painter->setPen(QPen(okLit ? palette.goldBright : palette.buttonBorder, borderWidth));
    painter->drawRoundedRect(button, buttonRadius, buttonRadius);

    painter->setFont(titleFont());
    painter->setPen(okLit ? palette.goldBright : palette.cream);
    painter->drawText(button, Qt::AlignCenter, foreheadnotice::ok());
}

void ForeheadNoticeItem::setOkLit(bool lit)
{
    if(okLit == lit)
        return;

    okLit = lit;
    itemcursor::show(*this,
                     lit ? std::optional<Qt::CursorShape>(Qt::PointingHandCursor) : std::nullopt);
    update();
}

void ForeheadNoticeItem::hoverMoveEvent(QGraphicsSceneHoverEvent* event)
{
    setOkLit(okRect().contains(event->pos()));
}

void ForeheadNoticeItem::hoverLeaveEvent(QGraphicsSceneHoverEvent*)
{
    setOkLit(false);
}

// Taken anywhere on the notice, so a press on it reaches nothing beneath.
void ForeheadNoticeItem::mousePressEvent(QGraphicsSceneMouseEvent* event)
{
    event->accept();
}

void ForeheadNoticeItem::mouseReleaseEvent(QGraphicsSceneMouseEvent* event)
{
    if(event->button() == Qt::LeftButton && okRect().contains(event->pos()))
        emit accepted();
}
