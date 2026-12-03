#include <catch2/catch_test_macros.hpp>

#include "MainWindow.h"
#include "RomanianTranslation.h"
#include "WindowDriving.h"
#include "table/TableView.h"
#include "ui/DropdownMenu.h"
#include "ui/MenuBar.h"
#include "ui/PauseOverlay.h"
#include "ui/RulesSheet.h"
#include "ui/SettingsSheet.h"

#include <QAction>
#include <QApplication>
#include <QDialog>
#include <QDockWidget>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QRadioButton>
#include <QStackedWidget>
#include <QString>
#include <QTimer>

#include <string>

// The window's File, Game and View menus: their rows, their keys and what they do to the game.
namespace
{
using driving::answerModalWatching;
using driving::pump;
using driving::pumpUntil;
using driving::requireChild;

// A key as the player presses it: sent to whatever has the keyboard, which is where Qt
// looks for a shortcut first.
void pressKey(QWidget* to, int key, Qt::KeyboardModifiers modifiers = Qt::NoModifier)
{
    QKeyEvent press(QEvent::KeyPress, key, modifiers);
    QKeyEvent release(QEvent::KeyRelease, key, modifiers);
    QCoreApplication::sendEvent(to, &press);
    QCoreApplication::sendEvent(to, &release);
}

QList<QAction*> rowsOf(const DropdownMenu* menu)
{
    return menu ? menu->actions() : QList<QAction*>();
}

}

TEST_CASE("The menu bar holds File Game and View with their rows in order", "[main-window]")
{
    MainWindow window;
    window.resize(1000, 700);
    window.show();
    pump(100);

    MenuBar* bar = window.findChild<MenuBar*>();
    REQUIRE(bar != nullptr);

    DropdownMenu* file = window.findChild<DropdownMenu*>("fileMenu");
    DropdownMenu* game = window.findChild<DropdownMenu*>("gameMenu");
    DropdownMenu* view = window.findChild<DropdownMenu*>("viewMenu");
    REQUIRE(file != nullptr);
    REQUIRE(game != nullptr);
    REQUIRE(view != nullptr);

    REQUIRE(bar->menu(MenuBar::Menu::File) == file);
    REQUIRE(bar->menu(MenuBar::Menu::Game) == game);
    REQUIRE(bar->menu(MenuBar::Menu::View) == view);

    QAction* newGame = requireChild<QAction>(window, "newGameAction");
    QAction* quit = requireChild<QAction>(window, "quitAction");
    QAction* pause = requireChild<QAction>(window, "pauseAction");
    QAction* settings = requireChild<QAction>(window, "settingsAction");
    QAction* rules = requireChild<QAction>(window, "rulesAction");
    QAction* log = requireChild<QDockWidget>(window, "logDock")->toggleViewAction();

    // File: New Game, Quit.
    REQUIRE(rowsOf(file) == QList<QAction*>({ newGame, quit }));
    REQUIRE(file->iconOf(newGame) == icons::Icon::NewGame);
    REQUIRE(file->iconOf(quit) == icons::Icon::Exit);

    // Game: Pause, Settings, Rules.
    REQUIRE(rowsOf(game) == QList<QAction*>({ pause, settings, rules }));
    REQUIRE(game->iconOf(pause) == icons::Icon::Pause);
    REQUIRE(game->iconOf(settings) == icons::Icon::Settings);
    REQUIRE(game->iconOf(rules) == icons::Icon::Rules);

    // View: Log with its tick, then Card art, a separator between.
    const QList<QAction*> viewRows = rowsOf(view);
    REQUIRE(viewRows.size() == 3);
    REQUIRE(viewRows.at(0) == log);
    REQUIRE(log->isCheckable());
    REQUIRE_FALSE(view->iconOf(log).has_value());
    REQUIRE(viewRows.at(1)->isSeparator());
    REQUIRE(menubar::labelOf(viewRows.at(2)->text()) == QStringLiteral("Card art..."));
    REQUIRE_FALSE(view->iconOf(viewRows.at(2)).has_value());

    REQUIRE(pause->text() == QStringLiteral("Pause"));
    REQUIRE(quit->text() == QStringLiteral("Quit"));
    REQUIRE(pause->shortcut() == QKeySequence(Qt::ALT | Qt::Key_X));
}

TEST_CASE("Pause in Game is greyed with nothing to pause", "[main-window]")
{
    MainWindow window;
    window.resize(1000, 700);
    window.show();
    pump(200);

    MenuBar* bar = requireChild<MenuBar>(window);
    DropdownMenu* game = bar->menu(MenuBar::Menu::Game);
    QAction* pause = requireChild<QAction>(window, "pauseAction");
    QAction* settings = requireChild<QAction>(window, "settingsAction");

    // On the menu page: greyed, and the keyboard opens Game on Settings past it.
    REQUIRE_FALSE(pause->isEnabled());

    bar->showMenu(MenuBar::Menu::Game);
    pump(20);
    REQUIRE(game->isVisible());
    REQUIRE(game->activeAction() == settings);

    pressKey(game, Qt::Key_Escape);
    pump(50);
    REQUIRE_FALSE(game->isVisible());

    // In a game: live, and chosen from the menu it pauses.
    answerModalWatching(window, 300);
    requireChild<QPushButton>(window, "newGame")->click();
    pump(1000);

    REQUIRE(pause->isEnabled());

    bar->showMenu(MenuBar::Menu::Game);
    pump(20);
    REQUIRE(game->activeAction() == pause);

    pressKey(game, Qt::Key_Return);
    pump(100);

    REQUIRE_FALSE(game->isVisible());

    PauseOverlay* overlay = requireChild<PauseOverlay>(window);
    REQUIRE(overlay->isVisible());
}

TEST_CASE("Quit in File closes the window and stops the game", "[main-window]")
{
    MainWindow window;
    window.resize(1000, 700);
    window.show();
    pump(200);

    answerModalWatching(window, 300);
    requireChild<QPushButton>(window, "newGame")->click();
    pump(1000);

    QStackedWidget* pages = requireChild<QStackedWidget>(window);
    QPlainTextEdit* log = requireChild<QPlainTextEdit>(window);
    REQUIRE(pages->currentIndex() == 1);

    // A game being played: its log grows.
    const int before = log->blockCount();
    REQUIRE(pumpUntil(5000, [&] { return log->blockCount() > before; }));

    MenuBar* bar = requireChild<MenuBar>(window);
    DropdownMenu* file = bar->menu(MenuBar::Menu::File);
    QAction* quit = window.findChild<QAction*>("quitAction");
    REQUIRE(quit != nullptr);

    // Down to Quit and Enter, as the player chooses it; no question asked.
    bar->showMenu(MenuBar::Menu::File);
    pump(20);
    pressKey(file, Qt::Key_Down);
    REQUIRE(file->activeAction() == quit);

    pressKey(file, Qt::Key_Return);
    pump(200);

    REQUIRE(QApplication::activeModalWidget() == nullptr);
    REQUIRE_FALSE(file->isVisible());
    REQUIRE_FALSE(window.isVisible());

    // And the game stopped with it: the log has its last line and gets no more.
    REQUIRE(log->toPlainText().contains(QStringLiteral("-- stopped --")));

    const int atClose = log->blockCount();
    pump(1000);
    REQUIRE(log->blockCount() == atClose);
}

TEST_CASE("A closed menu gives the keyboard back to the table", "[main-window]")
{
    MainWindow window;
    window.resize(1000, 700);
    window.show();
    window.activateWindow();
    pump(200);

    answerModalWatching(window, 300);
    requireChild<QPushButton>(window, "newGame")->click();
    pump(1000);

    TableView* table = window.findChild<TableView*>();
    MenuBar* bar = requireChild<MenuBar>(window);
    REQUIRE(table != nullptr);

    const auto keyboardOnTable = [&window, table]
    {
        pump(50);

        QWidget* focus = window.focusWidget();
        INFO("on " << (focus ? focus->objectName().toStdString() : std::string("nothing")));
        REQUIRE(qobject_cast<MenuBarButton*>(focus) == nullptr);
        REQUIRE(focus == table);
    };

    table->setFocus(Qt::OtherFocusReason);
    pump(20);

    // Opened by a press on the button and closed with Esc.
    MenuBarButton* view = bar->button(MenuBar::Menu::View);
    QMouseEvent press(QEvent::MouseButtonPress, QPointF(view->rect().center()),
                      QPointF(view->mapToGlobal(view->rect().center())), Qt::LeftButton,
                      Qt::LeftButton, Qt::NoModifier);
    QCoreApplication::sendEvent(view, &press);
    pump(20);
    REQUIRE(bar->openMenu() == bar->menu(MenuBar::Menu::View));

    pressKey(bar->openMenu(), Qt::Key_Escape);
    keyboardOnTable();

    // Opened from the keyboard, switched along the bar, and closed with Esc.
    bar->showMenu(MenuBar::Menu::File);
    pump(20);
    pressKey(bar->openMenu(), Qt::Key_Right);
    pump(20);
    REQUIRE(bar->openMenu() == bar->menu(MenuBar::Menu::Game));

    pressKey(bar->openMenu(), Qt::Key_Escape);
    keyboardOnTable();

    // A bar button Tab put the keyboard on keeps it when Space opened its menu, its first
    // row chosen as Alt+G would.
    MenuBarButton* game = bar->button(MenuBar::Menu::Game);
    game->setFocus(Qt::TabFocusReason);
    pump(20);
    REQUIRE(window.focusWidget() == game);

    pressKey(game, Qt::Key_Space);
    pump(20);
    REQUIRE(bar->openMenu() == bar->menu(MenuBar::Menu::Game));
    REQUIRE(bar->openMenu()->activeAction() == window.findChild<QAction*>("pauseAction"));

    pressKey(bar->openMenu(), Qt::Key_Escape);
    pump(50);
    REQUIRE(window.focusWidget() == game);

    // But a click on it is the mouse's, and the table takes the keyboard back.
    QMouseEvent click(QEvent::MouseButtonPress, QPointF(game->rect().center()),
                      QPointF(game->mapToGlobal(game->rect().center())), Qt::LeftButton,
                      Qt::LeftButton, Qt::NoModifier);
    QCoreApplication::sendEvent(game, &click);
    pump(20);
    REQUIRE(bar->openMenu() == bar->menu(MenuBar::Menu::Game));

    pressKey(bar->openMenu(), Qt::Key_Escape);
    keyboardOnTable();
}

TEST_CASE("Choosing Rules from Game leaves the keyboard on the sheet", "[main-window]")
{
    MainWindow window;
    window.resize(1000, 700);
    window.show();
    window.activateWindow();
    pump(200);

    MenuBar* bar = requireChild<MenuBar>(window);
    RulesSheet* rules = requireChild<RulesSheet>(window);
    QPushButton* newGame = requireChild<QPushButton>(window, "newGame");

    bar->showMenu(MenuBar::Menu::Game);
    pump(20);

    DropdownMenu* game = bar->openMenu();
    REQUIRE(game != nullptr);
    pressKey(game, Qt::Key_Down);
    REQUIRE(game->activeAction() == window.findChild<QAction*>("rulesAction"));

    pressKey(game, Qt::Key_Return);
    pump(100);

    REQUIRE(rules->isVisible());

    QWidget* focus = window.focusWidget();
    INFO("on " << (focus ? focus->objectName().toStdString() : std::string("nothing")));
    REQUIRE(qobject_cast<MenuBarButton*>(focus) == nullptr);
    REQUIRE(rules->isAncestorOf(focus));

    // And closed, back to the menu page's New Game.
    requireChild<QPushButton>(*rules, "rulesClose")->click();
    pump(50);
    REQUIRE(window.focusWidget() == newGame);
}

TEST_CASE("The Alt shortcuts open the sheets and the menus", "[main-window]")
{
    MainWindow window;
    window.resize(1000, 700);
    window.show();
    window.activateWindow();
    pump(200);

    MenuBar* bar = requireChild<MenuBar>(window);
    RulesSheet* rules = requireChild<RulesSheet>(window);
    SettingsSheet* settings = requireChild<SettingsSheet>(window);
    PauseOverlay* pause = requireChild<PauseOverlay>(window);

    const auto keyboard = [&window]
    {
        QWidget* focus = window.focusWidget();
        return focus ? focus : static_cast<QWidget*>(&window);
    };

    // Alt+R and Alt+S, on the menu page.
    pressKey(keyboard(), Qt::Key_R, Qt::AltModifier);
    pump(50);
    REQUIRE(rules->isVisible());

    pressKey(keyboard(), Qt::Key_S, Qt::AltModifier);
    pump(50);
    REQUIRE(settings->isVisible());
    REQUIRE_FALSE(rules->isVisible());

    requireChild<QPushButton>(*settings, "settingsDone")->click();
    pump(50);

    // Alt+X with nothing to pause does nothing.
    pressKey(keyboard(), Qt::Key_X, Qt::AltModifier);
    pump(50);
    REQUIRE_FALSE(pause->isVisible());

    // Alt+F, Alt+G and Alt+V open their menus, the first row chosen.
    const std::pair<Qt::Key, MenuBar::Menu> openers[] = { { Qt::Key_F, MenuBar::Menu::File },
                                                          { Qt::Key_G, MenuBar::Menu::Game },
                                                          { Qt::Key_V, MenuBar::Menu::View } };

    for(const auto& [key, which] : openers)
    {
        CAPTURE(static_cast<int>(which));

        pressKey(keyboard(), key, Qt::AltModifier);
        pump(20);

        DropdownMenu* menu = bar->menu(which);
        REQUIRE(bar->openMenu() == menu);
        REQUIRE(menu->activeAction() != nullptr);

        pressKey(menu, Qt::Key_Escape);
        pump(50);
        REQUIRE(bar->openMenu() == nullptr);

        // The offscreen platform gives an open menu the focus and does not hand it back. On
        // macOS the window stops being the active one with it, and a window shortcut needs one.
        window.activateWindow();
        pump(50);
    }

    // Alt+N opens the setup dialog, and Alt+X pauses the game it deals.
    bool dialogOpened = false;
    QTimer::singleShot(300, &window, [&dialogOpened]
    {
        if(QDialog* dialog = qobject_cast<QDialog*>(QApplication::activeModalWidget()))
        {
            dialogOpened = true;

            if(QRadioButton* watch = dialog->findChild<QRadioButton*>("watching"))
                watch->setChecked(true);

            dialog->done(QDialog::Accepted);
        }
    });

    pressKey(keyboard(), Qt::Key_N, Qt::AltModifier);
    pump(1000);
    REQUIRE(dialogOpened);

    QAction* pauseItem = requireChild<QAction>(window, "pauseAction");
    REQUIRE(pauseItem->isEnabled());

    // The offscreen platform does not hand activation back when the dialog goes, as a
    // window manager does, and a window shortcut needs an active window.
    window.activateWindow();
    pump(50);

    pressKey(keyboard(), Qt::Key_X, Qt::AltModifier);
    pump(50);
    REQUIRE(pause->isVisible());
}

TEST_CASE("The menu bar's menus and rows read in Romanian", "[main-window][language]")
{
    const RomanianTranslation romanian;

    MainWindow window;
    window.resize(1000, 700);
    window.show();
    pump(100);

    MenuBar* bar = requireChild<MenuBar>(window);
    REQUIRE(bar->button(MenuBar::Menu::File)->label() == QStringLiteral("Fișier"));
    REQUIRE(bar->button(MenuBar::Menu::Game)->label() == QStringLiteral("Joc"));
    REQUIRE(bar->button(MenuBar::Menu::View)->label() == QStringLiteral("Vizualizare"));

    QAction* pauseItem = requireChild<QAction>(window, "pauseAction");
    QAction* quitItem = requireChild<QAction>(window, "quitAction");
    REQUIRE(pauseItem->text() == QStringLiteral("Pauză"));
    REQUIRE(quitItem->text() == QStringLiteral("Ieșire"));
}
