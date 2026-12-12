#ifndef TRICK_ITEM_H
#define TRICK_ITEM_H

#include "core/GameSnapshot.h"
#include "paint/CardShadow.h"
#include "paint/Theme.h"
#include "table/Motion.h"
#include "table/SeatLayout.h"
#include "table/TableSpace.h"

#include <romanian_whist/Card.h>

#include <QGraphicsObject>
#include <QPointF>

#include <functional>
#include <optional>
#include <vector>

class CardItem;
class CardRenderer;
class QVariantAnimation;

// Where the trick goes, as free functions checked with no scene: each opponent's
// card lies in front of their rack, turned to line up with it, and yours straight
// below the centre.
namespace trickitem
{

// Where `seat`'s played card lies: on the line from the centre at its rack's angle,
// turned as the rack is, as near as it can lie and keep tablespace::trickGap from
// the trump's tray. Yours is straight below the centre, not turned.
tablespace::Placement cardPlacement(unsigned int seatCount, const seatlayout::Place& place);

// How far from the centre a played card's centre lies, at `angle` in radians: the
// least distance at which the card, its long side along that line, keeps
// tablespace::trickGap from the tray of a table of `seatCount`.
qreal distanceFromCentre(unsigned int seatCount, qreal angle);

// The same for a seat by number: none for a seat with no panel, which is a player
// count outside 2 to 6 or a seat that is not at the table.
std::optional<tablespace::Placement> cardPlacement(unsigned int seatCount, int humanSeat,
                                                   unsigned int seat);

// Where the lead rhombus goes for `seat`: an opponent's on the felt's gold circle
// at its rack's angle, turned so its long axis points at the rack; yours beside your
// card, on its left. None where cardPlacement() has none.
tablespace::Placement leadMarkPlacement(unsigned int seatCount, const seatlayout::Place& place);

std::optional<tablespace::Placement> leadMarkPlacement(unsigned int seatCount, int humanSeat,
                                                       unsigned int seat);

// Which seat the rhombus marks, if any: while the engine's phase is Playing, whoever
// played the trick's first card or, before it is down, snapshot.leadSeat. The phase,
// because after the last bid and after the last trick nobody is leading.
std::optional<unsigned int> leadSeat(const GameSnapshot& snapshot);

} // namespace trickitem

// The trick, in the middle of the table. Seats are read off
// PlayedCardView::seatIndex, never counted from the leader, which is the winner by
// a trick's last frame. Flights and sweeps come from comparing two frames.
class TrickItem : public QGraphicsObject
{
    Q_OBJECT

public:
    // `renderer` and `shadows`, the played cards' shadow cache, are TableScene's and
    // gone before it deletes its items: a destructor here must not use them. A null
    // `shadows` gives the item one of its own.
    explicit TrickItem(const CardRenderer* renderer, cardshadow::Cache* shadows = nullptr,
                       QGraphicsItem* parent = nullptr);

    // Where a card of yours stood in the fan, in table space, and its height in the fan,
    // which is scaled to the window. Empty for a table with no fan or a card it does not
    // hold: the card then flies from your panel, as a bot's does.
    struct Departure
    {
        tablespace::Placement place;
        qreal cardHeight = tablespace::handCardHeight;
    };

    using HandPlace = std::function<std::optional<Departure>(const romanian_whist::Card&)>;

    // Every card on the table, each where trickitem::cardPlacement() puts it. `places`
    // is seatlayout::places() for the snapshot's table. A card new since the last
    // frame flies to its place when the pace animates; `fromHand` is asked for it only.
    void setTrick(const GameSnapshot& snapshot, const seatlayout::Places& places,
                  const Theme& theme, const HandPlace& fromHand = {});

    // A new game: the felt goes bare, every flight and sweep ends, and the next
    // frame is a first frame. Without it, a new game's first frame could read as
    // the frame that cleared the last game's final trick, and sweep it.
    void clear();

    // How much the trick moves. Off by default, so an item on its own places every
    // card at once; TableScene hands over Settings' choice. Going to Off ends every
    // flight where it was going.
    void setPace(motion::Pace pace);
    [[nodiscard]] motion::Pace pace() const { return currentPace; }

    // The animation behind card `index`'s flight, null for a card at rest: for tests,
    // which drive it with pause() and setCurrentTime() rather than sleep. Never null
    // while a flight is under way.
    [[nodiscard]] QVariantAnimation* flight(std::size_t index) const;
    [[nodiscard]] bool isFlying() const;

    // Where `seat`'s card lies, in the scene, without its shadow; none for a seat that has
    // played none. And every card on the felt together.
    [[nodiscard]] std::optional<QRectF> cardRect(unsigned int seat) const;
    [[nodiscard]] std::optional<QRectF> cardsRect() const;

signals:
    // A flight or a sweep ended and no card was left in the air then. Delivered later than the
    // end, by which time the next frame's cards may be flying: ask isFlying() again.
    void settled();

public:

    [[nodiscard]] QRectF boundingRect() const override;

    void paint(QPainter* painter, const QStyleOptionGraphicsItem* option, QWidget* widget) override;

private:
    // One card's flight: what it starts from, what it ends at, and the clock between.
    // `to` is rewritten by every frame the card is still flying in, so a flight is
    // always on its way to where the card now belongs.
    struct Tween
    {
        tablespace::Placement from;
        tablespace::Placement to;
        qreal fromScale = 1.0;
        qreal fromOpacity = 1.0;
        qreal toScale = 1.0;
        qreal toOpacity = 1.0;

        // Whether the card is in the air, whether it left your hand (which is what
        // takes the trick over the fan: tablespace::z::flyingCard), and whether it is
        // leaving the felt in a sweep, to be hidden when it gets there.
        bool active = false;
        bool fromHand = false;
        bool leaving = false;

        QVariantAnimation* clock = nullptr;
    };

    // Grown on demand and reused for the life of the scene: six items at most. A
    // CardItem that outlives its frame is what a flight needs, and each keeps its
    // animation.
    CardItem* cardAt(std::size_t index);

    // What the last frame showed, to tell which cards a new one adds.
    struct Shown
    {
        unsigned int seat = 0;
        romanian_whist::Card card{};
        bool winning = false;
    };

    // Whether the flights under way agree with this frame, and where its new cards
    // begin. A frame agrees when the same round's last table is a prefix of this one.
    struct Arrivals
    {
        bool agrees = false;
        std::size_t first = 0;
    };

    [[nodiscard]] Arrivals arrivalsFor(const GameSnapshot& snapshot) const;

    // Starts card `index` on its flight to `place`, from where a card of its owner's
    // comes: `fromHand` for yours, the owner's panel for the rest.
    void launch(std::size_t index, const seatlayout::Place& seat,
                const tablespace::Placement& place, qreal cardHeight,
                const romanian_whist::Card& card, const HandPlace& fromHand);

    // Whether this frame clears a finished trick the last frame showed, in the same
    // round, so it sweeps to its winner; and if so, the winner's seat.
    [[nodiscard]] std::optional<unsigned int> sweepWinner(const GameSnapshot& snapshot) const;

    // Sends every card the last frame showed toward `winner`'s panel.
    void sweep(const seatlayout::Place& winner);

    // Ends every sweep under way: the cards it was carrying off are hidden.
    void finishLeaving();

    // One tick of card `index`'s flight, `progress` from 0 to 1 after the curve.
    void step(std::size_t index, qreal progress);

    // Ends card `index`'s flight where it was going. Safe for a card at rest.
    void finish(std::size_t index);
    void finishAll();

    // The trick's rung: over your hand while a card of yours is leaving it.
    void updateStacking();

    const CardRenderer* renderer;

    cardshadow::Cache ownShadows;
    cardshadow::Cache* shadows;

    std::vector<CardItem*> cards;

    // Parallel to `cards`.
    std::vector<Tween> tweens;

    motion::Pace currentPace = motion::Pace::Off;

    // The last frame shown, and the round it was in. `seen` is false until the first,
    // which has nothing to fly from.
    bool seen = false;
    unsigned int shownRound = 0;
    std::vector<Shown> shown;
};

#endif
