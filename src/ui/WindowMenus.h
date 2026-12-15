#ifndef WINDOW_MENUS_H
#define WINDOW_MENUS_H

#include "paint/Theme.h"

#include <QObject>

#include <vector>

QT_BEGIN_NAMESPACE
class QAction;
class QMainWindow;
QT_END_NAMESPACE

class CardArtWindow;
class GameTimer;
class MenuBar;

// The window's menu bar - File, Game and View - and the actions in its menus. What a row
// asks of the window leaves as a signal, so the window decides what each one does.
class WindowMenus : public QObject
{
    Q_OBJECT

public:
    // Builds the bar and installs it with `window`'s setMenuWidget(). Never call menuBar()
    // on the window after it: that makes a QMenuBar, and installing that deletes this bar.
    // `logAction` is the log dock's own toggle, which goes in View as its Log row.
    WindowMenus(QMainWindow* window, QAction* logAction, const Theme& theme);

    // The game's time in the middle of the bar, which the window starts and stops.
    [[nodiscard]] GameTimer* gameTimer() const;

public slots:
    // Pause is greyed while the pause menu may not go up.
    void setPauseEnabled(bool enabled);

    // The tutorial: no menu opens and no row or shortcut does anything, and the bar looks as it
    // always does.
    void setLocked(bool locked);

signals:
    // A row was triggered, or its Alt shortcut pressed.
    void newGameRequested();
    void quitRequested();
    void pauseRequested();
    void settingsRequested();
    void rulesRequested();

    // A menu closed and the keyboard is on a bar button that did not open it, or on
    // nothing. The window gives it back to the page.
    void keyboardLeftBehind();

private:
    // Shows the card-art window, creating it the first time. Parented to the window
    // with Qt::Window, so it is a top-level window that dies with its owner.
    void showCardArt();

    QMainWindow* window = nullptr;

    // Kept because Pause is the one row that is greyed from outside.
    QAction* pauseAction = nullptr;

    MenuBar* bar = nullptr;
    std::vector<QAction*> rows;
    bool locked = false;
    bool pauseAllowed = true;

    // Null until View > Card art is first chosen. Qt owns it through the parent; this
    // is a handle for raising the existing window.
    CardArtWindow* cardArt = nullptr;
};

#endif // WINDOW_MENUS_H
