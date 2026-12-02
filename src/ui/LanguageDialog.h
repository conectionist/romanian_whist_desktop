#ifndef LANGUAGE_DIALOG_H
#define LANGUAGE_DIALOG_H

#include "paint/Panel.h"
#include "paint/Theme.h"
#include "ui/LitButton.h"

#include <QDialog>
#include <QPixmap>
#include <QRectF>
#include <QSize>
#include <QString>

#include <optional>
#include <vector>

class QPainter;

// The language the client runs in, chosen before the main window is built, so every
// string is made in it from the start. `--language en` or `--language ro` chooses
// without asking; otherwise LanguageDialog asks, Romanian lit to start.
namespace language
{

enum class Language
{
    English,
    Romanian,
};

// A code as the command line gives it: "en" or "ro", in any case, with or without
// a country ("ro_RO", "en-GB"). Anything else is none.
std::optional<Language> fromCode(const QString& code);

// "en" or "ro": what --language takes.
QString codeOf(Language language);

// The language the app runs in, set once by main() before the window is built. Read
// for what the translation cannot carry: the names New Game draws (playernames::).
// English until set, as in every test that does not set it.
Language current();
void setCurrent(Language language);

// The language's name in itself, which is how the dialog names it: "English",
// "Română".
QString nativeName(Language language);

// The compiled translation's resource, which qt_add_translations() embeds under
// :/i18n/; none for English, which is the source language.
QString translationResource(Language language);

// The flag the dialog shows for `language`, filling `box`: Romania's tricolour or
// the Union Flag, both at the box's 3:2 shape. Colour literals outside Theme: a
// flag is the same in every scheme.
void paintFlag(QPainter& painter, const QRectF& box, Language language);

} // namespace language

// One of the dialog's two buttons: the language's flag, and nothing else on its
// face. Its text is the language's name, which a screen reader reads and the
// dialog paints under it.
class FlagButton : public LitButton
{
    Q_OBJECT

public:
    FlagButton(language::Language language, QWidget* parent = nullptr);

    [[nodiscard]] language::Language language() const { return shown; }

    [[nodiscard]] QSize sizeHint() const override;
    [[nodiscard]] QSize minimumSizeHint() const override;

protected:
    void paintEvent(QPaintEvent* event) override;

private:
    language::Language shown;
};

// The room, the logo's one word and a flag per language, each named under its
// button: no words to translate. Run with exec() by main() before the main window
// exists: accepted with a choice, or rejected, and then the app quits.
class LanguageDialog : public QDialog
{
    Q_OBJECT

public:
    // Romanian has the keyboard, so Enter takes it.
    explicit LanguageDialog(QWidget* parent = nullptr);

    // What was chosen: Romanian until a button is pressed.
    [[nodiscard]] language::Language choice() const { return chosen; }

    // Where each language's name is drawn, under its button: read by the tests.
    static QRectF nameRect(const FlagButton* button);

protected:
    // The room, the logo, the buttons' panels and their names.
    void paintEvent(QPaintEvent* event) override;

    // What lights a button lights the panel painted behind it, and its name.
    bool eventFilter(QObject* watched, QEvent* event) override;

    // The button with the keyboard looks it whenever the dialog is the active window,
    // so Enter's answer is in plain sight. Focus lights a button only when Tab brought
    // it, so the keyboard is handed over again, as Tab would, after Qt's own handover.
    bool event(QEvent* event) override;

private:
    [[nodiscard]] const QPixmap& logo(qreal ratio) const;

    Theme theme = Theme::dark();
    language::Language chosen = language::Language::Romanian;

    std::vector<FlagButton*> buttons;

    mutable QPixmap logoPicture;
    mutable panel::Cache chrome;
};

#endif
