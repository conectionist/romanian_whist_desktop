#include "ui/WindowMenus.h"

#include "ui/CardArtWindow.h"
#include "ui/DropdownMenu.h"
#include "ui/MenuBar.h"

#include <QAction>
#include <QKeySequence>
#include <QMainWindow>
#include <QShortcut>

WindowMenus::WindowMenus(QMainWindow* window, QAction* logAction, const Theme& theme)
    : QObject(window), window(window)
{
    // A QAction each, so a row's trigger, greyed state and shortcut are Qt's. Alt and a
    // letter is the shortcut: a painted label has no underline to show a mnemonic with.
    QAction* newGameAction = new QAction(tr("New Game"), window);
    newGameAction->setObjectName(QStringLiteral("newGameAction"));
    newGameAction->setShortcut(QKeySequence(Qt::ALT | Qt::Key_N));
    connect(newGameAction, &QAction::triggered, this, &WindowMenus::newGameRequested);

    QAction* quitAction = new QAction(tr("Quit"), window);
    quitAction->setObjectName(QStringLiteral("quitAction"));
    connect(quitAction, &QAction::triggered, this, &WindowMenus::quitRequested);

    // The pause menu's way in for the mouse; Esc is the keyboard's.
    pauseAction = new QAction(tr("Pause"), window);
    pauseAction->setObjectName(QStringLiteral("pauseAction"));
    pauseAction->setShortcut(QKeySequence(Qt::ALT | Qt::Key_X));
    connect(pauseAction, &QAction::triggered, this, &WindowMenus::pauseRequested);

    // Both live on every page. Settings changes the game in play and the next
    // one; Rules gives the rules for the game on the table, or on the menu page
    // for the one New Game will offer.
    QAction* settingsAction = new QAction(tr("Settings"), window);
    settingsAction->setObjectName(QStringLiteral("settingsAction"));
    settingsAction->setShortcut(QKeySequence(Qt::ALT | Qt::Key_S));
    connect(settingsAction, &QAction::triggered, this, &WindowMenus::settingsRequested);

    QAction* rulesAction = new QAction(tr("Rules"), window);
    rulesAction->setObjectName(QStringLiteral("rulesAction"));
    rulesAction->setShortcut(QKeySequence(Qt::ALT | Qt::Key_R));
    connect(rulesAction, &QAction::triggered, this, &WindowMenus::rulesRequested);

    // On the window too: an action's shortcut works only from a visible widget it is on,
    // and a closed menu is not one.
    rows = { newGameAction, pauseAction, settingsAction, rulesAction };
    window->addActions({ rows.begin(), rows.end() });

    DropdownMenu* file = new DropdownMenu(tr("File"), window);
    file->setObjectName(QStringLiteral("fileMenu"));
    file->addItem(newGameAction, icons::Icon::NewGame);
    file->addItem(quitAction, icons::Icon::Exit);

    DropdownMenu* game = new DropdownMenu(tr("Game"), window);
    game->setObjectName(QStringLiteral("gameMenu"));
    game->addItem(pauseAction, icons::Icon::Pause);
    game->addItem(settingsAction, icons::Icon::Settings);
    game->addItem(rulesAction, icons::Icon::Rules);

    // The developer's menu: the log is the thing to reach for when the table looks wrong.
    DropdownMenu* view = new DropdownMenu(tr("View"), window);
    view->setObjectName(QStringLiteral("viewMenu"));

    // Qt's own action for the dock, not one of ours.
    logAction->setText(tr("&Log"));
    view->addItem(logAction);

    view->addSeparator();

    QAction* cardArtAction = view->addAction(tr("&Card art..."));
    connect(cardArtAction, &QAction::triggered, this, &WindowMenus::showCardArt);

    bar = new MenuBar({ file, game, view }, window);
    bar->setTheme(theme);
    window->setMenuWidget(bar);

    // A button opens its menu on a press, so a shortcut's click would do nothing.
    const auto opener = [window, this](Qt::Key key, MenuBar::Menu which)
    {
        QShortcut* shortcut = new QShortcut(QKeySequence(Qt::ALT | key), window);
        connect(shortcut, &QShortcut::activated, bar, [this, which] { bar->showMenu(which); });
    };

    opener(Qt::Key_F, MenuBar::Menu::File);
    opener(Qt::Key_G, MenuBar::Menu::Game);
    opener(Qt::Key_V, MenuBar::Menu::View);

    // A closed menu gives the keyboard back to the window's focus widget. A bar button keeps
    // it only if the keyboard opened the menu from there; otherwise the page takes it.
    connect(bar, &MenuBar::menuClosed, this, [this, window](bool keyboardOnBar)
    {
        if(keyboardOnBar)
            return;

        QWidget* focus = window->focusWidget();

        if(!focus || qobject_cast<MenuBarButton*>(focus))
            emit keyboardLeftBehind();
    });
}

GameTimer* WindowMenus::gameTimer() const
{
    return bar->gameTimer();
}

void WindowMenus::setPauseEnabled(bool enabled)
{
    pauseAllowed = enabled;
    pauseAction->setEnabled(enabled && !locked);
}

void WindowMenus::setLocked(bool lock)
{
    locked = lock;
    bar->setLocked(lock);

    for(QAction* row : rows)
        row->setEnabled(!lock);

    pauseAction->setEnabled(pauseAllowed && !lock);
}

void WindowMenus::showCardArt()
{
    if(!cardArt)
        cardArt = new CardArtWindow(window);

    cardArt->show();

    // Both, and in this order: show() on an already-open window that is behind
    // another one does nothing visible, and a minimized one needs the state
    // cleared before raising means anything.
    cardArt->setWindowState(cardArt->windowState() & ~Qt::WindowMinimized);
    cardArt->raise();
    cardArt->activateWindow();
}
