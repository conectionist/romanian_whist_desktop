#ifndef HAND_ITEM_H
#define HAND_ITEM_H

#include "core/GameSnapshot.h"
#include "engine/Prompts.h"
#include "paint/CardShadow.h"
#include "paint/Theme.h"
#include "table/TableSpace.h"

#include <QGraphicsObject>
#include <QPainterPath>
#include <QRectF>
#include <QSizeF>

#include <cstddef>
#include <optional>
#include <vector>

class CardItem;
class CardRenderer;

// Where your cards go, from table.js renderHand(): 84 apart along the bottom of the
// rim, closing up so the fan is never wider than 720, dropping toward the ends on
// an arc and turned 1.9 degrees for every step from the middle.
namespace handitem
{

// Slot `slot` of a fan of `count` cards of `card` size, in table units: where the
// card's centre goes and how far it is turned. `slot` counts from the left and must be
// below `count`. Before the arc and the turn every card's top is tablespace::handTop.
tablespace::Placement cardPlacement(std::size_t count, std::size_t slot, QSizeF card);

// The most cards a round deals each player.
inline constexpr std::size_t mostCards = 8;

// What the faces of a fan of `count` cards at tablespace::handCardHeight cover,
// turned as they are laid. Their shadows reach a little further.
QRectF fanBounds(std::size_t count);

} // namespace handitem

// Your hand, fanned along the bottom of the table. Between turns it is drawn
// disabled from GameSnapshot::hand, which has no legality and is empty in a blind
// round; on your turn from PlayPrompt, which has the legal set and the positions.
class HandItem : public QGraphicsObject
{
    Q_OBJECT

public:
    // `renderer` and `shadows`, the cards' shadow cache shared with the played cards,
    // are TableScene's and gone before it deletes its items: a destructor here must
    // not use them. A null `shadows` gives the fan one of its own.
    explicit HandItem(const CardRenderer* renderer, cardshadow::Cache* shadows = nullptr,
                      QGraphicsItem* parent = nullptr);

    // Between turns: drawn disabled. Ignored while a prompt is live, because
    // TableScene sets the hand again from its last snapshot on every theme change,
    // and the colour scheme can flip in the middle of your turn.
    void setHand(const std::vector<HandEntry>& hand);

    // Your turn. In a blind round `entries` is empty and `blind` is set: the hand
    // is not sent, so handIndex.size() face-down backs are drawn, all playable.
    void setPrompt(const PlayPrompt& prompt);

    // Nothing to show: between games, and after the fan has been answered.
    void clear();

    // The cards' height, in table units: tablespace::handCardHeight on the table.
    // Their width follows from the art. The fan's steps, arc and turn are fixed
    // numbers, so a card of another size is spaced the same.
    void setCardHeight(qreal height);

    void setTheme(const Theme& newTheme);

    // Whether a click does anything. The fan is drawn either way: a disabled hand is
    // still the hand you look at while a bot thinks. False also ends the prompt's
    // claim on the fan, so the next snapshot is drawn again.
    void setPlayable(bool value);

    // How many cards are fanned, which is what a caller needs to know before it
    // can talk about fan - the digit keys, most of all.
    [[nodiscard]] std::size_t slotCount() const;

    // Whether a click on this slot would do anything: in range, playable, and
    // legal. Public because the keyboard asks the same question the mouse does
    // and the two must not answer it differently.
    [[nodiscard]] bool isPlayable(std::size_t slot) const;

    // Where `card` stands at rest, for the trick to fly it from: not risen, as a click ends the
    // prompt's claim (setPlayable(false)) and drops the card back. Backs, not knowing the card,
    // answer with the middle slot. None for a hand not shown, a card not in it or a sizeless fan.
    [[nodiscard]] std::optional<tablespace::Placement>
    restingPlacement(const romanian_whist::Card& card) const;

    // The part of card `slot` a click reaches, in the scene: its face less the cards drawn over
    // it. Empty for a slot with no card.
    [[nodiscard]] QPainterPath slotShape(std::size_t slot) const;

    // Plays a slot as though it had been clicked. The digit keys go through here
    // rather than emitting the signal themselves, so both paths run one rule.
    void activate(std::size_t slot);

    [[nodiscard]] QRectF boundingRect() const override;

    void paint(QPainter*, const QStyleOptionGraphicsItem*, QWidget*) override {}

signals:
    // The display slot, never a card or a position in the engine's hand. MainWindow
    // holds the prompt and maps the slot through PlayPrompt::handIndex: the one
    // mapping that decides whether the card played is the card clicked.
    void cardClicked(std::size_t slot);

protected:
    void mousePressEvent(QGraphicsSceneMouseEvent* event) override;
    void hoverMoveEvent(QGraphicsSceneHoverEvent* event) override;
    void hoverLeaveEvent(QGraphicsSceneHoverEvent* event) override;

private:
    // One entry per fanned card. `legal` is meaningless on a snapshot hand and
    // decisive on a prompt. The vector is `fan` and not `slots`: `slots` is a Qt
    // macro that expands to nothing, and the member would declare nothing.
    struct Slot
    {
        CardItem* item = nullptr;
        bool legal = true;
    };

    void rebuild();

    // Every card where cardPlacement() puts it, and the box they cover. Then
    // showLift(), which is all a hover changes: which card is raised.
    void layOut();
    void showLift();

    // page.html's .hcard.playable `cursor: pointer` and .hcard.illegal
    // `not-allowed`, over the card the cursor is on, on your turn; the plain arrow
    // otherwise. From slotAt(), so it is the card a click would reach.
    void showCursor();

    // The last card that contains the point, since later cards are drawn on top. A
    // raised card is hit where it rests and where it has risen to, or it would
    // flicker; so a click in the strip it uncovers plays it, on purpose.
    [[nodiscard]] std::optional<std::size_t> slotAt(QPointF position) const;

    // The slot to raise for a cursor at `position`: slotAt(), if that card can be
    // played. None for no cursor. The one rule for a hover and for a hand that
    // changes under a cursor that has not moved.
    [[nodiscard]] std::optional<std::size_t> liftAt(std::optional<QPointF> position) const;

    const CardRenderer* renderer;

    // The cards' shadows, used when the constructor was given no shared cache.
    cardshadow::Cache ownShadows;
    cardshadow::Cache* shadows;

    Theme theme = Theme::light();

    std::vector<Slot> fan;

    // What is currently being shown, so a rebuild knows what to build. Faces or
    // backs, never both: a blind round is all backs and every other round is all
    // faces.
    std::vector<HandEntry> entries;
    std::size_t backs = 0;

    qreal cardHeight = 0.0;
    bool playable = false;

    // Every card at rest and risen, in this item's coordinates: what the fan can be
    // hit on, and so what boundingRect() is. It does not depend on which card is
    // raised, so a hover moves no geometry.
    QRectF bounds;

    // Which of the two sources is on screen. They can arrive out of turn: a theme
    // change re-sources the snapshot while a prompt waits. The prompt takes the fan
    // and keeps it until the hand stops being playable.
    enum class Source
    {
        Snapshot,
        Prompt
    };

    Source source = Source::Snapshot;

    // The slot under the cursor, raised. Disengaged when the cursor is off the
    // fan, on a card that cannot be played, or the hand is not playable.
    std::optional<std::size_t> hovered;

    // Where the cursor last was over the fan, in this item's coordinates, and empty
    // once it has left. The hand changes under a cursor that has not moved, and the
    // scene sends no hover for that, so layOut() and setPlayable() raise the card under it.
    std::optional<QPointF> cursor;
};

#endif
