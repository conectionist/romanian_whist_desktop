#ifndef OPEN_CARDS_ITEM_H
#define OPEN_CARDS_ITEM_H

#include "core/GameSnapshot.h"
#include "paint/CardShadow.h"
#include "paint/Theme.h"
#include "table/TableLayout.h"

#include <romanian_whist/Card.h>

#include <QGraphicsItem>
#include <QPointF>
#include <QRectF>
#include <QSizeF>

#include <cstddef>
#include <optional>
#include <vector>

class CardItem;
class CardRenderer;

// A seat's open cards: its hand face up, flat and upright in a row beside its name panel, where
// the tutorial shows what the others hold. Its own frame has the origin at the row's top-left and
// cards `cardHeight` tall, and TableScene scales and places the row from the layout.
namespace opencards
{

inline constexpr qreal cardHeight = 100.0;
inline constexpr qreal gap = 6.0;

// Where the row's top-left lies from the panel's corner: right of a top seat's panel, from its
// top-right corner; below any other, from its bottom-left corner.
inline constexpr QPointF besidePanel(14.0, 4.0);
inline constexpr QPointF belowPanel(6.0, 12.0);

// The cards are this tall in pixels at the most, which is where a large window puts them, and at
// the least, which a small one keeps; between, they follow the table's own scale.
inline constexpr qreal mostHeight = 100.0;
inline constexpr qreal leastHeight = 72.0;
inline constexpr qreal perBoardUnit = 135.0;

// How tall a card is drawn in this layout, in pixels.
qreal pixelHeight(const tablelayout::Layout& layout);

// One card, in the row's frame.
QSizeF cardSize();

// How far apart `count` cards stand in a row that has `room` to spare: a card and the gap, or
// closer, so that the cards overlap where the row would otherwise run past its room.
qreal pitchFor(std::size_t count, qreal room);

// Card `index` of a row at `pitch`, and the row of `count` cards.
QRectF slot(std::size_t index, qreal pitch);
QRectF rowRect(std::size_t count, qreal pitch);

} // namespace opencards

// Hidden when the seat has no open cards. A played card leaves the row and the cards after it
// close up from the left, so the row never re-centres under the eye.
class OpenCardsItem : public QGraphicsItem
{
public:
    // `renderer` and `shadowCache` are TableScene's, destroyed before the scene deletes its
    // items, so a destructor here must not use them.
    OpenCardsItem(const CardRenderer* renderer, cardshadow::Cache* shadowCache);

    void setTheme(const Theme& newTheme);

    // The cards to show, in the seat's display order: SeatView::openHand. Their legality is not
    // shown.
    void setCards(const std::vector<HandEntry>& cards);

    [[nodiscard]] const std::vector<romanian_whist::Card>& cards() const { return shown; }

    // Where card `index` is, and where `card` is if it is in the row, in the item's own frame.
    [[nodiscard]] QRectF slotRect(std::size_t index) const;
    [[nodiscard]] std::optional<QRectF> rectOf(romanian_whist::Card card) const;

    // How much room the row has to the right, in the item's own units. The cards close up to
    // fit it, and stand a card and a gap apart when it is large enough.
    void setRoom(qreal width);

    // The cards' own rect, shadows left out: what a ring is drawn round.
    [[nodiscard]] QRectF rowRect() const { return opencards::rowRect(shown.size(), pitch); }

    // The room for a full hand, whatever is in the row now, so a card leaving changes nothing
    // the scene has indexed.
    [[nodiscard]] QRectF boundingRect() const override;

    void paint(QPainter*, const QStyleOptionGraphicsItem*, QWidget*) override {}

private:
    // Puts every card in its slot, for the cards and the room it has now.
    void layOut();

    cardshadow::Cache* shadows;
    Theme theme = Theme::dark();

    // Pooled, one for each card a hand can hold, and shown as far as the row goes.
    std::vector<CardItem*> items;
    std::vector<romanian_whist::Card> shown;

    qreal room = 1.0e9;
    qreal pitch = 0.0;
};

#endif
