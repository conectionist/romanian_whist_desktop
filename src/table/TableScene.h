#ifndef TABLE_SCENE_H
#define TABLE_SCENE_H

#include "core/GameSnapshot.h"
#include "paint/CardRenderer.h"
#include "paint/CardShadow.h"
#include "paint/Panel.h"
#include "paint/Theme.h"
#include "table/Motion.h"
#include "table/RackItem.h"
#include "table/SeatLayout.h"
#include "table/TableLayout.h"

#include <QGraphicsScene>
#include <QPointF>
#include <QRectF>
#include <QSizeF>

#include <memory>
#include <optional>
#include <vector>

class BidBubbleItem;
class BidStripItem;
class ForeheadNoticeItem;
class HandItem;
class LeadMarkItem;
class OpenCardsItem;
class PanelTabItem;
class RoundPanelItem;
class ScoreboardItem;
class SeatItem;
class TableButtonItem;
class TableTopItem;
class TrickItem;
class TrickPanelItem;
class TrumpTrayItem;

// The table, in table space (TableSpace.h), which fitTo() scales to the window with the
// panels round it (TableLayout.h). It reads one snapshot and never the engine, which has
// no locking. Items are built once and updated in place, so a card can be animated.
class TableScene : public QGraphicsScene
{
    Q_OBJECT

public:
    explicit TableScene(QObject* parent = nullptr);

    // The whole of the scene's input. Null is ignored rather than treated as an
    // empty game: a queued snapshot is a shared_ptr and nothing should be able
    // to blank the table by dropping one.
    void setSnapshot(std::shared_ptr<const GameSnapshot> next);

    // A new game is about to be dealt (MainWindow::startGame()): the trick on the
    // felt, its sweep and every bid bubble end here. A snapshot does not name its
    // game, so the scene cannot tell a new game's first frame by itself.
    void newGame();

    // The fan. Between turns it follows setSnapshot() like the rest; on your turn
    // MainWindow redraws it from the prompt through here.
    [[nodiscard]] HandItem* handItem() const { return hand; }

    // The frame the table is drawn from, or null before the first one. The window
    // heads the history sheet's columns with its names and gives the last-trick sheet
    // its round number.
    [[nodiscard]] std::shared_ptr<const GameSnapshot> lastSnapshot() const { return snapshot; }

    void setTheme(const Theme& newTheme);

    // How much the table moves: Settings' "Card animations", set live by
    // MainWindow. Off until set, so a scene built on its own, in a test or the
    // screenshot tool, shows each frame finished.
    void setMotion(motion::Pace pace);
    [[nodiscard]] motion::Pace motionPace() const { return animationPace; }

    // The theme the table is drawn in. TableView draws the room behind it from
    // this, so the room and the table cannot be in two different themes.
    [[nodiscard]] const Theme& currentTheme() const { return theme; }

    // The bid strip, on the felt below the trump's tray. Like the fan and the trick panel it
    // has a second source: MainWindow hands it the prompt for your bid through
    // here.
    [[nodiscard]] BidStripItem* bidStripItem() const { return bidStrip; }

    // Where the cursor last was over a view of this scene, in table space, and
    // nothing once it has left. The scene lights nothing under a cursor that has
    // not moved, so an item shown under one asks here (BidStripItem::setPrompt()).
    [[nodiscard]] std::optional<QPointF> cursorPosition() const { return cursor; }

    // The table itself, and the renderer every card on it is drawn by. Tests count what
    // each paints to show that a resize leaves their caches alone, and the window hands
    // the renderer to the last-trick sheet, which draws its cards with it.
    [[nodiscard]] const TableTopItem* tableTop() const { return top; }
    [[nodiscard]] const CardRenderer& cardRenderer() const { return cards; }

    // The cards' shadow pictures. For tests.
    [[nodiscard]] const cardshadow::Cache& cardShadows() const { return shadowPictures; }

    // The name panels', the corner buttons' and the bid strip's chrome, not the corner
    // panels'. For tests.
    [[nodiscard]] const panel::Cache& seatPanels() const { return panels; }

    // The lead rhombus. For tests.
    [[nodiscard]] const LeadMarkItem* leadMarkItem() const { return leadMark; }

    // The trump's tray in the middle of the felt. For tests.
    [[nodiscard]] const TrumpTrayItem* trumpTrayItem() const { return tray; }

    // The trick, and with it the cards in flight. For tests.
    [[nodiscard]] const TrickItem* trickItem() const { return trick; }

    // Whether a card is in the air: flying to the felt or swept off it. Nothing else on the table
    // is timed in a way that matters to a reader, and nothing moves at all while the pace is Off.
    [[nodiscard]] bool isMoving() const;

    // Seat `seat`'s bid bubble, shown for a moment as its bid is made. Read-only,
    // for tests. Null for a seat the table has never had.
    [[nodiscard]] BidBubbleItem* bidBubble(std::size_t seat) const
    {
        return seat < bubbles.size() ? bubbles[seat] : nullptr;
    }

    // Seat `seat`'s name panel. Null for a seat the table has never had.
    [[nodiscard]] SeatItem* seatItem(std::size_t seat) const
    {
        return seat < seats.size() ? seats[seat] : nullptr;
    }

    // Seat `seat`'s open cards, in a row beside its name panel, shown while the snapshot gives
    // the seat any. The tutorial's window reads where they are. Null for a seat the table has
    // never had.
    [[nodiscard]] OpenCardsItem* openCardsItem(std::size_t seat) const
    {
        return seat < openCards.size() ? openCards[seat] : nullptr;
    }

    // Lays the table out for a viewport of `size` and places every item by it: the
    // view then draws table space with the layout's transform(). `dragging` is a resize
    // still going on, which may fold an edge panel but not open one.
    tablelayout::Layout fitTo(QSizeF size, bool dragging);

    // The layout fitTo() last made, or none before a view has fitted the table.
    [[nodiscard]] const std::optional<tablelayout::Layout>& layout() const { return laidOut; }

    // What the layout is given of the panels: each one's size at its largest so far.
    [[nodiscard]] tablelayout::Sizes layoutSizes() const;

    // The tabs that fold the scores and hide the trick panel. For tests.
    [[nodiscard]] PanelTabItem* scoreTabItem() const { return scoreTab; }
    [[nodiscard]] PanelTabItem* trickTabItem() const { return trickTab; }

    // What a Forehead round is, on the felt until its "OK" (foreheadNoticeAccepted()).
    void showForeheadNotice(bool show);
    [[nodiscard]] ForeheadNoticeItem* foreheadNotice() const { return notice; }

signals:
    // The layout is out of date - a new table, a panel grown, a tab clicked - and the
    // view should fit the table again.
    void refitNeeded();

    // The Forehead notice's "OK".
    void foreheadNoticeAccepted();

    // The cards in the air have landed, or been swept away. Delivered after the fact: ask
    // isMoving() again, since the next frame may have launched more.
    void motionSettled();

public:

    // The round panel, top-right. Read-only, for tests.
    [[nodiscard]] const RoundPanelItem* roundPanelItem() const { return roundPanel; }

    // The scoreboard, at the window's right edge. Read-only, for tests.
    [[nodiscard]] const ScoreboardItem* scoreboardItem() const { return scoreboard; }

    // The trick panel, at the window's left edge. Like the fan, it has a second source:
    // MainWindow hands it the prompt for your card through here.
    [[nodiscard]] TrickPanelItem* trickPanelItem() const { return trickPanel; }

    // The two buttons top-left, whose clicked() OverlayStack opens a sheet on.
    [[nodiscard]] TableButtonItem* historyButton() const { return history; }
    [[nodiscard]] TableButtonItem* lastTrickButton() const { return lastTrick; }

    // A lesson has both edge panels open whatever the player chose: the choice is kept while this
    // holds, and comes back, untouched, when it lets go.
    void holdPanelsOpen(bool hold);

protected:
    // Notes where the cursor is, for cursorPosition(), and passes every event on.
    bool event(QEvent* event) override;

private:
    // Puts every item where the snapshot says. Run on a new snapshot and a new theme.
    // Returns every seat's place, its panel where the layout put it, for
    // announceBids(); none before the first snapshot.
    seatlayout::Places relayout();

    // The places with each seat's panel where the layout put it, in table space.
    [[nodiscard]] seatlayout::Places laidOutPlaces(const seatlayout::Places& places) const;

    // The seat count the layout is for: the snapshot's, or four before there is one.
    [[nodiscard]] unsigned int layoutSeats() const;

    // Whether the layout was made for another table or other panel sizes.
    [[nodiscard]] bool layoutStale() const;

    // How high a bubble may go, in table space: the window's top edge. No limit while the top
    // card is slim, whose name a lowered bubble would cover, or with no layout.
    [[nodiscard]] qreal bubbleLimit() const;

    // A tab was clicked: the player's choice for that panel from now on.
    void toggleScores();
    void toggleTrick();

    // A bid just made, between the last frame and `next`: each seat whose bid is in
    // now and was not then, in the same round, says it over its panel. Another
    // table clears them all, as newGame() does. `places` are for `next`.
    void announceBids(const GameSnapshot* last, const GameSnapshot& next,
                      const seatlayout::Places& places);

    // Grown when a game has more seats than the last one did, panels and racks
    // together. Six at most, and reused across games.
    void ensureSeats(std::size_t count);

    // Puts the seats, your hand and the panels where the last layout said, or with no
    // layout, the seats where seatlayout puts them and the panels hidden.
    void placeLaidOut();

    // Seat `seat`'s open cards in the pixels of the layout: beside its panel, which is wherever
    // placeLaidOut() has just put it.
    void placeOpenCards(const tablelayout::Layout& layout, std::size_t seat, unsigned int position,
                        bool besideIt);

    Theme theme = Theme::light();

    motion::Pace animationPace = motion::Pace::Off;

    // By value, so its cache lives as long as the scene and a repaint costs nothing
    // after the first. The base class deletes the items after this and the caches
    // below are destroyed, so no item may use them in its destructor.
    CardRenderer cards;

    // The seats', the corner buttons' and the bid strip's panel chrome.
    panel::Cache panels;

    // The round panel's, the scoreboard's and the trick panel's, apart from the
    // seats': their heights follow what they say, and would push the seats' out.
    panel::Cache hudPanels;

    // The racks' pictures, shared by every rack showing the same cards.
    rackitem::Cache rackPictures;

    // The cards' shadows, shared by every card on the felt and in your hand.
    cardshadow::Cache shadowPictures;

    std::shared_ptr<const GameSnapshot> snapshot;

    // The table, under everything else (tablespace::z).
    TableTopItem* top = nullptr;

    // The trump's tray, hidden until the first snapshot.
    TrumpTrayItem* tray = nullptr;

    std::vector<SeatItem*> seats;

    // Every seat's rack, indexed as `seats` is. Yours is built with the rest and
    // never shown: your hand is the fan at the bottom.
    std::vector<RackItem*> racks;

    // Every seat's bid bubble, indexed as `seats` is.
    std::vector<BidBubbleItem*> bubbles;

    // Every seat's open cards, indexed as `seats` is.
    std::vector<OpenCardsItem*> openCards;

    TrickItem* trick = nullptr;

    // The rhombus on the felt marking who leads the trick.
    LeadMarkItem* leadMark = nullptr;

    // The human's fan. Built for every game, and hidden in a spectator one.
    HandItem* hand = nullptr;

    // The panels round the table (tablespace::z::hud).
    RoundPanelItem* roundPanel = nullptr;
    ScoreboardItem* scoreboard = nullptr;
    TrickPanelItem* trickPanel = nullptr;
    TableButtonItem* history = nullptr;
    TableButtonItem* lastTrick = nullptr;

    // The bid strip (tablespace::z::bidStrip), hidden until you are asked to bid.
    BidStripItem* bidStrip = nullptr;

    // The edge panels' tabs, and the Forehead notice.
    PanelTabItem* scoreTab = nullptr;
    PanelTabItem* trickTab = nullptr;
    ForeheadNoticeItem* notice = nullptr;
    bool noticeShown = false;

    std::optional<QPointF> cursor;

    // The last layout, the viewport it was made for, its seat count and the sizes it was
    // given: none before a view has fitted the table.
    std::optional<tablelayout::Layout> laidOut;
    QSizeF laidViewport;
    unsigned int laidSeats = 0;
    tablelayout::Sizes laidSizes;

    // The trick and round panels at their largest so far, which the layout keeps room for.
    mutable QSizeF trickMost;
    mutable QSizeF roundMost;

    // The player's own choice for each edge panel, kept from the click on its tab on.
    std::optional<bool> scoresChoice;
    std::optional<bool> trickChoice;

    // Their value while holdPanelsOpen() holds.
    bool panelsHeld = false;
    std::optional<bool> keptScoresChoice;
    std::optional<bool> keptTrickChoice;
};

#endif
