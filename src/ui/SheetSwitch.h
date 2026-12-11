#ifndef SHEET_SWITCH_H
#define SHEET_SWITCH_H

#include "paint/Theme.h"
#include "ui/LitButton.h"

#include <QStringList>
#include <QWidget>

#include <vector>

// One of a SheetSwitch's choices: its words, on the buttons' green when chosen.
class SheetSwitchOption : public LitButton
{
    Q_OBJECT

public:
    SheetSwitchOption(const QString& text, QWidget* parent = nullptr);

    void setColours(const Theme::TablePalette& palette);

    [[nodiscard]] QSize sizeHint() const override;
    [[nodiscard]] QSize minimumSizeHint() const override;

protected:
    void paintEvent(QPaintEvent* event) override;

private:
    Theme::TablePalette colours;
};

// A row of choices in one gold-edged pill, exactly one of them chosen: the rules
// sheet's "At a glance" and "Full rules". Each choice is a button. Tab stops once in
// the row, as in a group of radio buttons, and Left and Right move along it.
class SheetSwitch : public QWidget
{
    Q_OBJECT

public:
    explicit SheetSwitch(const QStringList& choices, QWidget* parent = nullptr);

    [[nodiscard]] int current() const { return chosen; }
    void setCurrent(int index);

    [[nodiscard]] SheetSwitchOption* option(int index) const;

    void setColours(const Theme::TablePalette& palette);

signals:
    void currentChanged(int index);

protected:
    void paintEvent(QPaintEvent* event) override;
    bool eventFilter(QObject* watched, QEvent* event) override;

private:
    std::vector<SheetSwitchOption*> options;
    int chosen = 0;
    Theme::TablePalette colours;
};

#endif
