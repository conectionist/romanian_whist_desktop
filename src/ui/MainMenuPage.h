#ifndef MAIN_MENU_PAGE_H
#define MAIN_MENU_PAGE_H

#include "paint/Icons.h"
#include "paint/Panel.h"
#include "paint/Theme.h"
#include "ui/LitButton.h"

#include <QPixmap>
#include <QSize>
#include <QWidget>

#include <vector>

// One of the menu page's buttons: page.html's .panel.btn, a gold line icon and
// a heading-face label, in device-independent pixels. It paints only its face
// (tablebutton::paintFace()): the page paints the panel and its shadow.
class MenuPageButton : public LitButton
{
    Q_OBJECT

public:
    MenuPageButton(icons::Icon icon, const QString& text, QWidget* parent = nullptr);

    void setColours(const Theme::TablePalette& palette);

    // .panel.btn's size for its label: 76 tall, as wide as its icon and label
    // with 22 either side (tablebutton::sizeFor()).
    [[nodiscard]] QSize sizeHint() const override;
    [[nodiscard]] QSize minimumSizeHint() const override;

protected:
    void paintEvent(QPaintEvent* event) override;

private:
    icons::Icon icon;
    Theme::TablePalette colours;
};

// The screen the client opens on, and returns to when a game is abandoned: New Game,
// Tutorial and Quit, in the table's look. A page and not a dialog, so that no game exists
// while it is up: it is shown only after a game is stopped and joined.
namespace menupage
{

// The logo plaque is drawn at twice its size on the table: the page's title.
inline constexpr qreal logoScale = 2.0;

// Between the plaque and the first button, and between two buttons - the corner
// buttons' own gap (tablespace::buttonGap).
inline constexpr int logoGap = 40;
inline constexpr int buttonGap = 14;

} // namespace menupage

class MainMenuPage : public QWidget
{
    Q_OBJECT

public:
    explicit MainMenuPage(QWidget* parent = nullptr);

    // The one palette the window owns, handed down like every other widget's.
    void setTheme(const Theme& theme);

    // Puts the keyboard on New Game, so Enter deals - where it goes back to when
    // a sheet over this page closes.
    void focusNewGame();

    // Where the logo plaque is drawn - the plaque itself, without its shadow: read
    // by the tests, and by the window, to open the New Game dialog over it.
    [[nodiscard]] QRect logoRect() const;

signals:
    void newGameRequested();
    void tutorialRequested();
    void quitRequested();

protected:
    // The room, the logo, and the buttons' panels under their faces.
    void paintEvent(QPaintEvent* event) override;

    // Lays the logo and the buttons out, centred on the page.
    void resizeEvent(QResizeEvent* event) override;

    // The buttons' cursor and keyboard, which light the panels this paints.
    bool eventFilter(QObject* watched, QEvent* event) override;

private:
    void layOut();

    // The logo at `ratio`, painted once per ratio and palette.
    [[nodiscard]] const QPixmap& logo(qreal ratio) const;

    Theme theme = Theme::dark();

    MenuPageButton* newGame = nullptr;
    MenuPageButton* tutorial = nullptr;
    MenuPageButton* quit = nullptr;
    std::vector<MenuPageButton*> buttons;

    // Where the logo's centre is.
    QPointF logoCentre;

    mutable QPixmap logoPicture;
    mutable Theme::TablePalette logoPalette;

    // The buttons' panels, plain and lit, with their shadows.
    mutable panel::Cache chrome;
};

#endif
