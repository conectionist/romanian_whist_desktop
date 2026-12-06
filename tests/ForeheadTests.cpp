#include <catch2/catch_test_macros.hpp>

#include "MainWindow.h"
#include "TableFixtures.h"
#include "WindowDriving.h"
#include "core/GameSnapshot.h"

#include "paint/Theme.h"
#include "table/BidStripItem.h"
#include "table/ForeheadNoticeItem.h"
#include "table/RackItem.h"
#include "table/SeatItem.h"
#include "table/TableLayout.h"
#include "table/TableScene.h"
#include "table/TableSpace.h"
#include "table/TableView.h"
#include "ui/NewGameDialog.h"

#include <romanian_whist/Card.h>
#include <romanian_whist/RoundType.h>

#include <QApplication>
#include <QCheckBox>
#include <QCoreApplication>
#include <QDialog>
#include <QGraphicsSceneHoverEvent>
#include <QGraphicsSceneMouseEvent>
#include <QKeyEvent>
#include <QLineF>
#include <QList>
#include <QPainterPath>
#include <QPointF>
#include <QPushButton>
#include <QRadioButton>
#include <QRectF>
#include <QSize>
#include <QSlider>
#include <QTimer>

#include <algorithm>
#include <cmath>
#include <memory>
#include <optional>
#include <vector>

// A Forehead round: what the notice at its start says and when it goes, and the card each
// player holds to their forehead shown larger over their portrait while it is pointed at.

using romanian_whist::Card;
using romanian_whist::Rank;
using romanian_whist::Suit;

namespace
{

// Four seats, you at seat 0, being bid: every other seat's single card on its SeatView, yours on
// none, as the engine publishes a Forehead round.
GameSnapshot foreheadTable()
{
    GameSnapshot snapshot = fullTable();

    snapshot.seats.resize(4);
    snapshot.roundType = romanian_whist::RoundType::Forehead;
    snapshot.roundNumber = 1;
    snapshot.trickCount = 1;
    snapshot.trickNumber = 0;
    snapshot.phase = romanian_whist::GamePhase::Betting;
    snapshot.betsPlaced = 0;
    snapshot.betSum = 0;
    snapshot.table.clear();
    snapshot.hand.clear();

    const Card cards[] = { Card(Rank::Ace, Suit::Hearts), Card(Rank::Two, Suit::Clubs),
                           Card(Rank::King, Suit::Spades), Card(Rank::Ten, Suit::Diamonds) };

    for(unsigned int i = 0; i < 4; i++)
    {
        SeatView& seat = snapshot.seats[i];

        seat.cardsLeft = 1;
        seat.hasBet = false;
        seat.bet = 0;

        if(!snapshot.isHumanSeat(i))
            seat.hand = { HandEntry{ cards[i] } };
    }

    return snapshot;
}

template<typename Item>
std::vector<Item*> visibleOf(const QGraphicsScene& scene)
{
    std::vector<Item*> found;

    for(QGraphicsItem* item : scene.items())
    {
        if(Item* match = dynamic_cast<Item*>(item); match && match->isVisible())
            found.push_back(match);
    }

    return found;
}

// The seats showing their card over the portrait.
std::vector<SeatItem*> showingCards(const QGraphicsScene& scene)
{
    std::vector<SeatItem*> showing;

    for(SeatItem* seat : visibleOf<SeatItem>(scene))
    {
        if(seat->showsForeheadCard())
            showing.push_back(seat);
    }

    return showing;
}

// A point on `item`'s shape with nothing over it, in scene coordinates: a rack's card lies partly
// under its player's card.
std::optional<QPointF> exposedPoint(const QGraphicsScene& scene, const QGraphicsItem& item)
{
    const QPainterPath shape = item.shape();
    const QRectF box = shape.boundingRect();

    for(int y = 1; y < 10; y++)
    {
        for(int x = 1; x < 10; x++)
        {
            const QPointF local(box.left() + box.width() * x / 10.0,
                                box.top() + box.height() * y / 10.0);

            if(!shape.contains(local))
                continue;

            const QPointF at = item.mapToScene(local);
            const QList<QGraphicsItem*> under = scene.items(at, Qt::IntersectsItemShape,
                                                            Qt::DescendingOrder);

            if(!under.isEmpty() && under.front() == &item)
                return at;
        }
    }

    return std::nullopt;
}

// Through the scene, as a player's cursor goes: which item it is over is part of the question.
void hoverAt(QGraphicsScene& scene, QPointF where)
{
    QGraphicsSceneHoverEvent hover(QEvent::GraphicsSceneHoverMove);
    hover.setScenePos(where);
    QCoreApplication::sendEvent(&scene, &hover);
}

void pressAndRelease(QGraphicsScene& scene, QPointF at)
{
    QGraphicsSceneMouseEvent down(QEvent::GraphicsSceneMousePress);
    down.setScenePos(at);
    down.setButton(Qt::LeftButton);
    down.setButtons(Qt::LeftButton);
    QCoreApplication::sendEvent(&scene, &down);

    QGraphicsSceneMouseEvent up(QEvent::GraphicsSceneMouseRelease);
    up.setScenePos(at);
    up.setButton(Qt::LeftButton);
    QCoreApplication::sendEvent(&scene, &up);
}

}

// Every rack in a Forehead round shows its one card face up, small and on the rim. Pointing at it,
// or at its player's card, shows it again over that player's portrait, larger; pointing away puts
// it back.
TEST_CASE("Pointing at a rack or a player shows their card over the portrait", "[forehead]")
{
    TableScene scene;
    scene.setTheme(Theme::dark());
    scene.setSnapshot(std::make_shared<const GameSnapshot>(foreheadTable()));

    // Nowhere: the felt's middle, beside the trump's tray.
    const QPointF nowhere = tablespace::centre + QPointF(0.0, -300.0);

    REQUIRE(showingCards(scene).empty());

    const std::vector<RackItem*> racks = visibleOf<RackItem>(scene);
    REQUIRE(racks.size() == 3);

    for(RackItem* rack : racks)
    {
        REQUIRE(rack->shown().faces.size() == 1);

        const std::optional<QPointF> over = exposedPoint(scene, *rack);
        REQUIRE(over.has_value());

        hoverAt(scene, *over);

        const std::vector<SeatItem*> showing = showingCards(scene);
        REQUIRE(showing.size() == 1);
        REQUIRE(showing.front()->foreheadCard() == rack->shown().faces.front());

        hoverAt(scene, nowhere);
        REQUIRE(showingCards(scene).empty());
    }

    // Each player's own card, by pointing at the player: yours has none to show.
    for(SeatItem* seat : visibleOf<SeatItem>(scene))
    {
        hoverAt(scene, seat->sceneBoundingRect().center());

        INFO("seat at " << seat->scenePos().x() << ", " << seat->scenePos().y());
        REQUIRE(seat->showsForeheadCard() == seat->foreheadCard().has_value());

        hoverAt(scene, nowhere);
    }

    // Outside a Forehead round there is nothing to show, pointed at or not.
    scene.setSnapshot(std::make_shared<const GameSnapshot>(fullTable()));

    for(SeatItem* seat : visibleOf<SeatItem>(scene))
    {
        hoverAt(scene, seat->sceneBoundingRect().center());
        REQUIRE_FALSE(seat->showsForeheadCard());
    }
}

// The notice stands on the felt, over the panels and under the bid strip that waits for it, and
// goes only at its "OK".
TEST_CASE("The Forehead notice waits on the felt for its OK", "[forehead]")
{
    TableScene scene;
    scene.setTheme(Theme::dark());
    scene.setSnapshot(std::make_shared<const GameSnapshot>(foreheadTable()));

    TableView view(&scene);
    view.show();

    ForeheadNoticeItem& notice = *scene.foreheadNotice();

    int accepted = 0;
    QObject::connect(&scene, &TableScene::foreheadNoticeAccepted, [&accepted] { accepted++; });

    REQUIRE_FALSE(notice.isVisible());

    scene.showForeheadNotice(true);
    REQUIRE(notice.isVisible());

    REQUIRE(notice.zValue() > tablespace::z::hud);
    REQUIRE(notice.zValue() < scene.bidStripItem()->zValue());

    for(const QSize size : { QSize(1920, 1080), tablelayout::leastViewport })
    {
        INFO("window " << size.width() << "x" << size.height());

        view.resize(size);
        QCoreApplication::processEvents();
        view.finishResize();

        // Centred on the table, its corners on the felt.
        const tablelayout::Layout& layout = *scene.layout();
        const QRectF placed = view.viewportTransform().mapRect(
            notice.mapRectToScene(QRectF(QPointF(), notice.size())));

        REQUIRE(std::abs(placed.center().x() - layout.centre.x()) < 1e-6);
        REQUIRE(std::abs(placed.center().y() - layout.centre.y()) < 1e-6);

        const qreal felt = tablespace::feltRadius * layout.board;

        for(const QPointF corner :
            { placed.topLeft(), placed.topRight(), placed.bottomLeft(), placed.bottomRight() })
            REQUIRE(QLineF(corner, layout.centre).length() <= felt + 1e-6);
    }

    // A press on the notice off its "OK" is taken and does nothing.
    pressAndRelease(scene, notice.mapToScene(QPointF(notice.size().width() / 2.0,
                                                     notice.okRect().top() / 2.0)));
    REQUIRE(accepted == 0);

    pressAndRelease(scene, notice.mapToScene(notice.okRect().center()));
    REQUIRE(accepted == 1);

    // Hidden again by the window, which takes the "OK".
    scene.showForeheadNotice(false);
    REQUIRE_FALSE(notice.isVisible());
}

// Round 1 of a game whose one-card rounds are all Forehead rounds: you bid first, and the strip
// waits until the notice is answered, by its "OK" or by Enter.
TEST_CASE("A Forehead round opens with its notice, and nobody bids until its OK",
          "[main-window][forehead]")
{
    using driving::pump;
    using driving::pumpUntil;
    using driving::requireChild;

    MainWindow window;
    window.resize(1600, 1000);
    window.show();
    pump(100);

    QTimer::singleShot(300, &window, []
    {
        QDialog* dialog = qobject_cast<QDialog*>(QApplication::activeModalWidget());
        if(!dialog)
            return;

        if(QRadioButton* play = dialog->findChild<QRadioButton*>("playing"))
            play->setChecked(true);

        if(QSlider* speed = dialog->findChild<QSlider*>("speed"))
            speed->setValue(newgame::FastestSpeed);

        if(QCheckBox* ones = dialog->findChild<QCheckBox*>("allOnesForehead"))
            ones->setChecked(true);

        if(QCheckBox* wait = dialog->findChild<QCheckBox*>("waitEachRound"))
            wait->setChecked(false);

        dialog->done(QDialog::Accepted);
    });

    requireChild<QPushButton>(window, "newGame")->click();

    TableScene* scene = window.findChild<TableScene*>();
    REQUIRE(scene != nullptr);

    ForeheadNoticeItem* notice = scene->foreheadNotice();
    BidStripItem* strip = scene->bidStripItem();

    REQUIRE(pumpUntil(10000, [notice] { return notice->isVisible(); }));

    // At the fastest speed, where nothing else would wait: nobody is asked and nobody has bid,
    // whoever bids first.
    pump(500);

    const std::shared_ptr<const GameSnapshot> held = scene->lastSnapshot();
    REQUIRE(held->roundType == romanian_whist::RoundType::Forehead);
    REQUIRE(held->activeSeat < 0);
    REQUIRE(std::none_of(held->seats.begin(), held->seats.end(),
                         [](const SeatView& seat) { return seat.hasBet; }));

    REQUIRE(notice->isVisible());
    REQUIRE_FALSE(strip->isVisible());

    // Enter answers it: the notice goes, the bids before yours are made, and yours is asked for.
    QKeyEvent enter(QEvent::KeyPress, Qt::Key_Return, Qt::NoModifier);
    QWidget* keyboard = window.focusWidget() ? window.focusWidget() : &window;
    QCoreApplication::sendEvent(keyboard, &enter);

    REQUIRE_FALSE(notice->isVisible());
    REQUIRE(pumpUntil(5000, [strip] { return strip->isVisible(); }));

    // Once a round: the frames that follow in it bring no notice back.
    pump(300);
    REQUIRE_FALSE(notice->isVisible());
}
