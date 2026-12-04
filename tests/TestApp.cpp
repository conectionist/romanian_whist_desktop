#include <catch2/catch_test_macros.hpp>
#include <catch2/reporters/catch_reporter_event_listener.hpp>
#include <catch2/reporters/catch_reporter_registrars.hpp>

#include "engine/MetaTypes.h"
#include "paint/Fonts.h"

#include <QApplication>
#include <QFont>

#include <memory>

// One QApplication for the whole test binary, on the offscreen platform: no display needed, and it
// ships inside qtbase. A queued connection needs an event loop, QPixmap a QGuiApplication, and
// QGraphicsScene a QApplication: given only a QGuiApplication it segfaults in libQt6Widgets.
namespace
{
class QtEnvironment : public Catch::EventListenerBase
{
public:
    using Catch::EventListenerBase::EventListenerBase;

    void testRunStarting(const Catch::TestRunInfo&) override
    {
        // The platform is chosen when the application is constructed, so set it before: later does
        // nothing, silently. Not a ctest property, which the bare binary under the sanitizers would
        // miss; only when empty, so `QT_QPA_PLATFORM=xcb` still wins.
        if(qEnvironmentVariableIsEmpty("QT_QPA_PLATFORM"))
            qputenv("QT_QPA_PLATFORM", "offscreen");

        // Windows has neither fontconfig nor CoreText to point the offscreen platform's font
        // database at the system fonts, so QFontDatabase::families() comes back empty and every
        // QFont resolves to nothing, setBold() included. Set before QApplication exists.
#ifdef Q_OS_WIN
        if(qEnvironmentVariableIsEmpty("QT_QPA_FONTDIR"))
            qputenv("QT_QPA_FONTDIR", qgetenv("SystemRoot") + "\\Fonts");
#endif

        // Must outlive every test and be constructed before any QObject that
        // cares about thread affinity. argc is held by value because
        // QApplication takes it by reference and keeps the reference.
        app = std::make_unique<QApplication>(argc, argv);

        // The same call main() makes: registered in one binary and not the other, the tests would
        // exercise a configuration the shipped program never runs.
        registerMetaTypes();

        // Also what main() does: without it every test lays text out in a face the program never
        // uses.
        fonts::registerBundled();

        // On Windows offscreen only: the platform asks for "Helvetica", which this FreeType
        // database cannot substitute, so Qt breaks the tie among families alphabetically and a
        // registered bundled face such as "Alegreya Sans" would sort ahead of every system face.
#ifdef Q_OS_WIN
        // Only offscreen: a `QT_QPA_PLATFORM=windows` run has the system's real font and no tie to
        // break, and pinning over it would make that run something other than the shipped
        // configuration it is for.
        if(QApplication::platformName() == QLatin1String("offscreen"))
        {
            // Pinned to Segoe UI, the face the shipped program gets, since the windows platform
            // plugin reads the system's UI font. Only the family is pinned, so the size stays
            // offscreen's 12 pt where the Windows UI font is normally 9 pt.
            QFont font = QApplication::font();
            font.setFamilies({ QStringLiteral("Segoe UI") });
            // FontsTests fails by name if the default is ever a bundled face, Segoe UI missing from
            // the fonts directory included.
            QApplication::setFont(font);
        }
#endif
    }

    void testRunEnded(const Catch::TestRunStats&) override { app.reset(); }

private:
    int argc = 1;
    char programName[16] = "desktop_tests";
    char* argv[2] = { programName, nullptr };

    std::unique_ptr<QApplication> app;
};
}

CATCH_REGISTER_LISTENER(QtEnvironment)
