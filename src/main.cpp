#include "MainWindow.h"

#include "engine/MetaTypes.h"
#include "paint/Fonts.h"
#include "ui/LanguageDialog.h"

#include <QApplication>
#include <QCommandLineOption>
#include <QCommandLineParser>
#include <QIcon>
#include <QTranslator>

#include <optional>

int main(int argc, char* argv[])
{
    QApplication a(argc, argv);

    // Before any connect(): a queued signal needs its payload types registered.
    registerMetaTypes();

    // After the QApplication, which owns the font database, and before
    // MainWindow, so no widget ever lays text out without these faces.
    fonts::registerBundled();

    // Before the language dialog, the first window. X11 takes the window's class from the
    // application name, which would otherwise be the AppImage's file name. Launchers match the
    // window to the .desktop file by that class and by the desktop file name.
    QCoreApplication::setApplicationName(QStringLiteral("romanian_whist_desktop"));
#ifndef Q_OS_MACOS
    // On macOS this icon would replace the bundle's in the Dock while the game runs, larger, since
    // the bundle's keeps Apple's margin. A window there shows no icon of its own.
    QApplication::setWindowIcon(QIcon(QStringLiteral(":/icon/romanian_whist_desktop.png")));
#endif
    QGuiApplication::setDesktopFileName(QStringLiteral("romanian_whist_desktop"));

    // The language, before anything is built in it: --language en|ro says it, and
    // without one the player is asked, Romanian lit to start. Chosen first, every
    // string the window makes is made in it.
    QCommandLineParser parser;
    parser.setApplicationDescription(QStringLiteral("Romanian Whist, the desktop client."));
    const QCommandLineOption helpOption = parser.addHelpOption();

    const QCommandLineOption languageOption(
        QStringLiteral("language"),
        QStringLiteral("Start in this language without asking: en (English) "
                       "or ro (Romanian)."),
        QStringLiteral("code"));
    parser.addOption(languageOption);

    // parse() and not process(), which ends the app on any option it does not know:
    // a launcher or an old shortcut that passes one would stop it starting. An unknown
    // option, or --language with no code, is warned about and the app carries on.
    if(!parser.parse(QCoreApplication::arguments()))
        qWarning("%s Carrying on.", qPrintable(parser.errorText()));

    // Help is still process()'s to print, --help-all's too, and it ends the app.
    if(parser.isSet(helpOption) || parser.isSet(QStringLiteral("help-all")))
        parser.process(a);

    std::optional<language::Language> chosen;

    // Empty when not given, and when given with no code, which parse() has warned of.
    const QString code = parser.value(languageOption);

    if(!code.isEmpty())
    {
        chosen = language::fromCode(code);

        if(!chosen)
            qWarning("Unknown language \"%s\": use en or ro. Asking instead.", qPrintable(code));
    }

    if(!chosen)
    {
        LanguageDialog ask;

        // Closed without an answer: there is nothing to show yet, so the app ends.
        if(ask.exec() != QDialog::Accepted)
            return 0;

        chosen = ask.choice();
    }

    QTranslator translator;
    const QString resource = language::translationResource(*chosen);
    language::Language running = *chosen;

    if(!resource.isEmpty())
    {
        if(translator.load(resource))
        {
            QApplication::installTranslator(&translator);
        }
        else
        {
            qWarning("Could not load the translation %s: starting in English.",
                     qPrintable(resource));
            running = language::Language::English;
        }
    }

    // For what the translation does not carry: the players' names New Game draws.
    // The language the app runs in, not the one asked for: a translation that
    // failed to load starts the app in English, and its names with it.
    language::setCurrent(running);

    MainWindow w;

    // Maximized: the table is drawn at the window's scale, and a maximized window
    // draws it at its largest while keeping the title bar and the taskbar.
    // Restoring it gives the .ui's size, raised to the window's minimum.
    w.showMaximized();
    return QApplication::exec();
}
