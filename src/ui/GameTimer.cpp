#include "ui/GameTimer.h"

#include "paint/Fonts.h"
#include "ui/MenuBar.h"

#include <QFontMetricsF>
#include <QPainter>
#include <QTimer>

#include <algorithm>
#include <cmath>
#include <utility>

QString gametimer::textFor(std::chrono::seconds elapsed)
{
    const long long total = elapsed.count();
    const long long hours = total / 3600;
    const long long minutes = total / 60 % 60;
    const long long seconds = total % 60;

    const QChar zero = QLatin1Char('0');

    if(hours == 0)
        return QStringLiteral("%1:%2").arg(minutes).arg(seconds, 2, 10, zero);

    return QStringLiteral("%1:%2:%3")
        .arg(hours)
        .arg(minutes, 2, 10, zero)
        .arg(seconds, 2, 10, zero);
}

GameTimer::GameTimer(QWidget* parent) : QWidget(parent)
{
    // As tall as a bar item, and as wide as the longest text it shows: every figure is as wide
    // as the next in Belleza, so the text does not move as the figures change.
    const QFontMetricsF metrics(menubar::labelFont());

    setFixedSize(static_cast<int>(std::ceil(metrics.horizontalAdvance(QStringLiteral("00:00:00")))),
                 menubar::itemHeight);

    setAttribute(Qt::WA_TransparentForMouseEvents);
    setFocusPolicy(Qt::NoFocus);

    tick = new QTimer(this);
    tick->setSingleShot(true);
    tick->setTimerType(Qt::PreciseTimer);
    connect(tick, &QTimer::timeout, this, &GameTimer::refresh);

    hide();
}

void GameTimer::setTheme(const Theme& _theme)
{
    theme = _theme;
    update();
}

void GameTimer::start()
{
    began = readClock();
    running = true;

    show();
    refresh();
}

void GameTimer::stop()
{
    if(!running)
        return;

    // The total at this moment, not at the last tick.
    refresh();

    running = false;
    tick->stop();
}

void GameTimer::clear()
{
    running = false;
    tick->stop();

    shown.clear();
    hide();
}

void GameTimer::setClock(Now clock)
{
    readClock = std::move(clock);
    refresh();
}

std::chrono::milliseconds GameTimer::sinceStart() const
{
    return std::max(std::chrono::milliseconds::zero(),
                    std::chrono::duration_cast<std::chrono::milliseconds>(readClock() - began));
}

void GameTimer::refresh()
{
    if(!running)
        return;

    const std::chrono::milliseconds since = sinceStart();
    const QString text =
        gametimer::textFor(std::chrono::duration_cast<std::chrono::seconds>(since));

    if(text != shown)
    {
        shown = text;
        update();
    }

    // At the next whole second of the game: an interval of a second would drift past it, and a
    // figure would sooner or later be skipped.
    tick->start(std::chrono::milliseconds(1000) - since % 1000);
}

void GameTimer::paintEvent(QPaintEvent*)
{
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing);

    const QFont font = menubar::labelFont();
    const QFontMetricsF metrics(font);
    const qreal line = metrics.lineSpacing();

    painter.setFont(font);
    painter.setPen(theme.table.muted);

    // The line box centred on the height puts the baseline where File, Game and View have theirs.
    painter.drawText(QPointF((width() - metrics.horizontalAdvance(shown)) / 2.0,
                             fonts::baselineIn(metrics, (height() - line) / 2.0, line)),
                     shown);
}
