#ifndef WINDOW_DRIVING_H
#define WINDOW_DRIVING_H

#include <catch2/catch_test_macros.hpp>

#include "table/BidStripItem.h"
#include "table/TableButtonItem.h"
#include "ui/GameTimer.h"
#include "ui/NewGameDialog.h"
#include "ui/Overlay.h"

#include <QApplication>
#include <QCheckBox>
#include <QCoreApplication>
#include <QDialog>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QGraphicsScene>
#include <QGraphicsSceneMouseEvent>
#include <QLabel>
#include <QObject>
#include <QPushButton>
#include <QRadioButton>
#include <QSlider>
#include <QSpinBox>
#include <QString>
#include <QStringList>
#include <QTimer>
#include <QWidget>

#include <chrono>
#include <functional>
#include <memory>
#include <source_location>
#include <string>
#include <string_view>

// What every test that drives the real window needs, in one place: two copies of a
// helper are two places a fix has to reach.

namespace driving
{

// The time a game timer reads in a test. It stands where it is put and moves only when the test
// moves it, so what the timer shows does not depend on how fast the machine is. It has to outlive
// the timer that reads it, and stay where it is.
struct FakeClock
{
    GameTimer::Clock::time_point now;

    FakeClock() = default;
    FakeClock(const FakeClock&) = delete;
    FakeClock& operator=(const FakeClock&) = delete;

    void installOn(GameTimer& timer)
    {
        timer.setClock([this] { return now; });
    }
};

// Runs the event loop for a while. Not a sleep: the queued snapshots this is waiting for are
// delivered by the loop, so a blocking wait would hold the very thread that has to deliver them.
inline void pump(int ms)
{
    // Bounds the block below: with nothing else queued, an idle loop would otherwise sleep straight
    // past the deadline.
    QTimer tick;
    tick.start(20);

    QElapsedTimer clock;
    clock.start();

    // Not a spin: processEvents() with a time limit returns at once when the queue is empty, which
    // would keep a core busy for the whole wait, on the machine whose game thread it is waiting
    // for. WaitForMoreEvents blocks instead.
    while(clock.elapsed() < ms)
        QCoreApplication::processEvents(QEventLoop::WaitForMoreEvents);
}

// Pumps until `ready` answers true, or until the deadline. Returns what it last
// saw, so the caller asserts on a bool rather than on a hang - a game that never
// ends must fail a test rather than stop it. Blocks between events as pump() does.
inline bool pumpUntil(int limitMs, const std::function<bool()>& ready)
{
    QTimer tick;
    tick.start(20);

    QElapsedTimer clock;
    clock.start();

    while(clock.elapsed() < limitMs)
    {
        if(ready())
            return true;

        QCoreApplication::processEvents(QEventLoop::WaitForMoreEvents);
    }

    return ready();
}

// Clicks a bid on the strip as a player does: a press and a release through the scene, at the
// middle of the bid's button, so the scene decides which item takes them. False when the strip is
// not up or has no button for `bet`; a refused bid's click is made, and the strip refuses it.
inline bool clickBid(BidStripItem& strip, unsigned int bet)
{
    QGraphicsScene* scene = strip.scene();
    const QRectF button = strip.buttonRect(bet);

    if(!scene || !strip.isVisible() || button.isEmpty())
        return false;

    const QPointF at = strip.mapToScene(button.center());

    QGraphicsSceneMouseEvent down(QEvent::GraphicsSceneMousePress);
    down.setScenePos(at);
    down.setButton(Qt::LeftButton);
    down.setButtons(Qt::LeftButton);
    QCoreApplication::sendEvent(scene, &down);

    QGraphicsSceneMouseEvent up(QEvent::GraphicsSceneMouseRelease);
    up.setScenePos(at);
    up.setButton(Qt::LeftButton);
    QCoreApplication::sendEvent(scene, &up);

    return true;
}

// Clicks one of the table's corner buttons through its scene, as a player's click goes: the button
// has to be shown, enabled and on top there to take it.
inline void clickCorner(TableButtonItem* button)
{
    QGraphicsScene* scene = button->scene();
    REQUIRE(scene != nullptr);
    REQUIRE(button->isVisible());

    const QPointF middle = button->mapRectToScene(QRectF(QPointF(), button->size())).center();

    QGraphicsSceneMouseEvent down(QEvent::GraphicsSceneMousePress);
    down.setScenePos(middle);
    down.setButton(Qt::LeftButton);
    down.setButtons(Qt::LeftButton);
    QCoreApplication::sendEvent(scene, &down);

    QGraphicsSceneMouseEvent up(QEvent::GraphicsSceneMouseRelease);
    up.setScenePos(middle);
    up.setButton(Qt::LeftButton);
    QCoreApplication::sendEvent(scene, &up);
}

// What answerModalStrictly() saw: whether the dialog it was waiting for came, and
// everything that stopped it answering the way it was asked to. Empty problems
// and `found` together are the only success.
struct DialogAnswer
{
    bool found = false;
    QStringList problems;
};

// A control found by name, or a problem naming the one that was not there. A bare findChild() that
// comes back null and is skipped leaves that setting at what the dialog opened with, so a renamed
// control would turn into a different game, not an error.
template<class Control>
Control* need(QObject& parent, const QString& name, DialogAnswer& answer)
{
    Control* control = parent.findChild<Control*>(name);

    if(!control)
        answer.problems << QStringLiteral("no control named %1").arg(name);

    return control;
}

// The caller's file name and line, as the failure messages below name them.
inline std::string callerOf(const std::source_location& where)
{
    const std::string_view path = where.file_name();
    const std::string_view file = path.substr(path.find_last_of("/\\") + 1);

    return std::string(file) + ":" + std::to_string(where.line());
}

// The three helpers below fail this case, naming the caller's line, where a missing child, cell or
// heading would crash the binary. Not inside a `REQUIRE`, which would report it twice, nor a timer
// or nested exec(): a throw out of a slot ends the binary.

// A child of `parent` by type and, when given, name; a null name matches any.
template<class Child>
Child* requireChild(QObject& parent, const QString& name = {},
                    std::source_location where = std::source_location::current())
{
    Child* child = parent.findChild<Child*>(name);

    if(!child)
    {
        FAIL("no " << Child::staticMetaObject.className() << " named "
                   << (name.isNull() ? std::string("(any)") : name.toStdString()) << " under a "
                   << parent.metaObject()->className() << ", looked up at " << callerOf(where));
    }

    return child;
}

// A cell of a `SheetTable`, row 0 being the first under the headings.
inline QLabel* requireCell(const SheetTable& table, int row, int column,
                           std::source_location where = std::source_location::current())
{
    QLabel* cell = table.cell(row, column);

    if(!cell)
    {
        FAIL("no cell at row " << row << ", column " << column << " in a SheetTable of "
                               << table.rowCount() << " rows, looked up at " << callerOf(where));
    }

    return cell;
}

// A column's heading.
inline QLabel* requireHeading(const SheetTable& table, int column,
                              std::source_location where = std::source_location::current())
{
    QLabel* heading = table.heading(column);

    if(!heading)
    {
        FAIL("no heading at column " << column << " in a SheetTable, looked up at "
                                     << callerOf(where));
    }

    return heading;
}

// Answers the setup dialog from inside its nested event loop: QDialog::exec() does not return until
// something answers it, so only a timer firing within that loop can. The pause menu needs none of
// this: it is a child widget, so its buttons are clicked directly.
inline void answerModalWatching(QObject& context, int afterMs)
{
    // `context` owns the timer, so one a failed test leaves queued goes with the window, not into
    // the next test's dialog.
    QTimer::singleShot(afterMs, &context, []
    {
        QDialog* dialog = qobject_cast<QDialog*>(QApplication::activeModalWidget());
        if(!dialog)
            return;

        // A spectator game, because a seated game cannot show the pause working: at round 1 the
        // game thread is parked in makeBet() waiting for a bid, so nothing advances paused or not.
        // The pause holds pace(), and only a game with bots to pace is ever inside one.
        if(QRadioButton* watch = dialog->findChild<QRadioButton*>("watching"))
            watch->setChecked(true);

        // Not held at each round sheet, so the game runs on by itself.
        if(QCheckBox* wait = dialog->findChild<QCheckBox*>("waitEachRound"))
            wait->setChecked(false);

        dialog->done(QDialog::Accepted);
    });
}

// The shortest game this client can be asked for, for a test that has to reach the end of one:
// watched, so no seat has to answer prompts; two bots, the smallest table, 20 rounds; and the
// slider at FastestSpeed, where pacingFor() scales every beat by zero.
inline void answerModalShortWatchedGame(QObject& context, int afterMs)
{
    QTimer::singleShot(afterMs, &context, []
    {
        QDialog* dialog = qobject_cast<QDialog*>(QApplication::activeModalWidget());
        if(!dialog)
            return;

        // Every control is reached by name: a positional findChildren<QLineEdit*>() would type a
        // bot name into the seed box and assert nothing, because every QSpinBox owns an editable
        // QLineEdit of its own.
        if(QRadioButton* watch = dialog->findChild<QRadioButton*>("watching"))
            watch->setChecked(true);

        // After the radio, which is what moves the slider's range: a watched game seats two bots
        // at minimum, and setting the value first would set it against the playing bounds.
        if(QSlider* opponents = dialog->findChild<QSlider*>("opponents"))
            opponents->setValue(2);

        if(QSlider* speed = dialog->findChild<QSlider*>("speed"))
            speed->setValue(newgame::FastestSpeed);

        // Not held at each round sheet, so the game runs on by itself.
        if(QCheckBox* wait = dialog->findChild<QCheckBox*>("waitEachRound"))
            wait->setChecked(false);

        dialog->done(QDialog::Accepted);
    });
}

// A played game, dealt as fast as the client can be asked to deal one. The dialog's defaults are
// already a seated game, so this leaves the radio alone and moves the slider, where pacingFor()
// scales every beat by zero.
inline void answerModalFastSeatedGame(QObject& context, int afterMs)
{
    QTimer::singleShot(afterMs, &context, []
    {
        QDialog* dialog = qobject_cast<QDialog*>(QApplication::activeModalWidget());
        if(!dialog)
            return;

        // The speed is no convenience here: with a human seated GameBridge::delayOf() picks 700 ms
        // rather than the spectator's 250, so the dialog's three bots bidding would be some two
        // seconds of a test waiting for nothing before the human is asked for a card.
        if(QSlider* speed = dialog->findChild<QSlider*>("speed"))
            speed->setValue(newgame::FastestSpeed);

        // Not held at each round sheet, so the game runs on by itself.
        if(QCheckBox* wait = dialog->findChild<QCheckBox*>("waitEachRound"))
            wait->setChecked(false);

        dialog->done(QDialog::Accepted);
    });
}

// A game that stops at every round sheet, dealt as fast as it can be. The wait-after-each-round
// setting is on by default; this sets it anyway, so the case does not lean on the default.
inline void answerModalWaitingWatchedGame(QObject& context, int afterMs)
{
    QTimer::singleShot(afterMs, &context, []
    {
        QDialog* dialog = qobject_cast<QDialog*>(QApplication::activeModalWidget());
        if(!dialog)
            return;

        // Watched, not a shortcut around the seat: a seated game reaches no round sheet until
        // somebody answers both prompts, round 1 being one card, so a case about the hold would be
        // half about answering prompts. The setting is not seated-only.
        if(QRadioButton* watch = dialog->findChild<QRadioButton*>("watching"))
            watch->setChecked(true);

        if(QSlider* opponents = dialog->findChild<QSlider*>("opponents"))
            opponents->setValue(2);

        if(QSlider* speed = dialog->findChild<QSlider*>("speed"))
            speed->setValue(newgame::FastestSpeed);

        if(QCheckBox* wait = dialog->findChild<QCheckBox*>("waitEachRound"))
            wait->setChecked(true);

        dialog->done(QDialog::Accepted);
    });
}

// A played game with nothing yet played in it, whatever the last game was: seated, fast and not
// waiting after a round, so it parks at your first bid with no trick won and no round scored. Round
// 1 repeats the last game's number, which is what makes it the test of what the window clears.
inline void answerModalFreshSeatedGame(QObject& context, int afterMs)
{
    QTimer::singleShot(afterMs, &context, []
    {
        QDialog* dialog = qobject_cast<QDialog*>(QApplication::activeModalWidget());
        if(!dialog)
            return;

        if(QRadioButton* play = dialog->findChild<QRadioButton*>("playing"))
            play->setChecked(true);

        if(QSlider* speed = dialog->findChild<QSlider*>("speed"))
            speed->setValue(newgame::FastestSpeed);

        if(QCheckBox* wait = dialog->findChild<QCheckBox*>("waitEachRound"))
            wait->setChecked(false);

        dialog->done(QDialog::Accepted);
    });
}

// Answers a modal dialog from inside its nested event loop, as the answerModal* helpers above do,
// and fails where they would skip or hang. The caller owns `poll` and `answer`, which must outlive
// the click() that opens the dialog, and stops `poll` and checks `answer` once click() returns.
template<class Dialog>
void answerModalStrictly(QTimer& poll, DialogAnswer& answer,
                         std::function<void(Dialog&, DialogAnswer&)> fill, int deadlineMs = 10000)
{
    auto clock = std::make_shared<QElapsedTimer>();
    clock->start();

    poll.setInterval(50);

    QObject::connect(&poll, &QTimer::timeout, &poll,
                     [&poll, &answer, fill = std::move(fill), clock, deadlineMs]
    {
        // Polled until a `Dialog` is the active modal widget, not a single shot: a dialog that
        // opens late, or under another modal, is still answered, where a single shot that finds
        // none would return and leave exec() waiting for an answer nobody gives.
        if(Dialog* dialog = qobject_cast<Dialog*>(QApplication::activeModalWidget()))
        {
            poll.stop();
            answer.found = true;
            // `fill` sets the dialog up and answers it, accepted or rejected, itself, and records
            // whatever stopped it in `answer.problems`.
            fill(*dialog, answer);
            return;
        }

        if(clock->elapsed() < deadlineMs)
            return;

        poll.stop();
        // Said in `answer`, so a dialog that never came is a failure with a message rather than a
        // run that never ends.
        answer.problems << QStringLiteral("no %1 appeared within %2 ms")
                               .arg(QString::fromUtf8(Dialog::staticMetaObject.className()))
                               .arg(deadlineMs);

        // Closes every modal still up, which is what lets the caller's click() return. Bounded, so
        // a modal that refuses to close turns a hang into a failure rather than into a spin.
        for(int i = 0; i < 8; i++)
        {
            QWidget* modal = QApplication::activeModalWidget();

            if(!modal)
                break;

            modal->close();
        }
    });

    poll.start();
}

} // namespace driving

#endif
