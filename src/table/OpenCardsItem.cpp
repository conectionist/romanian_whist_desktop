#include "OpenCardsItem.h"

#include "paint/CardRenderer.h"
#include "table/CardItem.h"
#include "table/RackItem.h"
#include "table/TableSpace.h"

#include <algorithm>

qreal opencards::pixelHeight(const tablelayout::Layout& layout)
{
    return std::clamp(layout.board * perBoardUnit, leastHeight, mostHeight);
}

QSizeF opencards::cardSize()
{
    return CardRenderer::sizeForHeight(cardHeight);
}

qreal opencards::pitchFor(std::size_t count, qreal room)
{
    const qreal width = cardSize().width();
    const qreal natural = width + gap;

    if(count < 2)
        return natural;

    // Never closer than a quarter of a card, where a card's rank is still to be read.
    const qreal fits = (room - width) / static_cast<qreal>(count - 1);

    return std::clamp(fits, width / 4.0, natural);
}

QRectF opencards::slot(std::size_t index, qreal pitch)
{
    return QRectF(QPointF(static_cast<qreal>(index) * pitch, 0.0), cardSize());
}

QRectF opencards::rowRect(std::size_t count, qreal pitch)
{
    if(count == 0)
        return QRectF();

    return slot(0, pitch).united(slot(count - 1, pitch));
}

OpenCardsItem::OpenCardsItem(const CardRenderer* renderer, cardshadow::Cache* shadowCache)
    : shadows(shadowCache)
{
    setFlag(QGraphicsItem::ItemHasNoContents);
    setAcceptedMouseButtons(Qt::NoButton);
    setZValue(tablespace::z::panels);
    hide();

    pitch = opencards::pitchFor(0, room);

    for(std::size_t i = 0; i < rackitem::mostCards; i++)
    {
        auto* card = new CardItem(renderer, this);
        card->setCardHeight(opencards::cardHeight);
        card->hide();
        items.push_back(card);
    }
}

void OpenCardsItem::setTheme(const Theme& newTheme)
{
    theme = newTheme;

    for(CardItem* card : items)
        card->setPlayed(false, theme.table, shadows);
}

void OpenCardsItem::setCards(const std::vector<HandEntry>& cards)
{
    shown.clear();

    for(const HandEntry& entry : cards)
    {
        if(shown.size() < items.size())
            shown.push_back(entry.card);
    }

    for(std::size_t i = 0; i < items.size(); i++)
    {
        const bool used = i < shown.size();

        if(used)
            items[i]->setFace(shown[i]);

        items[i]->setVisible(used);
    }

    layOut();
}

void OpenCardsItem::setRoom(qreal width)
{
    room = width;
    layOut();
}

void OpenCardsItem::layOut()
{
    pitch = opencards::pitchFor(shown.size(), room);

    // Later cards over earlier ones, as a hand lies, when the row has closed up.
    for(std::size_t i = 0; i < shown.size(); i++)
    {
        items[i]->setZValue(static_cast<qreal>(i));
        items[i]->setPos(opencards::slot(i, pitch).center());
    }
}

QRectF OpenCardsItem::slotRect(std::size_t index) const
{
    return opencards::slot(index, pitch);
}

std::optional<QRectF> OpenCardsItem::rectOf(romanian_whist::Card card) const
{
    const auto found = std::ranges::find(shown, card);

    if(found == shown.end())
        return std::nullopt;

    return slotRect(static_cast<std::size_t>(found - shown.begin()));
}

QRectF OpenCardsItem::boundingRect() const
{
    return opencards::rowRect(items.size(), opencards::pitchFor(items.size(), 1.0e9));
}
