#include "TableButtonItem.h"

#include "paint/DevicePixels.h"
#include "paint/Fonts.h"
#include "table/ItemCursor.h"
#include "table/TableLayout.h"

#include <QCursor>
#include <QFont>
#include <QFontMetricsF>
#include <QGraphicsSceneMouseEvent>
#include <QPainter>

namespace
{

// page.html's .btn and .panel.btn, in table units.
constexpr qreal borderWidth = 1.0;
constexpr qreal paddingX = 22.0;
constexpr qreal iconSize = 24.0;
constexpr qreal iconGap = 12.0;

// The icon of a button with no label.
constexpr qreal iconAloneSize = 32.0;

QFont labelFont()
{
    QFont font = fonts::heading();
    font.setPixelSize(tablebutton::labelSize);
    return font;
}

}

QSizeF tablebutton::sizeFor(const QString& label)
{
    const qreal labelWidth = QFontMetricsF(labelFont()).horizontalAdvance(label);

    return QSizeF(2.0 * (borderWidth + paddingX) + iconSize + iconGap + labelWidth, height);
}

tablebutton::Colours tablebutton::coloursFor(const Theme::TablePalette& palette, bool enabled,
                                             bool lit)
{
    if(!enabled)
        return { palette.muted, palette.muted };

    if(lit)
        return { palette.goldBright, palette.goldBright };

    return { palette.gold, palette.cream };
}

void tablebutton::paintFace(QPainter& painter, const QRectF& box, icons::Icon icon,
                            const QString& label, const Colours& colours)
{
    const QFont font = labelFont();
    const QFontMetricsF metrics(font);
    const qreal line = metrics.lineSpacing();

    // align-items: center, so the icon and the label's line box are both centred on
    // the button's height; and the two together across it.
    const qreal across = iconSize + iconGap + metrics.horizontalAdvance(label);
    const qreal left = box.left() + (box.width() - across) / 2.0;

    icons::paint(painter, icon,
                 QRectF(left, box.top() + (box.height() - iconSize) / 2.0, iconSize, iconSize),
                 colours.icon);

    painter.setFont(font);
    painter.setPen(colours.label);
    painter.drawText(QPointF(left + iconSize + iconGap,
                             fonts::baselineIn(metrics, box.top() + (box.height() - line) / 2.0,
                                               line)),
                     label);
}

void tablebutton::paintIcon(QPainter& painter, const QRectF& box, icons::Icon icon,
                            const Colours& colours)
{
    const QSizeF size(iconAloneSize, iconAloneSize);

    icons::paint(painter, icon,
                 QRectF(box.center() - QPointF(size.width(), size.height()) / 2.0, size),
                 colours.icon);
}

TableButtonItem::TableButtonItem(icons::Icon _icon, const QString& label, panel::Cache* _panels,
                                 QGraphicsItem* parent)
    : QGraphicsObject(parent),
      icon(_icon),
      text(label),
      buttonSize(tablebutton::sizeFor(label)),
      panels(_panels ? _panels : &ownPanels)
{
    setAcceptHoverEvents(true);
    setAcceptedMouseButtons(Qt::LeftButton);

    // page.html's .btn: `cursor: pointer`, while it can be pressed (itemChange()).
    itemcursor::show(*this, Qt::PointingHandCursor);
}

void TableButtonItem::setTheme(const Theme& newTheme)
{
    if(theme.table == newTheme.table)
        return;

    theme = newTheme;
    memo.invalidate();
    update();
}

QSizeF TableButtonItem::size() const
{
    return compact ? tablelayout::iconButton : buttonSize;
}

void TableButtonItem::setCompact(bool iconOnly)
{
    if(compact == iconOnly)
        return;

    prepareGeometryChange();
    compact = iconOnly;
    setToolTip(compact ? text : QString());
    memo.invalidate();
    update();
}

QRectF TableButtonItem::boundingRect() const
{
    return QRectF(QPointF(), size()).marginsAdded(panel::reach());
}

QPainterPath TableButtonItem::shape() const
{
    return panel::shape(QRectF(QPointF(), size()));
}

void TableButtonItem::setHovered(bool now)
{
    if(hovered == now)
        return;

    hovered = now;
    memo.invalidate();
    update();
}

void TableButtonItem::hoverEnterEvent(QGraphicsSceneHoverEvent*)
{
    setHovered(isEnabled());
}

void TableButtonItem::hoverLeaveEvent(QGraphicsSceneHoverEvent*)
{
    setHovered(false);
}

// Taken, so the release comes here - and, as SeatItem's, so a press on the button
// never reaches whatever lies beneath it.
void TableButtonItem::mousePressEvent(QGraphicsSceneMouseEvent* event)
{
    event->accept();
}

// A click is a press and a release on the button: let go elsewhere, and it is not.
void TableButtonItem::mouseReleaseEvent(QGraphicsSceneMouseEvent* event)
{
    if(isEnabled() && event->button() == Qt::LeftButton && shape().contains(event->pos()))
        emit clicked();
}

QVariant TableButtonItem::itemChange(GraphicsItemChange change, const QVariant& value)
{
    if(change == ItemEnabledHasChanged)
    {
        // A disabled button neither lights up nor clicks. It still takes the cursor and
        // the press, which Qt then discards: one that went through it would land on
        // the seat or the card beneath.
        if(!value.toBool())
            hovered = false;

        // The pointing hand only while a click would do something, and the arrow at
        // once otherwise. Through itemcursor::show(), never unsetCursor(), which
        // crashes for a button greyed under a resting mouse.
        itemcursor::show(*this, value.toBool()
                                    ? std::optional<Qt::CursorShape>(Qt::PointingHandCursor)
                                    : std::nullopt);

        memo.invalidate();
        update();
    }

    return QGraphicsObject::itemChange(change, value);
}

void TableButtonItem::paint(QPainter* painter, const QStyleOptionGraphicsItem*, QWidget*)
{
    const panel::Picture& made = picture(devicepixels::effectiveRatio(*painter),
                                         devicepixels::frozen(*painter));

    if(made.pixmap.isNull())
        return;

    // On a whole device pixel, as the picture's own pixels were laid out to be.
    painter->drawPixmap(devicepixels::snapped(*painter, made.offset), made.pixmap);
}

const panel::Picture& TableButtonItem::picture(qreal ratio, bool frozen) const
{
    return memo.picture(ratio, frozen, [&]() -> panel::Picture
    {
        const panel::State state = hovered ? panel::State::Hovered : panel::State::Plain;
        const panel::Picture frame = panels->picture(size(), theme.table, state, ratio);

        if(frame.pixmap.isNull())
            return {};

        panel::Picture composed;
        composed.pixmap = QPixmap(frame.pixmap.size());
        composed.pixmap.setDevicePixelRatio(ratio);
        composed.pixmap.fill(Qt::transparent);
        composed.offset = frame.offset;

        QPainter painter(&composed.pixmap);
        painter.setRenderHint(QPainter::Antialiasing);
        painter.drawPixmap(QPointF(0.0, 0.0), frame.pixmap);

        // The button's own units from here, its top-left at the origin.
        painter.translate(-frame.offset);

        // .btn: the icon in gold and the label in cream; both gold-bright under the
        // cursor; and, disabled, both muted.
        const tablebutton::Colours colours = tablebutton::coloursFor(theme.table, isEnabled(),
                                                                     hovered);
        const QRectF box(QPointF(0.0, 0.0), size());

        if(compact)
            tablebutton::paintIcon(painter, box, icon, colours);
        else
            tablebutton::paintFace(painter, box, icon, text, colours);

        painter.end();

        return composed;
    });
}
