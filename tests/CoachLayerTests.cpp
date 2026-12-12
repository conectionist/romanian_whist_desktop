#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

#include "RomanianTranslation.h"
#include "WindowDriving.h"

#include "tutorial/Coach.h"
#include "ui/CoachLayer.h"
#include "ui/LanguageDialog.h"

#include <QApplication>
#include <QCoreApplication>
#include <QImage>
#include <QPushButton>
#include <QRect>
#include <QRegion>
#include <QSignalSpy>
#include <QString>
#include <QTest>
#include <QWidget>
#include <QWindow>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <map>
#include <optional>
#include <utility>
#include <vector>

using namespace tutorial;

// The coach's layer over a window with no table in it: the places a step lights come from a table
// of rects scaled to the window, so that what it does with them - dim, light, ring, let the mouse
// through, put the bubble - is checked at both window sizes without a game.
namespace
{

struct RunningIn
{
    explicit RunningIn(language::Language language) { language::setCurrent(language); }
    ~RunningIn() { language::setCurrent(language::Language::English); }

    RunningIn(const RunningIn&) = delete;
    RunningIn& operator=(const RunningIn&) = delete;
};

// Where the parts of the 1920x1080 table are, read off the approved pictures.
QRect rectOf(Part part, int seat, int index)
{
    switch(part)
    {
    case Part::Hand:      return QRect(828, 818, 262, 128);
    case Part::HandCard:  return QRect(828 + 62 * index, 818, 100, 128);
    case Part::BidStrip:  return QRect(742, 678, 438, 110);
    case Part::BidButton: return QRect(880 + 40 * index, 728, 40, 44);
    case Part::Trump:     return QRect(900, 480, 122, 170);
    case Part::PlayerCard:
    {
        const std::vector<QRect> panels = { QRect(836, 55, 250, 112), QRect(1358, 502, 278, 126),
                                            QRect(822, 946, 278, 130), QRect(285, 502, 278, 126) };
        return panels.at(static_cast<std::size_t>(seat));
    }
    case Part::OpenCards:
    case Part::OpenCard:
    {
        const std::vector<QRect> rows = { QRect(1098, 58, 220, 102), QRect(1363, 640, 222, 102),
                                          QRect(), QRect(290, 640, 222, 102) };
        return rows.at(static_cast<std::size_t>(seat));
    }
    case Part::TableCard:       return QRect(900, 320, 120, 165);
    case Part::TableCards:      return QRect(900, 320, 280, 340);
    case Part::LeadMark:        return QRect(940, 240, 40, 30);
    case Part::RoundPanel:      return QRect(1654, 55, 258, 110);
    case Part::CardsDealt:      return QRect(1700, 98, 90, 20);
    case Part::Scoreboard:      return QRect(1660, 766, 252, 175);
    case Part::RunColumn:       return QRect(1850, 778, 50, 150);
    case Part::TrickPanel:      return QRect(8, 785, 305, 135);
    case Part::LastTrickButton: return QRect(212, 55, 152, 72);
    case Part::LastTrickSheet:  return QRect(600, 250, 720, 500);
    case Part::LastTrickClose:  return QRect(1150, 680, 120, 48);
    case Part::RoundResults:    return QRect(600, 200, 720, 560);
    case Part::RoundRow:        return QRect(630, 330 + 52 * seat, 660, 48);
    case Part::RoundContinue:   return QRect(1150, 690, 140, 48);
    case Part::Standings:       return QRect(630, 330, 660, 240);
    case Part::FinalHistory:    return QRect(700, 650, 180, 48);
    case Part::FinalNewGame:    return QRect(1100, 650, 180, 48);
    case Part::FinalMainMenu:   return QRect(900, 650, 180, 48);
    case Part::MenuBar:         return QRect(0, 0, 1920, 46);
    }

    return QRect();
}

// The table at `window`: every rect moved and sized as the window is, which is rougher than the
// real layout and so a harder test of the bubble's placement.
QRect scaledTo(const QRect& rect, const QSize& window)
{
    const qreal across = window.width() / 1920.0;
    const qreal down = window.height() / 1080.0;

    return QRect(QPoint(qRound(rect.left() * across), qRound(rect.top() * down)),
                 QSize(qRound(rect.width() * across), qRound(rect.height() * down)));
}

CoachLayer::Locator locatorAt(const QSize& window)
{
    return [window](const Spot& spot) -> std::optional<CoachLayer::Target>
    {
        const QRect rect = scaledTo(rectOf(spot.part, spot.seat, std::max(spot.index, 0)), window);

        if(rect.isEmpty())
            return std::nullopt;

        return CoachLayer::Target{ rect, QRegion(rect) };
    };
}

CoachLayer::Surround surroundingsAt(const QSize& window)
{
    return [window]
    {
        CoachLayer::Surroundings around;

        for(const Part part : { Part::TrickPanel, Part::RoundPanel, Part::Scoreboard,
                                Part::LastTrickButton, Part::Hand, Part::Trump, Part::MenuBar })
            around.panels.push_back(scaledTo(rectOf(part, 0, 0), window));

        for(int seat = 0; seat < 4; seat++)
        {
            around.panels.push_back(scaledTo(rectOf(Part::PlayerCard, seat, 0), window));
            around.panels.push_back(scaledTo(rectOf(Part::OpenCards, seat, 0), window));
        }

        around.table = scaledTo(QRect(560, 160, 800, 800), window);
        return around;
    };
}

// The same surroundings with the sheet a step explains open over the table.
CoachLayer::Surround surroundingsWithSheet(const QSize& window)
{
    return [window]
    {
        CoachLayer::Surroundings around = surroundingsAt(window)();
        around.sheets.push_back(scaledTo(rectOf(Part::RoundResults, 0, 0), window));
        return around;
    };
}

// A step as the window would show it: what definitions() says, in the words running, with its
// click found as the coach finds it.
Step stepOf(std::size_t index)
{
    const StepDef& def = definitions().at(index);

    Step step;
    step.number = static_cast<int>(index) + 1;
    step.count = static_cast<int>(definitions().size());
    step.title = QCoreApplication::translate("tutorial", def.title);
    step.body = QCoreApplication::translate("tutorial", def.body);
    step.lit = def.lit;
    step.ending = def.ending;

    const auto find = [&](Part part)
    {
        const auto found = std::ranges::find(def.lit, part, &Spot::part);
        Spot spot;
        spot.part = part;
        return found != def.lit.end() ? *found : spot;
    };

    switch(def.ending)
    {
    case Ending::Next:      break;
    case Ending::Bid:       step.click = { find(Part::BidButton) }; break;
    case Ending::Card:      step.click = { find(Part::HandCard) }; break;
    case Ending::LastTrick: step.click = { find(Part::LastTrickButton) }; break;
    case Ending::Close:     step.click = { find(Part::LastTrickClose) }; break;
    case Ending::Continue:  step.click = { find(Part::RoundContinue) }; break;
    case Ending::Finish:
        step.click = { find(Part::FinalNewGame), find(Part::FinalMainMenu) };
        break;
    }

    return step;
}

// A window of `size`, shown, with the layer over it and the places of the table in it.
struct Stage
{
    explicit Stage(const QSize& size) : layer(&window)
    {
        window.resize(size);
        window.show();
        REQUIRE(QTest::qWaitForWindowExposed(&window));

        layer.setTheme(Theme::dark().table);
        layer.setLocator(locatorAt(size), surroundingsAt(size));
        layer.setGeometry(window.rect());
    }

    QWidget window;
    CoachLayer layer;
};

const QSize big(1920, 1080);
const QSize least(1366, 686);

// A step with nothing lit that ends as `ending` says, to look at the foot of the bubble alone.
Step bareStep(int number, Ending ending)
{
    Step step;
    step.number = number;
    step.count = 44;
    step.title = QStringLiteral("Title");
    step.body = QStringLiteral("One short line. Another short line.");
    step.ending = ending;

    return step;
}

// The count is centred on the bubble, or, where that would crowd Leave or Next, in the room they
// leave. It keeps the foot's gaps either way, give or take the buttons' rounding.
void checkTheCount(const CoachLayer& layer)
{
    const QRectF count = layer.countRect();
    const qreal middle = count.center().x();
    const qreal bubbleMiddle = layer.bubbleRect().center().x() + 0.5;

    const QWidget* leave = layer.leaveButton();
    const QWidget* next = layer.nextButton();

    const qreal roomLeft = leave->geometry().right() + 1 + 22.0;
    const qreal roomRight = next->isVisible() ? next->geometry().left() - 16.0
                                              : layer.bubbleRect().right() + 1 - 24.0;

    CHECK(count.left() >= roomLeft - 2.0);
    CHECK(count.right() <= roomRight + 2.0);

    // The foot's own line: the count is level with Leave.
    CHECK(std::abs(count.center().y() - leave->geometry().center().y() - 0.5) <= 1.5);

    const bool roomy = bubbleMiddle - count.width() / 2.0 >= roomLeft + 3.0
                    && bubbleMiddle + count.width() / 2.0 <= roomRight - 3.0;
    const bool onTheBubble = std::abs(middle - bubbleMiddle) <= 1.0;
    const bool inTheRoom = std::abs(middle - (roomLeft + roomRight) / 2.0) <= 2.0;

    CHECK((onTheBubble || (!roomy && inTheRoom)));
}

// The runs of rows in `box` that hold text, which is light on the bubble's dark panel.
std::vector<std::pair<int, int>> textLines(const QImage& image, const QRectF& box)
{
    std::vector<std::pair<int, int>> lines;
    int first = -1;

    for(int y = static_cast<int>(box.top()); y <= static_cast<int>(box.bottom()) + 1; y++)
    {
        bool ink = false;

        for(int x = static_cast<int>(box.left()); x < static_cast<int>(box.right()) && !ink; x++)
            ink = qGray(image.pixel(x, y)) > 150;

        if(ink && first < 0)
            first = y;

        if(!ink && first >= 0)
        {
            lines.emplace_back(first, y - 1);
            first = -1;
        }
    }

    return lines;
}

// How far across the text in rows `rows` reaches.
int textWidth(const QImage& image, const QRectF& box, const std::pair<int, int>& rows)
{
    int left = static_cast<int>(box.right());
    int right = static_cast<int>(box.left());

    for(int y = rows.first; y <= rows.second; y++)
    {
        for(int x = static_cast<int>(box.left()); x < static_cast<int>(box.right()); x++)
        {
            if(qGray(image.pixel(x, y)) > 150)
            {
                left = std::min(left, x);
                right = std::max(right, x);
            }
        }
    }

    return right - left;
}

}

TEST_CASE("A step lights what it names and rings the one thing to click", "[tutorial][coach-layer]")
{
    Stage stage(big);

    // Step 12: the bid strip, your hand and the trump, and a ring on the bid.
    stage.layer.showStep(stepOf(11));

    REQUIRE(stage.layer.hasStep());

    const std::vector<QRect> lit = stage.layer.litRects();
    REQUIRE(lit.size() == 4);
    CHECK(lit[0] == rectOf(Part::BidStrip, -1, 0));
    CHECK(lit[1] == rectOf(Part::Hand, -1, 0));
    CHECK(lit[2] == rectOf(Part::Trump, -1, 0));

    REQUIRE(stage.layer.ringedRects().size() == 1);
    CHECK(stage.layer.ringedRects().front() == lit[3]);

    CHECK(stage.layer.clickRegion() == QRegion(lit[3]));
}

TEST_CASE("A step that ends with Next rings everything it lights, as one ring where cards lie side "
          "by side",
          "[tutorial][coach-layer]")
{
    Stage stage(big);

    // Step 2: four name panels, none beside another.
    stage.layer.showStep(stepOf(1));
    CHECK(stage.layer.litRects().size() == 4);
    CHECK(stage.layer.ringedRects().size() == 4);

    // Step 18 names its ring, on one card.
    stage.layer.showStep(stepOf(17));
    CHECK(stage.layer.ringedRects().size() == 1);

    // Step 20, with two cards of Bob's a few pixels apart: his panel, the two cards in one ring and
    // the Ace on the felt.
    const QRect first(290, 640, 70, 100);
    const QRect second(366, 640, 70, 100);

    stage.layer.setLocator([&](const Spot& spot) -> std::optional<CoachLayer::Target>
    {
        QRect rect = rectOf(spot.part, spot.seat, 0);

        if(spot.part == Part::OpenCard)
            rect = spot.trick == 1 ? first : second;

        return CoachLayer::Target{ rect, QRegion(rect) };
    }, surroundingsAt(big));

    stage.layer.showStep(stepOf(19));

    CHECK(stage.layer.litRects().size() == 4);
    REQUIRE(stage.layer.ringedRects().size() == 3);
    CHECK(stage.layer.ringedRects()[1] == first.united(second));
}

TEST_CASE("A step that ends with Next lets no click through, and one that asks for a click lets "
          "that click through and nothing else",
          "[tutorial][coach-layer]")
{
    Stage stage(big);

    const auto reaches = [&](const QPoint& at)
    {
        return stage.window.childAt(at);
    };

    // Welcome: nothing is lit, and nothing is let through.
    stage.layer.showStep(stepOf(0));
    CHECK(stage.layer.clickRegion().isEmpty());
    CHECK(reaches(QPoint(960, 540)) == &stage.layer);
    CHECK(reaches(QPoint(5, 5)) == &stage.layer);

    // The bid: its button, and the lit strip around it, which takes the mouse and keeps it.
    QPushButton below(QStringLiteral("below"), &stage.window);
    below.setGeometry(rectOf(Part::BidButton, -1, 0));
    below.show();
    stage.layer.raise();

    stage.layer.showStep(stepOf(11));

    const QRect button = rectOf(Part::BidButton, -1, 0);

    CHECK(reaches(button.center()) == &below);
    CHECK(reaches(QPoint(button.right() + 8, button.center().y())) == &stage.layer);
    CHECK(reaches(rectOf(Part::Hand, -1, 0).center()) == &stage.layer);
    CHECK(reaches(QPoint(5, 5)) == &stage.layer);

    // Between steps it takes everything, as it does when a step is on show.
    stage.layer.clear();

    CHECK_FALSE(stage.layer.hasStep());
    CHECK(reaches(button.center()) == &stage.layer);
}

TEST_CASE("A real click goes to the widget under the clickable target and to no other",
          "[tutorial][coach-layer]")
{
    Stage stage(big);

    QPushButton wanted(QStringLiteral("wanted"), &stage.window);
    wanted.setGeometry(rectOf(Part::BidButton, -1, 0));
    wanted.show();

    QPushButton other(QStringLiteral("other"), &stage.window);
    other.setGeometry(rectOf(Part::BidButton, -1, 3));
    other.show();

    stage.layer.raise();
    stage.layer.showStep(stepOf(11));

    QSignalSpy wantedClicks(&wanted, &QPushButton::clicked);
    QSignalSpy otherClicks(&other, &QPushButton::clicked);

    QWindow* handle = stage.window.windowHandle();
    REQUIRE(handle);

    QTest::mouseClick(handle, Qt::LeftButton, Qt::NoModifier, other.geometry().center());
    CHECK(otherClicks.count() == 0);

    QTest::mouseClick(handle, Qt::LeftButton, Qt::NoModifier, wanted.geometry().center());
    CHECK(wantedClicks.count() == 1);
}

TEST_CASE("Next is on the bubble of a step that ends with Next, with the keyboard on it",
          "[tutorial][coach-layer]")
{
    Stage stage(big);
    stage.window.activateWindow();

    QSignalSpy nexts(&stage.layer, &CoachLayer::nextClicked);
    QSignalSpy leaves(&stage.layer, &CoachLayer::leaveClicked);

    stage.layer.showStep(stepOf(0));

    REQUIRE(stage.layer.nextButton()->isVisible());
    CHECK(stage.layer.nextButton()->text() == Coach::nextLabel());
    CHECK(stage.layer.leaveButton()->text() == Coach::leaveLabel());
    CHECK(stage.layer.nextButton()->hasFocus());

    // Enter, and Space, press Next and not Leave.
    QTest::keyClick(stage.layer.nextButton(), Qt::Key_Return);
    CHECK(nexts.count() == 1);

    QTest::keyClick(stage.layer.nextButton(), Qt::Key_Space);
    CHECK(nexts.count() == 2);
    CHECK(leaves.count() == 0);

    QTest::mouseClick(stage.layer.leaveButton(), Qt::LeftButton);
    CHECK(leaves.count() == 1);
}

TEST_CASE("A step that asks for a click has no Next, and Enter does nothing on it",
          "[tutorial][coach-layer]")
{
    Stage stage(big);
    stage.window.activateWindow();

    QSignalSpy nexts(&stage.layer, &CoachLayer::nextClicked);
    QSignalSpy leaves(&stage.layer, &CoachLayer::leaveClicked);

    stage.layer.showStep(stepOf(11));

    CHECK_FALSE(stage.layer.nextButton()->isVisible());
    CHECK(stage.layer.leaveButton()->isVisible());

    // The keyboard is on the layer and not on Leave, so a stray Enter cannot leave the lesson.
    CHECK(stage.layer.hasFocus());

    QTest::keyClick(&stage.layer, Qt::Key_Return);
    QTest::keyClick(&stage.layer, Qt::Key_Space);

    CHECK(nexts.count() == 0);
    CHECK(leaves.count() == 0);
}

TEST_CASE("Tab stays inside the bubble", "[tutorial][coach-layer]")
{
    Stage stage(big);
    stage.window.activateWindow();

    QPushButton elsewhere(QStringLiteral("elsewhere"), &stage.window);
    elsewhere.setGeometry(10, 500, 100, 30);
    elsewhere.show();
    stage.layer.raise();

    SECTION("a step with Next: Next, Leave and round again")
    {
        stage.layer.showStep(stepOf(0));

        QWidget* next = stage.layer.nextButton();
        QWidget* leave = stage.layer.leaveButton();

        REQUIRE(next->hasFocus());

        CHECK(stage.layer.focusNextInside(true));
        CHECK(leave->hasFocus());

        CHECK(stage.layer.focusNextInside(true));
        CHECK(next->hasFocus());

        CHECK(stage.layer.focusNextInside(false));
        CHECK(leave->hasFocus());

        CHECK_FALSE(elsewhere.hasFocus());
    }

    SECTION("a step with a click: only Leave")
    {
        stage.layer.showStep(stepOf(11));

        CHECK(stage.layer.focusNextInside(true));
        CHECK(stage.layer.leaveButton()->hasFocus());

        CHECK(stage.layer.focusNextInside(true));
        CHECK(stage.layer.leaveButton()->hasFocus());
    }

    SECTION("between steps: on the layer itself")
    {
        stage.layer.clear();

        CHECK(stage.layer.focusNextInside(true));
        CHECK(stage.layer.hasFocus());
    }
}

TEST_CASE("The bubble stays inside the window and off what it lights, in every step at both sizes",
          "[tutorial][coach-layer]")
{
    const QSize size = GENERATE(big, least);
    CAPTURE(size);

    Stage stage(size);

    for(std::size_t i = 0; i < definitions().size(); i++)
    {
        CAPTURE(i + 1);

        stage.layer.showStep(stepOf(i));

        const QRect bubble = stage.layer.bubbleRect();
        REQUIRE(!bubble.isEmpty());

        // Inside the window, with a margin.
        CHECK(QRect(QPoint(), size).adjusted(11, 11, -11, -11).contains(bubble));

        // Off every lit rect, and off the ring and light round it.
        for(const QRect& lit : stage.layer.litRects())
            CHECK_FALSE(bubble.intersects(lit.adjusted(-6, -6, 6, 6)));

        // Readable: the body is never set under 15 pixels.
        CHECK(stage.layer.bodyPixels() >= 15);
    }
}

TEST_CASE("A bubble keeps off the panels in most steps, at both sizes", "[tutorial][coach-layer]")
{
    const QSize size = GENERATE(big, least);
    CAPTURE(size);

    Stage stage(size);
    const CoachLayer::Surroundings around = surroundingsAt(size)();
    int clear = 0;

    for(std::size_t i = 0; i < definitions().size(); i++)
    {
        CAPTURE(i + 1);

        stage.layer.showStep(stepOf(i));

        const QRect bubble = stage.layer.bubbleRect();
        const bool covers = std::ranges::any_of(around.panels, [&](const QRect& panel)
        { return bubble.intersects(panel); });

        if(!covers)
            clear++;
    }

    // Most steps find a place between the panels; a few have none that is not on one.
    CHECK(clear >= static_cast<int>(definitions().size()) - 8);
}

TEST_CASE("A bubble keeps off more of the sheet a step explains, and the dim is lighter over it",
          "[tutorial][coach-layer]")
{
    const QSize size = GENERATE(big, least);
    CAPTURE(size);

    Stage stage(size);
    const QRect sheet = scaledTo(rectOf(Part::RoundResults, 0, 0), size);

    const auto overlap = [&](const QRect& bubble)
    {
        const QRect both = bubble.intersected(sheet);
        return both.isEmpty() ? 0 : both.width() * both.height();
    };

    // Step 37 lights one row of the round sheet.
    stage.layer.showStep(stepOf(36));
    const QColor bare = stage.layer.dimColour();
    CHECK(bare == Theme::dark().table.scrim);
    const int without = overlap(stage.layer.bubbleRect());

    stage.layer.setLocator(locatorAt(size), surroundingsWithSheet(size));
    stage.layer.showStep(stepOf(36));

    // Where the bubble would lie on the sheet, it lies on less of it; where it did not, it still
    // does not.
    const int with = overlap(stage.layer.bubbleRect());
    CHECK(with < std::max(without, 1));
    CHECK(stage.layer.dimColour().alpha() < bare.alpha());
    CHECK(stage.layer.dimColour().alpha() > bare.alpha() / 2);
    CHECK(stage.layer.dimColour().red() == bare.red());
}

TEST_CASE("With no bubble clear of the panels, the one that covers least is kept",
          "[tutorial][coach-layer]")
{
    Stage stage(big);

    stage.layer.showStep(stepOf(11));
    const QRect bare = stage.layer.bubbleRect();

    // A panel over the whole window: every bubble lies on it entirely, so the smallest covers
    // least.
    stage.layer.setLocator(locatorAt(big), [&]
    {
        CoachLayer::Surroundings around = surroundingsAt(big)();
        around.panels.push_back(QRect(QPoint(), big));
        return around;
    });
    stage.layer.showStep(stepOf(11));

    const QRect covering = stage.layer.bubbleRect();
    CHECK(covering.width() * covering.height() < bare.width() * bare.height());
}

TEST_CASE("A body is set in paragraphs, with the gap between them in the bubble's height",
          "[tutorial][coach-layer]")
{
    Stage stage(big);

    Step step;
    step.number = 1;
    step.count = 44;
    step.title = QStringLiteral("Title");
    step.body = QStringLiteral("One short line. Another short line.");

    stage.layer.showStep(step);
    const int together = stage.layer.bubbleRect().height();
    CHECK(stage.layer.paragraphCount() == 1);

    step.body = QStringLiteral("One short line.\n\nAnother short line.");

    stage.layer.showStep(step);
    CHECK(stage.layer.paragraphCount() == 2);

    // A second line, and the half line between the two.
    CHECK(stage.layer.bubbleRect().height() - together >= stage.layer.bodyPixels() * 15 / 10);

    // The steps that ask for a click: the ask is a paragraph of its own.
    stage.layer.showStep(stepOf(11));
    CHECK(stage.layer.paragraphCount() == 2);

    stage.layer.showStep(stepOf(18));
    CHECK(stage.layer.paragraphCount() == 3);

    stage.layer.showStep(stepOf(1));
    CHECK(stage.layer.paragraphCount() == 1);
}

TEST_CASE("A line break inside a paragraph is a line of its own, with no gap, and the bubble "
          "counts it",
          "[tutorial][coach-layer]")
{
    Stage stage(big);

    Step step;
    step.number = 4;
    step.count = 45;
    step.title = QStringLiteral("Title");

    const auto show = [&](const QString& body)
    {
        step.body = body;
        stage.layer.showStep(step);
        QTest::qWait(20);

        return stage.layer.bubbleRect().height();
    };

    const int together = show(QStringLiteral("Forehead In a Forehead round, the rest."));
    const QImage oneLine = stage.window.grab().toImage();
    const QRectF oneBox = stage.layer.paragraphBox(0);

    CHECK(stage.layer.paragraphCount() == 1);
    CHECK(textLines(oneLine, oneBox).size() == 1);

    const int broken = show(QStringLiteral("Forehead\nIn a Forehead round, the rest."));
    const QImage twoLines = stage.window.grab().toImage();
    const QRectF box = stage.layer.paragraphBox(0);

    // One paragraph, drawn as two lines: the word alone, then the sentence.
    CHECK(stage.layer.paragraphCount() == 1);

    const std::vector<std::pair<int, int>> lines = textLines(twoLines, box);
    REQUIRE(lines.size() == 2);
    CHECK(textWidth(twoLines, box, lines[0]) < textWidth(twoLines, box, lines[1]) / 2);

    // The box and the bubble are one line taller, the line being the distance between the two.
    const int pitch = lines[1].first - lines[0].first;

    CHECK(box.height() - oneBox.height() >= pitch);
    CHECK(box.bottom() >= lines[1].second);
    CHECK(broken - together >= pitch);
    CHECK(stage.layer.bubbleRect().bottom() > box.bottom());

    // Two paragraphs, as a blank line makes them, are further apart than the two lines are.
    const int apart = show(QStringLiteral("Forehead\n\nIn a Forehead round, the rest."));
    const QImage twoParagraphs = stage.window.grab().toImage();
    const QRectF both = stage.layer.paragraphBox(0).united(stage.layer.paragraphBox(1));

    CHECK(stage.layer.paragraphCount() == 2);
    CHECK(apart > broken);

    const std::vector<std::pair<int, int>> paragraphs = textLines(twoParagraphs, both);
    REQUIRE(paragraphs.size() == 2);
    CHECK(paragraphs[1].first - paragraphs[0].first > pitch);
}

TEST_CASE("The step count is centred on the bubble, whether or not there is a Next",
          "[tutorial][coach-layer]")
{
    Stage stage(big);

    for(const Ending ending : { Ending::Next, Ending::Bid })
    {
        stage.layer.showStep(bareStep(7, ending));

        REQUIRE(stage.layer.hasStep());
        CHECK(stage.layer.nextButton()->isVisible() == (ending == Ending::Next));

        const QRectF count = stage.layer.countRect();
        CHECK(std::abs(count.center().x() - (stage.layer.bubbleRect().center().x() + 0.5)) <= 1.0);
        checkTheCount(stage.layer);
    }
}

TEST_CASE("In a narrow bubble the step count is centred between Leave and Next, a gap from each",
          "[tutorial][coach-layer]")
{
    // The English words, and the Romanian ones, which are longer.
    std::optional<RomanianTranslation> romanian;
    std::optional<RunningIn> running;

    if(GENERATE(false, true))
    {
        romanian.emplace();
        running.emplace(language::Language::Romanian);
    }

    bool shown = false;

    for(const int across : { 360, 380, 400, 420, 440, 460, 480, 500, 520, 560 })
    {
        Stage stage(QSize(across, 700));

        for(const Ending ending : { Ending::Next, Ending::Bid })
        {
            stage.layer.showStep(bareStep(44, ending));

            if(!stage.layer.hasStep() || stage.layer.bubbleRect().isEmpty())
                continue;

            shown = true;

            INFO("window " << across << " wide, bubble " << stage.layer.bubbleRect().width());
            checkTheCount(stage.layer);
        }
    }

    CHECK(shown);
}

TEST_CASE("The bubble is as readable in Romanian, whose words are longer",
          "[tutorial][coach-layer]")
{
    const RomanianTranslation romanian;
    const RunningIn running(language::Language::Romanian);

    const QSize size = GENERATE(big, least);
    CAPTURE(size);

    Stage stage(size);

    for(std::size_t i = 0; i < definitions().size(); i++)
    {
        CAPTURE(i + 1);

        stage.layer.showStep(stepOf(i));

        const QRect bubble = stage.layer.bubbleRect();
        REQUIRE(!bubble.isEmpty());

        CHECK(QRect(QPoint(), size).adjusted(11, 11, -11, -11).contains(bubble));

        for(const QRect& lit : stage.layer.litRects())
            CHECK_FALSE(bubble.intersects(lit.adjusted(-6, -6, 6, 6)));

        CHECK(stage.layer.bodyPixels() >= 15);
    }
}

TEST_CASE("The bubble points at what it stands beside, and stands apart where there is no room",
          "[tutorial][coach-layer]")
{
    Stage stage(big);

    // Step 20: Bob's two open cards, with John's card on the felt: room below Bob's cards.
    stage.layer.showStep(stepOf(19));

    const QRect bubble = stage.layer.bubbleRect();
    const QRect bobs = rectOf(Part::OpenCards, 3, 0);

    CHECK(stage.layer.pointerSide() != CoachLayer::Side::None);

    if(stage.layer.pointerSide() == CoachLayer::Side::Top)
    {
        // The pointer is below what it points at, between the two edges that face.
        CHECK(bubble.top() > bobs.bottom());
        CHECK(bubble.top() - bobs.bottom() < 60);
    }

    // Step 12: the strip, the hand and the trump together leave no room beside them.
    stage.layer.showStep(stepOf(11));
    CHECK(stage.layer.pointerSide() == CoachLayer::Side::None);

    // Nothing lit: in the middle of the window, with no pointer.
    stage.layer.showStep(stepOf(0));
    CHECK(stage.layer.pointerSide() == CoachLayer::Side::None);
    CHECK(std::abs(stage.layer.bubbleRect().center().x() - 960) <= 1);
}

TEST_CASE("The layer follows the window's size and puts the bubble again",
          "[tutorial][coach-layer]")
{
    Stage stage(big);

    stage.layer.showStep(stepOf(18));
    const QRect before = stage.layer.bubbleRect();

    stage.window.resize(least);
    stage.layer.setLocator(locatorAt(least), surroundingsAt(least));
    driving::pumpUntil(1000, [&] { return stage.layer.geometry() == stage.window.rect(); });

    CHECK(stage.layer.geometry() == stage.window.rect());

    driving::pump(50);

    const QRect after = stage.layer.bubbleRect();
    CHECK(QRect(QPoint(), least).adjusted(11, 11, -11, -11).contains(after));
    CHECK(after != before);
}

TEST_CASE("The layer stays over a widget that raises itself", "[tutorial][coach-layer]")
{
    Stage stage(big);

    auto* sheet = new QWidget(&stage.window);
    sheet->setGeometry(100, 100, 400, 400);
    sheet->show();
    sheet->raise();

    driving::pumpUntil(1000, [&] { return stage.window.children().last() == &stage.layer; });

    CHECK(stage.window.children().last() == &stage.layer);
    CHECK(stage.window.childAt(QPoint(200, 200)) == &stage.layer);
}
