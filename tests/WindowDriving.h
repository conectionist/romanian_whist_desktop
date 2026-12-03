#ifndef WINDOW_DRIVING_H
#define WINDOW_DRIVING_H

#include <catch2/catch_test_macros.hpp>

#include "table/BidStripItem.h"
#include "table/TableButtonItem.h"
#include "ui/NewGameDialog.h"

#include <QApplication>
#include <QCheckBox>
#include <QCoreApplication>
#include <QDialog>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QGraphicsScene>
#include <QGraphicsSceneMouseEvent>
#include <QObject>
#include <QPushButton>
#include <QRadioButton>
#include <QSlider>
#include <QSpinBox>
#include <QString>
#include <QStringList>
#include <QTimer>
#include <QWidget>

#include <functional>
#include <memory>
#include <source_location>
#include <string>
#include <string_view>

// What every test that drives the real window needs, in one place: two copies of a
// helper are two places a fix has to reach.

namespace driving
{

// Runs the event loop for a while. Not a sleep: the queued snapshots this is
// waiting for are delivered by the loop, so a blocking wait would hold the very
// thread that has to deliver them - the asymmetry HumanSeatTests records as
// "anything answering a prompt has to pump, not wait".
//
// AND NOT A SPIN. processEvents() with a time limit returns at once when the
// queue is empty, so a loop of those kept a core busy for the whole wait - on the
// machine whose game thread it was waiting for. WaitForMoreEvents blocks instead,
// and the tick is what bounds the block: with nothing else queued, an idle loop
// would otherwise sleep straight past the deadline.
inline void pump(int ms)
{
    QTimer tick;
    tick.start(20);

    QElapsedTimer clock;
    clock.start();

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

// CLICKS A BID ON THE STRIP AS A PLAYER DOES: a press and a release through the
// scene, at the middle of the bid's button, so the scene decides which item takes
// them. Found by the bid it offers rather than by position. False when the strip
// is not up or has no button for `bet`; a refused bid's click is made, and the
// strip refuses it.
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

// A CLICK ON ONE OF THE TABLE'S CORNER BUTTONS, through its scene as a player's
// goes: the button has to be shown, enabled and on top there to take it.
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

// A control found BY NAME, or a problem naming the one that was not there.
//
// THE DIFFERENCE FROM A BARE findChild() IS THE POINT. A lookup that comes back
// null and is skipped leaves that setting at whatever the dialog opened with, and
// nothing fails - a renamed control turns into a different game rather than an
// error. The caller still null-checks; it just cannot do so quietly.
template<class Control>
Control* need(QObject& parent, const QString& name, DialogAnswer& answer)
{
    Control* control = parent.findChild<Control*>(name);

    if(!control)
        answer.problems << QStringLiteral("no control named %1").arg(name);

    return control;
}

// A child of `parent` by type and, when given, name; a missing one fails this case, naming the
// caller's line, not the binary. A null name matches any. Not inside a REQUIRE, which would
// report it twice, nor a timer or nested exec(): a throw out of a slot ends the binary.
template<class Child>
Child* requireChild(QObject& parent, const QString& name = {},
                    std::source_location where = std::source_location::current())
{
    Child* child = parent.findChild<Child*>(name);

    if(!child)
    {
        const std::string_view path = where.file_name();
        const std::string_view file = path.substr(path.find_last_of("/\\") + 1);

        FAIL("no " << Child::staticMetaObject.className() << " named "
                   << (name.isNull() ? std::string("(any)") : name.toStdString()) << " under a "
                   << parent.metaObject()->className() << ", looked up at " << file << ":"
                   << where.line());
    }

    return child;
}

// Answers the setup dialog FROM INSIDE ITS NESTED EVENT LOOP. QDialog::exec()
// does not return until something answers it, so a test that clicked New Game
// and then looked would never reach the looking - the only way in is a timer
// that fires within that loop.
//
// THE PAUSE MENU NEEDS NONE OF THIS, which is what changed when it stopped
// being a modal dialog: it is a child widget, so its buttons are clicked
// directly and the assertion after the click just runs.
//
// Flips the dialog to "I'm watching" on the way past.
//
// A spectator game, because a seated game cannot show the pause working: at round 1
// the game thread is parked in makeBet() waiting for a bid, so nothing advances whether
// it is paused or not. The pause holds pace(), and only a game with bots to pace is
// ever inside one.
//
// `context` owns the timer, so one a failed test leaves queued goes with the window, not into
// the next test's dialog. Locals declared after the window are safe to capture: they die first,
// and ~MainWindow runs no events.
inline void answerModalWatching(QObject& context, int afterMs)
{
    QTimer::singleShot(afterMs, &context, []
    {
        QDialog* dialog = qobject_cast<QDialog*>(QApplication::activeModalWidget());
        if(!dialog)
            return;

        if(QRadioButton* watch = dialog->findChild<QRadioButton*>("watching"))
            watch->setChecked(true);

        dialog->done(QDialog::Accepted);
    });
}

// THE SHORTEST GAME THIS CLIENT CAN BE ASKED FOR, and the only reason to want
// one: a test about the END of a game has to get there. Watched, so the pause
// and the ending both work without a seat to answer prompts from; two bots,
// which is the smallest table and an 18-round schedule; and the slider at
// FastestSpeed, where pacingFor() scales every beat by zero.
//
// Every control is reached by NAME, which is D1's own finding - a positional
// findChildren<QLineEdit*>() typed a bot name into the seed box and asserted
// nothing, because every QSpinBox owns an editable QLineEdit of its own.
inline void answerModalShortWatchedGame(QObject& context, int afterMs)
{
    QTimer::singleShot(afterMs, &context, []
    {
        QDialog* dialog = qobject_cast<QDialog*>(QApplication::activeModalWidget());
        if(!dialog)
            return;

        if(QRadioButton* watch = dialog->findChild<QRadioButton*>("watching"))
            watch->setChecked(true);

        // AFTER the radio, which is what moves the spinner's range: a watched
        // game seats two bots at minimum, and setting the value first would set
        // it against the playing bounds.
        if(QSpinBox* opponents = dialog->findChild<QSpinBox*>("opponents"))
            opponents->setValue(2);

        if(QSlider* speed = dialog->findChild<QSlider*>("speed"))
            speed->setValue(newgame::FastestSpeed);

        dialog->done(QDialog::Accepted);
    });
}

// A PLAYED game, dealt as fast as the client can be asked to deal one. The
// dialog's defaults are already a seated game, so this leaves the radio alone
// and moves only the slider - where pacingFor() scales every beat by zero.
//
// THE SPEED IS NOT A CONVENIENCE HERE. With a human seated GameBridge::delayOf() picks 700ms
// rather than the spectator's 250 (section 4.1's split), so three bots bidding
// is some two seconds of a test waiting for nothing before the human is asked
// for a card.
inline void answerModalFastSeatedGame(QObject& context, int afterMs)
{
    QTimer::singleShot(afterMs, &context, []
    {
        QDialog* dialog = qobject_cast<QDialog*>(QApplication::activeModalWidget());
        if(!dialog)
            return;

        if(QSlider* speed = dialog->findChild<QSlider*>("speed"))
            speed->setValue(newgame::FastestSpeed);

        dialog->done(QDialog::Accepted);
    });
}

// A game that stops at every round sheet, dealt as fast as it can be. Section
// 16.1's dismissal setting, which is off by default - so this is the only
// helper that turns it on.
//
// WATCHED, AND THAT IS NOT A SHORTCUT AROUND THE SEAT. A seated game reaches no
// round sheet without somebody answering both prompts - round 1 is one card, so
// the human bids AND plays before anything is scored - and a case about the
// HOLD would then be half a case about answering prompts. The setting is not
// seated-only; a player watching bots may want to read each round just as much.
inline void answerModalWaitingWatchedGame(QObject& context, int afterMs)
{
    QTimer::singleShot(afterMs, &context, []
    {
        QDialog* dialog = qobject_cast<QDialog*>(QApplication::activeModalWidget());
        if(!dialog)
            return;

        if(QRadioButton* watch = dialog->findChild<QRadioButton*>("watching"))
            watch->setChecked(true);

        if(QSpinBox* opponents = dialog->findChild<QSpinBox*>("opponents"))
            opponents->setValue(2);

        if(QSlider* speed = dialog->findChild<QSlider*>("speed"))
            speed->setValue(newgame::FastestSpeed);

        if(QCheckBox* wait = dialog->findChild<QCheckBox*>("waitEachRound"))
            wait->setChecked(true);

        dialog->done(QDialog::Accepted);
    });
}

// A PLAYED GAME WITH NOTHING YET PLAYED IN IT, whatever the last game was: seated,
// as fast as it goes, and not waiting after a round - so it parks at your first
// bid, round 1's, with no trick won and no round scored. A new game's round 1 is
// the same number as the last game's, which is what makes it the test of what the
// window clears.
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

// Answers a modal dialog from inside its nested event loop, as the answerModal*
// helpers above do, and fails where they would skip or hang.
//
// IT KEEPS LOOKING. A single-shot timer that finds no dialog returns; if the
// dialog then opens late, exec() waits for an answer nobody is going to give.
// This polls until a `Dialog` is the active modal widget, so one that opens late,
// or under another modal, is still answered.
//
// AND IT GIVES UP LOUDLY. Past the deadline it closes every modal still up -
// which is what lets the caller's click() return - and says so in `answer`, so a
// dialog that never came is a failure with a message rather than a run that never
// ends.
//
// `fill` sets the dialog up and answers it, accepted or rejected, itself; it
// records whatever stopped it in `answer.problems`. The caller owns `poll` and
// `answer`, both of which must outlive the click() that opens the dialog, and
// stops `poll` and checks `answer` once that click() returns.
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
        if(Dialog* dialog = qobject_cast<Dialog*>(QApplication::activeModalWidget()))
        {
            poll.stop();
            answer.found = true;
            fill(*dialog, answer);
            return;
        }

        if(clock->elapsed() < deadlineMs)
            return;

        poll.stop();
        answer.problems << QStringLiteral("no %1 appeared within %2 ms")
                               .arg(QString::fromUtf8(Dialog::staticMetaObject.className()))
                               .arg(deadlineMs);

        // BOUNDED, so a modal that refuses to close turns a hang into a failure
        // rather than into a spin.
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
