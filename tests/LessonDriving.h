#ifndef LESSON_DRIVING_H
#define LESSON_DRIVING_H

#include "MainWindow.h"
#include "ShotDriving.h"
#include "WindowDriving.h"
#include "table/BidStripItem.h"
#include "table/TableScene.h"
#include "tutorial/Coach.h"
#include "ui/CoachLayer.h"
#include "ui/NewGameDialog.h"
#include "ui/PauseOverlay.h"

#include <QAction>
#include <QPushButton>
#include <QTest>
#include <QTimer>
#include <QWidget>

#include <cstdint>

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

// An ordinary game dealt from the menu page, through the setup dialog as it opens but for `seed`,
// which fixes the deal and so the face you get.
inline void dealOrdinaryGame(MainWindow& window, std::uint32_t seed)
{
    newgame::Config want = newgame::defaults();
    want.shuffleSeed = seed;

    QTimer poll;
    DialogAnswer answer;

    answerModalStrictly<NewGameDialog>(poll, answer,
                                       [&want](NewGameDialog& dialog, DialogAnswer& found)
    { shots::fillShotDialog(dialog, found, want); });
    requireChild<QPushButton>(window, "newGame")->click();
    poll.stop();

    REQUIRE(answer.found);
    REQUIRE(answer.problems.isEmpty());
}

// The game in play left again by Pause and Main menu. Ends on the menu page.
inline void backToTheMenu(MainWindow& window)
{
    requireChild<QAction>(window, "pauseAction")->trigger();
    requireChild<QPushButton>(*requireChild<PauseOverlay>(window), "mainMenu")->click();
    pump(100);
}

// A fixed deal as the last game's, so that the lesson after it gives you the same face every time.
// Ends on the menu page.
inline void fixTheFace(MainWindow& window, std::uint32_t seed)
{
    dealOrdinaryGame(window, seed);
    backToTheMenu(window);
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

// Plays the lesson on by the one press each step asks for, as a player does, until `target` is
// shown. The last step is not pressed.
inline void playLessonTo(MainWindow& window, int target)
{
    const auto shownNumber = [&window]
    {
        const tutorial::Step* step = lessonStep(window);
        return step ? step->number : 0;
    };

    for(;;)
    {
        REQUIRE(pumpUntil(30000, [&] { return shownNumber() != 0; }));

        const int number = shownNumber();

        if(number >= target)
            return;

        pressRight(window, "gameOverMainMenu");

        REQUIRE(pumpUntil(30000, [&] { return shownNumber() > number; }));
    }
}

}

#endif
