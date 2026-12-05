#include "CardItem.h"

#include "paint/CardRenderer.h"
#include "paint/CardShadow.h"
#include "paint/DevicePixels.h"

#include <QPainter>

#include <algorithm>

CardItem::CardItem(const CardRenderer* renderer, QGraphicsItem* parent)
    : QGraphicsObject(parent), renderer(renderer)
{
}

void CardItem::setFace(romanian_whist::Card face)
{
    if(card && *card == face)
        return;

    card = face;
    update();
}

void CardItem::setBack()
{
    if(!card)
        return;

    card.reset();
    update();
}

void CardItem::setCardHeight(qreal height)
{
    if(qFuzzyCompare(cardHeight, height))
        return;

    // Around the change, not after it. The scene indexes items by their bounding
    // rect, and a rect that changes without this is a stale entry: the old area
    // is never repainted and the new one may never be visited.
    prepareGeometryChange();
    cardHeight = height;
    shadowMemo.invalidate();
    update();
}

void CardItem::setPlayed(bool winning, const Theme::TablePalette& palette, cardshadow::Cache* cache)
{
    setCast(winning ? cardshadow::Look::Winning : cardshadow::Look::Played, palette, cache);
}

void CardItem::setHeld(bool raised, const Theme::TablePalette& palette, cardshadow::Cache* cache)
{
    setCast(raised ? cardshadow::Look::Raised : cardshadow::Look::Held, palette, cache);
}

void CardItem::setCast(cardshadow::Look look, const Theme::TablePalette& palette,
                       cardshadow::Cache* cache)
{
    const cardshadow::Colours wanted = cardshadow::colours(palette);

    if(cast == look && colours == wanted && shadows == cache)
        return;

    // The shadow lives outside the card, and the winner and a raised card rise, so
    // any of these changes the bounding rect as much as a resize does.
    prepareGeometryChange();
    cast = look;
    colours = wanted;
    shadows = cache;
    shadowMemo.invalidate();
    update();
}

void CardItem::setDimmed(bool isDimmed)
{
    if(dimmed == isDimmed)
        return;

    dimmed = isDimmed;
    update();
}

QSizeF CardItem::cardSize() const
{
    if(!renderer || cardHeight <= 0.0)
        return QSizeF();

    return CardRenderer::sizeForHeight(cardHeight);
}

QRectF CardItem::cardRect() const
{
    return cardshadow::cardRect(cardSize());
}

QRectF CardItem::boundingRect() const
{
    if(cardSize().isEmpty())
        return QRectF();

    const QRectF body = cardRect();

    if(!cast)
        return body;

    // The shadow's whole reach, and the rise, so the scene neither clips the
    // highlight nor leaves a trail behind a card that moves.
    return body.translated(0.0, -cardshadow::lift(*cast)).marginsAdded(cardshadow::reach(*cast));
}

void CardItem::paint(QPainter* painter, const QStyleOptionGraphicsItem*, QWidget*)
{
    const QSizeF size = cardSize();

    if(!renderer || size.isEmpty())
        return;

    // At the pixels it will cover, devicepixels::effectiveRatio(): the device's
    // ratio times the view's scale, so the pixmap is not resampled. Without the
    // item's own scale: a card in flight would miss the cache on every frame.
    const qreal dpr = devicepixels::effectiveRatio(*painter) / std::max(scale(), 1e-3);
    const bool frozen = devicepixels::frozen(*painter);

    const QRectF body = cardRect();

    // The winner rises toward its own top, which on every seat's card points at the
    // table's centre, and so does a raised card in your hand, along its tilt. The
    // shadow, glow and ring rise with them.
    if(cast)
        painter->translate(0.0, -cardshadow::lift(*cast));

    // One snapped corner for the art and its shadow. Each is a picture of its own, and
    // laid separately at a fraction of a pixel the two could round apart. The shadow
    // is a whole number of pixels from the card's corner, so both go down from it.
    const QPointF at = devicepixels::snapped(*painter, body.topLeft());

    // Under the card: one cached picture, turned with the card by the item's
    // rotation, so the shadow falls toward the card's own bottom.
    if(cast && shadows)
    {
        const cardshadow::Picture& picture = shadow(size, dpr, frozen);

        if(!picture.pixmap.isNull())
            painter->drawPixmap(at + (picture.offset - body.topLeft()), picture.pixmap);
    }

    const QSize pixels(qRound(size.width()), qRound(size.height()));

    const CardRenderer::State state = dimmed ? CardRenderer::State::Dimmed
                                             : CardRenderer::State::Normal;

    const bool same = !drawn.pixmap.isNull() && drawn.card == card && drawn.pixels == pixels
                   && drawn.dimmed == dimmed;

    if(!frozen || !same)
    {
        drawn = { card, pixels, dimmed,
                  card ? renderer->face(*card, pixels, dpr, state) : renderer->back(pixels, dpr) };
    }

    painter->drawPixmap(at, drawn.pixmap);
}

const cardshadow::Picture& CardItem::shadow(QSizeF size, qreal ratio, bool frozen) const
{
    return shadowMemo.picture(ratio, frozen,
                              [&] { return shadows->picture(size, *cast, colours, ratio); });
}
