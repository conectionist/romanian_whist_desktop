#ifndef LESSON_DRIVING_H
#define LESSON_DRIVING_H

#include "MainWindow.h"
#include "WindowDriving.h"
#include "table/BidStripItem.h"
#include "table/TableScene.h"
#include "tutorial/Coach.h"
#include "ui/CoachLayer.h"

#include <QPushButton>
#include <QTest>
#include <QWidget>

// The tutorial's presses in the real window, as a player makes them. The tests of the lesson and
// the picture tool, which walks it to the steps it takes pictures at, both need them.
namespace driving
{

// The coach's layer that is up, not one taken down and waiting to be deleted.
inline CoachLayer* lessonLayer(const QWidget& window)
{
    for(CoachLayer* found : window.findChildren<CoachLayer*>("coachLayer"))
    {
        if(found->isVisible())
            return found;
    }

    return nullptr;
}

// The step on show, or null between steps and when there is no lesson.
inline const tutorial::Step* lessonStep(const QWidget& window)
{
    const CoachLayer* layer = lessonLayer(window);
    return layer ? layer->shownStep() : nullptr;
}

// The one press the step on show asks for. `finish` is the button that ends the lesson:
// playAgain or gameOverMainMenu.
inline void pressRight(MainWindow& window, const char* finish)
{
    const tutorial::Step* step = lessonStep(window);
    REQUIRE(step != nullptr);

    auto* scene = requireChild<TableScene>(window);

    switch(step->ending)
    {
    case tutorial::Ending::Next:
        QTest::mouseClick(lessonLayer(window)->nextButton(), Qt::LeftButton);
        break;

    case tutorial::Ending::Bid:
        REQUIRE(clickBid(*scene->bidStripItem(),
                         static_cast<unsigned int>(step->click.front().index)));
        break;

    // By the key, as the step says: 1 is the leftmost card.
    case tutorial::Ending::Card:
        QTest::keyClick(&window, static_cast<Qt::Key>(Qt::Key_1 + step->click.front().index));
        break;

    case tutorial::Ending::LastTrick: clickCorner(scene->lastTrickButton()); break;

    case tutorial::Ending::Close:
        requireChild<QPushButton>(window, "closeLastTrick")->click();
        break;

    case tutorial::Ending::Continue:
        requireChild<QPushButton>(window, "continueRound")->click();
        break;

    case tutorial::Ending::Finish: requireChild<QPushButton>(window, finish)->click(); break;
    }
}

}

#endif
