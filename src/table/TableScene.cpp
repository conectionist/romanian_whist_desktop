#include "TableScene.h"

#include "table/BidBubbleItem.h"
#include "table/BidStripItem.h"
#include "table/CardItem.h"
#include "table/ForeheadNoticeItem.h"
#include "table/HandItem.h"
#include "table/LeadMarkItem.h"
#include "table/OpenCardsItem.h"
#include "table/PanelTabItem.h"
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
#include <initializer_list>
#include <limits>
#include <tuple>
#include <utility>

namespace
{

// The Forehead notice's text, in the units of the edge panels' body and the bid strip's
// question: it is drawn at their sizes.
constexpr qreal noticeBody = 17.0;
constexpr qreal noticeTitle = 34.0;

// The bid strip at its most: an 8-card round's nine bids. The layout keeps room for it.
// Measured again only for another question, which a new language brings.
QSizeF largestStrip()
{
    static QString question;
    static QSizeF size;

    BetPrompt prompt;
    prompt.handSize = 8;

    const bidstrip::Fields fields = bidstrip::fieldsFor(prompt);

    if(fields.question != question || size.isEmpty())
    {
        question = fields.question;
        size = bidstrip::sizeFor(fields);
    }

    return size;
}

QSizeF atLeast(QSizeF size, QSizeF least)
{
    return size.expandedTo(least);
}

}

TableScene::TableScene(QObject* parent) : QGraphicsScene(parent)
{
    // The views each show their own part of it (TableView::fitTable()).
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
    connect(trick, &TrickItem::settled, this, &TableScene::motionSettled);

    leadMark = new LeadMarkItem;
    addItem(leadMark);

    hand = new HandItem(&cards, &shadowPictures);
    hand->setZValue(tablespace::z::hand);
    addItem(hand);

    // The round panel, hidden until the layout has a corner and a game for it.
    roundPanel = new RoundPanelItem(&hudPanels);
    roundPanel->setZValue(tablespace::z::hud);
    roundPanel->hide();
    addItem(roundPanel);

    // The scoreboard and the trick panel, the same, at the window's edges.
    scoreboard = new ScoreboardItem(&hudPanels);
    scoreboard->setZValue(tablespace::z::hud);
    scoreboard->hide();
    addItem(scoreboard);

    trickPanel = new TrickPanelItem(&hudPanels);
    trickPanel->setZValue(tablespace::z::hud);
    trickPanel->hide();
    addItem(trickPanel);

    // A prompt resizes it between snapshots, and it is placed by its middle.
    connect(trickPanel, &TrickPanelItem::resized, this, [this]
    {
        if(layoutStale())
            emit refitNeeded();

        placeLaidOut();
    });

    // Their tabs, over them: each overlaps its panel's edge.
    scoreTab = new PanelTabItem(PanelTabItem::Edge::Right);
    trickTab = new PanelTabItem(PanelTabItem::Edge::Left);

    for(PanelTabItem* tab : { scoreTab, trickTab })
    {
        tab->setZValue(tablespace::z::hud + 1.0);
        tab->setTheme(theme);
        tab->hide();
        addItem(tab);
    }

    connect(scoreTab, &PanelTabItem::clicked, this, &TableScene::toggleScores);
    connect(trickTab, &PanelTabItem::clicked, this, &TableScene::toggleTrick);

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

    // The bid strip, on the seats' chrome cache. It shows only while it holds a prompt.
    bidStrip = new BidStripItem(&panels);
    addItem(bidStrip);

    // The Forehead notice where the strip goes, which it comes before.
    notice = new ForeheadNoticeItem;
    notice->setZValue(tablespace::z::notice);
    notice->setTheme(theme);
    notice->hide();
    addItem(notice);

    connect(notice, &ForeheadNoticeItem::accepted, this, &TableScene::foreheadNoticeAccepted);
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

        bubbles[i]->say(bidbubble::textFor(yours, next.seats[i].bet), place->panel,
                        seats[i]->scale(), viewTop(), animationPace, theme.table);
    }
}

bool TableScene::isMoving() const
{
    return trick->isFlying();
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
    scoreTab->setTheme(theme);
    trickTab->setTheme(theme);
    notice->setTheme(theme);

    for(OpenCardsItem* open : openCards)
        open->setTheme(theme);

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
        SeatItem* seat = new SeatItem(&panels, &cards);
        addItem(seat);
        seats.push_back(seat);

        RackItem* rack = new RackItem(&cards, &rackPictures);
        rack->setZValue(tablespace::z::racks);
        addItem(rack);
        racks.push_back(rack);

        // The mouse on a Forehead card in the rack shows it larger on the seat's panel.
        connect(rack, &RackItem::pointed, seat, &SeatItem::setRackPointed);

        BidBubbleItem* bubble = new BidBubbleItem;
        addItem(bubble);
        bubbles.push_back(bubble);

        auto* open = new OpenCardsItem(&cards, &shadowPictures);
        open->setTheme(theme);
        addItem(open);
        openCards.push_back(open);
    }

    // Hidden rather than deleted: a second game may seat more players again.
    for(std::size_t i = count; i < seats.size(); i++)
    {
        seats[i]->hide();
        racks[i]->hide();
        bubbles[i]->dismiss();
        openCards[i]->hide();
    }
}

tablelayout::Layout TableScene::fitTo(QSizeF size, bool dragging)
{
    tablelayout::Wanted wanted;
    wanted.scoresOpen = scoresChoice;
    wanted.trickShown = trickChoice;

    // A drag folds what no longer fits and opens nothing; the drag's end opens it again.
    if(dragging && laidOut)
    {
        wanted.mayOpen = laidOut->scoresOpen;
        wanted.mayShow = laidOut->trickShown;
    }

    laidSeats = layoutSeats();
    laidSizes = layoutSizes();
    laidViewport = size;
    const tablelayout::Layout layout = tablelayout::layOut(laidSeats, size, laidSizes, wanted);
    laidOut = layout;

    placeLaidOut();

    return layout;
}

tablelayout::Sizes TableScene::layoutSizes() const
{
    trickMost = atLeast(trickMost, atLeast(trickPanel->size(), trickpanel::largestSize()));
    roundMost = atLeast(roundMost, roundPanel->size());

    tablelayout::Sizes sizes;
    sizes.scores = scoreboard->sizeWhen(false);
    sizes.scoresFolded = scoreboard->sizeWhen(true);
    sizes.trick = trickMost;
    sizes.round = roundMost;
    sizes.history = history->fullSize();
    sizes.lastTrick = lastTrick->fullSize();
    sizes.strip = largestStrip();
    sizes.watched = snapshot && !snapshot->seats.empty()
                 && !seatlayout::humanSeated(layoutSeats(), snapshot->humanSeat);

    return sizes;
}

unsigned int TableScene::layoutSeats() const
{
    if(!snapshot || snapshot->seats.empty())
        return 4;

    return static_cast<unsigned int>(snapshot->seats.size());
}

bool TableScene::layoutStale() const
{
    return laidOut && (laidSeats != layoutSeats() || laidSizes != layoutSizes());
}

qreal TableScene::viewTop() const
{
    return laidOut ? laidOut->toTable(QPointF()).y() : -std::numeric_limits<qreal>::infinity();
}

void TableScene::toggleScores()
{
    if(!laidOut)
        return;

    scoresChoice = !laidOut->scoresOpen;
    emit refitNeeded();
}

void TableScene::toggleTrick()
{
    if(!laidOut)
        return;

    trickChoice = !laidOut->trickShown;
    emit refitNeeded();
}

void TableScene::holdPanelsOpen(bool hold)
{
    if(hold == panelsHeld)
        return;

    panelsHeld = hold;

    if(hold)
    {
        keptScoresChoice = scoresChoice;
        keptTrickChoice = trickChoice;
        scoresChoice = true;
        trickChoice = true;
    }
    else
    {
        scoresChoice = keptScoresChoice;
        trickChoice = keptTrickChoice;
    }

    emit refitNeeded();
}

void TableScene::showForeheadNotice(bool show)
{
    noticeShown = show;
    placeLaidOut();
}

seatlayout::Places TableScene::laidOutPlaces(const seatlayout::Places& places) const
{
    seatlayout::Places laid = places;

    for(std::size_t i = 0; i < laid.size() && i < seats.size(); i++)
    {
        std::optional<seatlayout::Place>& place = laid[i];

        if(place && seats[i]->isVisible())
            place->panel = seats[i]->mapRectToScene(seats[i]->layoutFor().panel);
    }

    return laid;
}

namespace
{
// With no view yet, each seat at its spot at the table's own scale.
void placeAtOwnScale(const std::vector<SeatItem*>& seats, const GameSnapshot& snapshot,
                     HandItem& hand)
{
    const auto seatCount = static_cast<unsigned int>(snapshot.seats.size());

    for(unsigned int i = 0; i < seatCount && i < seats.size(); i++)
    {
        const QRectF spot = seatlayout::panelRect(seatCount, snapshot.humanSeat, i);

        seats[i]->setPanelSize(tablespace::panelSize);
        scaleTo(*seats[i], 1.0);
        seats[i]->setPos(spot.center());
    }

    scaleTo(hand, 1.0);
}
}

void TableScene::placeLaidOut()
{
    const bool shown = laidOut && snapshot;

    for(QGraphicsItem* item : std::initializer_list<QGraphicsItem*>{
            roundPanel, scoreboard, history, lastTrick, scoreTab, trickTab })
        item->setVisible(shown);

    trickPanel->setVisible(shown && laidOut->trickShown);
    notice->setVisible(shown && noticeShown);

    if(!snapshot)
        return;

    const auto seatCount = static_cast<unsigned int>(snapshot->seats.size());

    // Shown again below, for the seats this layout has a place for.
    std::ranges::for_each(openCards, &QGraphicsItem::hide);

    if(!laidOut)
    {
        placeAtOwnScale(seats, *snapshot, *hand);
        return;
    }

    const tablelayout::Layout& layout = *laidOut;
    const qreal board = layout.board;

    // An item drawn at `scale` pixels per unit of its own, its top-left at `pixel`.
    const auto put = [&](QGraphicsItem& item, QPointF pixel, qreal scale)
    {
        scaleTo(item, scale / board);
        item.setPos(layout.toTable(pixel));
    };

    for(unsigned int i = 0; i < seatCount && i < seats.size(); i++)
    {
        const unsigned int position = seatlayout::stepsFromBottom(seatCount, snapshot->humanSeat,
                                                                  i);

        if(position >= layout.seats.size())
            continue;

        const bool atTop = tablelayout::isTop(seatCount, position);
        const bool yours = position == 0;
        const bool slim = (atTop && layout.forms.slimTop) || (yours && layout.forms.slimYou);
        qreal scale = layout.scales.seat;

        if(atTop)
            scale = layout.scales.top;
        else if(yours)
            scale = layout.scales.you;

        seats[i]->setPanelSize(slim ? tablelayout::slimPanel : tablespace::panelSize);
        put(*seats[i], layout.seats[position].center(), scale);

        // A bid still showing over the seat goes with it.
        if(i < bubbles.size())
            bubbles[i]->follow(seats[i]->mapRectToScene(seats[i]->layoutFor().panel),
                               seats[i]->scale(), viewTop());

        // The bottom seat of a game nobody plays has no hand under it, so its cards take the
        // top seats' place, beside the panel.
        placeOpenCards(layout, i, position, atTop || yours);
    }

    // The fan grows from its top, which stays where the table puts it.
    static const QRectF widest = handitem::fanBounds(handitem::mostCards);
    const QPointF origin(tablespace::centre.x(), widest.top());

    // Set only when it changes, as scaleTo() does: Qt prepares a geometry change first.
    if(hand->transformOriginPoint() != origin)
        hand->setTransformOriginPoint(origin);

    scaleTo(*hand, layout.scales.hand / board);

    history->setCompact(layout.forms.icons);
    lastTrick->setCompact(layout.forms.icons);
    put(*history, layout.history.topLeft(), layout.scales.button);
    put(*lastTrick, layout.lastTrick.topLeft(), layout.scales.button);

    // The round panel by its right edge, at its width now.
    const qreal roundWidth = roundPanel->size().width() * layout.scales.round;
    put(*roundPanel, QPointF(layout.round.right() - roundWidth, layout.round.top()),
        layout.scales.round);

    // The edge panels by their outer edges and their middles, at their sizes now.
    scoreboard->setFolded(!layout.scoresOpen);
    const QSizeF scores = scoreboard->size() * layout.scales.trick;
    put(*scoreboard,
        QPointF(layout.scores.right() - scores.width(),
                layout.scores.center().y() - scores.height() / 2.0),
        layout.scales.trick);

    const QSizeF trickSize = trickPanel->size() * layout.scales.trick;
    put(*trickPanel,
        QPointF(layout.trick.left(), layout.trick.center().y() - trickSize.height() / 2.0),
        layout.scales.trick);

    for(auto [tab, rect, open] : { std::tuple(scoreTab, layout.scoreTab, layout.scoresOpen),
                                   std::tuple(trickTab, layout.trickTab, layout.trickShown) })
    {
        tab->setSize(rect.size());
        tab->setOpen(open);
        put(*tab, rect.topLeft(), 1.0);
    }

    bidStrip->setPlacement(layout.toTable(layout.strip.center()), layout.scales.strip / board);

    // On the felt, as wide as the strip and narrower if its corners would leave it.
    notice->setMetrics(layout.scales.strip * noticeTitle, layout.scales.trick * noticeBody,
                       layout.strip.width(), tablespace::feltRadius * board);
    put(*notice, layout.centre - QPointF(notice->size().width(), notice->size().height()) / 2.0,
        1.0);
}

void TableScene::placeOpenCards(const tablelayout::Layout& layout, std::size_t seat,
                                unsigned int position, bool besideIt)
{
    OpenCardsItem* open = openCards[seat];

    if(!seats[seat]->isVisible() || open->cards().empty())
        return;

    const QRectF panel =
        layout.transform().mapRect(seats[seat]->mapRectToScene(seats[seat]->layoutFor().panel));

    const qreal height = opencards::pixelHeight(layout);
    const qreal scale = height / opencards::cardHeight;
    const QPointF corner = besideIt ? panel.topRight() + opencards::besidePanel * scale
                                    : panel.bottomLeft() + opencards::belowPanel * scale;

    // What the row has to keep clear of: the corner panels and the edge panels at the room the
    // layout holds for them, and the other seats' panels.
    std::vector<QRectF> obstacles = { layout.round,  layout.history,  layout.lastTrick,
                                      layout.scores, layout.scoreTab, layout.trickTab };

    if(layout.trickShown)
        obstacles.push_back(layout.trick);

    for(std::size_t other = 0; other < layout.seats.size(); other++)
    {
        if(other != position)
            obstacles.push_back(layout.seats[other]);
    }

    // A row that starts under an obstacle starts past it instead, and one with an obstacle
    // ahead closes up to stop short of it, or short of the window's edge.
    const qreal apart = tablelayout::gap;
    qreal left = corner.x();
    const qreal rowTop = corner.y();
    const qreal bottom = rowTop + height;

    for(std::size_t pass = 0; pass < obstacles.size(); pass++)
    {
        bool moved = false;

        for(const QRectF& blocked : obstacles)
        {
            const bool beside = blocked.bottom() > rowTop - apart && blocked.top() < bottom + apart;

            if(beside && blocked.left() <= left && blocked.right() + apart > left)
            {
                left = blocked.right() + apart;
                moved = true;
            }
        }

        if(!moved)
            break;
    }

    qreal right = laidViewport.width() - tablelayout::inset;

    for(const QRectF& blocked : obstacles)
    {
        const bool beside = blocked.bottom() > rowTop - apart && blocked.top() < bottom + apart;

        if(beside && blocked.left() > left)
            right = std::min(right, blocked.left() - apart);
    }

    open->setRoom((right - left) / scale);
    scaleTo(*open, scale / layout.board);
    open->setPos(layout.toTable(QPointF(left, rowTop)));
    open->show();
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
            openCards[i]->hide();
            continue;
        }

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

        // Shown, and placed, by placeLaidOut(), which knows where the panel is.
        openCards[i]->setCards(snapshot->seats[i].openHand);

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

    // The panels' words before the layout, which keeps room for their sizes.
    roundPanel->setSnapshot(*snapshot, theme);
    scoreboard->setSnapshot(*snapshot, theme);
    trickPanel->setSnapshot(snapshot, theme);

    // A new table, or a panel larger than the layout kept room for: the view lays it
    // out again, which places everything. The seats are placed either way.
    if(layoutStale())
        emit refitNeeded();

    placeLaidOut();

    const seatlayout::Places laid = laidOutPlaces(places);

    // The trick and who leads it. A card of yours that is new on the felt flies
    // from where it stood in the fan, so the trick is placed before the fan is
    // drawn again below: until hand->setHand() the fan still holds it.
    trick->setTrick(*snapshot, laid, theme,
                    [this](const romanian_whist::Card& card) -> std::optional<TrickItem::Departure>
    {
        const std::optional<tablespace::Placement> stood = hand->restingPlacement(card);

        if(!stood)
            return std::nullopt;

        return TrickItem::Departure{ { hand->mapToScene(stood->centre), stood->rotation },
                                     tablespace::handCardHeight * hand->scale() };
    });

    const std::optional<unsigned int> lead = trickitem::leadSeat(*snapshot);
    std::optional<tablespace::Placement> mark;

    if(lead && *lead < laid.size())
    {
        const std::optional<seatlayout::Place>& leadPlace = laid[*lead];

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

    // And the strip, which reads how the others have bid from the frame.
    bidStrip->setSnapshot(snapshot, theme);

    return laid;
}
