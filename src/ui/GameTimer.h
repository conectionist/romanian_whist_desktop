#ifndef GAME_TIMER_H
#define GAME_TIMER_H

#include "paint/Theme.h"

#include <QString>
#include <QWidget>

#include <chrono>
#include <functional>

QT_BEGIN_NAMESPACE
class QTimer;
QT_END_NAMESPACE

namespace gametimer
{

// A time as the timer shows it: minutes and seconds, "0:00" and "12:47", and with hours from the
// first one on, "1:02:47". Whole seconds, with no zero before the leading figure.
QString textFor(std::chrono::seconds elapsed);

} // namespace gametimer

// How long the game has taken so far, in the middle of the menu bar: from the deal to the final
// results, whatever is open in between, a pause and a break included. It draws like the bar's
// items, in the muted colour, and takes neither the mouse nor the keyboard.
class GameTimer : public QWidget
{
    Q_OBJECT

public:
    // The system clock, not a steady one: a steady clock may stand still while a laptop sleeps,
    // and a game left open overnight would then come back a few minutes old.
    using Clock = std::chrono::system_clock;
    using Now = std::function<Clock::time_point()>;

    explicit GameTimer(QWidget* parent = nullptr);

    void setTheme(const Theme& theme);

    // Shown and counting from 0:00, whatever it showed before.
    void start();

    // Freezes at the time it has now and stays shown. Does nothing when it is not counting, so a
    // game that never started it leaves it hidden.
    void stop();

    // Hidden, and what it showed is forgotten.
    void clear();

    [[nodiscard]] bool isRunning() const { return running; }

    // What is shown, empty while hidden.
    [[nodiscard]] QString text() const { return shown; }

    // Where the time is read from, for tests. Set it before start(): a running timer's start was
    // read from the clock it had.
    void setClock(Now clock);

    // Shows the time the clock gives now, where the tick would at the next second. A test that
    // has moved the clock it set calls it, and does not wait for the tick.
    void refresh();

protected:
    void paintEvent(QPaintEvent* event) override;

private:
    // Milliseconds since start(), never below zero: a clock set back leaves the time at 0:00 and
    // does not count it backwards.
    [[nodiscard]] std::chrono::milliseconds sinceStart() const;

    Theme theme = Theme::light();

    Now readClock = []
    {
        return Clock::now();
    };
    Clock::time_point began;
    bool running = false;
    QString shown;

    // A single shot, aimed by refresh() at the next whole second of the game.
    QTimer* tick = nullptr;
};

#endif
