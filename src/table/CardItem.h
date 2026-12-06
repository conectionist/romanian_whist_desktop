#ifndef CARD_ITEM_H
#define CARD_ITEM_H

#include "paint/CardShadow.h"
#include "paint/PictureMemo.h"
#include "paint/Theme.h"

#include <romanian_whist/Card.h>

#include <QGraphicsObject>
#include <QPixmap>
#include <QSize>

#include <optional>

class CardRenderer;

// One card on the table, face up or face down. It owns no art: paint() blits what
// CardRenderer hands back for the size and ratio it is drawn at.
class CardItem : public QGraphicsObject
{
    Q_OBJECT

public:
    // `renderer` is TableScene's, destroyed before the scene deletes its items, so a
    // destructor here must not use it.
    explicit CardItem(const CardRenderer* renderer, QGraphicsItem* parent = nullptr);

    // Face up. The card is the whole of what it draws.
    void setFace(romanian_whist::Card face);

    // Face down: an opponent's hand, a Forehead round, a Hidden one.
    void setBack();

    // In scene units, and the only size this takes: the width follows from the art's
    // aspect through CardRenderer::sizeForHeight(), so a card cannot be given a
    // shape the art does not have.
    void setCardHeight(qreal height);

    // A card on the felt: it casts a shadow, and the trick's winning card rises,
    // ringed in gold-bright and glowing. `winning` is the engine's own ranking
    // (PlayedCardView::isWinning). `cache` is the shadow cache every card shares.
    void setPlayed(bool winning, const Theme::TablePalette& palette, cardshadow::Cache* cache);

    // A card in your hand: it casts the hand's shadow, and raised under the cursor
    // it rises toward its own top, ringed in gold-bright and glowing. The rise is
    // drawn, not a move: the item stays put, and HandItem does the hit test.
    void setHeld(bool raised, const Theme::TablePalette& palette, cardshadow::Cache* cache);

    // What setPlayed() or setHeld() last said: read-only and for tests. None for a
    // card set neither, which casts nothing.
    [[nodiscard]] std::optional<cardshadow::Look> look() const { return cast; }
    [[nodiscard]] bool isPlayed() const
    {
        return cast == cardshadow::Look::Played || cast == cardshadow::Look::Winning;
    }
    [[nodiscard]] bool isWinning() const { return cast == cardshadow::Look::Winning; }
    [[nodiscard]] bool isRaised() const { return cast == cardshadow::Look::Raised; }

    // Darkened and dulled (CardRenderer::State::Dimmed), baked into the cached
    // pixmap by CardRenderer rather than applied here, so this stays a blit.
    void setDimmed(bool dimmed);

    // The card itself, in table units, from the art's aspect: empty without a
    // renderer or a height. Not boundingRect(), which a played card's shadow and
    // rise reach past.
    [[nodiscard]] QSizeF cardSize() const;

    // That size where paint() draws it, centred on the origin and before any rise
    // (cardshadow::cardRect()). Not boundingRect() either. What "on the card" means
    // to HandItem's hit test and to the tests.
    [[nodiscard]] QRectF cardRect() const;

    // Origin at the centre, not the top left. A card is placed in front of its
    // owner's rack and turned to line up with it, and both of those are one line
    // when the origin is the middle of the card.
    [[nodiscard]] QRectF boundingRect() const override;

    void paint(QPainter* painter, const QStyleOptionGraphicsItem* option, QWidget* widget) override;

private:

    const CardRenderer* renderer;

    // Disengaged is face down. A card and a bool would let the two disagree.
    std::optional<romanian_whist::Card> card;

    qreal cardHeight = 0.0;
    bool dimmed = false;

    // The shadow's picture, asked of the cache only when it is stale or the ratio
    // has moved, through the same PictureMemo the racks and panels keep theirs in,
    // rather than on every paint.
    [[nodiscard]] const cardshadow::Picture& shadow(QSizeF size, qreal ratio, bool frozen) const;

    // What it casts: on the felt or in your hand, and how. The colours are the
    // shadows', the glows' and the ring's - a few of the table's, not all of
    // them - and the cache is where their picture comes from.
    void setCast(cardshadow::Look look, const Theme::TablePalette& palette,
                 cardshadow::Cache* cache);

    std::optional<cardshadow::Look> cast;
    cardshadow::Colours colours;
    cardshadow::Cache* shadows = nullptr;

    mutable PictureMemo shadowMemo;

    // The art last drawn and what it showed. While a resize settles the same art is drawn
    // again and Qt scales it, rather than the renderer making it at every step.
    struct Drawn
    {
        std::optional<romanian_whist::Card> card;
        QSize pixels;
        bool dimmed = false;
        QPixmap pixmap;
    };

    mutable Drawn drawn;
};

#endif
