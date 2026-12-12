#include "HandItem.h"

#include "paint/CardRenderer.h"
#include "table/CardItem.h"
#include "table/ItemCursor.h"
#include "table/Turn.h"

#include <QGraphicsSceneHoverEvent>
#include <QGraphicsSceneMouseEvent>
#include <QPainterPath>
#include <QPolygonF>
#include <QTransform>
#include <QtMath>

#include <algorithm>
#include <cmath>

namespace
{
// The fan's shape, table.js renderHand()'s numbers, in table units. The cards step
// this far apart, and the fan is never wider than the second: a hand of eight
// 155-wide cards closes up to a step of 80.7.
constexpr qreal widestStep = 84.0;
constexpr qreal widestFan = 720.0;

// Each card drops this much times the square of how many steps it is from the
// middle, so the fan curves away toward its ends.
constexpr qreal arc = 1.6;

// Each is turned this many degrees per step from the middle, about a hinge this
// many of its own heights below its top: CSS's transform-origin: 50% 130%.
constexpr qreal turnStep = 1.9;
constexpr qreal hingeDepth = 1.3;

// Whether two hands would fan the same. `legal` is compared too: the fan may still
// hold the last prompt's entries when the next snapshot lands, and that is when the
// dimming has to come off.
bool sameEntries(const std::vector<HandEntry>& left, const std::vector<HandEntry>& right)
{
    return std::ranges::equal(left, right, [](const HandEntry& a, const HandEntry& b)
    { return a.card == b.card && a.legal == b.legal; });
}
}

tablespace::Placement handitem::cardPlacement(std::size_t count, std::size_t slot, QSizeF card)
{
    const qreal gaps = count > 1 ? static_cast<qreal>(count - 1) : 0.0;

    // Never below zero. A card wider than the whole fan would make it negative and
    // lay each card left of the one before it while drawing it on top, and slotAt()
    // would hand a click to the card underneath.
    const qreal step = count > 1
                         ? std::max(0.0, std::min(widestStep, (widestFan - card.width()) / gaps))
                         : 0.0;
    const qreal span = gaps * step + card.width();

    // How many steps the card is from the middle of the fan: negative to the left,
    // and a half for each of the two middle cards of an even hand.
    const qreal fromMiddle = static_cast<qreal>(slot) - gaps / 2.0;

    const qreal left = tablespace::centre.x() - span / 2.0 + static_cast<qreal>(slot) * step;
    const qreal top = tablespace::handTop + arc * fromMiddle * fromMiddle;
    const qreal degrees = turnStep * fromMiddle;

    // Turned about the hinge, not the centre: CSS turns the card about a point below
    // it, and QGraphicsItem about the item's origin, its middle. So the centre goes
    // where turning about the hinge carries it, and the item is turned there.
    const qreal radians = qDegreesToRadians(degrees);
    const qreal arm = (hingeDepth - 0.5) * card.height();
    const QPointF hinge(left + card.width() / 2.0, top + hingeDepth * card.height());

    return { hinge + QPointF(arm * std::sin(radians), -arm * std::cos(radians)), degrees };
}

QRectF handitem::fanBounds(std::size_t count)
{
    const QSizeF card(CardRenderer::sizeForHeight(tablespace::handCardHeight));
    const QRectF face(QPointF(-card.width() / 2.0, -card.height() / 2.0), card);

    QRectF covered;

    for(std::size_t slot = 0; slot < count; slot++)
    {
        const tablespace::Placement placed = cardPlacement(count, slot, card);

        covered |= QTransform::fromTranslate(placed.centre.x(), placed.centre.y())
                       .rotate(placed.rotation)
                       .mapRect(face);
    }

    return covered;
}

HandItem::HandItem(const CardRenderer* _renderer, cardshadow::Cache* _shadows,
                   QGraphicsItem* parent)
    : QGraphicsObject(parent), renderer(_renderer), shadows(_shadows ? _shadows : &ownShadows)
{
    setAcceptHoverEvents(true);

    // The left button only: a press plays the card at once and cannot be taken
    // back, so a right or middle click must not play one. The scene passes the
    // other buttons to whatever is behind the fan.
    setAcceptedMouseButtons(Qt::LeftButton);

    // The cards draw themselves; this only places them and takes the cursor. Without
    // the flag the view still calls the empty paint() for every exposed frame, and
    // boundingRect() covers the whole fan, risen strip included.
    setFlag(QGraphicsItem::ItemHasNoContents);
}

void HandItem::setHand(const std::vector<HandEntry>& hand)
{
    // The prompt outranks the snapshot while it is live: TableScene::relayout()
    // sets the hand from the snapshot on every theme change, even while the engine
    // waits in playCard(). Without this return a blind round's empty hand hangs it.
    if(source == Source::Prompt)
        return;

    // Nothing to do if nothing changed: rebuilding deletes and re-creates every
    // CardItem in the fan. `backs` is part of the question: a blind round's fan is
    // backs against an empty `entries`, as empty as the snapshot's hand.
    if(backs == 0 && sameEntries(entries, hand))
        return;

    entries = hand;
    backs = 0;

    rebuild();
}

void HandItem::setPrompt(const PlayPrompt& prompt)
{
    // The fan is the prompt's now, until setPlayable(false) hands it back, so a theme
    // change while the engine waits cannot redraw it from the snapshot.
    source = Source::Prompt;

    if(prompt.blind)
    {
        // Nothing but a count, which is all a blind round sends: no entries, as the
        // player may not see the card, and a handIndex, which is positions only.
        entries.clear();
        backs = prompt.handIndex.size();
    }
    else
    {
        entries = prompt.entries;
        backs = 0;
    }

    rebuild();
}

void HandItem::clear()
{
    source = Source::Snapshot;

    entries.clear();
    backs = 0;

    rebuild();
}

void HandItem::setCardHeight(qreal height)
{
    if(qFuzzyCompare(cardHeight, height))
        return;

    cardHeight = height;

    for(Slot& slot : fan)
        slot.item->setCardHeight(cardHeight);

    layOut();
}

void HandItem::setTheme(const Theme& newTheme)
{
    theme = newTheme;

    rebuild();
}

void HandItem::setPlayable(bool value)
{
    // Before the guard below: setPrompt() takes the fan and the caller arms it a line
    // later. Ending the claim only on a change to false would leave the prompt owning
    // the fan past its turn, a stale hand no snapshot can redraw.
    if(!value)
        source = Source::Snapshot;

    if(playable == value)
        return;

    playable = value;

    // The lift goes with it, both ways: a hand that stops being playable must not
    // leave a card raised, and one that becomes playable under a resting cursor
    // raises that card.
    hovered = liftAt(cursor);

    showLift();
}

std::size_t HandItem::slotCount() const
{
    return fan.size();
}

bool HandItem::isPlayable(std::size_t slot) const
{
    // The one rule, asked by the mouse and by the digit keys. Three separate
    // conditions, and leaving any of them to a caller is how the keyboard ends up
    // able to play a card the mouse refuses.
    return playable && slot < fan.size() && fan[slot].legal;
}

std::optional<tablespace::Placement>
HandItem::restingPlacement(const romanian_whist::Card& card) const
{
    if(!isVisible() || fan.empty() || cardHeight <= 0.0)
        return std::nullopt;

    std::optional<std::size_t> slot;

    if(backs > 0)
    {
        slot = (fan.size() - 1) / 2;
    }
    else
    {
        for(std::size_t i = 0; i < entries.size() && i < fan.size(); i++)
        {
            if(entries[i].card == card)
                slot = i;
        }
    }

    if(!slot)
        return std::nullopt;

    return handitem::cardPlacement(fan.size(), *slot, CardRenderer::sizeForHeight(cardHeight));
}

void HandItem::activate(std::size_t slot)
{
    if(!isPlayable(slot))
        return;

    emit cardClicked(slot);
}

void HandItem::rebuild()
{
    // Deleted, not hidden: the hand shrinks by one card every trick, so most
    // rebuilds are smaller than the last, and a hidden item still belongs to this
    // one's children and still answers a hit test.
    for(Slot& slot : fan)
        delete slot.item;

    fan.clear();
    hovered.reset();

    const std::size_t count = backs > 0 ? backs : entries.size();

    for(std::size_t i = 0; i < count; i++)
    {
        auto* item = new CardItem(renderer, this);

        if(backs > 0)
        {
            item->setBack();
        }
        else
        {
            item->setFace(entries[i].card);

            // Darkened and dulled, baked into the cached pixmap by
            // CardRenderer. An illegal card is still shown - a hand with cards
            // missing from it is a different hand - it is just not for clicking.
            item->setDimmed(!entries[i].legal);
        }

        item->setCardHeight(cardHeight);

        // A back is always playable: a blind round has one card and no decision,
        // and nothing else here could answer the prompt.
        fan.push_back(Slot{ item, backs > 0 || entries[i].legal });
    }

    layOut();
}

void HandItem::layOut()
{
    prepareGeometryChange();

    bounds = QRectF();

    if(fan.empty() || cardHeight <= 0.0)
        return;

    const QSizeF card = CardRenderer::sizeForHeight(cardHeight);
    const QRectF body = cardshadow::cardRect(card);

    // A card at rest and risen: everywhere it can be hit, so everywhere this item
    // has to cover for the scene to send it the event.
    const QRectF reach = body.united(body.translated(0.0, -cardshadow::raisedLift));

    for(std::size_t i = 0; i < fan.size(); i++)
    {
        CardItem* item = fan[i].item;
        const tablespace::Placement place = handitem::cardPlacement(fan.size(), i, card);

        item->setPos(place.centre);
        turnTo(*item, place.rotation);

        // Later cards on top, which is what makes the fan read left to right -
        // and it is the same ordering slotAt() walks backwards. The two have to
        // agree or the card a player points at is not the card they get.
        item->setZValue(static_cast<qreal>(i));

        bounds |= item->mapRectToParent(reach);
    }

    // The card now under a still cursor. A rebuild replaces every card and a new
    // height moves them, and neither is a mouse move: without this the card stays
    // down until the mouse is nudged.
    hovered = liftAt(cursor);

    showLift();
}

void HandItem::showCursor()
{
    const std::optional<std::size_t> slot = playable && cursor ? slotAt(*cursor) : std::nullopt;

    if(!slot)
        itemcursor::show(*this, std::nullopt);
    else if(isPlayable(*slot))
        itemcursor::show(*this, Qt::PointingHandCursor);
    else
        itemcursor::show(*this, Qt::ForbiddenCursor);
}

void HandItem::showLift()
{
    // Every card casts the hand's shadow; the one under the cursor is raised, and
    // CardItem draws it risen and glowing. Nothing moves, so nothing here changes
    // the fan's geometry.
    for(std::size_t i = 0; i < fan.size(); i++)
        fan[i].item->setHeld(hovered && *hovered == i, theme.table, shadows);

    showCursor();
}

std::optional<std::size_t> HandItem::slotAt(QPointF position) const
{
    // Backwards, so the topmost card wins: first-match returns the card underneath
    // the one being pointed at, and most of the fan is overlap.
    for(std::size_t i = fan.size(); i-- > 0;)
    {
        const CardItem* item = fan[i].item;
        const QRectF body = item->cardRect();
        const QPointF local = item->mapFromParent(position);

        if(body.contains(local))
            return i;

        // And where the raised card has risen to. The card above it, tested first,
        // still wins where it overlaps the risen part: the cards keep their order
        // when one rises.
        if(hovered && *hovered == i
           && body.translated(0.0, -cardshadow::raisedLift).contains(local))
            return i;
    }

    return std::nullopt;
}

QPainterPath HandItem::slotShape(std::size_t slot) const
{
    if(slot >= fan.size())
        return {};

    const auto outline = [&](std::size_t i)
    {
        QPainterPath path;
        path.addPolygon(fan[i].item->mapToParent(QPolygonF(fan[i].item->cardRect())));
        path.closeSubpath();
        return path;
    };

    QPainterPath shape = outline(slot);

    // Later cards are drawn on top, as slotAt() walks them.
    for(std::size_t i = slot + 1; i < fan.size(); i++)
        shape = shape.subtracted(outline(i));

    return mapToScene(shape);
}

std::optional<std::size_t> HandItem::liftAt(std::optional<QPointF> position) const
{
    const std::optional<std::size_t> slot = position ? slotAt(*position) : std::nullopt;

    // Only a playable card lifts. A dimmed card rising under the cursor says it
    // can be clicked, which is exactly what it cannot.
    return slot && isPlayable(*slot) ? slot : std::nullopt;
}

void HandItem::mousePressEvent(QGraphicsSceneMouseEvent* event)
{
    const std::optional<std::size_t> slot = slotAt(event->pos());

    if(!slot || !isPlayable(*slot))
    {
        // Ignored rather than accepted, so a click on a dimmed card or on the gap
        // between cards reaches whatever is behind the fan.
        event->ignore();
        return;
    }

    event->accept();

    activate(*slot);
}

void HandItem::hoverMoveEvent(QGraphicsSceneHoverEvent* event)
{
    cursor = event->pos();

    const std::optional<std::size_t> next = liftAt(cursor);

    if(next == hovered)
    {
        // The card under the cursor may still have changed - from one dimmed card
        // to the next, or onto the gap between - and the cursor with it.
        showCursor();
        return;
    }

    hovered = next;

    showLift();
}

void HandItem::hoverLeaveEvent(QGraphicsSceneHoverEvent*)
{
    cursor.reset();
    itemcursor::show(*this, std::nullopt);

    if(!hovered)
        return;

    hovered.reset();

    showLift();
}

QRectF HandItem::boundingRect() const
{
    // Every card, at rest and risen, turned as it is; layOut() works it out once.
    // The scene tests it before it sends a press or a hover, so a raised card is hit
    // in its risen part too.
    return bounds;
}
