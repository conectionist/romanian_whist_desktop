#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include "RomanianTranslation.h"
#include "TableFixtures.h"

#include "engine/Prompts.h"
#include "paint/Fonts.h"
#include "paint/Icons.h"
#include "paint/Theme.h"
#include "table/PanelTabItem.h"
#include "table/RoundPanelItem.h"
#include "table/ScoreboardItem.h"
#include "table/TableButtonItem.h"
#include "table/TableLayout.h"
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
#include <QSizeF>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <memory>
#include <string>
#include <vector>

// The panels round the table: the buttons and the round panel in the window's top corners, the
// trick panel and the scoreboard at its edges, where the layout puts them. Their place has a right
// answer, and so does what a button does with the cursor and a click; their look is checked by eye.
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

// Windows of every shape from the least up: the screenshot size, a laptop, the least, an
// ultra-wide, and one taller than it is wide.
const QSize shapes[] = { QSize(1920, 1080), QSize(1440, 900), QSize(1366, 640), QSize(2560, 1080),
                         QSize(1366, 1300) };

// The view at `size`, its resize settled, so that the layout is not a drag's.
void fit(TableView& view, QSize size)
{
    view.resize(size);
    QCoreApplication::processEvents();
    view.finishResize();
}

// The same rect, edge by edge, up to rounding.
void requireSame(const QRectF& drawn, const QRectF& laid)
{
    INFO("drawn " << drawn.x() << ", " << drawn.y() << ", " << drawn.width() << " x "
                  << drawn.height() << "; laid out " << laid.x() << ", " << laid.y() << ", "
                  << laid.width() << " x " << laid.height());

    REQUIRE(std::abs(drawn.left() - laid.left()) < 1e-6);
    REQUIRE(std::abs(drawn.top() - laid.top()) < 1e-6);
    REQUIRE(std::abs(drawn.right() - laid.right()) < 1e-6);
    REQUIRE(std::abs(drawn.bottom() - laid.bottom()) < 1e-6);
}

// `drawn` inside `laid`, up to rounding: a panel smaller than the room kept for it.
void requireWithin(const QRectF& drawn, const QRectF& laid)
{
    INFO("drawn " << drawn.x() << ", " << drawn.y() << ", " << drawn.width() << " x "
                  << drawn.height() << "; laid out " << laid.x() << ", " << laid.y() << ", "
                  << laid.width() << " x " << laid.height());

    REQUIRE(laid.adjusted(-1e-6, -1e-6, 1e-6, 1e-6).contains(drawn));
}

bool apart(const QRectF& a, const QRectF& b)
{
    return a.right() <= b.left() + 1e-6 || b.right() <= a.left() + 1e-6
        || a.bottom() <= b.top() + 1e-6 || b.bottom() <= a.top() + 1e-6;
}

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

// Eight pixels in from the window's left and top edges, whatever its shape, where the layout puts
// them: the table's place in table space stays and theirs changes with the window.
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

        fit(view, size);

        const tablelayout::Layout& layout = *scene.layout();
        const QRectF history = onScreen(view, *scene.historyButton());
        const QRectF last = onScreen(view, *scene.lastTrickButton());

        requireSame(history, layout.history);
        requireSame(last, layout.lastTrick);

        REQUIRE(std::abs(history.left() - tablelayout::inset) < 1e-6);
        REQUIRE(std::abs(history.top() - tablelayout::inset) < 1e-6);

        // Side by side, 14 of their units apart, tops level.
        REQUIRE(std::abs(last.left()
                         - (history.right() + tablespace::buttonGap * layout.scales.button))
                < 1e-6);
        REQUIRE(std::abs(last.top() - history.top()) < 1e-6);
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

        fit(view, size);

        const tablelayout::Layout& layout = *scene.layout();
        const RoundPanelItem& panel = *scene.roundPanelItem();
        const QRectF placed = onScreen(view, panel);

        // Placed by its right edge, as wide as its widest line, at the layout's scale.
        REQUIRE(panel.isVisible());
        REQUIRE(std::abs(placed.right() - (view.viewport()->width() - tablelayout::inset)) < 1e-6);
        REQUIRE(std::abs(placed.top() - tablelayout::inset) < 1e-6);
        REQUIRE(std::abs(placed.width() - panel.size().width() * layout.scales.round) < 1e-6);

        // Inside the room the layout keeps for it.
        requireWithin(placed, layout.round);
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

    const qreal corner = view.viewport()->width() - tablelayout::inset;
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

// Eight pixels in from the window's left edge, its middle where the layout puts it, whatever it
// says: a prompt, which comes between snapshots, does not move it. Hidden where the layout has no
// room for it.
TEST_CASE("The trick panel stands at the window's left edge", "[hud]")
{
    TableScene scene;
    scene.setTheme(Theme::dark());
    scene.setSnapshot(std::make_shared<const GameSnapshot>(fullTable()));

    TableView view(&scene);
    view.show();

    const auto placedLeft = [&]
    {
        const tablelayout::Layout& layout = *scene.layout();
        const TrickPanelItem& panel = *scene.trickPanelItem();

        REQUIRE(panel.isVisible() == layout.trickShown);

        const QRectF placed = onScreen(view, panel);

        if(layout.trickShown)
        {
            REQUIRE(std::abs(placed.left() - tablelayout::inset) < 1e-6);
            REQUIRE(std::abs(placed.center().y() - layout.trick.center().y()) < 1e-6);
            REQUIRE(std::abs(placed.width() - trickpanel::width * layout.scales.trick) < 1e-6);
            requireWithin(placed, layout.trick);
        }

        return placed;
    };

    for(const QSize& size : shapes)
    {
        INFO("window " << size.width() << "x" << size.height());

        fit(view, size);
        placedLeft();
    }

    fit(view, QSize(1920, 1080));
    REQUIRE(scene.layout()->trickShown);

    const QRectF before = placedLeft();

    PlayPrompt prompt;
    prompt.promptId = 7;
    prompt.entries.push_back(HandEntry{
        romanian_whist::Card(romanian_whist::Rank::Ace, romanian_whist::Suit::Spades), true });
    prompt.entries.push_back(HandEntry{
        romanian_whist::Card(romanian_whist::Rank::Two, romanian_whist::Suit::Hearts), false });

    scene.trickPanelItem()->setPrompt(prompt);

    // The premise: the panel says something else.
    REQUIRE_FALSE(scene.trickPanelItem()->fields().prompt.empty());
    placedLeft();

    scene.trickPanelItem()->clearPrompt();
    REQUIRE(placedLeft() == before);
}

// Eight pixels in from the window's right edge and its middle where the layout puts it, whatever
// its size: it grows left with the names and up and down with the seats.
TEST_CASE("The scoreboard stands at the window's right edge as it grows", "[hud]")
{
    TableScene scene;
    scene.setTheme(Theme::dark());
    scene.setSnapshot(std::make_shared<const GameSnapshot>(tableOf(3)));

    TableView view(&scene);
    view.show();
    fit(view, QSize(1920, 1080));

    const QSizeF small = scene.scoreboardItem()->sizeWhen(false);

    const auto placedRight = [&]
    {
        const tablelayout::Layout& layout = *scene.layout();
        const QRectF placed = onScreen(view, *scene.scoreboardItem());

        REQUIRE(scene.scoreboardItem()->isVisible());
        REQUIRE(scene.scoreboardItem()->isFolded() == !layout.scoresOpen);
        REQUIRE(std::abs(placed.right() - (view.viewport()->width() - tablelayout::inset)) < 1e-6);
        REQUIRE(std::abs(placed.center().y() - layout.scores.center().y()) < 1e-6);
        requireWithin(placed, layout.scores);
    };

    placedRight();

    // Six seats with long names: wider and taller, and in the same place.
    scene.setSnapshot(std::make_shared<const GameSnapshot>(widestTableOf(6)));
    REQUIRE(scene.scoreboardItem()->sizeWhen(false).width() > small.width());
    REQUIRE(scene.scoreboardItem()->sizeWhen(false).height() > small.height());
    placedRight();

    // Three short ones again.
    scene.setSnapshot(std::make_shared<const GameSnapshot>(tableOf(3)));
    REQUIRE(scene.scoreboardItem()->sizeWhen(false) == small);
    placedRight();
}

// Every panel where the layout put it, in the window and clear of the seats, your hand and each
// other, for 2 to 6 players at each of `windows`, on `tableFor`'s table; a tab overlaps its own
// panel, and your card your hand, on purpose. The scoreboard no wider than the mock-up's 236.
namespace
{
void requireCornersClear(GameSnapshot (*tableFor)(unsigned int), const std::vector<QSize>& windows)
{
    for(unsigned int seats = 2; seats <= 6; seats++)
    {
        TableScene scene;
        scene.setTheme(Theme::dark());
        scene.setSnapshot(std::make_shared<const GameSnapshot>(tableFor(seats)));

        REQUIRE(scene.scoreboardItem()->sizeWhen(false).width() <= scoreboard::mockupWidth + 1e-6);

        TableView view(&scene);
        view.show();

        for(const QSize& window : windows)
        {
            INFO(seats << " seats, window " << window.width() << "x" << window.height());

            fit(view, window);

            const tablelayout::Layout& layout = *scene.layout();
            REQUIRE(layout.fits);

            // Up to rounding: a hidden trick panel's tab lies flush with the window's edge.
            const QRectF viewport = QRectF(QPointF(), QSizeF(view.viewport()->size()))
                                        .adjusted(-1e-6, -1e-6, 1e-6, 1e-6);

            const QRectF scores = onScreen(view, *scene.scoreboardItem());
            const QRectF scoreTab = onScreen(view, *scene.scoreTabItem());
            const QRectF trickTab = onScreen(view, *scene.trickTabItem());

            requireWithin(onScreen(view, *scene.roundPanelItem()), layout.round);
            requireSame(onScreen(view, *scene.historyButton()), layout.history);
            requireSame(onScreen(view, *scene.lastTrickButton()), layout.lastTrick);
            requireWithin(scores, layout.scores);
            requireSame(scoreTab, layout.scoreTab);
            requireSame(trickTab, layout.trickTab);

            std::vector<QRectF> every = { onScreen(view, *scene.roundPanelItem()),
                                          onScreen(view, *scene.historyButton()),
                                          onScreen(view, *scene.lastTrickButton()),
                                          scores,
                                          scoreTab,
                                          trickTab };

            REQUIRE(scene.trickPanelItem()->isVisible() == layout.trickShown);

            if(layout.trickShown)
            {
                const QRectF trick = onScreen(view, *scene.trickPanelItem());

                requireWithin(trick, layout.trick);
                every.push_back(trick);
            }

            // The others' cards; yours lies over your hand.
            const std::vector<QRectF> others(layout.seats.begin() + 1, layout.seats.end());
            const std::size_t panels = every.size();

            every.insert(every.end(), others.begin(), others.end());
            every.push_back(layout.fan);

            for(std::size_t i = 0; i < every.size(); i++)
            {
                INFO("rect " << i << " of " << panels << " panels, " << others.size()
                             << " seats and your hand");

                REQUIRE(viewport.contains(every[i]));

                for(std::size_t j = std::max(i + 1, panels); j < every.size(); j++)
                {
                    INFO("against " << j);
                    REQUIRE(apart(every[i], every[j]));
                }

                for(std::size_t j = i + 1; j < panels; j++)
                {
                    const bool ownTab = (every[i] == scores && every[j] == scoreTab)
                                     || (every[i] == trickTab && j == panels - 1
                                         && layout.trickShown);

                    INFO("against " << j);

                    if(!ownTab)
                        REQUIRE(apart(every[i], every[j]));
                }
            }
        }
    }
}
}

// At the window sizes people play at, no panel covers a seat or is cut off, from the least window
// up. Each is a bare view as large as the window's table, which loses height to the menu bar.
TEST_CASE("The corner panels sit inside the window and clear of every seat", "[hud]")
{
    // The scoreboard at its widest (widestTableOf(), its 236 cap).
    {
        TableScene scene;
        scene.setTheme(Theme::dark());
        scene.setSnapshot(std::make_shared<const GameSnapshot>(widestTableOf(3)));

        REQUIRE(scene.scoreboardItem()->sizeWhen(false).width()
                == Catch::Approx(scoreboard::mockupWidth));
    }

    requireCornersClear(&widestTableOf, { QSize(1366, 640), QSize(1366, 722), QSize(1440, 810),
                                          QSize(1920, 1034), QSize(1920, 1154), QSize(2560, 1394),
                                          QSize(3840, 2114), QSize(1366, 1300), QSize(2400, 640) });
}

// Ordinary names, in Romanian, whose words set the round panel's width and the trick panel's
// lines.
TEST_CASE("In Romanian the corner panels clear every seat too", "[hud]")
{
    const RomanianTranslation romanian;

    requireCornersClear(&tableOf, { QSize(1366, 640), QSize(1920, 1034), QSize(1600, 1154),
                                    QSize(2048, 1490) });
}

// ---- the edge panels' tabs ----

// The scores fold to their names, bids and tricks at the tab's click, and stay folded in every
// window after it: the click is the player's choice for the rest of the session, whether or not
// the panel would fit open. The tab's arrow points the way the panel will move.
TEST_CASE("A tab folds the scores, and the choice holds as the window changes", "[hud]")
{
    TableScene scene;
    scene.setTheme(Theme::dark());
    scene.setSnapshot(std::make_shared<const GameSnapshot>(tableOf(4)));

    TableView view(&scene);
    view.show();
    fit(view, QSize(1920, 1080));

    PanelTabItem& tab = *scene.scoreTabItem();
    const ScoreboardItem& board = *scene.scoreboardItem();
    const qreal edge = view.viewport()->width() - tablelayout::inset;

    // Open where it fits, its arrow toward the window's edge, where it would fold to.
    REQUIRE(scene.layout()->scoresOpen);
    REQUIRE_FALSE(board.isFolded());
    REQUIRE(tab.isVisible());
    REQUIRE(tab.pointsRight());

    const qreal open = onScreen(view, board).width();
    const auto click = [&]
    {
        const QPointF middle = inScene(tab).center();
        pressAndRelease(scene, middle, middle);
    };

    click();

    REQUIRE_FALSE(scene.layout()->scoresOpen);
    REQUIRE(board.isFolded());
    REQUIRE(onScreen(view, board).width() < open);
    REQUIRE(std::abs(onScreen(view, board).right() - edge) < 1e-6);
    REQUIRE_FALSE(tab.pointsRight());

    // A window with room to spare: still folded, as the player left it.
    fit(view, QSize(2560, 1440));
    REQUIRE_FALSE(scene.layout()->scoresOpen);
    REQUIRE(board.isFolded());

    click();

    REQUIRE(scene.layout()->scoresOpen);
    REQUIRE_FALSE(board.isFolded());
    REQUIRE(tab.pointsRight());
}

// The trick panel hides to its tab at the window's left edge, and comes back at the next click.
TEST_CASE("A tab hides the trick panel and shows it again", "[hud]")
{
    TableScene scene;
    scene.setTheme(Theme::dark());
    scene.setSnapshot(std::make_shared<const GameSnapshot>(tableOf(4)));

    TableView view(&scene);
    view.show();
    fit(view, QSize(1920, 1080));

    PanelTabItem& tab = *scene.trickTabItem();
    const TrickPanelItem& panel = *scene.trickPanelItem();

    // Shown, its tab on its right edge, the arrow toward the window's edge.
    REQUIRE(scene.layout()->trickShown);
    REQUIRE(panel.isVisible());
    REQUIRE(onScreen(view, tab).left() < onScreen(view, panel).right());
    REQUIRE_FALSE(tab.pointsRight());

    const auto click = [&]
    {
        const QPointF middle = inScene(tab).center();
        pressAndRelease(scene, middle, middle);
    };

    click();

    REQUIRE_FALSE(scene.layout()->trickShown);
    REQUIRE_FALSE(panel.isVisible());
    REQUIRE(std::abs(onScreen(view, tab).left()) < 1e-6);
    REQUIRE(tab.pointsRight());

    click();

    REQUIRE(scene.layout()->trickShown);
    REQUIRE(panel.isVisible());
    REQUIRE_FALSE(tab.pointsRight());
}

// Dragging a window smaller folds what no longer fits. Dragging it back opens nothing while the
// drag goes on, so a panel does not flicker open and shut under the cursor; letting go does.
TEST_CASE("A drag may fold an edge panel but opens it again only once it ends", "[hud]")
{
    TableScene scene;
    scene.setTheme(Theme::dark());
    scene.setSnapshot(std::make_shared<const GameSnapshot>(tableOf(6)));

    TableView view(&scene);
    view.show();
    fit(view, QSize(1920, 1080));

    REQUIRE(scene.layout()->scoresOpen);
    REQUIRE(scene.layout()->trickShown);

    // Down to the least window and back, without letting go. Each step draws its frame, as a drag
    // does, but processes no events: on a slow machine the settle timer would fire in them, and
    // that ends the drag.
    view.resize(tablelayout::leastViewport);
    view.viewport()->grab();

    const bool folded = !scene.layout()->scoresOpen;
    const bool hidden = !scene.layout()->trickShown;

    // The premise: the least window has no room for one of them at least.
    REQUIRE((folded || hidden));

    view.resize(1920, 1080);
    view.viewport()->grab();

    // Still mid-drag, its pictures frozen.
    REQUIRE(view.isSettling());
    REQUIRE(scene.layout()->scoresOpen == !folded);
    REQUIRE(scene.layout()->trickShown == !hidden);

    view.finishResize();

    REQUIRE(scene.layout()->scoresOpen);
    REQUIRE(scene.layout()->trickShown);
    REQUIRE(scene.trickPanelItem()->isVisible());
    REQUIRE_FALSE(scene.scoreboardItem()->isFolded());
}

// The buttons' last form in a small window: the icon alone, the label in a tooltip.
TEST_CASE("A compact button is its icon alone, with its label as its tooltip", "[hud]")
{
    LoneButton lone;

    const QSizeF full = lone.button->size();
    REQUIRE(lone.button->toolTip().isEmpty());

    lone.button->setCompact(true);

    REQUIRE(lone.button->size() == tablelayout::iconButton);
    REQUIRE(lone.button->size().width() < full.width());
    REQUIRE(lone.button->toolTip() == lone.button->label());

    // And it still clicks.
    pressAndRelease(lone.scene, lone.middle(), lone.middle());
    REQUIRE(lone.clicks == 1);

    lone.button->setCompact(false);

    REQUIRE(lone.button->size() == full);
    REQUIRE(lone.button->toolTip().isEmpty());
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
