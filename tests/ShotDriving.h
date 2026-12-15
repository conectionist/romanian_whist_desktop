#ifndef SHOT_DRIVING_H
#define SHOT_DRIVING_H

#include "MainWindow.h"
#include "WindowDriving.h"
#include "core/GameSnapshot.h"
#include "table/HandItem.h"
#include "ui/GameTimer.h"
#include "ui/NewGameDialog.h"

#include <QCheckBox>
#include <QComboBox>
#include <QLineEdit>
#include <QPushButton>
#include <QRadioButton>
#include <QSlider>
#include <QSpinBox>
#include <QString>
#include <QStringList>

#include <chrono>
#include <cstddef>
#include <memory>
#include <optional>
#include <string>

// What both picture tools, ScreenshotTool.cpp and ReadmePictures.cpp, need to deal a game through
// the real setup dialog and to say where it has got to.
namespace shots
{

using driving::DialogAnswer;
using driving::need;

// The window's game timer at `elapsed` and staying there, so that two runs' pictures show the same
// time and can be compared.
inline void holdTimerAt(MainWindow& window, std::chrono::seconds elapsed)
{
    GameTimer* timer = driving::requireChild<GameTimer>(window);

    // Started on a clock that has not moved, then moved on: the timer cannot be set to a time.
    const GameTimer::Clock::time_point began = GameTimer::Clock::now();
    timer->setClock([began] { return began; });
    timer->start();
    timer->setClock([began, elapsed] { return began + elapsed; });
}

// The fields of `got` that are not what `want` asked for, by name. A field added to newgame::Config
// that changes the game has to be added here, or the dialog is free to deal it at any value.
inline QStringList differences(const newgame::Config& want, const newgame::Config& got)
{
    QStringList wrong;

    const auto compare = [&wrong](bool same, const char* field)
    {
        if(!same)
            wrong << QString::fromUtf8(field);
    };

    compare(want.spectator == got.spectator, "spectator");
    compare(want.human == got.human, "human");
    compare(want.bots == got.bots, "bots");
    compare(want.botLevels == got.botLevels, "botLevels");
    compare(want.structure == got.structure, "structure");
    compare(want.endWithForeheadAndHidden == got.endWithForeheadAndHidden,
            "endWithForeheadAndHidden");
    compare(want.all1GamesAreForehead == got.all1GamesAreForehead, "all1GamesAreForehead");
    compare(want.shuffleSeed == got.shuffleSeed, "shuffleSeed");
    compare(want.botSpeed == got.botSpeed, "botSpeed");
    compare(want.waitAfterEachRound == got.waitAfterEachRound, "waitAfterEachRound");

    return wrong;
}

// Sets the dialog to `want` control by control, then reads back what it would deal and deals it.
inline void fillShotDialog(NewGameDialog& dialog, DialogAnswer& answer, const newgame::Config& want)
{
    // The choice of who sits at the table comes first: it moves the opponents slider's range.
    if(QRadioButton* mode = need<QRadioButton>(
           dialog, want.spectator ? QStringLiteral("watching") : QStringLiteral("playing"), answer))
        mode->setChecked(true);

    if(QLineEdit* name = need<QLineEdit>(dialog, QStringLiteral("humanName"), answer))
        name->setText(QString::fromStdString(want.human.name));

    // The index is the enum's own value: Male, then Female.
    if(QComboBox* gender = need<QComboBox>(dialog, QStringLiteral("humanGender"), answer))
        gender->setCurrentIndex(static_cast<int>(want.human.gender));

    // Before the rows: they follow the opponent count.
    if(QSlider* opponents = need<QSlider>(dialog, QStringLiteral("opponents"), answer))
        opponents->setValue(static_cast<int>(want.bots.size()));

    // The name last: a new gender or level draws a new name for a row that still shows the one
    // drawn for it, which could be the very name wanted here.
    for(std::size_t i = 0; i < want.bots.size(); i++)
    {
        if(QComboBox* gender = need<QComboBox>(dialog, QStringLiteral("botGender%1").arg(i),
                                               answer))
            gender->setCurrentIndex(static_cast<int>(want.bots.at(i).gender));

        // The index is the enum's own value, which is what BotLevels is ordered by.
        if(QComboBox* level = need<QComboBox>(dialog, QStringLiteral("botLevel%1").arg(i), answer))
            level->setCurrentIndex(static_cast<int>(want.botLevels.at(i)));

        if(QLineEdit* name = need<QLineEdit>(dialog, QStringLiteral("botName%1").arg(i), answer))
            name->setText(QString::fromStdString(want.bots.at(i).name));
    }

    const QString structure = want.structure == romanian_whist::GameStructure::S_181
                                ? QStringLiteral("structure181")
                                : QStringLiteral("structure818");

    if(QRadioButton* button = need<QRadioButton>(dialog, structure, answer))
        button->setChecked(true);

    if(QCheckBox* box = need<QCheckBox>(dialog, QStringLiteral("foreheadAndHidden"), answer))
        box->setChecked(want.endWithForeheadAndHidden);

    if(QCheckBox* box = need<QCheckBox>(dialog, QStringLiteral("allOnesForehead"), answer))
        box->setChecked(want.all1GamesAreForehead);

    if(QSlider* speed = need<QSlider>(dialog, QStringLiteral("speed"), answer))
        speed->setValue(want.botSpeed);

    if(QCheckBox* wait = need<QCheckBox>(dialog, QStringLiteral("waitEachRound"), answer))
        wait->setChecked(want.waitAfterEachRound);

    if(QCheckBox* fixedDeal = need<QCheckBox>(dialog, QStringLiteral("fixedDeal"), answer))
        fixedDeal->setChecked(want.shuffleSeed.has_value());

    if(QSpinBox* seed = need<QSpinBox>(dialog, QStringLiteral("seed"), answer);
       seed && want.shuffleSeed)
        seed->setValue(static_cast<int>(*want.shuffleSeed));

    // A control that is there but no longer feeds its setting, which only the dialog's own config()
    // can show; need() has already named the controls that are gone.
    for(const QString& field : differences(want, dialog.config()))
        answer.problems << QStringLiteral("the dialog would deal a different %1").arg(field);

    QPushButton* deal = need<QPushButton>(dialog, QStringLiteral("deal"), answer);

    if(!deal || !answer.problems.isEmpty())
    {
        dialog.reject();
        return;
    }

    if(!deal->isEnabled())
    {
        answer.problems << QStringLiteral("Deal is disabled: %1")
                               .arg(newgame::firstError(dialog.config())
                                        .value_or(QStringLiteral("no reason given")));
        dialog.reject();
        return;
    }

    // Clicked, not done(Accepted), so the dialog's own gate applies: a config it would refuse is
    // reported above, not dealt anyway and surfacing as a timeout at decision 0.
    deal->click();
}

// The first slot a click would play, or nothing when the hand is not asking.
inline std::optional<std::size_t> firstPlayableSlot(const HandItem& hand)
{
    for(std::size_t slot = 0; slot < hand.slotCount(); slot++)
    {
        if(hand.isPlayable(slot))
            return slot;
    }

    return std::nullopt;
}

// The moment, as words, for the line beside each picture and for every failure.
inline std::string describe(const std::shared_ptr<const GameSnapshot>& s)
{
    if(!s)
        return "no frame yet";

    return "round " + std::to_string(s->roundNumber) + " of " + std::to_string(s->roundCount)
         + ", trick " + std::to_string(s->trickNumber) + " of " + std::to_string(s->trickCount)
         + ", " + std::to_string(s->table.size()) + " on the table, "
         + std::to_string(s->hand.size()) + " in hand";
}

} // namespace shots

#endif
