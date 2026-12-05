#include "TableScene.h"

#include "table/BidBubbleItem.h"
#include "table/BidStripItem.h"
#include "table/CardItem.h"
#include "table/HandItem.h"
#include "table/LeadMarkItem.h"
#include "table/RackItem.h"
#include "table/RoundPanelItem.h"
#include "table/ScoreboardItem.h"
#include "table/SeatItem.h"
#include "table/SeatLayout.h"
#include "table/TableButtonItem.h"
#include "table/TableSpace.h"
#include "table/TableTopItem.h"
#include "table/TrickItem.h"
#include "table/TrickPanelItem.h"
#include "table/TrumpTrayItem.h"
#include "table/Turn.h"

#include <QGraphicsSceneHoverEvent>
#include <QGraphicsSceneMouseEvent>

#include <algorithm>
#include <utility>

TableScene::TableScene(QObject* parent) : QGraphicsScene(parent)
{
    // Fixed: TableView fits this box to the window, and nothing in the scene is
    // told the window's size.
    setSceneRect(tablespace::fitBox);

    // Every item's place in the stack comes from tablespace::z, so no two files
    // can disagree about what is drawn over what.
    top = new TableTopItem;
    top->setTheme(theme);
    addItem(top);

    tray = new TrumpTrayItem(&cards, &shadowPictures);
    tray->setTheme(theme);
    tray->hide();
    addItem(tray);

    trick = new TrickItem(&cards, &shadowPictures);
    trick->setZValue(tablespace::z::playedCards);
    addItem(trick);

    leadMark = new LeadMarkItem;
    addItem(leadMark);

    hand = new HandItem(&cards, &shadowPictures);
    hand->setZValue(tablespace::z::hand);
    addItem(hand);

    // The round panel, drawn larger than the table as the mock-up's scoreboard is,
    // and hidden until placeHud() has a corner and a game for it.
    roundPanel = new RoundPanelItem(&hudPanels);
    roundPanel->setZValue(tablespace::z::hud);
    roundPanel->setScale(tablespace::hudScale);
    roundPanel->hide();
    addItem(roundPanel);

    // The scoreboard and the trick panel, the same.
    scoreboard = new ScoreboardItem(&hudPanels);
    scoreboard->setZValue(tablespace::z::hud);
    scoreboard->setScale(tablespace::hudScale);
    scoreboard->hide();
    addItem(scoreboard);

    trickPanel = new TrickPanelItem(&hudPanels);
    trickPanel->setZValue(tablespace::z::hud);
    trickPanel->setScale(tablespace::hudScale);
    trickPanel->hide();
    addItem(trickPanel);

    // The corner buttons. OverlayStack opens their sheets on a click.
    history = new TableButtonItem(icons::Icon::RoundHistory, tr("Round history"), &panels);
    lastTrick = new TableButtonItem(icons::Icon::LastTrick, tr("Last trick"), &panels);

    for(TableButtonItem* button : { history, lastTrick })
    {
        button->setZValue(tablespace::z::hud);
        button->setTheme(theme);
        button->hide();
        addItem(button);
    }

    // The bid strip, at the seats' scale and so on their chrome cache. It places
    // itself, and shows only while it holds a prompt.
    bidStrip = new BidStripItem(&panels);
    addItem(bidStrip);
}

void TableScene::setSnapshot(std::shared_ptr<const GameSnapshot> next)
{
    if(!next)
        return;

    const std::shared_ptr<const GameSnapshot> last = snapshot;

    snapshot = std::move(next);
    const seatlayout::Places places = relayout();

    // After relayout(), which grows the seats - and the bubbles with them - for a
    // table larger than the last, and on the places it found for them.
    announceBids(last.get(), *snapshot, places);
}

void TableScene::newGame()
{
    trick->clear();

    for(BidBubbleItem* bubble : bubbles)
        bubble->dismiss();
}

void TableScene::announceBids(const GameSnapshot* last, const GameSnapshot& next,
                              const seatlayout::Places& places)
{
    const std::size_t seatCount = next.seats.size();

    // No frame to compare with, or another table: what the last one said is over.
    // Another game is newGame()'s to clear: the round number cannot say so, since a
    // game abandoned in round 1 is followed by another game's round 1.
    if(!last || last->seats.size() != seatCount)
    {
        for(BidBubbleItem* bubble : bubbles)
            bubble->dismiss();

        return;
    }

    // Bids belong to a round; the next round's first frame has none in yet.
    if(next.roundNumber != last->roundNumber)
        return;

    for(std::size_t i = 0; i < seatCount && i < bubbles.size() && i < places.size(); i++)
    {
        const std::optional<seatlayout::Place>& place = places[i];

        if(last->seats[i].hasBet || !next.seats[i].hasBet || !place)
            continue;

        const bool yours = std::cmp_equal(i, next.humanSeat);

        bubbles[i]->say(bidbubble::textFor(yours, next.seats[i].bet), place->panel, animationPace,
                        theme.table);
    }
}

void TableScene::setMotion(motion::Pace pace)
{
    animationPace = pace;
    trick->setPace(pace);
}

void TableScene::setTheme(const Theme& newTheme)
{
    theme = newTheme;

    top->setTheme(theme);
    tray->setTheme(theme);
    hand->setTheme(theme);
    history->setTheme(theme);
    lastTrick->setTheme(theme);

    // Handed over by relayout() below whenever there is a snapshot - only a theme
    // set before the first one has to reach the strip from here.
    if(!snapshot)
        bidStrip->setSnapshot(snapshot, theme);

    // The room is drawn by TableView::drawBackground() rather than held in an
    // item, so this has to say so - nothing else would repaint it. Invalidating
    // the scene's background layer is what tells every view to redraw its own.
    invalidate(sceneRect(), QGraphicsScene::BackgroundLayer);
    relayout();
}

void TableScene::ensureSeats(std::size_t count)
{
    while(seats.size() < count)
    {
        SeatItem* seat = new SeatItem(&panels);
        addItem(seat);
        seats.push_back(seat);

        RackItem* rack = new RackItem(&cards, &rackPictures);
        rack->setZValue(tablespace::z::racks);
        addItem(rack);
        racks.push_back(rack);

        BidBubbleItem* bubble = new BidBubbleItem;
        addItem(bubble);
        bubbles.push_back(bubble);
    }

    // Hidden rather than deleted: a second game may seat more players again.
    for(std::size_t i = count; i < seats.size(); i++)
    {
        seats[i]->hide();
        racks[i]->hide();
        bubbles[i]->dismiss();
    }
}

void TableScene::pinHud(const QRectF& visible, qreal scale)
{
    if(visible.isEmpty() || scale <= 0.0)
        return;

    pin = Pin{ visible, scale };
    placeHud();
}

void TableScene::placeHud()
{
    const bool shown = pin && snapshot;

    roundPanel->setVisible(shown);
    scoreboard->setVisible(shown);
    trickPanel->setVisible(shown);

    for(TableButtonItem* button : { history, lastTrick })
        button->setVisible(shown);

    if(!shown)
        return;

    // The inset is in the window's pixels, so in table units it is larger the
    // smaller the table is drawn.
    const qreal inset = tablespace::hudInset / pin->scale;

    // The buttons top-left, side by side.
    const QPointF corner(pin->visible.left() + inset, pin->visible.top() + inset);

    history->setPos(corner);
    lastTrick->setPos(corner.x() + history->size().width() + tablespace::buttonGap, corner.y());

    // The round panel top-right, placed by its right edge at its drawn width, which
    // can follow the translation. This runs again on every snapshot, so the panel
    // stays pinned as it grows or shrinks.
    roundPanel->setPos(pin->visible.right() - inset
                           - roundPanel->size().width() * roundPanel->scale(),
                       pin->visible.top() + inset);

    // Either side of your hand at its widest, so they keep their place from round
    // to round. Placed by their bottom edges: the scoreboard's height follows the
    // seat count, the trick panel's the phase. Both clear every seat (HudTests).
    static const QRectF fan = handitem::fanBounds(handitem::mostCards);
    const qreal bottom = tablespace::bottomPanel.bottom();

    trickPanel->setPos(fan.left() - tablespace::besideHand
                           - trickPanel->size().width() * trickPanel->scale(),
                       bottom - trickPanel->size().height() * trickPanel->scale());

    scoreboard->setPos(fan.right() + tablespace::besideHand,
                       bottom - scoreboard->size().height() * scoreboard->scale());
}

bool TableScene::event(QEvent* event)
{
    // A view sends the scene its mouse moves, with or without a button down, and
    // a leave when the cursor goes off it; a test may send hover moves straight to
    // the scene. All three say where the cursor is.
    bool moved = true;

    switch(event->type())
    {
    case QEvent::GraphicsSceneMouseMove:
        cursor = static_cast<QGraphicsSceneMouseEvent*>(event)->scenePos();
        break;

    case QEvent::GraphicsSceneHoverEnter:
    case QEvent::GraphicsSceneHoverMove:
        cursor = static_cast<QGraphicsSceneHoverEvent*>(event)->scenePos();
        break;

    case QEvent::GraphicsSceneHoverLeave:
    case QEvent::GraphicsSceneLeave:      cursor.reset(); break;

    default: moved = false; break;
    }

    // And the strip hears it: a bid it lit under a resting cursor is one the scene
    // would never tell it the cursor had left (BidStripItem::followCursor()).
    if(moved)
        bidStrip->followCursor(cursor);

    return QGraphicsScene::event(event);
}

seatlayout::Places TableScene::relayout()
{
    if(!snapshot)
        return {};

    const std::size_t seatCount = snapshot->seats.size();

    ensureSeats(seatCount);

    // Every seat's place, once: its panel, and its rack's angle, which the rack, its
    // played card and the rhombus all line up with.
    const seatlayout::Places places = seatlayout::places(static_cast<unsigned int>(seatCount),
                                                         snapshot->humanSeat);

    // Whether anyone has still to bid, which is all the pills need to know about
    // the phase: until then a bid is shown, not judged.
    const bool biddingOpen = snapshot->betsPlaced < seatCount;

    for(std::size_t i = 0; i < seatCount; i++)
    {
        SeatItem* item = seats[i];
        const std::optional<seatlayout::Place>& place = places[i];

        RackItem* rack = racks[i];

        // A player count with no row of panels: the seat is not drawn rather than
        // drawn somewhere invented.
        if(!place)
        {
            item->hide();
            rack->hide();
            continue;
        }

        item->setPanelSize(place->panel.size());
        item->setPos(place->panel.center());

        // Yours under the others, and over your hand (tablespace::z). Set here
        // rather than when the panel is made, because which panel is yours is a
        // fact about this game: the items are reused from the last one.
        item->setZValue(std::cmp_equal(i, snapshot->humanSeat) ? tablespace::z::humanPanel
                                                               : tablespace::z::panels);

        // activeSeat is -1 between turns, which is a real state and not a
        // missing one: no ring anywhere is what the table should show while
        // nobody is being asked to move.
        const bool active = snapshot->activeSeat >= 0 && std::cmp_equal(snapshot->activeSeat, i);

        item->setSeat(snapshot->seats[i], active, biddingOpen, theme);
        item->show();

        // Every rack but yours: your hand is the fan at the bottom. A spectated
        // game has nobody there, so seat 0's rack stands on the rim at the bottom,
        // in line with its panel.
        if(!place->angle)
        {
            rack->hide();
            continue;
        }

        rack->setPos(seatlayout::rackOrigin(*place->angle));
        turnTo(*rack, rackitem::frameRotation(*place->angle));
        rack->setRack(snapshot->seats[i], theme);
        rack->show();
    }

    // The trump, sized as this table's played cards are, or the tray's words in a
    // round of 8, which has none.
    tray->setRound(seatCount, snapshot->hasTrump ? std::optional(snapshot->trump) : std::nullopt);
    tray->show();

    // The trick and who leads it. A card of yours that is new on the felt flies
    // from where it stood in the fan, so the trick is placed before the fan is
    // drawn again below: until hand->setHand() the fan still holds it.
    trick->setTrick(*snapshot, places, theme, [this](const romanian_whist::Card& card)
    { return hand->restingPlacement(card); });

    const std::optional<unsigned int> lead = trickitem::leadSeat(*snapshot);
    std::optional<tablespace::Placement> mark;

    if(lead && *lead < places.size())
    {
        const std::optional<seatlayout::Place>& leadPlace = places[*lead];

        if(leadPlace)
            mark = trickitem::leadMarkPlacement(static_cast<unsigned int>(snapshot->seats.size()),
                                                *leadPlace);
    }

    leadMark->setMark(mark, theme.table);

    // The fan follows the snapshot here, drawn and never playable.
    // HandItem::setHand() refuses the call while a prompt is live, since this also
    // runs on a theme change. The fan lays itself out in table space.
    hand->setCardHeight(tablespace::handCardHeight);
    hand->setHand(snapshot->hand);

    // Nobody seated, no hand: a spectated table does not draw the bottom hand area.
    hand->setVisible(seatlayout::humanSeated(static_cast<unsigned int>(seatCount),
                                             snapshot->humanSeat));

    // The corner panels, shown from the first snapshot on.
    roundPanel->setSnapshot(*snapshot, theme);
    scoreboard->setSnapshot(*snapshot, theme);
    trickPanel->setSnapshot(snapshot, theme);
    placeHud();

    // And the strip, which reads how the others have bid from the frame.
    bidStrip->setSnapshot(snapshot, theme);

    return places;
}
