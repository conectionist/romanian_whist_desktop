#ifndef TABLE_BUTTON_ITEM_H
#define TABLE_BUTTON_ITEM_H

#include "paint/Icons.h"
#include "paint/Panel.h"
#include "paint/PictureMemo.h"
#include "paint/Theme.h"

#include <QColor>
#include <QGraphicsObject>
#include <QRectF>
#include <QSizeF>
#include <QString>

#include <cstddef>

// The two buttons in the window's top-left corner, Round history and Last trick:
// page.html's .panel.btn, placed by the window's layout (TableLayout.h). Each
// is one cached picture. Disabled, a button is muted and takes no click.
namespace tablebutton
{

// .panel.btn: 76 tall, its border included; the label in Marcellus 21.
inline constexpr qreal height = 76.0;
inline constexpr int labelSize = 21;

// How big a button with this label is, in table units: its border, 22 of padding
// either side, the 24-unit icon, 12 between the icon and the label, and the label.
QSizeF sizeFor(const QString& label);

// .btn's colours: the icon gold and the label cream; both gold-bright when lit -
// under the cursor, or reached by the keyboard; and both muted when the button
// cannot be used.
struct Colours
{
    QColor icon;
    QColor label;
};

Colours coloursFor(const Theme::TablePalette& palette, bool enabled, bool lit);

// The button's face: its icon and its label, side by side and centred together in
// `box`. In the painter's units. The main-menu page's buttons wear the same face.
void paintFace(QPainter& painter, const QRectF& box, icons::Icon icon, const QString& label,
               const Colours& colours);

// The icon alone, larger, centred in `box`: a button with no room for its label.
void paintIcon(QPainter& painter, const QRectF& box, icons::Icon icon, const Colours& colours);

} // namespace tablebutton

class TableButtonItem : public QGraphicsObject
{
    Q_OBJECT

public:
    // `panels` is the chrome cache the button shares with the seats, which are
    // drawn at the same scale, owned by TableScene. Null gives the button one of
    // its own.
    TableButtonItem(icons::Icon icon, const QString& label, panel::Cache* panels,
                    QGraphicsItem* parent = nullptr);

    void setTheme(const Theme& newTheme);

    // The button's own rect, from its top-left at the item's origin: where it is
    // pinned from: as drawn now, and with its label.
    [[nodiscard]] QSizeF size() const;
    [[nodiscard]] QSizeF fullSize() const { return buttonSize; }

    // Only the icon, its label in a tooltip, for a window with no room for the label.
    void setCompact(bool iconOnly);
    [[nodiscard]] bool isCompact() const { return compact; }

    [[nodiscard]] const QString& label() const { return text; }

    // Whether the cursor is over it. Never, while it is disabled.
    [[nodiscard]] bool isHovered() const { return hovered; }

    // The button plus its drop shadow and glow.
    [[nodiscard]] QRectF boundingRect() const override;

    // The panel as drawn, which is what takes the mouse.
    [[nodiscard]] QPainterPath shape() const override;

    void paint(QPainter* painter, const QStyleOptionGraphicsItem* option, QWidget* widget) override;

    // How many times the button has been composed: read-only and for tests, as
    // SeatItem::compositions() is.
    [[nodiscard]] std::size_t compositions() const { return memo.compositions(); }

signals:
    // Pressed and released on the button, while it is enabled.
    void clicked();

protected:
    void hoverEnterEvent(QGraphicsSceneHoverEvent* event) override;
    void hoverLeaveEvent(QGraphicsSceneHoverEvent* event) override;
    void mousePressEvent(QGraphicsSceneMouseEvent* event) override;
    void mouseReleaseEvent(QGraphicsSceneMouseEvent* event) override;

    // Enabling or disabling it changes what it takes and how it is drawn.
    QVariant itemChange(GraphicsItemChange change, const QVariant& value) override;

private:
    void setHovered(bool now);

    [[nodiscard]] const panel::Picture& picture(qreal ratio, bool frozen = false) const;

    icons::Icon icon;
    QString text;
    QSizeF buttonSize;

    mutable panel::Cache ownPanels;
    panel::Cache* panels;

    Theme theme = Theme::dark();
    bool hovered = false;
    bool compact = false;

    mutable PictureMemo memo;
};

#endif
