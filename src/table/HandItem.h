#ifndef HAND_ITEM_H
#define HAND_ITEM_H

#include "core/GameSnapshot.h"
#include "engine/Prompts.h"
#include "paint/CardShadow.h"
#include "paint/Theme.h"
#include "table/TableSpace.h"

#include <QGraphicsObject>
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

// SLOT `slot` OF A FAN OF `count` cards of `card` size, in table units: where the
// card's centre goes and how far it is turned. `slot` counts from the left and must
// be below `count`. Before the arc and the turn every card's top is
// tablespace::handTop, so the middle card of an odd hand stands exactly there.
tablespace::Placement cardPlacement(std::size_t count, std::size_t slot, QSizeF card);

} // namespace handitem

// Your hand, fanned along the bottom of the table. Between turns it is drawn
// disabled from GameSnapshot::hand, which has no legality and is empty in a blind
// round; on your turn from PlayPrompt, which has the legal set and the positions.
class HandItem : public QGraphicsObject
{
    Q_OBJECT

public:
    // The renderer outlives every item, exactly as CardItem documents: TableScene
    // owns it by value and the items are its children. `shadows` is the cards'
    // shadow cache, owned with it and shared with the played cards; null gives the
    // fan one of its own.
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
    // Their width follows from the art. The fan's steps, arc and turn are section
    // 2.8's own numbers, so a card of another size is spaced the same - up to a
    // card as wide as the fan, which stacks them.
    void setCardHeight(qreal height);

    void setTheme(const Theme& theme);

    // Whether a click does anything. The fan is drawn either way: a disabled hand
    // is still the hand you are looking at while a bot thinks.
    //
    // FALSE ALSO ENDS THE PROMPT'S CLAIM on the fan - an answer submitted, or a
    // game that stopped - so the next snapshot is drawn again. There is no
    // separate "the turn is over" call because there is no state where the hand
    // is unplayable and the prompt still owns what is drawn.
    void setPlayable(bool playable);

    // How many cards are fanned, which is what a caller needs to know before it
    // can talk about fan - the digit keys, most of all.
    std::size_t slotCount() const;

    // Whether a click on this slot would do anything: in range, playable, and
    // legal. Public because the keyboard asks the same question the mouse does
    // and the two must not answer it differently.
    bool isPlayable(std::size_t slot) const;

    // WHERE `card` STANDS IN THE FAN, at rest, for the trick to fly it from: its
    // slot's placement. In a round where the fan is backs - Forehead, Hidden - the
    // card played is not known to the fan, and there is only the one: the middle
    // slot. None for a hand that is not shown, a card not in it, or a fan with no
    // size yet.
    //
    // THE RISE IS NOT INCLUDED: clicking a card ends the prompt's claim on the fan
    // (setPlayable(false)), and with it the raised card drops back to rest.
    std::optional<tablespace::Placement> restingPlacement(const romanian_whist::Card& card) const;

    // Plays a slot as though it had been clicked. The digit keys go through here
    // rather than emitting the signal themselves, so both paths run one rule.
    void activate(std::size_t slot);

    QRectF boundingRect() const override;

    void paint(QPainter*, const QStyleOptionGraphicsItem*, QWidget*) override {}

signals:
    // THE DISPLAY SLOT - never a card, and never a position in the engine's hand.
    // The translation through PlayPrompt::handIndex belongs to whoever holds the
    // prompt, which is MainWindow, and it is the single mapping that decides
    // whether the card played is the card clicked. Emitting a hand position from
    // here would put that mapping in two places.
    void cardClicked(std::size_t slot);

protected:
    void mousePressEvent(QGraphicsSceneMouseEvent* event) override;
    void hoverMoveEvent(QGraphicsSceneHoverEvent* event) override;
    void hoverLeaveEvent(QGraphicsSceneHoverEvent* event) override;

private:
    // One entry per fanned card. `legal` is meaningless on a snapshot hand and
    // decisive on a prompt, which is the distinction the class comment is about.
    //
    // THE VECTOR BELOW IS NAMED `fan` AND NOT `slots`, which is not a style
    // choice: `slots` is a Qt macro that expands to nothing, so the member
    // declares away to `std::vector<Slot> ;` and the compiler reports
    // "declaration does not declare anything" against a line that looks correct.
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
    std::optional<std::size_t> slotAt(QPointF position) const;

    // The slot to raise for a cursor at `position`: slotAt(), if that card can be
    // played. None for no cursor. The one rule for a hover and for a hand that
    // changes under a cursor that has not moved.
    std::optional<std::size_t> liftAt(std::optional<QPointF> position) const;

    const CardRenderer* renderer;

    // The cards' shadows, shared with the played cards unless the fan was given
    // none (see the constructor).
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

    // WHICH OF THE TWO SOURCES is currently on screen. The class comment above is
    // about there being two; this is the one bit that says which, and it is here
    // because the two arrive from different places and can arrive out of turn - a
    // theme change re-sources the snapshot at any moment, including while a prompt
    // is waiting to be answered. The prompt takes the fan and keeps it until the
    // hand stops being playable.
    enum class Source
    {
        Snapshot,
        Prompt
    };

    Source source = Source::Snapshot;

    // The slot under the cursor, raised. Disengaged when the cursor is off the
    // fan, on a card that cannot be played, or the hand is not playable.
    std::optional<std::size_t> hovered;

    // WHERE THE CURSOR LAST WAS over the fan, in this item's coordinates, and
    // disengaged once it has left. Kept because the hand changes under a cursor
    // that has not moved - your turn arrives, the fan is rebuilt - and the scene
    // sends no hover for that. layOut() and setPlayable() raise the card now
    // under it, as the mock-up's browser does.
    std::optional<QPointF> cursor;
};

#endif
