#include "TrickItem.h"

#include "paint/CardRenderer.h"
#include "table/CardItem.h"
#include "table/RackItem.h"
#include "table/SeatLayout.h"
#include "table/TableSpace.h"
#include "table/Turn.h"

#include <QVariantAnimation>
#include <QtMath>

#include <algorithm>
#include <cmath>

namespace
{
// table.js animateIn()'s starting looks: a bot's card leaves its owner's panel small
// and faint, and yours leaves the fan at the fan's size, a little larger than it
// rests at - the hand's cards are 225 tall and the felt's 205.2 or 181.2.
constexpr qreal botFlightScale = 0.55;
constexpr qreal botFlightOpacity = 0.3;

// table.js sweep(): each card ends at the winner's panel at a third of its size, gone.
constexpr qreal sweepScale = 0.35;

QPointF lerp(QPointF from, QPointF to, qreal t)
{
    return from + (to - from) * t;
}

qreal lerp(qreal from, qreal to, qreal t)
{
    return from + (to - from) * t;
}
}

qreal trickitem::distanceFromCentre(unsigned int seatCount, qreal angle)
{
    const QSizeF card(CardRenderer::sizeForHeight(tablespace::playedCardHeight(seatCount)));
    const QSizeF tray = tablespace::trumpTraySize(seatCount);

    const qreal along = std::abs(std::cos(angle));
    const qreal down = std::abs(std::sin(angle));

    // Half of each, the tray grown by the gap. The card's long side is its height.
    const qreal trayX = tray.width() / 2.0 + tablespace::trickGap;
    const qreal trayY = tray.height() / 2.0 + tablespace::trickGap;
    const qreal cardLong = card.height() / 2.0;
    const qreal cardShort = card.width() / 2.0;

    // Two rectangles are clear of each other once one of their four sides' directions
    // separates them. The card's short side never can, since the card moves along its
    // long one, so the answer is the nearest of the other three.
    qreal distance = cardLong + trayX * along + trayY * down;

    // A seat straight across or straight down leaves one of them nothing to divide by.
    constexpr qreal none = 1e-9;

    if(along > none)
        distance = std::min(distance, (cardLong * along + cardShort * down + trayX) / along);

    if(down > none)
        distance = std::min(distance, (cardLong * down + cardShort * along + trayY) / down);

    return distance;
}

tablespace::Placement trickitem::cardPlacement(unsigned int seatCount,
                                               const seatlayout::Place& place)
{
    // Yours straight down, unturned.
    if(!place.angle)
    {
        const qreal radius = distanceFromCentre(seatCount, qDegreesToRadians(90.0));
        return tablespace::Placement{ tablespace::centre + QPointF(0.0, radius), 0.0 };
    }

    return tablespace::Placement{ seatlayout::onCircle(*place.angle,
                                                       distanceFromCentre(seatCount, *place.angle)),
                                  rackitem::frameRotation(*place.angle) };
}

std::optional<tablespace::Placement> trickitem::cardPlacement(unsigned int seatCount, int humanSeat,
                                                              unsigned int seat)
{
    const std::optional<seatlayout::Place> place = seatlayout::place(seatCount, humanSeat, seat);

    if(!place)
        return std::nullopt;

    return cardPlacement(seatCount, *place);
}

tablespace::Placement trickitem::leadMarkPlacement(unsigned int seatCount,
                                                   const seatlayout::Place& place)
{
    // Yours beside your card, on its left, half way down it.
    if(!place.angle)
    {
        const tablespace::Placement card = cardPlacement(seatCount, place);
        const qreal halfWidth =
            CardRenderer::sizeForHeight(tablespace::playedCardHeight(seatCount)).width() / 2.0;

        return tablespace::Placement{
            card.centre - QPointF(halfWidth + tablespace::leadMarkBeside, 0.0), 0.0
        };
    }

    return tablespace::Placement{ seatlayout::onCircle(*place.angle, tablespace::goldLineRadius),
                                  rackitem::frameRotation(*place.angle) };
}

std::optional<tablespace::Placement> trickitem::leadMarkPlacement(unsigned int seatCount,
                                                                  int humanSeat, unsigned int seat)
{
    const std::optional<seatlayout::Place> place = seatlayout::place(seatCount, humanSeat, seat);

    if(!place)
        return std::nullopt;

    return leadMarkPlacement(seatCount, *place);
}

std::optional<unsigned int> trickitem::leadSeat(const GameSnapshot& snapshot)
{
    // In the play phase only, as table.js draws it: from the completed bids,
    // before the first card is asked for, until the round's last trick is won.
    if(snapshot.seats.empty() || snapshot.phase != romanian_whist::GamePhase::Playing)
        return std::nullopt;

    // The first card's owner - and still while a full trick waits to be cleared,
    // which is when the engine's own leader has already moved on to the winner.
    if(!snapshot.table.empty())
        return snapshot.table.front().seatIndex;

    // Nothing down yet: the engine's leader for the trick about to start.
    return snapshot.leadSeat;
}

TrickItem::TrickItem(const CardRenderer* renderer, cardshadow::Cache* shadows,
                     QGraphicsItem* parent)
    : QGraphicsObject(parent), renderer(renderer), shadows(shadows ? shadows : &ownShadows)
{
    setFlag(QGraphicsItem::ItemHasNoContents);
}

CardItem* TrickItem::cardAt(std::size_t index)
{
    while(cards.size() <= index)
    {
        const std::size_t own = cards.size();

        cards.push_back(new CardItem(renderer, this));

        // Its own clock, made once. Capturing the index and not a pointer into
        // `tweens`, which grows.
        Tween tween;
        tween.clock = new QVariantAnimation(this);
        tween.clock->setStartValue(0.0);
        tween.clock->setEndValue(1.0);

        connect(tween.clock, &QVariantAnimation::valueChanged, this,
                [this, own](const QVariant& value) { step(own, value.toReal()); });

        // Stopped, however it stopped: it ran out, or a frame cut it short, or a test
        // set its time to the end. finish() is safe to reach twice.
        connect(tween.clock, &QAbstractAnimation::stateChanged, this,
                [this, own](QAbstractAnimation::State now, QAbstractAnimation::State)
        {
            if(now == QAbstractAnimation::Stopped)
                finish(own);
        });

        tweens.push_back(tween);
    }

    return cards[index];
}

void TrickItem::setPace(motion::Pace pace)
{
    currentPace = pace;

    // Nothing flies at Off, and what was in the air lands where it was going.
    if(!motion::animates(pace))
        finishAll();
}

QVariantAnimation* TrickItem::flight(std::size_t index) const
{
    return index < tweens.size() && tweens[index].active ? tweens[index].clock : nullptr;
}

bool TrickItem::isFlying() const
{
    return std::ranges::any_of(tweens, [](const Tween& tween) { return tween.active; });
}

TrickItem::Arrivals TrickItem::arrivalsFor(const GameSnapshot& snapshot) const
{
    // With nothing to fly from or nothing to fly with: the first frame, a pace of
    // Off. Every card is placed at once.
    if(!seen || !motion::animates(currentPace))
        return {};

    // A new round's table is a new table, whatever it holds.
    if(snapshot.roundNumber != shownRound || snapshot.table.size() < shown.size())
        return {};

    for(std::size_t i = 0; i < shown.size(); i++)
    {
        if(snapshot.table[i].seatIndex != shown[i].seat
           || !(snapshot.table[i].card == shown[i].card))
            return {};
    }

    return { true, shown.size() };
}

void TrickItem::launch(std::size_t index, const seatlayout::Place& seat,
                       const tablespace::Placement& place, qreal cardHeight,
                       const romanian_whist::Card& card, const HandPlace& fromHand)
{
    // Whatever this card was doing ends first - a sweep carrying it off, most of all,
    // since the first card of a trick reuses the first card of the last - and on its
    // own terms, before this flight's are written over them.
    finish(index);

    Tween& tween = tweens[index];

    tween.to = place;
    tween.toScale = 1.0;
    tween.toOpacity = 1.0;
    tween.leaving = false;

    // Yours from the fan where it stood, when the fan can say; every other card from
    // its owner's panel, turned as it will lie, so it only has to travel.
    const std::optional<Departure> departure = seat.human() && fromHand ? fromHand(card)
                                                                        : std::nullopt;

    if(departure)
    {
        tween.from = departure->place;
        tween.fromScale = departure->cardHeight / cardHeight;
        tween.fromOpacity = 1.0;
        tween.fromHand = true;
    }
    else
    {
        tween.from = { seat.panel.center(), place.rotation };
        tween.fromScale = botFlightScale;
        tween.fromOpacity = botFlightOpacity;
        tween.fromHand = false;
    }

    tween.active = true;

    tween.clock->stop();
    tween.clock->setDuration(motion::flightDuration(currentPace));
    tween.clock->setEasingCurve(motion::flightCurve());

    // At the start before the first frame is painted, rather than at the end for one
    // frame and then jumping back: start() reports the start value, which does the
    // same, but a clock that never ticks (a test's) must not leave the card at rest.
    step(index, 0.0);

    updateStacking();

    tween.clock->start();
}

void TrickItem::step(std::size_t index, qreal progress)
{
    const Tween& tween = tweens[index];

    if(!tween.active)
        return;

    CardItem* item = cards[index];

    item->setPos(lerp(tween.from.centre, tween.to.centre, progress));
    turnTo(*item, lerp(tween.from.rotation, tween.to.rotation, progress));
    scaleTo(*item, lerp(tween.fromScale, tween.toScale, progress));
    item->setOpacity(lerp(tween.fromOpacity, tween.toOpacity, progress));
}

void TrickItem::finish(std::size_t index)
{
    if(index >= tweens.size())
        return;

    Tween& tween = tweens[index];

    // Before the stop below, which reports it stopped and comes back here.
    if(!tween.active)
        return;

    tween.active = false;
    tween.clock->stop();

    CardItem* item = cards[index];

    item->setPos(tween.to.centre);
    turnTo(*item, tween.to.rotation);
    scaleTo(*item, 1.0);
    item->setOpacity(1.0);

    // A swept card is gone when it gets there; the item waits for the next trick.
    if(tween.leaving)
    {
        tween.leaving = false;
        item->hide();
    }

    updateStacking();

    // Queued, so a card that lands as the next one is launched reports it later, to a trick that
    // is flying again.
    if(!isFlying())
        QMetaObject::invokeMethod(this, &TrickItem::settled, Qt::QueuedConnection);
}

void TrickItem::finishLeaving()
{
    for(std::size_t i = 0; i < tweens.size(); i++)
    {
        if(tweens[i].active && tweens[i].leaving)
            finish(i);
    }
}

std::optional<unsigned int> TrickItem::sweepWinner(const GameSnapshot& snapshot) const
{
    // The frame after a full trick, in its round, with the felt bare: onTrickWon()'s
    // frame, held for the dwell, then the next trick's first. A round's last trick is
    // followed by the next round, which this leaves alone.
    if(!seen || !motion::animates(currentPace) || snapshot.roundNumber != shownRound)
        return std::nullopt;

    if(!snapshot.table.empty() || shown.empty() || shown.size() != snapshot.seats.size())
        return std::nullopt;

    // The engine's winner, as the full trick's frame ranked it, never recomputed.
    for(const Shown& card : shown)
    {
        if(card.winning)
            return card.seat;
    }

    return std::nullopt;
}

void TrickItem::sweep(const seatlayout::Place& winner)
{
    for(std::size_t i = 0; i < shown.size() && i < cards.size(); i++)
    {
        // A card still landing lands first, so the sweep starts from the felt.
        finish(i);

        CardItem* item = cards[i];

        if(!item->isVisible())
            continue;

        Tween& tween = tweens[i];

        tween.from = { item->pos(), item->rotation() };
        tween.to = { winner.panel.center(), item->rotation() };
        tween.fromScale = 1.0;
        tween.fromOpacity = 1.0;
        tween.toScale = sweepScale;
        tween.toOpacity = 0.0;
        tween.fromHand = false;
        tween.leaving = true;
        tween.active = true;

        tween.clock->setDuration(motion::sweepDuration(currentPace));
        tween.clock->setEasingCurve(motion::sweepCurve());

        step(i, 0.0);
        tween.clock->start();
    }

    updateStacking();
}

void TrickItem::finishAll()
{
    for(std::size_t i = 0; i < tweens.size(); i++)
        finish(i);
}

void TrickItem::clear()
{
    finishAll();

    for(CardItem* item : cards)
        item->hide();

    shown.clear();
    shownRound = 0;
    seen = false;

    updateStacking();
}

void TrickItem::updateStacking()
{
    bool leavingYourHand = false;

    for(const Tween& tween : tweens)
        leavingYourHand = leavingYourHand || (tween.active && tween.fromHand);

    setZValue(leavingYourHand ? tablespace::z::flyingCard : tablespace::z::playedCards);
}

void TrickItem::setTrick(const GameSnapshot& snapshot, const seatlayout::Places& places,
                         const Theme& theme, const HandPlace& fromHand)
{
    const unsigned int seatCount = static_cast<unsigned int>(snapshot.seats.size());
    const qreal cardHeight = tablespace::playedCardHeight(seatCount);

    // A winner once there is something to beat. The engine ranks a lone first card
    // as winning, which it is; table.js highlights from the second card on, since
    // until then the highlight says nothing the card does not.
    const bool contested = snapshot.table.size() >= 2;

    // Which cards are new, and whether the flights already in the air still belong:
    // when this frame does not follow the last, whatever was moving lands where it
    // was going before anything is placed.
    const Arrivals arrivals = arrivalsFor(snapshot);
    const std::optional<unsigned int> winner = sweepWinner(snapshot);

    // A card on the felt ends any sweep: the next trick has begun.
    if(!snapshot.table.empty())
        finishLeaving();

    if(!arrivals.agrees)
        finishAll();

    if(winner && *winner < places.size())
    {
        const std::optional<seatlayout::Place>& winnerPlace = places[*winner];

        if(winnerPlace)
            sweep(*winnerPlace);
    }

    for(std::size_t i = 0; i < snapshot.table.size(); i++)
    {
        const PlayedCardView& played = snapshot.table[i];

        // Read off the entry, never counted from the leader, who is the winner by a
        // trick's last frame. A seat this table cannot place is a snapshot this scene
        // cannot draw, and leaving it off is better than inventing a place.
        const std::optional<seatlayout::Place>* seat = played.seatIndex < places.size()
                                                         ? &places[played.seatIndex]
                                                         : nullptr;

        if(!seat || !*seat)
        {
            // Hidden, not skipped: the item at this index may be on the table from
            // a previous frame, and the hide pass below starts past the end of this
            // table.
            cardAt(i);
            finish(i);
            cards[i]->hide();
            continue;
        }

        CardItem* item = cardAt(i);

        item->setCardHeight(cardHeight);
        item->setFace(played.card);
        const tablespace::Placement place = trickitem::cardPlacement(seatCount, **seat);

        if(arrivals.agrees && i >= arrivals.first)
        {
            launch(i, **seat, place, cardHeight, played.card, fromHand);
        }
        else if(tweens[i].active)
        {
            // Still in the air: the same card, so only where it is going can change.
            tweens[i].to = place;
        }
        else
        {
            item->setPos(place.centre);
            turnTo(*item, place.rotation);
            scaleTo(*item, 1.0);
            item->setOpacity(1.0);
        }

        // isWinning is the engine's ranking, never recomputed here.
        item->setPlayed(contested && played.isWinning, theme.table, shadows);

        item->setZValue(static_cast<qreal>(i));
        item->show();
    }

    // Hidden, not deleted: the items are reused. But a card being swept off is the
    // sweep's to hide: the frames that follow the clearing one show the same bare
    // felt, and must not cut it short.
    for(std::size_t i = snapshot.table.size(); i < cards.size(); i++)
    {
        if(tweens[i].active && tweens[i].leaving)
            continue;

        finish(i);
        cards[i]->hide();
    }

    shown.clear();

    for(const PlayedCardView& played : snapshot.table)
        shown.push_back({ played.seatIndex, played.card, played.isWinning });

    shownRound = snapshot.roundNumber;
    seen = true;
}

std::optional<QRectF> TrickItem::cardRect(unsigned int seat) const
{
    for(std::size_t i = 0; i < shown.size() && i < cards.size(); i++)
    {
        if(shown[i].seat == seat && cards[i]->isVisible())
            return cards[i]->mapRectToScene(cards[i]->cardRect());
    }

    return std::nullopt;
}

std::optional<QRectF> TrickItem::cardsRect() const
{
    std::optional<QRectF> covered;

    for(std::size_t i = 0; i < shown.size() && i < cards.size(); i++)
    {
        if(!cards[i]->isVisible())
            continue;

        const QRectF rect = cards[i]->mapRectToScene(cards[i]->cardRect());
        covered = covered ? covered->united(rect) : rect;
    }

    return covered;
}

QRectF TrickItem::boundingRect() const
{
    // The cards are children and carry their own rects; this paints nothing.
    return QRectF();
}

void TrickItem::paint(QPainter*, const QStyleOptionGraphicsItem*, QWidget*)
{
}
