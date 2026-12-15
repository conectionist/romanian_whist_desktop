#include "ScoreRaceSheet.h"

#include "paint/Fonts.h"
#include "paint/Paths.h"
#include "ui/RoundSheet.h"

#include <QBoxLayout>
#include <QCoreApplication>
#include <QEvent>
#include <QFontMetricsF>
#include <QKeyEvent>
#include <QLabel>
#include <QPainter>
#include <QPixmap>
#include <QSignalBlocker>
#include <QSlider>
#include <QTransform>
#include <QVariantAnimation>

#include <algorithm>
#include <cmath>
#include <utility>

namespace
{
// A row a player, and in it the bar, centred.
constexpr int rowHeight = 44;
constexpr qreal barHeight = 26.0;
constexpr qreal barRadius = 6.0;
constexpr int avatarSize = 32;
constexpr qreal avatarRadius = 6.0;
constexpr qreal avatarBorder = 1.0;

// Between where a bar ends and the avatar, the avatar and the score, and the score and the round's.
constexpr qreal tipGap = 8.0;
constexpr qreal partGap = 8.0;

// Between the place, the name, the star and the bars.
constexpr qreal labelGap = 8.0;
constexpr qreal longestName = 170.0;

// The zero line, and the rings that make a payout's glow, each a little wider and fainter.
constexpr qreal zeroLineWidth = 1.0;
constexpr int glowRings = 3;
constexpr qreal glowRingWidth = 2.0;
constexpr qreal glowRingAlpha = 0.22;

// The room a score has, so a bar's length is not what its text is.
constexpr int valueDigits = 3;

QFont nameFont(bool strong)
{
    QFont font = sheet::fontFor(sheet::Role::Body);

    if(strong)
        font.setWeight(QFont::Bold);

    return font;
}

QFont valueFont()
{
    QFont font = fonts::tabular(fonts::body());
    font.setPixelSize(18);
    return font;
}

QFont deltaFont()
{
    QFont font = fonts::tabular(fonts::body());
    font.setPixelSize(15);
    return font;
}

QColor faded(QColor colour, qreal by)
{
    colour.setAlphaF(colour.alphaF() * static_cast<float>(std::clamp(by, 0.0, 1.0)));
    return colour;
}

// Where the chart's parts lie across its width: the labels at the left, then the scale, which
// starts at its lowest score, with room at the right end for what follows a bar's end.
struct Geometry
{
    qreal placeWidth = 0.0;
    qreal nameLeft = 0.0;
    qreal nameWidth = 0.0;
    qreal starLeft = 0.0;
    qreal starWidth = 0.0;
    qreal valueWidth = 0.0;
    qreal deltaWidth = 0.0;
    qreal from = 0.0;
    qreal zero = 0.0;
    qreal perPoint = 0.0;
};

Geometry geometryFor(const scorerace::Series& series, qreal width)
{
    const QFontMetricsF names(nameFont(true));
    const QFontMetricsF values(valueFont());
    const QFontMetricsF deltas(deltaFont());

    Geometry geometry;
    geometry.placeWidth = names.horizontalAdvance(QStringLiteral("00."));

    qreal widest = 0.0;

    for(const scorerace::Player& player : series.players)
        widest = std::max(widest, names.horizontalAdvance(player.name));

    geometry.nameLeft = geometry.placeWidth + labelGap;
    geometry.nameWidth = std::min(widest, longestName);
    geometry.starLeft = geometry.nameLeft + geometry.nameWidth + labelGap;

    geometry.starWidth = names.horizontalAdvance(QStringLiteral("★"));

    geometry.valueWidth =
        std::max({ values.horizontalAdvance(sheet::number(series.axis.lo)),
                   values.horizontalAdvance(sheet::number(series.axis.hi)),
                   values.horizontalAdvance(QString(valueDigits, QLatin1Char('0'))) });
    geometry.deltaWidth = std::max(deltas.horizontalAdvance(roundsheet::signedScore(-10)),
                                   deltas.horizontalAdvance(roundsheet::signedScore(10)));

    const qreal tipRoom = tipGap + avatarSize + partGap + geometry.valueWidth + partGap
                        + geometry.deltaWidth;

    geometry.from = geometry.starLeft + geometry.starWidth + labelGap;

    const qreal to = width - tipRoom;

    geometry.perPoint = std::max(0.0, to - geometry.from) / (series.axis.hi - series.axis.lo);
    geometry.zero = geometry.from - series.axis.lo * geometry.perPoint;

    return geometry;
}

// What a bar is painted from.
struct Context
{
    const scorerace::Series& series;
    const Theme& theme;
    Geometry geometry;
    qreal width = 0.0;
    qreal height = 0.0;
};

void paintText(QPainter& painter, const QRectF& box, Qt::Alignment across, const QString& text,
               const QFont& font, const QColor& colour)
{
    painter.setFont(font);
    painter.setPen(colour);
    painter.drawText(box, static_cast<int>(across | Qt::AlignVCenter), text);
}

// The portrait as the seat's panel draws it: a brush over a rounded rect, because Qt draws a
// clipped picture aliased, with a hairline frame round it.
void paintAvatar(QPainter& painter, const Context& context, const std::string& id,
                 const QRectF& box)
{
    const qreal ratio = painter.device()->devicePixelRatioF();
    const QSizeF inside = box.size() - QSizeF(2.0 * avatarBorder, 2.0 * avatarBorder);

    QPixmap picture = context.theme.avatar(id, inside.toSize(), ratio);

    if(picture.isNull())
        return;

    picture.setDevicePixelRatio(1.0);

    const QPointF corner = box.topLeft() + QPointF(avatarBorder, avatarBorder);

    QTransform placed = QTransform::fromTranslate(corner.x(), corner.y());
    placed.scale(1.0 / ratio, 1.0 / ratio);

    QBrush brush(picture);
    brush.setTransform(placed);

    const QRectF face(corner, QSizeF(picture.size()) / ratio);
    const QRectF frame = face.adjusted(-avatarBorder, -avatarBorder, avatarBorder, avatarBorder);

    painter.fillPath(paths::roundedBand(frame, avatarRadius, face, avatarRadius - avatarBorder),
                     context.theme.table.portraitBorder);
    painter.fillPath(paths::rounded(face, avatarRadius - avatarBorder), brush);
}

// The place and the name, and the star of a winner at the end. The name is bold for you and for a
// winner, so neither is told by colour alone.
void paintLabels(QPainter& painter, const Context& context, const scorerace::Bar& bar, qreal top)
{
    const Theme::TablePalette& colours = context.theme.table;
    const scorerace::Player& player = context.series.players[static_cast<std::size_t>(bar.player)];
    const Geometry& geometry = context.geometry;

    const bool strong = player.isHuman || bar.star;
    const QFont font = nameFont(strong);

    const QRectF place(0.0, top, geometry.placeWidth, rowHeight);
    paintText(painter, place, Qt::AlignRight,
              QCoreApplication::translate("scorerace", "%1.").arg(bar.place), nameFont(false),
              colours.muted);

    const QRectF name(geometry.nameLeft, top, geometry.nameWidth, rowHeight);
    const QString text = QFontMetricsF(font).elidedText(player.name, Qt::ElideRight,
                                                        geometry.nameWidth);
    paintText(painter, name, Qt::AlignLeft, text, font, colours.cream);

    if(bar.star)
    {
        const QRectF star(geometry.starLeft, top, geometry.starWidth, rowHeight);
        paintText(painter, star, Qt::AlignLeft, QStringLiteral("★"), font, colours.goldBright);
    }
}

// A halo of rings, so a bar that has just been paid its streak shines without a blur to paint
// every frame.
void paintGlow(QPainter& painter, const Context& context, const QRectF& body, qreal glow)
{
    if(glow <= 0.0)
        return;

    const QColor ring = faded(context.theme.table.goldBright, glowRingAlpha * glow);

    for(int i = glowRings; i >= 1; i--)
    {
        const qreal reach = i * glowRingWidth;

        painter.fillPath(paths::rounded(body.adjusted(-reach, -reach, reach, reach),
                                        barRadius + reach),
                         ring);
    }
}

// Rightwards from where the bar ends on the positive side, which is the zero line for a bar below
// it: the avatar, the score and the round's score. No bar lies there, and nothing jumps as a bar
// crosses zero.
void paintTip(QPainter& painter, const Context& context, const scorerace::Bar& bar, qreal end,
              qreal middle)
{
    const Theme::TablePalette& colours = context.theme.table;
    const Geometry& geometry = context.geometry;
    const scorerace::Player& player = context.series.players[static_cast<std::size_t>(bar.player)];

    // The edge of what is laid so far, which each part moves out from.
    qreal edge = end + tipGap;

    const auto take = [&edge, middle](qreal width, qreal height)
    {
        const QRectF box(edge, middle - height / 2.0, width, height);
        edge += width + partGap;
        return box;
    };

    paintAvatar(painter, context, player.avatar, take(avatarSize, avatarSize));

    paintText(painter, take(geometry.valueWidth, rowHeight), Qt::AlignLeft,
              sheet::number(bar.shown), valueFont(), colours.cream);

    if(!bar.showsDelta)
        return;

    QColor tone = colours.muted;

    if(bar.delta > 0)
        tone = colours.good;
    else if(bar.delta < 0)
        tone = colours.bad;

    paintText(painter, take(geometry.deltaWidth, rowHeight), Qt::AlignLeft,
              roundsheet::signedScore(bar.delta), deltaFont(), tone);
}

void paintBar(QPainter& painter, const Context& context, const scorerace::Bar& bar)
{
    const Theme::TablePalette& colours = context.theme.table;
    const scorerace::Player& player = context.series.players[static_cast<std::size_t>(bar.player)];

    const qreal top = bar.slot * rowHeight;
    const qreal middle = top + rowHeight / 2.0;
    const qreal tip = context.geometry.zero + bar.value * context.geometry.perPoint;

    const QRectF body(std::min(tip, context.geometry.zero), middle - barHeight / 2.0,
                      std::abs(tip - context.geometry.zero), barHeight);

    // Everything of the bar is dimmed together, behind a winner.
    painter.setOpacity(bar.opacity);

    paintLabels(painter, context, bar, top);
    paintGlow(painter, context, body, bar.glow);

    // Your own bar is the brighter gold, and your name bold as well.
    painter.fillPath(paths::rounded(body, barRadius),
                     player.isHuman ? colours.goldBright : colours.gold);

    paintTip(painter, context, bar, std::max(tip, context.geometry.zero), middle);

    painter.setOpacity(1.0);
}
}

// ---- the chart ----

ScoreRaceChart::ScoreRaceChart(QWidget* parent) : QWidget(parent)
{
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
}

void ScoreRaceChart::setSeries(scorerace::Series given)
{
    race = std::move(given);
    now = {};

    updateGeometry();
    update();
}

void ScoreRaceChart::setMoment(const scorerace::Moment& moment)
{
    if(moment == now)
        return;

    now = moment;
    update();
}

void ScoreRaceChart::setTheme(const Theme& given)
{
    theme = given;
    update();
}

scorerace::Frame ScoreRaceChart::frame() const
{
    return scorerace::frameAt(race, now);
}

ScoreRaceChart::Scale ScoreRaceChart::scale() const
{
    const Geometry geometry = geometryFor(race, width());
    return { geometry.from, geometry.zero, geometry.perPoint };
}

QSize ScoreRaceChart::sizeHint() const
{
    return QSize(sheet::contentWidth,
                 rowHeight * static_cast<int>(std::max<std::size_t>(1, race.players.size())));
}

QSize ScoreRaceChart::minimumSizeHint() const
{
    return QSize(360, sizeHint().height());
}

void ScoreRaceChart::paintEvent(QPaintEvent*)
{
    if(race.players.empty())
        return;

    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setRenderHint(QPainter::TextAntialiasing);

    const Context context{ race, theme, geometryFor(race, width()), static_cast<qreal>(width()),
                           static_cast<qreal>(height()) };

    // The zero line only where a score can go below it; under every bar.
    if(race.axis.lo < 0)
    {
        painter.fillRect(QRectF(context.geometry.zero - zeroLineWidth / 2.0, 0.0, zeroLineWidth,
                                context.height),
                         theme.table.hudRule);
    }

    for(const scorerace::Bar& bar : frame().bars)
        paintBar(painter, context, bar);
}

// ---- the sheet ----

ScoreRaceSheet::ScoreRaceSheet(QWidget* parent) : Overlay(parent)
{
    QWidget* panel = this->panel();
    QVBoxLayout* inside = panelLayout();

    title = new QLabel(QCoreApplication::translate("scorerace", "Score race"), panel);
    title->setObjectName("raceTitle");
    dress(title, sheet::Role::Title);

    inside->addWidget(title);

    meta = new QLabel(panel);
    meta->setObjectName("raceMeta");
    dress(meta, sheet::Role::Meta);

    inside->addSpacing(2);
    inside->addWidget(meta);
    inside->addSpacing(16);

    chart = new ScoreRaceChart(panel);
    chart->setObjectName("raceChart");
    chart->setTheme(theme());

    inside->addWidget(chart);
    inside->addSpacing(14);

    // Play, Pause and Replay are as wide as the widest, so the slider beside it does not move
    // when the word changes.
    playButton = new SheetButton(QString(), SheetButton::Kind::Quiet, panel);
    playButton->setObjectName("racePlay");
    playButton->setColours(theme().table);

    // Enter on it, as Space: a button that is not the default takes Enter only if it asks to.
    playButton->setAutoDefault(true);
    playButton->installEventFilter(this);

    int widest = 0;

    for(const QString& word : { QCoreApplication::translate("scorerace", "Play"),
                                QCoreApplication::translate("scorerace", "Pause"),
                                QCoreApplication::translate("scorerace", "Replay") })
    {
        playButton->setText(word);
        widest = std::max(widest, playButton->sizeHint().width());
    }

    playButton->setMinimumWidth(widest);

    slider = new QSlider(Qt::Horizontal, panel);
    slider->setObjectName("raceSlider");
    slider->setPageStep(1);

    QHBoxLayout* controls = new QHBoxLayout;
    controls->setSpacing(16);
    controls->addWidget(playButton);
    controls->addWidget(slider, 1);

    inside->addLayout(controls);

    // Room for the longest a game's streak lines get, so a payout does not move the buttons.
    streak = new QLabel(panel);
    streak->setObjectName("raceStreak");
    dress(streak, sheet::Role::Note);
    streak->setAlignment(Qt::AlignHCenter | Qt::AlignTop);
    streak->setContentsMargins(0, 10, 0, 0);
    streak->hide();

    inside->addWidget(streak);

    closeButton = new SheetButton(QCoreApplication::translate("scorerace", "Close"),
                                  SheetButton::Kind::Primary, panel);
    closeButton->setObjectName("closeRace");
    closeButton->setDefault(true);

    addActions({ closeButton });

    clock = new QVariantAnimation(this);
    clock->setObjectName("raceClock");

    connect(clock, &QVariantAnimation::valueChanged, this,
            [this](const QVariant& value) { showAt(value.toInt()); });
    connect(clock, &QAbstractAnimation::stateChanged, this, [this] { updateButton(); });

    connect(playButton, &QPushButton::clicked, this, [this]
    {
        if(isPlaying())
            pause();
        else
            play();
    });

    connect(slider, &QSlider::valueChanged, this, [this](int value) { seekStep(value); });
    connect(closeButton, &QPushButton::clicked, this, &ScoreRaceSheet::closeRequested);

    showRace({}, motion::defaultPace);
}

ScoreRaceSheet::~ScoreRaceSheet()
{
    clock->stop();
}

void ScoreRaceSheet::showRace(scorerace::Series series, motion::Pace pace)
{
    clock->stop();

    schedule = scorerace::scheduleFor(series, pace);
    chart->setSeries(std::move(series));

    {
        const QSignalBlocker quiet(slider);
        slider->setRange(0, rounds());
    }

    slider->setEnabled(rounds() > 0);
    playButton->setEnabled(rounds() > 0);

    shownStep = -1;
    shownFinale = false;
    fitMeta();
    fitStreakLine();
    showAt(0);
    placeSheet();

    play();
    updateButton();
}

void ScoreRaceSheet::seekStep(int step)
{
    clock->stop();
    showAt(scorerace::msForStep(std::clamp(step, 0, rounds()), schedule));
    updateButton();
}

void ScoreRaceSheet::play()
{
    if(rounds() == 0)
        return;

    // From the start, once it has ended.
    const int from = position >= endMs() ? 0 : position;

    clock->stop();

    {
        // Set up quietly: a start value given to a clock that has run before would show a moment
        // it is not at.
        const QSignalBlocker quiet(clock);
        clock->setStartValue(from);
        clock->setEndValue(endMs());
        clock->setDuration(endMs() - from);
    }

    clock->start();

    // Shown at once, whether or not starting a clock reports its first value.
    showAt(from);
    updateButton();
}

void ScoreRaceSheet::pause()
{
    clock->stop();
    updateButton();
}

bool ScoreRaceSheet::isPlaying() const
{
    return clock->state() == QAbstractAnimation::Running;
}

int ScoreRaceSheet::step() const
{
    return slider->value();
}

void ScoreRaceSheet::focusDefault()
{
    playButton->setFocus(Qt::OtherFocusReason);
}

void ScoreRaceSheet::contentWidthChanged()
{
    fitMeta();
    fitStreakLine();
}

void ScoreRaceSheet::themeChanged()
{
    chart->setTheme(theme());
}

void ScoreRaceSheet::hideEvent(QHideEvent* event)
{
    Overlay::hideEvent(event);
    pause();
}

bool ScoreRaceSheet::eventFilter(QObject* watched, QEvent* event)
{
    if(watched == playButton && event->type() == QEvent::KeyPress)
    {
        const int key = static_cast<QKeyEvent*>(event)->key();

        if(key == Qt::Key_Left || key == Qt::Key_Right)
        {
            seekStep(step() + (key == Qt::Key_Right ? 1 : -1));
            return true;
        }
    }

    return Overlay::eventFilter(watched, event);
}

int ScoreRaceSheet::rounds() const
{
    return chart->series().rounds();
}

int ScoreRaceSheet::endMs() const
{
    return schedule.endMs();
}

void ScoreRaceSheet::showAt(int ms)
{
    position = ms;

    const scorerace::Moment moment = scorerace::momentAt(ms, schedule);
    chart->setMoment(moment);

    const int now = scorerace::stepOf(moment);
    const bool finale = chart->frame().finished;

    if(now == shownStep && finale == shownFinale)
        return;

    shownStep = now;
    shownFinale = finale;

    meta->setText(scorerace::metaFor(chart->series(), moment));
    streak->setText(scorerace::streakLines(chart->series(), now).join(QLatin1Char('\n')));

    // Moved by the race, which is not a player asking for a round.
    const QSignalBlocker quiet(slider);
    slider->setValue(now);
}

void ScoreRaceSheet::updateButton()
{
    const bool ended = rounds() > 0 && position >= endMs();

    if(isPlaying())
        playButton->setText(QCoreApplication::translate("scorerace", "Pause"));
    else if(ended)
        playButton->setText(QCoreApplication::translate("scorerace", "Replay"));
    else
        playButton->setText(QCoreApplication::translate("scorerace", "Play"));
}

void ScoreRaceSheet::fitMeta()
{
    const scorerace::Series& series = chart->series();
    const QFontMetrics metrics(meta->font());
    const QRect room(0, 0, std::max(1, contentWidth()), 0);

    int tallest = metrics.height();

    for(int step = 0; step <= series.rounds(); step++)
    {
        const QString text =
            scorerace::metaFor(series,
                               scorerace::momentAt(scorerace::msForStep(step, schedule), schedule));

        tallest = std::max(
            tallest,
            metrics.boundingRect(room, Qt::AlignHCenter | Qt::TextWordWrap, text).height());
    }

    meta->setMinimumHeight(tallest);
}

void ScoreRaceSheet::fitStreakLine()
{
    const scorerace::Series& series = chart->series();
    const QFontMetrics metrics(streak->font());
    const QRect room(0, 0, std::max(1, contentWidth()), 0);

    int tallest = 0;

    for(int round = 1; round <= series.rounds(); round++)
    {
        const QString lines = scorerace::streakLines(series, round).join(QLatin1Char('\n'));

        if(!lines.isEmpty())
        {
            tallest = std::max(
                tallest,
                metrics.boundingRect(room, Qt::AlignHCenter | Qt::TextWordWrap, lines).height());
        }
    }

    streak->setVisible(tallest > 0);

    if(tallest > 0)
        streak->setFixedHeight(tallest + streak->contentsMargins().top());
}
