#include <catch2/catch_test_macros.hpp>

#include "WindowDriving.h"
#include "ui/GameTimer.h"

#include <QTimer>
#include <QWidget>

#include <chrono>

// The game timer on its own, in a bare window, on a clock the test moves. What the window does
// with it, and how the menu bar places it, are MainWindowTests' and MenuBarTests'.
namespace
{
using namespace std::chrono_literals;
using driving::FakeClock;
using driving::pumpUntil;
using gametimer::textFor;

struct Fixture
{
    FakeClock clock;
    QWidget window;
    GameTimer* timer = new GameTimer(&window);

    Fixture()
    {
        clock.installOn(*timer);
        window.resize(300, 100);
        window.show();
    }

    // The tick is the timer's own, and a test that has moved the clock does not wait for it.
    void pass(std::chrono::milliseconds time)
    {
        clock.now += time;
        timer->refresh();
    }

    [[nodiscard]] QTimer* tick() const { return timer->findChild<QTimer*>(); }
};

}

TEST_CASE("The text is minutes and seconds, and hours from the first one on", "[game-timer]")
{
    REQUIRE(textFor(0s) == QStringLiteral("0:00"));
    REQUIRE(textFor(9s) == QStringLiteral("0:09"));
    REQUIRE(textFor(59s) == QStringLiteral("0:59"));
    REQUIRE(textFor(1min) == QStringLiteral("1:00"));
    REQUIRE(textFor(12min + 47s) == QStringLiteral("12:47"));
    REQUIRE(textFor(59min + 59s) == QStringLiteral("59:59"));

    // The minutes are padded once there are hours to lead them, as the seconds always are.
    REQUIRE(textFor(1h) == QStringLiteral("1:00:00"));
    REQUIRE(textFor(1h + 2min + 47s) == QStringLiteral("1:02:47"));
    REQUIRE(textFor(10h) == QStringLiteral("10:00:00"));
}

TEST_CASE("A timer nobody started is hidden and stays hidden", "[game-timer]")
{
    Fixture fixture;

    REQUIRE_FALSE(fixture.timer->isVisible());
    REQUIRE_FALSE(fixture.timer->isRunning());
    REQUIRE(fixture.timer->text().isEmpty());
    REQUIRE_FALSE(fixture.tick()->isActive());

    // The lesson ends in a final result without ever having started it.
    fixture.timer->stop();

    REQUIRE_FALSE(fixture.timer->isVisible());
    REQUIRE(fixture.timer->text().isEmpty());
}

TEST_CASE("A started timer shows 0:00 and counts whole seconds", "[game-timer]")
{
    Fixture fixture;

    fixture.timer->start();

    REQUIRE(fixture.timer->isVisible());
    REQUIRE(fixture.timer->isRunning());
    REQUIRE(fixture.timer->text() == QStringLiteral("0:00"));

    // A second is whole only when it is over.
    fixture.pass(999ms);
    REQUIRE(fixture.timer->text() == QStringLiteral("0:00"));

    fixture.pass(1ms);
    REQUIRE(fixture.timer->text() == QStringLiteral("0:01"));

    fixture.pass(12min + 46s);
    REQUIRE(fixture.timer->text() == QStringLiteral("12:47"));

    fixture.pass(50min);
    REQUIRE(fixture.timer->text() == QStringLiteral("1:02:47"));
}

TEST_CASE("A timer ticks by itself", "[game-timer]")
{
    Fixture fixture;

    fixture.timer->start();

    // Moved without a refresh: the tick, a second away, has to read it. The deadline is far past
    // that second, so a slow machine fails nothing here.
    fixture.clock.now += 3s;

    REQUIRE(pumpUntil(10000, [&] { return fixture.timer->text() == QStringLiteral("0:03"); }));
    REQUIRE(fixture.timer->isRunning());
}

TEST_CASE("The tick is aimed at the next whole second of the game", "[game-timer]")
{
    Fixture fixture;

    fixture.timer->start();

    // A single shot, and precise: an interval of a second would drift past each second's end, and
    // a figure would sooner or later be skipped.
    QTimer* tick = fixture.tick();
    REQUIRE(tick != nullptr);
    REQUIRE(tick->isSingleShot());
    REQUIRE(tick->timerType() == Qt::PreciseTimer);
    REQUIRE(tick->isActive());
    REQUIRE(tick->interval() == 1000);

    fixture.pass(2250ms);
    REQUIRE(tick->interval() == 750);

    fixture.pass(740ms);
    REQUIRE(tick->interval() == 10);

    // On the second itself, the next one is a whole second away.
    fixture.pass(10ms);
    REQUIRE(tick->interval() == 1000);
}

TEST_CASE("A timer that slept catches up in one step", "[game-timer]")
{
    Fixture fixture;

    fixture.timer->start();
    fixture.pass(5s);
    REQUIRE(fixture.timer->text() == QStringLiteral("0:05"));

    // A laptop shut for two hours: the next tick shows the time that went by, not the next second.
    fixture.pass(2h + 3min + 4s);
    REQUIRE(fixture.timer->text() == QStringLiteral("2:03:09"));
}

TEST_CASE("A clock set back never takes the time below zero", "[game-timer]")
{
    Fixture fixture;

    fixture.timer->start();
    fixture.pass(5s);
    REQUIRE(fixture.timer->text() == QStringLiteral("0:05"));

    fixture.pass(-10s);

    REQUIRE(fixture.timer->text() == QStringLiteral("0:00"));
    REQUIRE(fixture.timer->isRunning());

    // And the next tick is still a second away at most, not a negative wait.
    REQUIRE(fixture.tick()->isActive());
    REQUIRE(fixture.tick()->interval() > 0);
    REQUIRE(fixture.tick()->interval() <= 1000);
}

TEST_CASE("A stopped timer keeps the time it had and stays shown", "[game-timer]")
{
    Fixture fixture;

    fixture.timer->start();
    fixture.pass(5s);

    // The total at this moment, not at the last tick: the clock moved on since the last refresh.
    fixture.clock.now += 2s;
    fixture.timer->stop();

    REQUIRE(fixture.timer->isVisible());
    REQUIRE_FALSE(fixture.timer->isRunning());
    REQUIRE(fixture.timer->text() == QStringLiteral("0:07"));
    REQUIRE_FALSE(fixture.tick()->isActive());

    // Frozen: neither a refresh nor a second stop reads the clock again.
    fixture.pass(1h);
    fixture.timer->stop();

    REQUIRE(fixture.timer->text() == QStringLiteral("0:07"));
    REQUIRE(fixture.timer->isVisible());
}

TEST_CASE("A cleared timer is hidden and forgets what it showed", "[game-timer]")
{
    Fixture fixture;

    fixture.timer->start();
    fixture.pass(90s);
    REQUIRE(fixture.timer->text() == QStringLiteral("1:30"));

    fixture.timer->clear();

    REQUIRE_FALSE(fixture.timer->isVisible());
    REQUIRE_FALSE(fixture.timer->isRunning());
    REQUIRE(fixture.timer->text().isEmpty());
    REQUIRE_FALSE(fixture.tick()->isActive());

    // Cleared, it has no time to freeze either.
    fixture.pass(10s);
    fixture.timer->stop();

    REQUIRE_FALSE(fixture.timer->isVisible());
    REQUIRE(fixture.timer->text().isEmpty());
}

TEST_CASE("A timer started again begins at zero, whatever it showed", "[game-timer]")
{
    Fixture fixture;

    // Over a game that ended: frozen at its total, then the next game is dealt.
    fixture.timer->start();
    fixture.pass(65s);
    fixture.timer->stop();
    REQUIRE(fixture.timer->text() == QStringLiteral("1:05"));

    fixture.pass(1h);
    fixture.timer->start();

    REQUIRE(fixture.timer->isRunning());
    REQUIRE(fixture.timer->isVisible());
    REQUIRE(fixture.timer->text() == QStringLiteral("0:00"));

    // Over a game still running, as New Game replaces it.
    fixture.pass(30s);
    REQUIRE(fixture.timer->text() == QStringLiteral("0:30"));

    fixture.timer->start();
    REQUIRE(fixture.timer->text() == QStringLiteral("0:00"));

    fixture.pass(1s);
    REQUIRE(fixture.timer->text() == QStringLiteral("0:01"));
}

TEST_CASE("A new clock is read at once", "[game-timer]")
{
    FakeClock later;
    Fixture fixture;

    fixture.timer->start();
    REQUIRE(fixture.timer->text() == QStringLiteral("0:00"));

    // Another clock, which stands 12:47 on from where this one began. The tick that was waiting is
    // aimed by the old one, and the text must not wait for it.
    later.now = fixture.clock.now + 12min + 47s;
    later.installOn(*fixture.timer);

    REQUIRE(fixture.timer->text() == QStringLiteral("12:47"));
    REQUIRE(fixture.tick()->interval() == 1000);
}
