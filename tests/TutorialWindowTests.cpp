#include <catch2/catch_test_macros.hpp>

#include "LessonDriving.h"
#include "MainWindow.h"
#include "WindowDriving.h"

#include "paint/Theme.h"
#include "table/BidStripItem.h"
#include "table/HandItem.h"
#include "table/Motion.h"
#include "table/OpenCardsItem.h"
#include "table/PanelTabItem.h"
#include "table/RoundPanelItem.h"
#include "table/ScoreboardItem.h"
#include "table/SeatItem.h"
#include "table/TableButtonItem.h"
#include "table/TableScene.h"
#include "table/TableSpace.h"
#include "table/TableView.h"
#include "tutorial/Coach.h"
#include "tutorial/TutorialDeal.h"
#include "ui/CoachLayer.h"
#include "ui/CoachTargets.h"
#include "ui/GameOverPanel.h"
#include "ui/GameTimer.h"
#include "ui/HistorySheet.h"
#include "ui/LastTrickSheet.h"
#include "ui/MenuBar.h"
#include "ui/NewGameDialog.h"
#include "ui/Overlay.h"
#include "ui/PauseOverlay.h"
#include "ui/RoundSheet.h"
#include "ui/RulesSheet.h"
#include "ui/SettingsSheet.h"

#include <QAction>
#include <QApplication>
#include <QCheckBox>
#include <QCoreApplication>
#include <QDialog>
#include <QGraphicsItem>
#include <QGraphicsSceneMouseEvent>
#include <QLabel>
#include <QPushButton>
#include <QSlider>
#include <QStackedWidget>
#include <QTest>
#include <QTimer>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

using namespace tutorial;

// The tutorial in the real window: the menu page's button, the stepped game under the coach's
// layer, and the one press each step asks for. Everything is done as a player does it, by a click
// or a key, and the presses that are wrong are made too, to see them refused.
namespace
{

using driving::pressRight;
using driving::pump;
using driving::pumpUntil;
using driving::requireChild;

// The window the lesson is taught in, at the least size the table is laid out for.
struct Taught
{
    Taught()
    {
        window.resize(1366, 686);
        window.show();
        window.activateWindow();
        REQUIRE(QTest::qWaitForWindowActive(&window));
        pump(50);

        scene = window.findChild<TableScene*>();
        REQUIRE(scene != nullptr);
    }

    // The lesson's own game, as the button starts it.
    void begin() { requireChild<QPushButton>(window, "tutorial")->click(); }

    [[nodiscard]] CoachLayer* layer() const { return driving::lessonLayer(window); }

    // The step on show, or 0 between steps and when there is no lesson.
    [[nodiscard]] int number() const
    {
        const CoachLayer* up = layer();
        return up && up->shownStep() ? up->shownStep()->number : 0;
    }

    [[nodiscard]] const Step* step() const
    {
        const CoachLayer* up = layer();
        return up ? up->shownStep() : nullptr;
    }

    bool waitFor(int target)
    {
        return pumpUntil(10000, [&] { return number() == target; });
    }

    // The next step after `from`, whichever it is; false if none came.
    bool waitPast(int from)
    {
        return pumpUntil(10000, [&]
        {
            if(scene->isMoving())
                CHECK(number() == 0);

            return number() > from;
        });
    }

    MainWindow window;
    TableScene* scene = nullptr;
};

QPushButton* shown(MainWindow& window, const char* name)
{
    for(QPushButton* button : window.findChildren<QPushButton*>(QString::fromLatin1(name)))
    {
        if(button->isVisible())
            return button;
    }

    return nullptr;
}

bool anySheetOpen(MainWindow& window)
{
    return requireChild<PauseOverlay>(window)->isVisible()
        || requireChild<SettingsSheet>(window)->isVisible()
        || requireChild<RulesSheet>(window)->isVisible()
        || requireChild<HistorySheet>(window)->isVisible()
        || QApplication::activeModalWidget() != nullptr;
}

// Every press the step on show does not ask for. None may change anything: the step stays, no
// sheet opens, no card or bid goes, and the lesson waits for the right press.
void pressWrong(Taught& lesson)
{
    const Step step = *lesson.step();
    MainWindow& window = lesson.window;

    // The digits, but for the one the step asks for.
    for(int digit = 0; digit <= 8; digit++)
    {
        const bool right = (step.ending == Ending::Bid && step.click.front().index == digit)
                        || (step.ending == Ending::Card && step.click.front().index + 1 == digit);

        if(!right)
            QTest::keyClick(&window, static_cast<Qt::Key>(Qt::Key_0 + digit));
    }

    // Esc, which is Pause outside the lesson, and the menu bar's keys.
    QTest::keyClick(&window, Qt::Key_Escape);

    for(const Qt::Key key :
        { Qt::Key_X, Qt::Key_S, Qt::Key_R, Qt::Key_N, Qt::Key_F, Qt::Key_G, Qt::Key_V })
        QTest::keyClick(&window, key, Qt::AltModifier);

    // A bid, and a card, that the step did not ask for.
    BidStripItem* strip = lesson.scene->bidStripItem();

    if(strip->isVisible())
    {
        for(unsigned int bet = 0; bet <= 3; bet++)
        {
            if(step.ending != Ending::Bid || step.click.front().index != static_cast<int>(bet))
                driving::clickBid(*strip, bet);
        }
    }

    HandItem* hand = lesson.scene->handItem();

    for(std::size_t slot = 0; slot < 8; slot++)
    {
        if(step.ending != Ending::Card || step.click.front().index != static_cast<int>(slot))
            hand->activate(slot);
    }

    // The buttons of the sheets and of the table, pressed straight, past the layer.
    if(step.ending != Ending::LastTrick)
        driving::clickCorner(lesson.scene->lastTrickButton());

    driving::clickCorner(lesson.scene->historyButton());

    const std::vector<std::pair<const char*, Ending>> buttons = {
        { "closeLastTrick", Ending::Close },    { "continueRound", Ending::Continue },
        { "roundHistory", Ending::Next },       { "gameOverHistory", Ending::Next },
        { "gameOverMainMenu", Ending::Finish }, { "playAgain", Ending::Finish },
    };

    for(const auto& [name, ending] : buttons)
    {
        QPushButton* button = shown(window, name);

        if(button && step.ending != ending)
            button->click();
        else if(button && ending == Ending::Next)
            button->click();
    }

    pump(30);
}

// What a player sees of a step: the bubble inside the window, kept off what is lit and readable,
// and the mouse taken everywhere but over the one click the step asks for.
void checkTheLayer(Taught& lesson)
{
    const CoachLayer* layer = lesson.layer();
    REQUIRE(layer != nullptr);

    const Step& step = *layer->shownStep();
    INFO("step " << step.number);

    const QRect bubble = layer->bubbleRect();
    CHECK(QRect(QPoint(), lesson.window.size()).adjusted(11, 11, -11, -11).contains(bubble));

    for(const QRect& lit : layer->litRects())
        CHECK_FALSE(bubble.intersects(lit.adjusted(-6, -6, 6, 6)));

    CHECK(layer->bodyPixels() >= 15);

    const QWidget& window = lesson.window;
    const QRegion click = layer->clickRegion();

    if(step.ending == Ending::Next)
        CHECK(click.isEmpty());
    else
        CHECK_FALSE(click.isEmpty());

    // Taken, but at the click itself.
    for(const QPoint at : { QPoint(4, 4), QPoint(window.width() - 4, window.height() - 4),
                            QPoint(window.width() / 2, 70) })
    {
        if(!click.contains(at))
            CHECK(window.childAt(at) == layer);
    }

    if(!click.isEmpty())
    {
        const QPoint middle = click.boundingRect().center();

        if(click.contains(middle))
            CHECK(window.childAt(middle) != layer);
    }
}

// The lesson played to its end by the right presses, with the wrong ones made first at every
// step. Returns the numbers of the steps seen.
std::vector<int> playToTheEnd(Taught& lesson, const char* finish, bool pressingWrong)
{
    std::vector<int> seen;

    REQUIRE(lesson.waitFor(1));

    for(;;)
    {
        const int number = lesson.number();
        REQUIRE(number != 0);
        seen.push_back(number);

        checkTheLayer(lesson);

        if(pressingWrong)
        {
            pressWrong(lesson);

            // Nothing moved on, and nothing opened that the step did not ask for.
            REQUIRE(lesson.number() == number);
            CHECK_FALSE(anySheetOpen(lesson.window));
        }

        const bool last = lesson.step()->ending == Ending::Finish;

        pressRight(lesson.window, finish);

        if(last)
            break;

        REQUIRE(lesson.waitPast(number));
    }

    return seen;
}

}

TEST_CASE(
    "The Tutorial button deals the lesson, with you at the bottom and the first bot at the top",
    "[tutorial][tutorial-window]")
{
    Taught lesson;
    lesson.begin();

    REQUIRE(lesson.waitFor(1));
    CHECK(requireChild<QStackedWidget>(lesson.window)->currentIndex() == 1);

    // Seats 0 to 3 are John, Carol, you and Bob: you are the bottom seat, John across from you.
    const auto centreOf = [&](std::size_t seat)
    {
        const SeatItem* item = lesson.scene->seatItem(seat);
        REQUIRE(item != nullptr);
        return item->mapRectToScene(item->layoutFor().panel).center();
    };

    CHECK(centreOf(0).y() < tablespace::centre.y());
    CHECK(centreOf(2).y() > tablespace::centre.y());
    CHECK(centreOf(1).x() > tablespace::centre.x());
    CHECK(centreOf(3).x() < tablespace::centre.x());

    // The others' cards lie open from the first round's deal, and yours do not.
    REQUIRE(lesson.waitFor(1));
    lesson.scene->setMotion(motion::Pace::Off);

    for(int number = 1; number < 7; number++)
    {
        pressRight(lesson.window, "playAgain");
        REQUIRE(lesson.waitPast(number));
    }

    CHECK(lesson.scene->openCardsItem(0)->isVisible());
    CHECK(lesson.scene->openCardsItem(1)->isVisible());
    CHECK(lesson.scene->openCardsItem(3)->isVisible());
    CHECK_FALSE(lesson.scene->openCardsItem(2)->isVisible());
    CHECK(lesson.scene->openCardsItem(3)->cards().size() == 3);
}

TEST_CASE("The whole tutorial is taught by the right presses, and the wrong ones are refused",
          "[tutorial][tutorial-window]")
{
    Taught lesson;
    lesson.begin();

    const std::vector<int> seen = playToTheEnd(lesson, "gameOverMainMenu", true);

    // Every step once, in order.
    REQUIRE(seen.size() == 45);

    for(std::size_t i = 0; i < seen.size(); i++)
        CHECK(seen[i] == static_cast<int>(i) + 1);

    // Main menu, the way out: the window is the menu page's again, with its menus.
    pumpUntil(5000,
              [&] { return requireChild<QStackedWidget>(lesson.window)->currentIndex() == 0; });
    CHECK(requireChild<QStackedWidget>(lesson.window)->currentIndex() == 0);

    pump(50);
    CHECK(lesson.layer() == nullptr);
    CHECK(requireChild<QAction>(lesson.window, "settingsAction")->isEnabled());
}

TEST_CASE("A fixed deal gives the lesson the same face every time", "[tutorial][tutorial-window]")
{
    constexpr std::uint32_t seed = 4242;

    const GameDeal expected = tutorial::buildDeal(newgame::defaults().human.gender, seed);
    const std::string face = expected.profiles.at(tutorial::kHumanSeat).avatar;
    REQUIRE_FALSE(face.empty());

    for(int run = 0; run < 2; run++)
    {
        Taught lesson;
        driving::fixTheFace(lesson.window, seed);
        lesson.begin();

        REQUIRE(lesson.waitFor(1));

        const std::shared_ptr<const GameSnapshot> snapshot = lesson.scene->lastSnapshot();
        REQUIRE(snapshot != nullptr);
        CHECK(snapshot->seats.at(tutorial::kHumanSeat).avatar == face);
    }
}

TEST_CASE("The ring on a card of your hand stops where your player card begins",
          "[tutorial][tutorial-window]")
{
    Taught lesson;
    lesson.begin();

    const auto* view = lesson.window.findChild<TableView*>();
    REQUIRE(view != nullptr);

    for(const int number : { 19, 27, 34 })
    {
        CAPTURE(number);
        driving::playLessonTo(lesson.window, number);
        REQUIRE(lesson.number() == number);
        pump(150);

        const SeatItem* you = lesson.scene->seatItem(tutorial::kHumanSeat);
        const HandItem* hand = lesson.scene->handItem();
        REQUIRE(you != nullptr);
        REQUIRE(hand != nullptr);

        const QRect panel = view->mapFromScene(you->mapRectToScene(you->layoutFor().panel))
                                .boundingRect()
                                .translated(view->viewport()->mapTo(&lesson.window, QPoint()));

        // The cards do reach down behind the panel, so the ring has something to keep off.
        QRectF cards;

        for(std::size_t slot = 0; !hand->slotShape(slot).isEmpty(); slot++)
            cards |= hand->slotShape(slot).boundingRect();

        const QRect whole = view->mapFromScene(cards).boundingRect().translated(
            view->viewport()->mapTo(&lesson.window, QPoint()));
        REQUIRE(whole.bottom() > panel.top());

        const std::vector<QRect>& rings = lesson.layer()->ringedRects();
        REQUIRE_FALSE(rings.empty());

        for(const QRect& ring : rings)
            CHECK(ring.bottom() < panel.top());
    }
}

TEST_CASE("Over a sheet the bubble keeps off the sheet and the dim is lighter",
          "[tutorial][tutorial-window]")
{
    Taught lesson;
    lesson.begin();

    REQUIRE(lesson.waitFor(1));
    lesson.scene->setMotion(motion::Pace::Off);

    const QColor scrim = Theme::dark().table.scrim;

    for(int number = 36; number <= 45; number++)
    {
        // In a full game is on the table, the round's sheet being gone.
        if(number == 41)
            continue;

        CAPTURE(number);
        driving::playLessonTo(lesson.window, number);
        REQUIRE(lesson.number() == number);
        pump(150);

        const CoachLayer* layer = lesson.layer();
        const Overlay* sheet = nullptr;

        for(const Overlay* found : lesson.window.findChildren<Overlay*>())
        {
            if(found->isVisible())
                sheet = found;
        }

        REQUIRE(sheet != nullptr);

        const QRect shown(sheet->mapTo(&lesson.window, sheet->sheetRect().topLeft()),
                          sheet->sheetRect().size());
        CHECK_FALSE(layer->bubbleRect().intersects(shown));
        CHECK(layer->dimColour().alpha() < scrim.alpha());
    }
}

TEST_CASE("At the least size the bubble of step 27 keeps off the score table and the open cards",
          "[tutorial][tutorial-window]")
{
    Taught lesson;
    lesson.begin();

    REQUIRE(lesson.waitFor(1));
    lesson.scene->setMotion(motion::Pace::Off);

    driving::playLessonTo(lesson.window, 27);
    REQUIRE(lesson.number() == 27);
    pump(150);

    auto* view = lesson.window.findChild<TableView*>();
    REQUIRE(view != nullptr);

    const CoachTargets targets(&lesson.window, view, lesson.scene);
    const QRect bubble = lesson.layer()->bubbleRect();

    std::vector<tutorial::Spot> spots;

    for(const int seat : { 0, 1, 3 })
    {
        tutorial::Spot spot;
        spot.part = tutorial::Part::OpenCards;
        spot.seat = seat;
        spots.push_back(spot);
    }

    tutorial::Spot board;
    board.part = tutorial::Part::Scoreboard;
    spots.push_back(board);

    for(const tutorial::Spot& spot : spots)
    {
        const std::optional<CoachLayer::Target> found = targets.locate(spot);

        if(!found)
            continue;

        CAPTURE(static_cast<int>(spot.part), spot.seat);
        CAPTURE(bubble.left(), bubble.top(), bubble.right(), bubble.bottom());
        CAPTURE(found->rect.left(), found->rect.top(), found->rect.right(), found->rect.bottom());
        CHECK_FALSE(bubble.intersects(found->rect));
    }
}

TEST_CASE("The deal step rings the cards dealt on the round panel, before any card is out",
          "[tutorial][tutorial-window]")
{
    Taught lesson;
    lesson.begin();

    REQUIRE(lesson.waitFor(1));
    lesson.scene->setMotion(motion::Pace::Off);

    driving::playLessonTo(lesson.window, 5);
    REQUIRE(lesson.number() == 5);
    pump(150);

    CHECK_FALSE(lesson.scene->openCardsItem(0)->isVisible());
    CHECK_FALSE(lesson.scene->openCardsItem(3)->isVisible());

    auto* view = lesson.window.findChild<TableView*>();
    const RoundPanelItem* round = lesson.scene->roundPanelItem();
    REQUIRE(view != nullptr);
    REQUIRE(round != nullptr);

    const CoachTargets targets(&lesson.window, view, lesson.scene);

    tutorial::Spot panel;
    panel.part = tutorial::Part::RoundPanel;

    const std::optional<CoachLayer::Target> whole = targets.locate(panel);
    REQUIRE(whole.has_value());

    // The panel is lit, and the ring is round the words that say how many cards are dealt.
    const CoachLayer* layer = lesson.layer();
    CHECK(std::ranges::find(layer->litRects(), whole->rect) != layer->litRects().end());

    REQUIRE(layer->ringedRects().size() == 1);

    const QRect ring = layer->ringedRects().front();
    const QRect words = view->mapFromScene(round->mapRectToScene(round->dealtRect()))
                            .boundingRect()
                            .translated(view->viewport()->mapTo(&lesson.window, QPoint()));

    CHECK(ring == words);
    CHECK(whole->rect.contains(ring));
    CHECK(ring.height() < whole->rect.height() / 2);

    // The cards are dealt when the step ends.
    pressRight(lesson.window, "playAgain");
    REQUIRE(lesson.waitPast(5));
    CHECK(lesson.scene->openCardsItem(0)->isVisible());
}

TEST_CASE("The open cards step lights and rings each open hand, with the cards on the table",
          "[tutorial][tutorial-window]")
{
    Taught lesson;
    lesson.begin();

    REQUIRE(lesson.waitFor(1));
    lesson.scene->setMotion(motion::Pace::Off);

    driving::playLessonTo(lesson.window, 6);
    REQUIRE(lesson.number() == 6);
    pump(150);

    auto* view = lesson.window.findChild<TableView*>();
    REQUIRE(view != nullptr);

    const CoachTargets targets(&lesson.window, view, lesson.scene);
    const CoachLayer* layer = lesson.layer();

    for(const int seat : { 0, 1, 3 })
    {
        CAPTURE(seat);
        REQUIRE(lesson.scene->openCardsItem(static_cast<std::size_t>(seat))->isVisible());

        tutorial::Spot spot;
        spot.part = tutorial::Part::OpenCards;
        spot.seat = seat;

        const std::optional<CoachLayer::Target> found = targets.locate(spot);
        REQUIRE(found.has_value());

        CHECK(std::ranges::find(layer->litRects(), found->rect) != layer->litRects().end());
        CHECK(std::ranges::find(layer->ringedRects(), found->rect) != layer->ringedRects().end());
    }

    CHECK(layer->litRects().size() == 3);
    CHECK(layer->ringedRects().size() == 3);
    CHECK_FALSE(lesson.scene->openCardsItem(2)->isVisible());

    // Your own hand is lit by the step after it, once this one is done.
    pressRight(lesson.window, "playAgain");
    REQUIRE(lesson.waitPast(6));
    CHECK(lesson.number() == 7);
}

TEST_CASE("Tab and Shift+Tab stay in the coach's bubble, over the table and over a sheet",
          "[tutorial][tutorial-window]")
{
    Taught lesson;
    lesson.begin();

    REQUIRE(lesson.waitFor(1));
    lesson.scene->setMotion(motion::Pace::Off);

    // A table step with Next, a table step that asks for a click, and a sheet step with Next.
    for(const int number : { 1, 12, 37 })
    {
        CAPTURE(number);
        driving::playLessonTo(lesson.window, number);
        REQUIRE(lesson.number() == number);
        pump(150);

        const CoachLayer* layer = lesson.layer();
        QWidget* next = layer->nextButton();
        QWidget* leave = layer->leaveButton();
        const bool hasNext = lesson.step()->ending == tutorial::Ending::Next;

        // Next where there is one; the layer itself where there is not, so Enter never leaves.
        QWidget* start = hasNext ? next : lesson.window.focusWidget();
        REQUIRE(start != nullptr);
        CHECK(lesson.window.focusWidget() == start);

        const auto tab = [&](Qt::KeyboardModifiers modifiers)
        {
            QTest::keyClick(lesson.window.focusWidget(), Qt::Key_Tab, modifiers);

            const QWidget* focus = lesson.window.focusWidget();
            REQUIRE(focus != nullptr);
            CHECK((focus == layer || layer->isAncestorOf(focus)));

            return focus;
        };

        if(hasNext)
        {
            CHECK(tab(Qt::NoModifier) == leave);
            CHECK(tab(Qt::NoModifier) == next);
            CHECK(tab(Qt::ShiftModifier) == leave);
            CHECK(tab(Qt::ShiftModifier) == next);
        }
        else
        {
            // Leave is the only stop, and the keyboard stays on it.
            CHECK(tab(Qt::NoModifier) == leave);
            CHECK(tab(Qt::NoModifier) == leave);
            CHECK(tab(Qt::ShiftModifier) == leave);
        }
    }
}

TEST_CASE("A lesson that fails ends, and the failure panel and the menus work",
          "[tutorial][tutorial-window]")
{
    Taught lesson;
    lesson.begin();

    REQUIRE(lesson.waitFor(1));
    REQUIRE(lesson.layer() != nullptr);
    CHECK_FALSE(requireChild<QAction>(lesson.window, "settingsAction")->isEnabled());

    // Delivered by name, as the bridge delivers it: the window deals the one lesson, so a wrong
    // script has no way in from here.
    REQUIRE(QMetaObject::invokeMethod(&lesson.window, "showFailure", Qt::DirectConnection,
                                      Q_ARG(QString, QStringLiteral("the script broke"))));
    pump(50);

    CHECK(lesson.layer() == nullptr);
    CHECK(requireChild<QAction>(lesson.window, "settingsAction")->isEnabled());

    QPushButton* mainMenu = shown(lesson.window, "gameOverMainMenu");
    REQUIRE(mainMenu != nullptr);
    CHECK(shown(lesson.window, "playAgain") == nullptr);

    mainMenu->click();

    REQUIRE(pumpUntil(5000, [&]
    { return requireChild<QStackedWidget>(lesson.window)->currentIndex() == 0; }));
}

TEST_CASE("The lesson has the score table and the trick panel open, and gives the player's "
          "choice back",
          "[tutorial][tutorial-window]")
{
    Taught lesson;

    // A click on a panel's tab, through the scene as a press and release reach it.
    const auto clickTab = [&](const QGraphicsItem* tab)
    {
        const QPointF middle = tab->mapToScene(tab->boundingRect().center());

        QGraphicsSceneMouseEvent down(QEvent::GraphicsSceneMousePress);
        down.setScenePos(middle);
        down.setButton(Qt::LeftButton);
        down.setButtons(Qt::LeftButton);
        QCoreApplication::sendEvent(lesson.scene, &down);

        QGraphicsSceneMouseEvent up(QEvent::GraphicsSceneMouseRelease);
        up.setScenePos(middle);
        up.setButton(Qt::LeftButton);
        QCoreApplication::sendEvent(lesson.scene, &up);
    };

    const auto open = [&](bool scores, bool trick)
    {
        REQUIRE(lesson.scene->layout().has_value());
        CHECK(lesson.scene->layout()->scoresOpen == scores);
        CHECK(lesson.scene->layout()->trickShown == trick);
    };

    // A game in which the player folds the score table and hides the trick panel.
    driving::dealOrdinaryGame(lesson.window, 7);
    REQUIRE(pumpUntil(10000, [&] { return lesson.scene->layout().has_value(); }));
    pump(100);

    clickTab(lesson.scene->scoreTabItem());
    clickTab(lesson.scene->trickTabItem());
    pump(100);
    open(false, false);

    driving::backToTheMenu(lesson.window);

    // The lesson has both open, and its steps find them.
    lesson.begin();
    REQUIRE(lesson.waitFor(1));
    lesson.scene->setMotion(motion::Pace::Off);

    auto* view = lesson.window.findChild<TableView*>();
    REQUIRE(view != nullptr);
    const CoachTargets targets(&lesson.window, view, lesson.scene);

    open(true, true);

    for(const int number : { 9, 15, 22, 41 })
    {
        CAPTURE(number);
        driving::playLessonTo(lesson.window, number);
        REQUIRE(lesson.number() == number);
        pump(150);

        open(true, true);

        for(const tutorial::Spot& spot : lesson.step()->lit)
        {
            if(spot.part == tutorial::Part::Scoreboard || spot.part == tutorial::Part::TrickPanel)
                CHECK(targets.locate(spot).has_value());
        }

        CHECK_FALSE(lesson.layer()->litRects().empty());
    }

    // The player's own choice is back for the next game.
    QTest::mouseClick(lesson.layer()->leaveButton(), Qt::LeftButton);
    REQUIRE(pumpUntil(5000, [&]
    { return requireChild<QStackedWidget>(lesson.window)->currentIndex() == 0; }));

    driving::dealOrdinaryGame(lesson.window, 7);
    pump(300);
    open(false, false);
}

TEST_CASE("A held Enter presses Next once, and so does a held Space", "[tutorial][tutorial-window]")
{
    Taught lesson;
    lesson.begin();

    REQUIRE(lesson.waitFor(1));
    lesson.scene->setMotion(motion::Pace::Off);

    const auto send = [&](QEvent::Type type, int key, bool repeating)
    {
        QWidget* focus = lesson.window.focusWidget();
        REQUIRE(focus != nullptr);

        QKeyEvent event(type, key, Qt::NoModifier, QString(), repeating);
        QCoreApplication::sendEvent(focus, &event);
    };

    for(const int key : { static_cast<int>(Qt::Key_Return), static_cast<int>(Qt::Key_Space) })
    {
        CAPTURE(key);

        const int from = lesson.number();
        REQUIRE(from != 0);

        // The key goes down, and is held across the next steps with the repeats the keyboard
        // sends: every one of them lands on whichever Next is up.
        send(QEvent::KeyPress, key, false);

        for(int repeat = 0; repeat < 12; repeat++)
        {
            pump(30);

            if(lesson.number() != 0)
            {
                send(QEvent::KeyPress, key, true);

                // Space is released with every repeat; Enter is not.
                if(key == Qt::Key_Space)
                    send(QEvent::KeyRelease, key, true);
            }
        }

        // One press of Return clicked at once; Space clicks when it is let go.
        if(key == Qt::Key_Space)
        {
            CHECK(lesson.number() == from);
            send(QEvent::KeyRelease, key, false);
        }

        REQUIRE(lesson.waitFor(from + 1));
        pump(300);
        CHECK(lesson.number() == from + 1);
    }
}

TEST_CASE("In a full game stands over the table with the run column ringed, and the final results "
          "wait for its Next",
          "[tutorial][tutorial-window]")
{
    Taught lesson;
    lesson.begin();

    REQUIRE(lesson.waitFor(1));
    lesson.scene->setMotion(motion::Pace::Off);

    driving::playLessonTo(lesson.window, 41);
    REQUIRE(lesson.number() == 41);
    pump(300);

    // The round's sheet went with Continue: the dim is the table's own, and no sheet is up.
    for(const Overlay* sheet : lesson.window.findChildren<Overlay*>())
        CHECK_FALSE(sheet->isVisible());

    const CoachLayer* layer = lesson.layer();
    CHECK(layer->dimColour() == Theme::dark().table.scrim);

    // The score table is lit, and the one ring is round its run column.
    auto* view = lesson.window.findChild<TableView*>();
    const ScoreboardItem* board = lesson.scene->scoreboardItem();
    REQUIRE(view != nullptr);
    REQUIRE(board != nullptr);

    const CoachTargets targets(&lesson.window, view, lesson.scene);

    tutorial::Spot whole;
    whole.part = tutorial::Part::Scoreboard;

    const std::optional<CoachLayer::Target> table = targets.locate(whole);
    REQUIRE(table.has_value());
    CHECK(std::ranges::find(layer->litRects(), table->rect) != layer->litRects().end());

    const QRect run = view->mapFromScene(board->mapRectToScene(board->runRect()))
                          .boundingRect()
                          .translated(view->viewport()->mapTo(&lesson.window, QPoint()));

    REQUIRE(layer->ringedRects().size() == 1);
    CHECK(layer->ringedRects().front() == run);
    CHECK(table->rect.contains(run));
    CHECK_FALSE(layer->bubbleRect().intersects(table->rect));

    // The game is held where Continue left it: the final results are not up, and do not come up
    // by themselves.
    CHECK(shown(lesson.window, "gameOverMainMenu") == nullptr);
    pump(500);
    CHECK(lesson.number() == 41);
    CHECK(shown(lesson.window, "gameOverMainMenu") == nullptr);

    pressRight(lesson.window, "gameOverMainMenu");
    REQUIRE(lesson.waitFor(42));
    CHECK(shown(lesson.window, "gameOverMainMenu") != nullptr);
}

TEST_CASE("The final results are lit from their title down to the last row",
          "[tutorial][tutorial-window]")
{
    Taught lesson;
    lesson.begin();

    REQUIRE(lesson.waitFor(1));
    lesson.scene->setMotion(motion::Pace::Off);

    driving::playLessonTo(lesson.window, 42);
    REQUIRE(lesson.number() == 42);
    pump(150);

    const auto* title = requireChild<QLabel>(lesson.window, "gameOverTitle");
    const auto* rows = requireChild<SheetTable>(lesson.window, "standings");
    const int top = title->mapTo(&lesson.window, QPoint()).y();
    const int bottom = rows->mapTo(&lesson.window, rows->rect().bottomLeft()).y();

    const std::vector<QRect>& lit = lesson.layer()->litRects();
    REQUIRE_FALSE(lit.empty());
    CHECK(lit.front().top() <= top);
    CHECK(lit.front().bottom() >= bottom);
}

TEST_CASE("The bubble waits for a card to land before it speaks of it",
          "[tutorial][tutorial-window]")
{
    Taught lesson;
    lesson.begin();

    REQUIRE(lesson.waitFor(1));

    // The default pace, so that cards fly, and a step is shown only when none is in the air:
    // checked on every turn of the loop while each step is waited for. The first 19 steps take
    // John's card, Bob's bid and the card John leads, which are all flights.
    bool sawFlight = false;

    for(int count = 0; count < 19; count++)
    {
        const int number = lesson.number();
        REQUIRE(number != 0);

        pressRight(lesson.window, "playAgain");

        REQUIRE(pumpUntil(10000, [&]
        {
            if(lesson.scene->isMoving())
            {
                sawFlight = true;
                CHECK(lesson.number() == 0);
            }

            return lesson.number() > number;
        }));
    }

    CHECK(sawFlight);
}

TEST_CASE("Leave tutorial goes back to the menu, and the next game is a plain one",
          "[tutorial][tutorial-window]")
{
    Taught lesson;
    lesson.begin();

    REQUIRE(lesson.waitFor(1));
    pressRight(lesson.window, "playAgain");
    REQUIRE(lesson.waitPast(1));

    QTest::mouseClick(lesson.layer()->leaveButton(), Qt::LeftButton);

    pumpUntil(5000,
              [&] { return requireChild<QStackedWidget>(lesson.window)->currentIndex() == 0; });
    CHECK(requireChild<QStackedWidget>(lesson.window)->currentIndex() == 0);

    pump(50);
    CHECK(lesson.layer() == nullptr);

    // The menu bar's rows work again.
    CHECK(requireChild<QAction>(lesson.window, "newGameAction")->isEnabled());

    // A game dealt from New Game is not stepped: it runs to your bid by itself, and shows nobody's
    // cards but yours.
    driving::answerModalFreshSeatedGame(lesson.window, 300);
    requireChild<QPushButton>(lesson.window, "newGame")->click();

    BidStripItem* strip = lesson.scene->bidStripItem();
    REQUIRE(pumpUntil(10000, [&] { return strip->isVisible(); }));

    for(std::size_t seat = 0; seat < 4; seat++)
        CHECK_FALSE(lesson.scene->openCardsItem(seat)->isVisible());

    CHECK(lesson.layer() == nullptr);
}

TEST_CASE("Closing the window in the middle of a step stops the game and joins its thread",
          "[tutorial][tutorial-window]")
{
    Taught lesson;
    lesson.begin();

    REQUIRE(lesson.waitFor(1));
    pressRight(lesson.window, "playAgain");
    REQUIRE(lesson.waitPast(1));

    // The game is held at a step, and the thread is waiting to be let go.
    lesson.window.close();

    CHECK_FALSE(lesson.window.isVisible());
}

TEST_CASE("New Game at the end opens the setup dialog on what the player last chose, and the "
          "lesson changes none of it",
          "[tutorial][tutorial-window]")
{
    Taught lesson;

    // What a real game would open on, set the way a player sets it, on Settings.
    requireChild<QAction>(lesson.window, "settingsAction")->trigger();
    SettingsSheet* settings = requireChild<SettingsSheet>(lesson.window);
    requireChild<QSlider>(*settings, "settingsSpeed")->setValue(newgame::FastestSpeed);
    requireChild<QCheckBox>(*settings, "settingsWait")->setChecked(false);
    requireChild<QPushButton>(*settings, "settingsDone")->click();

    lesson.begin();
    lesson.scene->setMotion(motion::Pace::Off);

    REQUIRE(lesson.waitFor(1));

    // Up to the last step, whose two buttons are the way out.
    for(;;)
    {
        const int number = lesson.number();

        if(lesson.step()->ending == Ending::Finish)
            break;

        pressRight(lesson.window, "playAgain");
        REQUIRE(lesson.waitPast(number));
    }

    QPushButton* newGame = shown(lesson.window, "playAgain");
    REQUIRE(newGame != nullptr);
    CHECK(newGame->text() == QStringLiteral("New Game"));

    int speed = -1;
    bool wait = true;

    QTimer::singleShot(400, &lesson.window, [&]
    {
        auto* dialog = qobject_cast<NewGameDialog*>(QApplication::activeModalWidget());

        if(!dialog)
            return;

        speed = dialog->config().botSpeed;
        wait = dialog->config().waitAfterEachRound;
        dialog->reject();
    });

    pressRight(lesson.window, "playAgain");

    CHECK(speed == newgame::FastestSpeed);
    CHECK_FALSE(wait);

    // Cancelled: what a finished game does today, the final results back over the table.
    pump(50);
    CHECK(requireChild<GameOverPanel>(lesson.window)->isVisible());
    CHECK(lesson.layer() == nullptr);
}

TEST_CASE("The game timer stays hidden through the lesson and on its final results",
          "[tutorial][tutorial-window]")
{
    Taught lesson;
    const GameTimer* timer = requireChild<GameTimer>(lesson.window);

    lesson.begin();
    REQUIRE(lesson.waitFor(1));
    lesson.scene->setMotion(motion::Pace::Off);

    CHECK_FALSE(timer->isVisible());
    CHECK_FALSE(timer->isRunning());

    // The final results are where a game's timer would freeze, and the lesson has none to freeze.
    driving::playLessonTo(lesson.window, 42);
    REQUIRE(lesson.number() == 42);
    pump(150);

    CHECK(shown(lesson.window, "gameOverMainMenu") != nullptr);
    CHECK_FALSE(timer->isVisible());
    CHECK(timer->text().isEmpty());
}
