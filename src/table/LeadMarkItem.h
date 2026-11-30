#ifndef LEAD_MARK_ITEM_H
#define LEAD_MARK_ITEM_H

#include "paint/PictureMemo.h"
#include "paint/Theme.h"
#include "table/TableSpace.h"

#include <QGraphicsItem>
#include <QPixmap>
#include <QPointF>
#include <QRectF>

#include <cstddef>
#include <optional>

// Who leads this trick: a small gold rhombus on the felt's gold circle, between the
// leader's rack and their card, or your card and your hand. table.js's .leadpip: an
// 11 x 11 square turned 45 degrees, stretched 1.45 along the radius.
class LeadMarkItem : public QGraphicsItem
{
public:
    explicit LeadMarkItem(QGraphicsItem* parent = nullptr);

    // Where the mark goes, or none, and the table's colours for it.
    void setMark(std::optional<tablespace::Placement> place, const Theme::TablePalette& palette);

    QRectF boundingRect() const override;

    void paint(QPainter* painter, const QStyleOptionGraphicsItem* option, QWidget* widget) override;

    // How many times the picture has been drawn: READ-ONLY and for tests, which show
    // with it that a resize settling leaves it alone.
    std::size_t renders() const { return memo.compositions(); }

private:
    Theme::TablePalette palette;

    // ONE CACHED PICTURE, for the glow's blur: tiny, but a blur all the same, and
    // drawn on every frame of a drag otherwise. Drawn before the stretch, as CSS
    // blurs the box before its transform, at the ratio the stretch will magnify it
    // to.
    mutable PictureMemo memo;
};

#endif
