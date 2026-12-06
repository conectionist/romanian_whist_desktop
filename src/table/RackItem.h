#ifndef RACK_ITEM_H
#define RACK_ITEM_H

#include "core/GameSnapshot.h"
#include "paint/PictureCache.h"
#include "paint/PictureMemo.h"
#include "paint/Theme.h"

#include <romanian_whist/Card.h>

#include <QGraphicsObject>
#include <QPainterPath>
#include <QPixmap>
#include <QPointF>
#include <QPolygonF>
#include <QRectF>
#include <QSizeF>
#include <QTransform>

#include <cstddef>
#include <vector>

class CardRenderer;

// What goes where in a rack, as free functions checked with no scene and no painter.
// In the rack's own frame: the origin on the rim, +x along it and +y outward, toward
// the owner. Each tilted card is a flat picture drawn through the quad it projects to.
namespace rackitem
{

// The most cards a hand holds. The bounding rect is sized for a full rack, so a
// card leaving changes nothing the scene has indexed.
inline constexpr std::size_t mostCards = 8;

// A card's size in the rack before it is tilted: tablespace::rackCardHeight, and
// the mock-up's 62 wide - which CardRenderer::sizeForHeight() gives too, and a
// test holds them together.
QSizeF cardSize();

// The four corners card `index` of `count` projects to, in the rack's frame: the
// flat card's top-left, top-right, bottom-right and bottom-left. In CSS's order:
// tilted, turned, moved along the row and only then projected.
QPolygonF cardQuad(std::size_t count, std::size_t index);

// The flat card, QRectF(QPointF(), cardSize()), onto cardQuad(). What a card in
// the rack is painted through.
QTransform cardTransform(std::size_t count, std::size_t index);

// How a card's art is laid on the flat card, from the art's own size: scaled to fill
// it and, for a face, turned half round. The card hangs from the rail by its top
// edge, so a Forehead card facing the table has its top at the raised far end.
QTransform artTransform(QSizeF art, bool face);

// How much a card's far edge is magnified by the perspective, so its picture can
// be made at that many more pixels and stay sharp where it is largest.
qreal farMagnification();

// The rail the cards stand in, lying on the rim across their near edges: the
// row's width plus 16, from 9 toward the table to 7 past the cards' top edge, and
// raised 8 toward the viewer, which magnifies it a little. Empty with no cards.
QRectF railRect(std::size_t count);

// Everything a rack of `count` draws, shadows aside: the cards and the rail.
QRectF extent(std::size_t count);

// The item's rotation, in degrees as QGraphicsItem::setRotation() takes it, for a
// rack at `angle` (radians, y down): the frame turned so its +y points from the
// table's centre out through the rack. A quarter turn exactly when it is one.
qreal frameRotation(qreal angle);

// What a rack shows, worked out once per snapshot. The picture is composed from
// this and composed again only when it changes, so anything drawn in the rack has
// to be in here.
struct Shown
{
    // How many cards stand in the rack. None draws nothing, not even the rail.
    std::size_t count = 0;

    // The cards face up, left to right in the rack's frame, when the seat's hand
    // can be seen - a Forehead round. Empty otherwise: every card is a back.
    std::vector<romanian_whist::Card> faces;

    bool operator==(const Shown&) const = default;
};

// A seat's rack. A non-empty hand is the permission to show it: the snapshot fills
// a seat's hand only where canSeeHand() allows, and a spectated game fills none.
// Otherwise one back per card left.
Shown shownFor(const SeatView& seat);

// A rack as a picture, in its own frame: the shadow, the cards and the rail, made
// at `ratio`. `offset` is where its top-left goes in the rack's frame, on a whole
// pixel at that ratio. Null for a rack with no cards.
using Picture = devicepixels::Canvas;

Picture render(const Shown& shown, const Theme::TablePalette& palette, qreal ratio,
               const CardRenderer& renderer);

// render()'s pictures, shared by every rack showing the same cards: a rack is drawn
// in its own frame and turned into place by its item. One ratio and one palette at
// a time. Owned by TableScene.
class Cache
{
public:
    // By value, which costs a reference count: a reference into the cache would
    // dangle the moment another rack's request cleared it.
    Picture picture(const Shown& shown, const Theme::TablePalette& palette, qreal ratio,
                    const CardRenderer& renderer);

    // How many pictures this has rendered: read-only and for tests.
    [[nodiscard]] std::size_t renders() const { return pictures.renders(); }

private:
    // A round deals each rack down from eight cards: eight pictures of backs. A
    // six-player Forehead round adds a face for each of the five opponents, so
    // sixteen holds a round's backs, a Forehead round's faces and room to spare.
    PictureCache<Shown, Theme::TablePalette, 16> pictures;
};

} // namespace rackitem

// One opponent's hand, standing in a wooden rack on the rim, and the count of cards
// they have left. One cached picture in the rack's own frame, shared through
// rackitem::Cache: a blur and projected cards are too dear to paint on every frame.
class RackItem : public QGraphicsObject
{
    Q_OBJECT

public:
    // `renderer` and `racks`, the picture cache every rack shares, are TableScene's and
    // gone before it deletes its items: a destructor here must not use them. A null
    // `racks` gives the item one of its own.
    RackItem(const CardRenderer* renderer, rackitem::Cache* racks, QGraphicsItem* parent = nullptr);

    // Everything this draws: the seat's cards, and the table's colours for the
    // rail and the light on them.
    void setRack(const SeatView& seat, const Theme& theme);

    // What it shows. Read-only and for tests.
    [[nodiscard]] const rackitem::Shown& shown() const { return showing; }

    // A full rack plus its shadow, whatever it holds now.
    [[nodiscard]] QRectF boundingRect() const override;

    // The cards it holds now, which is what the mouse finds.
    [[nodiscard]] QPainterPath shape() const override;

    void paint(QPainter* painter, const QStyleOptionGraphicsItem* option, QWidget* widget) override;

signals:
    // The mouse came onto a rack whose cards are face up, or left it: the seat shows its
    // Forehead card larger while it is there.
    void pointed(bool on);

protected:
    void hoverEnterEvent(QGraphicsSceneHoverEvent* event) override;
    void hoverLeaveEvent(QGraphicsSceneHoverEvent* event) override;

public:
    // The picture paint() blits at `ratio`, composed if it is not already held.
    // Public because it is the contract a test can check, as TableTopItem's is.
    [[nodiscard]] QPixmap picture(qreal ratio) const;

    // How many new pictures this rack has taken, composed or found in the cache. For
    // tests, which show that a resize settling leaves it alone. A request that came
    // back null, as for a rack with no cards, is not counted.
    [[nodiscard]] std::size_t compositions() const { return memo.compositions(); }

private:
    const CardRenderer* renderer;

    mutable rackitem::Cache ownRacks;
    rackitem::Cache* racks;

    rackitem::Shown showing;
    Theme::TablePalette palette;

    // boundingRect(), kept rather than worked out: the scene asks for it on every
    // paint and every hit test, and it is eight projected cards to work out.
    QRectF bounds;

    // Whether the mouse is on it: pointed() said so.
    bool hovered = false;

    // The rack's picture at `ratio`, from the shared cache when what it shows or
    // the ratio has changed, and kept otherwise.
    [[nodiscard]] const rackitem::Picture& composedAt(qreal ratio, bool frozen = false) const;

    mutable PictureMemo memo;
};

#endif
