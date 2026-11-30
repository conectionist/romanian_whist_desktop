#ifndef SETTINGS_SHEET_H
#define SETTINGS_SHEET_H

#include "table/Motion.h"
#include "ui/Overlay.h"

QT_BEGIN_NAMESPACE
class QCheckBox;
class QSlider;
QT_END_NAMESPACE

// The menu bar's Settings: the bot speed, whether the round sheet waits for you,
// and how much the cards move (motion::Pace, where Off is also "reduce motion").
// Live: each change is applied at once to the game in play.
class SettingsSheet : public Overlay
{
    Q_OBJECT

public:
    explicit SettingsSheet(QWidget* parent = nullptr);

    // What the sheet opens on, without announcing it as a change.
    void setValues(int botSpeed, bool waitAfterEachRound, motion::Pace animations);

    // Done, so Enter closes, as the other overlays do.
    void focusDefault() override;

signals:
    // A control moved: the bot speed's position (newgame::SlowestSpeed to
    // FastestSpeed), the box, and the animations' pace.
    void settingsChanged(int botSpeed, bool waitAfterEachRound, motion::Pace animations);

    void closeRequested();

private:
    void announce();

    QSlider* speed = nullptr;
    QSlider* animations = nullptr;
    QCheckBox* waitEachRound = nullptr;
    SheetButton* done = nullptr;
};

#endif
