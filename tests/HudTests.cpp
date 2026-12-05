#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include "RomanianTranslation.h"
#include "TableFixtures.h"

#include "engine/Prompts.h"
#include "paint/Fonts.h"
#include "paint/Icons.h"
#include "paint/Theme.h"
#include "table/HandItem.h"
#include "table/RoundPanelItem.h"
#include "table/ScoreboardItem.h"
#include "table/SeatLayout.h"
#include "table/TableButtonItem.h"
#include "table/TableScene.h"
#include "table/TableSpace.h"
#include "table/TableView.h"
#include "table/TrickPanelItem.h"
#include "ui/NewGameDialog.h"

#include <QCoreApplication>
#include <QCursor>
#include <QFontMetricsF>
#include <QGraphicsRectItem>
#include <QGraphicsScene>
#include <QGraphicsSceneHoverEvent>
#include <QGraphicsSceneMouseEvent>
#include <QImage>
#include <QPainter>
#include <QRectF>
#include <QSize>

#include <cmath>
#include <cstddef>
#include <memory>
#include <string>
#include <vector>

// The panels round the table: the buttons and the round panel pinned to the window's top corners,
// the trick panel and the scoreboard beside your hand. Their place has a right answer, and so does
// what a button does with the cursor and a click; how they look is checked by eye.
namespace
{

// Through the scene, as TableSceneTests' presses go: which item takes the event is part of the
// question.
void pressAndRelease(QGraphicsScene& scene, QPointF press, QPointF release)
{
    QGraphicsSceneMouseEvent down(QEvent::GraphicsSceneMousePress);

    down.setScenePos(press);
    down.setButton(Qt::LeftButton);
    down.setButtons(Qt::LeftButton);

    QCoreApplication::sendEvent(&scene, &down);

    QGraphicsSceneMouseEvent up(QEvent::GraphicsSceneMouseRelease);

    up.setScenePos(release);
    up.setButton(Qt::LeftButton);

    QCoreApplication::sendEvent(&scene, &up);
}

void hoverAt(QGraphicsScene& scene, QPointF where)
{
    QGraphicsSceneHoverEvent hover(QEvent::GraphicsSceneHoverMove);

    hover.setScenePos(where);

    QCoreApplication::sendEvent(&scene, &hover);
}

// A button in a scene of its own, at the origin.
struct LoneButton
{
    QGraphicsScene scene;
    TableButtonItem* button = new TableButtonItem(icons::Icon::RoundHistory,
                                                  QStringLiteral("Round history"), nullptr);
    int clicks = 0;

    LoneButton()
    {
        scene.addItem(button);

        QObject::connect(button, &TableButtonItem::clicked, [this] { clicks++; });
    }

    QPointF middle() const { return QRectF(QPointF(), button->size()).center(); }
};

// A corner panel's own rect in table space: the panel as drawn, without the
// shadow round it. Every corner panel has its top-left at its origin.
template<typename Panel>
QRectF inScene(const Panel& panel)
{
    return panel.mapRectToScene(QRectF(QPointF(), panel.size()));
}

// And where that lands in the view's viewport, in pixels.
template<typename Panel>
QRectF onScreen(const TableView& view, const Panel& panel)
{
    return view.viewportTransform().mapRect(inScene(panel));
}

// A table of `seats`, you at the bottom, mid-play, with a trump: the scoreboard
// at its tallest for that many rows.
GameSnapshot tableOf(unsigned int seats)
{
    using romanian_whist::Card;
    using romanian_whist::Rank;
    using romanian_whist::Suit;

    GameSnapshot snapshot = fullTable();

    snapshot.seats.resize(seats);
    snapshot.betsPlaced = seats;
    snapshot.hasTrump = true;
    snapshot.trump = Card(Rank::Queen, Suit::Clubs);

    for(unsigned int i = 0; i < seats; i++)
        snapshot.seats[i].bidOrder = i + 1;

    snapshot.table.clear();

    return snapshot;
}

// The same table with the scoreboard at its widest: every name as long as New Game allows, in the
// widest capital. Only the names widen it, as its number columns are at their widest whatever the
// scores are, and they take it to the panel's cap, past which they are elided.
GameSnapshot widestTableOf(unsigned int seats)
{
    GameSnapshot snapshot = tableOf(seats);

    for(unsigned int i = 0; i < seats; i++)
        snapshot.seats[i].name = std::string(newgame::MaximumNameLength - 1, 'W')
                               + std::to_string(i);

    return snapshot;
}

// Windows of every shape: the screenshot size, a laptop, the size the suite plays
// at, an ultra-wide, and one taller than it is wide.
const QSize shapes[] = { QSize(1920, 1080), QSize(1440, 900), QSize(1000, 700), QSize(2560, 1080),
                         QSize(800, 1200) };

}

TEST_CASE("A button is as wide as its icon and its label", "[hud]")
{
    // .panel.btn: a border of 1 and padding of 22 either side, the 24-unit icon and
    // 12 after it, then the label in the heading face at 21. 76 tall, border included.
    QFont label = fonts::heading();
    label.setPixelSize(tablebutton::labelSize);

    for(const char* text : { "Round history", "Last trick" })
    {
        INFO(text);

        const QSizeF size = tablebutton::sizeFor(QString::fromUtf8(text));
        const qreal advance = QFontMetricsF(label).horizontalAdvance(QString::fromUtf8(text));

        REQUIRE(size.height() == tablebutton::height);
        REQUIRE(std::abs(size.width() - (82.0 + advance)) < 1e-9);
    }
}

TEST_CASE("A disabled button takes no click and does not light up", "[hud]")
{
    // A control that looked live and did nothing would be a defect of its own.
    LoneButton lone;

    lone.button->setEnabled(false);

    hoverAt(lone.scene, lone.middle());
    pressAndRelease(lone.scene, lone.middle(), lone.middle());

    REQUIRE_FALSE(lone.button->isHovered());
    REQUIRE(lone.clicks == 0);
}

// The button is drawn over the table, so a press or a hover that went through it would reach a
// seat or a card in your hand.
TEST_CASE("A disabled button keeps the cursor and the click from what lies beneath", "[hud]")
{
    // What lies beneath: something that takes both, and counts them.
    struct Beneath : QGraphicsRectItem
    {
        int presses = 0;
        int hovers = 0;

        explicit Beneath(const QRectF& rect) : QGraphicsRectItem(rect)
        {
            setAcceptHoverEvents(true);
            setAcceptedMouseButtons(Qt::LeftButton);
        }

        void mousePressEvent(QGraphicsSceneMouseEvent* event) override
        {
            presses++;
            event->accept();
        }

        void hoverEnterEvent(QGraphicsSceneHoverEvent*) override { hovers++; }
        void hoverMoveEvent(QGraphicsSceneHoverEvent*) override { hovers++; }
    };

    LoneButton lone;

    Beneath* beneath = new Beneath(QRectF(QPointF(), lone.button->size()));
    beneath->setZValue(lone.button->zValue() - 1.0);
    lone.scene.addItem(beneath);

    // Enabled, then disabled: the switch is what runs the item's change handler.
    lone.button->setEnabled(false);

    hoverAt(lone.scene, lone.middle());
    pressAndRelease(lone.scene, lone.middle(), lone.middle());

    REQUIRE(beneath->presses == 0);
    REQUIRE(beneath->hovers == 0);
    REQUIRE_FALSE(lone.button->isHovered());
    REQUIRE(lone.clicks == 0);
}

TEST_CASE("An enabled button lights up under the cursor and is clicked", "[hud]")
{
    LoneButton lone;

    hoverAt(lone.scene, lone.middle());
    REQUIRE(lone.button->isHovered());

    pressAndRelease(lone.scene, lone.middle(), lone.middle());
    REQUIRE(lone.clicks == 1);

    // Off it, it goes out again.
    hoverAt(lone.scene, QPointF(-200.0, -200.0));
    REQUIRE_FALSE(lone.button->isHovered());
}

TEST_CASE("A press let go off the button is not a click", "[hud]")
{
    // As any button: the player who presses and thinks better of it drags away.
    LoneButton lone;

    pressAndRelease(lone.scene, lone.middle(), QPointF(-200.0, -200.0));

    REQUIRE(lone.clicks == 0);
}

TEST_CASE("Disabling a lit button puts it out", "[hud]")
{
    LoneButton lone;

    hoverAt(lone.scene, lone.middle());
    REQUIRE(lone.button->isHovered());

    lone.button->setEnabled(false);

    REQUIRE_FALSE(lone.button->isHovered());
}

TEST_CASE("A lit button is a different picture and the same size", "[hud]")
{
    // The hover redraws it - and the bounding rect does not move, so the scene is
    // not re-indexed every time the cursor crosses it.
    LoneButton lone;

    const QRectF bounds = lone.button->boundingRect();
    const QImage before = [&]
    {
        QImage image(400, 200, QImage::Format_ARGB32_Premultiplied);
        image.fill(Qt::transparent);
        QPainter painter(&image);
        lone.scene.render(&painter, QRectF(), QRectF(-50.0, -50.0, 400.0, 200.0));
        return image;
    }();

    hoverAt(lone.scene, lone.middle());

    QImage after(400, 200, QImage::Format_ARGB32_Premultiplied);
    after.fill(Qt::transparent);
    {
        QPainter painter(&after);
        lone.scene.render(&painter, QRectF(), QRectF(-50.0, -50.0, 400.0, 200.0));
    }

    REQUIRE(lone.button->boundingRect() == bounds);
    REQUIRE(after != before);
}

TEST_CASE("The corner panels wait for a view and a game", "[hud]")
{
    const auto snapshot = std::make_shared<const GameSnapshot>(fullTable());

    // A scene drawn with no view has no corners to pin to.
    TableScene unseen;
    unseen.setSnapshot(snapshot);

    REQUIRE_FALSE(unseen.historyButton()->isVisible());
    REQUIRE_FALSE(unseen.lastTrickButton()->isVisible());

    // A view with no game yet: the table, and nothing in its corners.
    TableScene scene;
    TableView view(&scene);

    view.resize(1000, 700);
    view.show();
    QCoreApplication::processEvents();

    REQUIRE_FALSE(scene.historyButton()->isVisible());

    scene.setSnapshot(snapshot);

    REQUIRE(scene.historyButton()->isVisible());
    REQUIRE(scene.lastTrickButton()->isVisible());
}

TEST_CASE("The corner buttons are live once a game is on the table", "[hud]")
{
    // Pinned in a view over a game, each lights and clicks where it is drawn, through the scene as
    // a player's click goes.
    TableScene scene;
    scene.setTheme(Theme::dark());
    scene.setSnapshot(std::make_shared<const GameSnapshot>(fullTable()));

    TableView view(&scene);
    view.resize(1440, 900);
    view.show();
    QCoreApplication::processEvents();

    for(TableButtonItem* button : { scene.historyButton(), scene.lastTrickButton() })
    {
        INFO(button->label().toStdString());

        REQUIRE(button->isVisible());
        REQUIRE(button->isEnabled());

        int clicks = 0;
        QObject::connect(button, &TableButtonItem::clicked, [&clicks] { clicks++; });

        const QPointF middle = inScene(*button).center();

        hoverAt(scene, middle);
        REQUIRE(button->isHovered());

        pressAndRelease(scene, middle, middle);
        REQUIRE(clicks == 1);

        hoverAt(scene, QPointF(768.0, 512.0));
    }
}

// A window dragged from a 1x screen to a 2x one repaints at the new ratio, and everything on the
// scoreboard has to be drawn again at it. The scoreboard's picture is keyed on the ratio it is
// painted at, so this holds it to that.
TEST_CASE("The scoreboard is drawn again at a new pixel ratio and not otherwise", "[hud]")
{
    QGraphicsScene scene;

    auto* board = new ScoreboardItem(nullptr);
    board->setSnapshot(tableOf(4), Theme::dark());
    board->setScale(tablespace::hudScale);
    scene.addItem(board);

    const QRectF source = board->mapRectToScene(QRectF(QPointF(), board->size()));

    const auto renderAt = [&](qreal ratio)
    {
        QImage image((source.size() * ratio).toSize(), QImage::Format_ARGB32_Premultiplied);
        image.setDevicePixelRatio(ratio);
        image.fill(Qt::transparent);

        QPainter painter(&image);
        scene.render(&painter, QRectF(QPointF(), source.size()), source);
        painter.end();

        return image;
    };

    renderAt(1.0);
    const std::size_t first = board->compositions();

    REQUIRE(first >= 1);

    // The same ratio again: nothing to compose.
    renderAt(1.0);
    REQUIRE(board->compositions() == first);

    // Another screen: the picture at the new ratio.
    renderAt(2.0);
    REQUIRE(board->compositions() == first + 1);

    // And back again, the memo holding one ratio at a time.
    renderAt(1.0);
    REQUIRE(board->compositions() == first + 2);
}

// Eight pixels in from the window's left and top edges, whatever its shape: the mock-up's fit()
// recomputes them on every resize, so the buttons' place in table space changes with the window
// while the table's does not.
TEST_CASE("The corner buttons stay eight pixels in from the top-left corner", "[hud]")
{
    TableScene scene;
    scene.setTheme(Theme::dark());
    scene.setSnapshot(std::make_shared<const GameSnapshot>(fullTable()));

    TableView view(&scene);
    view.show();

    for(const QSize& size : shapes)
    {
        INFO("window " << size.width() << "x" << size.height());

        view.resize(size);
        QCoreApplication::processEvents();

        const qreal scale = view.transform().m11();
        const QRectF history = onScreen(view, *scene.historyButton());
        const QRectF last = onScreen(view, *scene.lastTrickButton());

        REQUIRE(std::abs(history.left() - tablespace::hudInset) < 1e-6);
        REQUIRE(std::abs(history.top() - tablespace::hudInset) < 1e-6);

        // Side by side, 14 table units apart, tops level.
        REQUIRE(std::abs(last.left() - (history.right() + tablespace::buttonGap * scale)) < 1e-6);
        REQUIRE(std::abs(last.top() - history.top()) < 1e-6);

        // At the table's own scale: 76 units tall.
        REQUIRE(std::abs(history.height() - tablebutton::height * scale) < 1e-6);
    }
}

TEST_CASE("The round panel stays eight pixels in from the top-right corner", "[hud]")
{
    TableScene scene;
    scene.setTheme(Theme::dark());
    scene.setSnapshot(std::make_shared<const GameSnapshot>(fullTable()));

    TableView view(&scene);
    view.show();

    for(const QSize& size : shapes)
    {
        INFO("window " << size.width() << "x" << size.height());

        view.resize(size);
        QCoreApplication::processEvents();

        const qreal scale = view.transform().m11();
        const RoundPanelItem& panel = *scene.roundPanelItem();
        const QRectF placed = onScreen(view, panel);

        // Placed by its right edge, as wide as its widest line.
        REQUIRE(panel.isVisible());
        REQUIRE(std::abs(placed.right() - (view.viewport()->width() - tablespace::hudInset))
                < 1e-6);
        REQUIRE(std::abs(placed.top() - tablespace::hudInset) < 1e-6);

        // Drawn 1.2 times the table, as page.html's .score is.
        REQUIRE(std::abs(placed.width() - panel.size().width() * tablespace::hudScale * scale)
                < 1e-6);
    }
}

// The round panel is pinned by its right edge and its width follows the language, so the scene
// re-places the corner panels after the panel takes each snapshot (relayout()): placed before, one
// that widened would reach past the window's edge, and one that narrowed would leave a gap.
TEST_CASE("The round panel keeps its right edge on the corner as its width changes", "[hud]")
{
    TableScene scene;
    scene.setTheme(Theme::dark());
    scene.setSnapshot(std::make_shared<const GameSnapshot>(fullTable()));

    TableView view(&scene);
    view.resize(1920, 1080);
    view.show();
    QCoreApplication::processEvents();

    const auto rightEdge = [&]
    {
        return onScreen(view, *scene.roundPanelItem()).right();
    };

    const qreal corner = view.viewport()->width() - tablespace::hudInset;
    const qreal english = scene.roundPanelItem()->size().width();

    REQUIRE(std::abs(rightEdge() - corner) < 1e-6);

    // Another width in Romanian, and still on the corner.
    {
        const RomanianTranslation romanian;

        scene.setSnapshot(std::make_shared<const GameSnapshot>(fullTable()));
        REQUIRE(scene.roundPanelItem()->size().width() != Catch::Approx(english));
        REQUIRE(std::abs(rightEdge() - corner) < 1e-6);
    }

    // English again: its own width, and still on the corner.
    scene.setSnapshot(std::make_shared<const GameSnapshot>(fullTable()));
    REQUIRE(scene.roundPanelItem()->size().width() == Catch::Approx(english));
    REQUIRE(std::abs(rightEdge() - corner) < 1e-6);
}

// In table space, so the same place in every window: its right edge this far left of the widest
// hand, its bottom level with your panel's. A prompt does not move it.
TEST_CASE("The trick panel stands left of your hand, level with your panel", "[hud]")
{
    TableScene scene;
    scene.setTheme(Theme::dark());
    scene.setSnapshot(std::make_shared<const GameSnapshot>(fullTable()));

    TableView view(&scene);
    view.show();

    const QRectF fan = handitem::fanBounds(handitem::mostCards);

    const auto placedRight = [&]
    {
        const TrickPanelItem& panel = *scene.trickPanelItem();
        const QRectF placed = inScene(panel);

        REQUIRE(panel.isVisible());
        REQUIRE(placed.right() == Catch::Approx(fan.left() - tablespace::besideHand));
        REQUIRE(placed.bottom() == Catch::Approx(tablespace::bottomPanel.bottom()));

        // 264 units, drawn 1.2 times the table, as page.html's .trickinfo is.
        REQUIRE(placed.width() == Catch::Approx(trickpanel::width * tablespace::hudScale));
    };

    for(const QSize& size : shapes)
    {
        INFO("window " << size.width() << "x" << size.height());

        view.resize(size);
        QCoreApplication::processEvents();

        placedRight();
    }

    PlayPrompt prompt;
    prompt.promptId = 7;
    prompt.entries.push_back(HandEntry{
        romanian_whist::Card(romanian_whist::Rank::Ace, romanian_whist::Suit::Spades), true });

    scene.trickPanelItem()->setPrompt(prompt);
    placedRight();

    scene.trickPanelItem()->clearPrompt();
    placedRight();
}

// Its left edge this far right of the widest hand and its bottom level with your panel's, whatever
// its size: it grows right with the names and up with the seats.
TEST_CASE("The scoreboard stands right of your hand as it grows", "[hud]")
{
    TableScene scene;
    scene.setTheme(Theme::dark());
    scene.setSnapshot(std::make_shared<const GameSnapshot>(tableOf(3)));

    TableView view(&scene);
    view.resize(1920, 1080);
    view.show();
    QCoreApplication::processEvents();

    const QRectF fan = handitem::fanBounds(handitem::mostCards);
    const QSizeF small = scene.scoreboardItem()->size();

    const auto placedRight = [&]
    {
        const QRectF placed = inScene(*scene.scoreboardItem());

        REQUIRE(scene.scoreboardItem()->isVisible());
        REQUIRE(placed.left() == Catch::Approx(fan.right() + tablespace::besideHand));
        REQUIRE(placed.bottom() == Catch::Approx(tablespace::bottomPanel.bottom()));
    };

    placedRight();

    // Six seats with long names: wider and taller, and in the same place.
    scene.setSnapshot(std::make_shared<const GameSnapshot>(widestTableOf(6)));
    REQUIRE(scene.scoreboardItem()->size().width() > small.width());
    REQUIRE(scene.scoreboardItem()->size().height() > small.height());
    placedRight();

    // Three short ones again.
    scene.setSnapshot(std::make_shared<const GameSnapshot>(tableOf(3)));
    REQUIRE(scene.scoreboardItem()->size() == small);
    placedRight();
}

// Every panel inside the window and clear of every seat, for 3 to 6 players at each
// of `windows`, on the table `tableFor` lays; the two beside your hand clear of it at
// its widest and of your panel too. The scoreboard no wider than the mock-up's 236.
namespace
{
void requireCornersClear(GameSnapshot (*tableFor)(unsigned int), const std::vector<QSize>& windows)
{
    for(unsigned int seats = 3; seats <= 6; seats++)
    {
        TableScene scene;
        scene.setTheme(Theme::dark());
        scene.setSnapshot(std::make_shared<const GameSnapshot>(tableFor(seats)));

        REQUIRE(scene.scoreboardItem()->size().width() <= scoreboard::mockupWidth + 1e-6);

        TableView view(&scene);
        view.show();

        for(const QSize& window : windows)
        {
            INFO(seats << " seats, window " << window.width() << "x" << window.height());

            view.resize(window);
            QCoreApplication::processEvents();

            const QRectF viewport(QPointF(), QSizeF(view.viewport()->size()));

            const std::vector<QRectF> corners = { inScene(*scene.roundPanelItem()),
                                                  inScene(*scene.historyButton()),
                                                  inScene(*scene.lastTrickButton()) };
            const std::vector<QRectF> besideHand = { inScene(*scene.trickPanelItem()),
                                                     inScene(*scene.scoreboardItem()) };

            std::vector<QRectF> every = corners;
            every.insert(every.end(), besideHand.begin(), besideHand.end());

            for(std::size_t i = 0; i < every.size(); i++)
            {
                INFO("panel " << i);

                REQUIRE(viewport.contains(view.viewportTransform().mapRect(every[i])));

                for(unsigned int seat = 0; seat < seats; seat++)
                {
                    INFO("seat " << seat);

                    REQUIRE_FALSE(every[i].intersects(seatlayout::panelRect(seats, 0, seat)));
                }

                for(std::size_t j = i + 1; j < every.size(); j++)
                    REQUIRE_FALSE(every[i].intersects(every[j]));
            }

            for(const QRectF& panel : besideHand)
            {
                REQUIRE_FALSE(panel.intersects(handitem::fanBounds(handitem::mostCards)));
                REQUIRE_FALSE(panel.intersects(tablespace::bottomPanel));
            }
        }
    }
}
}

// At the window sizes people play at, no panel covers a seat or is cut off. Each is a bare view as
// large as the window, a little stricter than the real one, which loses height to the menu bar.
// 3840 x 2880 is where the round panel comes closest to the top-right seat.
TEST_CASE("The corner panels sit inside the window and clear of every seat", "[hud]")
{
    // The scoreboard at its widest (widestTableOf(), its 236 cap), growing towards the seat on your
    // right.
    {
        TableScene scene;
        scene.setTheme(Theme::dark());
        scene.setSnapshot(std::make_shared<const GameSnapshot>(widestTableOf(3)));

        REQUIRE(scene.scoreboardItem()->size().width() == Catch::Approx(scoreboard::mockupWidth));
    }

    requireCornersClear(&widestTableOf,
                        { QSize(1920, 1080), QSize(1920, 1200), QSize(1440, 900), QSize(1024, 768),
                          QSize(1280, 1024), QSize(2560, 1440), QSize(3840, 2880) });
}

// Ordinary names, in Romanian, whose words set the round panel's width and the trick panel's
// lines.
TEST_CASE("In Romanian the corner panels clear every seat too", "[hud]")
{
    const RomanianTranslation romanian;

    requireCornersClear(&tableOf, { QSize(1920, 1080), QSize(1024, 768), QSize(1280, 1024),
                                    QSize(1600, 1200), QSize(2048, 1536) });
}

// page.html's .btn: `cursor: pointer` while a click would do something.
TEST_CASE("A corner button points only while it can be pressed", "[hud]")
{
    LoneButton lone;

    REQUIRE(lone.button->hasCursor());
    REQUIRE(lone.button->cursor().shape() == Qt::PointingHandCursor);

    lone.button->setEnabled(false);
    REQUIRE(lone.button->cursor().shape() == Qt::ArrowCursor);

    lone.button->setEnabled(true);
    REQUIRE(lone.button->cursor().shape() == Qt::PointingHandCursor);
}
