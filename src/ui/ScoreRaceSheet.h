#ifndef SCORE_RACE_SHEET_H
#define SCORE_RACE_SHEET_H

#include "paint/Theme.h"
#include "table/Motion.h"
#include "ui/Overlay.h"
#include "ui/ScoreRace.h"

#include <QSize>
#include <QWidget>

QT_BEGIN_NAMESPACE
class QLabel;
class QSlider;
class QVariantAnimation;
QT_END_NAMESPACE

// The bars of a race: a row a player, each bar from the zero line to its score, with the place and
// name to its left and the avatar, score and round's worth after its end on the positive side. It
// paints what scorerace::frameAt() says and keeps no state but the moment.
class ScoreRaceChart : public QWidget
{
    Q_OBJECT

public:
    explicit ScoreRaceChart(QWidget* parent = nullptr);

    // Replaces the race, and shows its start.
    void setSeries(scorerace::Series given);
    void setMoment(const scorerace::Moment& moment);
    void setTheme(const Theme& given);

    [[nodiscard]] const scorerace::Series& series() const { return race; }
    [[nodiscard]] scorerace::Moment moment() const { return now; }

    // What is painted now, for tests.
    [[nodiscard]] scorerace::Frame frame() const;

    // Where the scale lies across the chart, for tests: its left end, the zero line and the width
    // of a point.
    struct Scale
    {
        qreal from = 0.0;
        qreal zero = 0.0;
        qreal perPoint = 0.0;
    };
    [[nodiscard]] Scale scale() const;

    [[nodiscard]] QSize sizeHint() const override;
    [[nodiscard]] QSize minimumSizeHint() const override;

protected:
    void paintEvent(QPaintEvent* event) override;

private:
    scorerace::Series race;
    scorerace::Moment now;
    Theme theme = Theme::dark();
};

// The sheet over the game-over panel that replays the game's scores as a bar chart race: the
// chart, Play or Pause beside a slider over the rounds, and a line for a streak's payout. An
// Overlay like every sheet the menu bar opens, and closed back to what is under it.
class ScoreRaceSheet : public Overlay
{
    Q_OBJECT

public:
    explicit ScoreRaceSheet(QWidget* parent = nullptr);

    // Stops the clock while the widgets it reports to still stand.
    ~ScoreRaceSheet() override;

    // Fills the sheet with a race and starts it from the first round. At Off, which is also
    // reduce motion, the bars do not slide and nothing glows.
    void showRace(scorerace::Series series, motion::Pace pace);

    // Shows `step` settled, and pauses: 0 is before the first round.
    void seekStep(int step);

    // Plays from where the race is, or from the start once it has ended.
    void play();
    void pause();
    [[nodiscard]] bool isPlaying() const;

    // The round the race shows, which is the slider's.
    [[nodiscard]] int step() const;

    // Play, so Space or Enter pauses and plays.
    void focusDefault() override;

signals:
    void closeRequested();

protected:
    void contentWidthChanged() override;
    void themeChanged() override;

    // A race that is out of sight is paused.
    void hideEvent(QHideEvent* event) override;

    // Left and Right on the play button step the slider.
    bool eventFilter(QObject* watched, QEvent* event) override;

private:
    [[nodiscard]] int rounds() const;
    [[nodiscard]] int endMs() const;

    // Shows the race `ms` into its clock, and changes the words only when the round or the finale
    // does.
    void showAt(int ms);

    // The button's word for what it does next.
    void updateButton();

    // Heights fixed at the tallest the game will have, so the sheet never jumps: the line over the
    // chart, which wraps for a long announcement, and the streak line.
    void fitMeta();
    void fitStreakLine();

    QLabel* title = nullptr;
    QLabel* meta = nullptr;
    ScoreRaceChart* chart = nullptr;
    SheetButton* playButton = nullptr;
    QSlider* slider = nullptr;
    QLabel* streak = nullptr;
    SheetButton* closeButton = nullptr;

    // Linear over the race's own milliseconds. Never relied on for where the race is: that is
    // `position`, which a seek moves with the clock stopped.
    QVariantAnimation* clock = nullptr;

    scorerace::Schedule schedule;
    int position = 0;

    // The round the words and the slider last showed, and whether it was the finale's, so they are
    // set once a round.
    int shownStep = -1;
    bool shownFinale = false;
};

#endif
