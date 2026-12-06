#ifndef PANEL_TAB_ITEM_H
#define PANEL_TAB_ITEM_H

#include "paint/Theme.h"

#include <QGraphicsObject>
#include <QPainterPath>
#include <QRectF>
#include <QSizeF>

// The small tab beside an edge panel - the scores at the window's right edge, the trick
// panel at its left - that folds or unfolds it. Its arrow points the way the panel will
// move. Drawn in its own units, which TableScene makes viewport pixels.
class PanelTabItem : public QGraphicsObject
{
    Q_OBJECT

public:
    // Which edge of the window the tab's panel is at.
    enum class Edge
    {
        Left,
        Right
    };

    explicit PanelTabItem(Edge edge, QGraphicsItem* parent = nullptr);

    void setTheme(const Theme& newTheme);

    // Its size in its own units, its top-left at the item's origin.
    void setSize(QSizeF tabSize);
    [[nodiscard]] QSizeF size() const { return tabSize; }

    // Whether its panel is open: the arrow then points toward the window's edge.
    void setOpen(bool isOpen);
    [[nodiscard]] bool isOpen() const { return open; }

    // Whether the arrow points right.
    [[nodiscard]] bool pointsRight() const;

    [[nodiscard]] QRectF boundingRect() const override;
    [[nodiscard]] QPainterPath shape() const override;

    void paint(QPainter* painter, const QStyleOptionGraphicsItem* option, QWidget* widget) override;

signals:
    // Pressed and released on the tab.
    void clicked();

protected:
    void hoverEnterEvent(QGraphicsSceneHoverEvent* event) override;
    void hoverLeaveEvent(QGraphicsSceneHoverEvent* event) override;
    void mousePressEvent(QGraphicsSceneMouseEvent* event) override;
    void mouseReleaseEvent(QGraphicsSceneMouseEvent* event) override;

private:
    // The outline, rounded on the side away from its panel and open on the panel's side.
    [[nodiscard]] QPainterPath outline() const;

    Edge edge;
    QSizeF tabSize;
    bool open = true;
    bool hovered = false;
    Theme theme = Theme::dark();
};

#endif
