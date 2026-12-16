cmake_minimum_required(VERSION 3.21)

project(romanian_whist_desktop
    VERSION 2.8.0
    DESCRIPTION "Qt desktop client for Romanian Whist"
    LANGUAGES CXX)

# ---------------------------------------------------------------------------
# Qt
# ---------------------------------------------------------------------------

# Qt6::Gui passes OpenGL::GL on to us. Its default, libglvnd's libOpenGL and libGLX, ends up in
# the executable's DT_NEEDED although nothing here calls OpenGL, and many desktops lack libOpenGL.
# libGL is already needed by Qt's own libraries, so the linker drops it from ours.
set(OpenGL_GL_PREFERENCE LEGACY)

# Qt 6 only, since Qt 5 is untested, and 6.7 or newer: the translation keywords SOURCE_TARGETS,
# QT_EXCLUDE_SOURCES_FROM_TRANSLATION and LRELEASE_TARGET arrived in 6.7, and older Qt reads them as
# file or target names instead of failing with a version message.
find_package(Qt6 6.7 REQUIRED COMPONENTS Widgets LinguistTools Svg)
if(CMAKE_SYSTEM_NAME STREQUAL "Linux" AND NOT OPENGL_gl_LIBRARY)
    message(WARNING "libGL.so not found (apt install libgl-dev): the executable will need "
                    "libOpenGL.so.0, which many desktops lack.")
endif()

# Turns on AUTOMOC and AUTOUIC and the rest of the modern defaults, so they do not have to be set
# one at a time, but not AUTORCC: a .qrc listed as a target source embeds nothing without it.
qt_standard_project_setup(REQUIRES 6.7)

# MSVC compiles one .cpp per cl.exe invocation by default, which leaves most of a CI runner's cores
# idle. /MP compiles the files of one project in parallel. Set before any add_subdirectory() so it
# reaches the engine and Catch2 too: it changes how many files compile at once, not the output.
if(MSVC)
    add_compile_options(/MP)
endif()

# ---------------------------------------------------------------------------
# Application
# ---------------------------------------------------------------------------

# Everything but main(), so the tests have something to link against. qt_add_library rather than
# add_library so the Qt tooling treats it as a Qt target: MainWindow needs AUTOMOC for Q_OBJECT and
# AUTOUIC for its .ui.
qt_add_library(desktop_core STATIC
    src/MainWindow.h
    src/MainWindow.cpp
    src/MainWindow.ui        # AUTOUIC turns this into ui_MainWindow.h

    src/core/CardOrder.h
    src/core/CardOrder.cpp
    src/core/GameSnapshot.h
    src/core/PlayerProfile.h
    src/core/HandLayout.h
    src/core/HandLayout.cpp
    src/core/Snapshot.h
    src/core/Snapshot.cpp

    src/engine/GameAbandoned.h
    src/engine/GameHolds.h
    src/engine/GameStep.h
    src/engine/Prompts.h
    src/engine/RoundResult.h
    src/engine/QtMoveProvider.h
    src/engine/QtMoveProvider.cpp
    src/engine/GameBridge.h
    src/engine/GameBridge.cpp
    src/engine/GameController.h
    src/engine/GameController.cpp
    src/engine/MetaTypes.h
    src/engine/MetaTypes.cpp

    src/paint/Theme.h
    src/paint/Theme.cpp
    src/paint/Avatars.h
    src/paint/Avatars.cpp
    src/paint/Fonts.h
    src/paint/Fonts.cpp
    src/paint/CardRenderer.h
    src/paint/CardRenderer.cpp
    src/paint/DevicePixels.h
    src/paint/DevicePixels.cpp
    src/paint/Gradients.h
    src/paint/Gradients.cpp
    src/paint/Panel.h
    src/paint/Panel.cpp
    src/paint/Paths.h
    src/paint/PictureCache.h
    src/paint/PictureMemo.h
    src/paint/Shadows.h
    src/paint/Shadows.cpp
    src/paint/CardShadow.h
    src/paint/CardShadow.cpp
    src/paint/TextRuns.h
    src/paint/TextRuns.cpp
    src/paint/Icons.h
    src/paint/Icons.cpp

    src/table/TableSpace.h
    src/table/TableSpace.cpp
    src/table/Motion.h
    src/table/Motion.cpp
    src/table/ItemCursor.h
    src/table/ItemCursor.cpp
    src/table/TableTopItem.h
    src/table/TableTopItem.cpp
    src/table/SeatLayout.h
    src/table/SeatLayout.cpp
    src/table/TableLayout.h
    src/table/TableLayout.cpp
    src/table/PanelTabItem.h
    src/table/PanelTabItem.cpp
    src/table/ForeheadNoticeItem.h
    src/table/ForeheadNoticeItem.cpp
    src/table/CardItem.h
    src/table/CardItem.cpp
    src/table/OpenCardsItem.h
    src/table/OpenCardsItem.cpp
    src/table/RackItem.h
    src/table/RackItem.cpp
    src/table/SeatItem.h
    src/table/SeatItem.cpp
    src/table/TrickItem.h
    src/table/TrickItem.cpp
    src/table/TrumpTrayItem.h
    src/table/TrumpTrayItem.cpp
    src/table/Turn.h
    src/table/LeadMarkItem.h
    src/table/LeadMarkItem.cpp
    src/table/HandItem.h
    src/table/HandItem.cpp
    src/table/TableButtonItem.h
    src/table/TableButtonItem.cpp
    src/table/CardText.h
    src/table/CardText.cpp
    src/table/HudText.h
    src/table/HudText.cpp
    src/table/RoundText.h
    src/table/RoundText.cpp
    src/table/RoundPanelItem.h
    src/table/RoundPanelItem.cpp
    src/table/ScoreboardItem.h
    src/table/ScoreboardItem.cpp
    src/table/TrickPanelItem.h
    src/table/TrickPanelItem.cpp
    src/table/PersonText.h
    src/table/PersonText.cpp
    src/table/BidStripItem.h
    src/table/BidStripItem.cpp
    src/table/BidBubbleItem.h
    src/table/BidBubbleItem.cpp
    src/table/TableScene.h
    src/table/TableScene.cpp
    src/table/TableView.h
    src/table/TableView.cpp

    src/ui/SnapshotLog.h
    src/ui/SnapshotLog.cpp
    src/ui/CardArtWindow.h
    src/ui/CardArtWindow.cpp

    src/ui/NewGameDialog.h
    src/ui/PlayerNames.h
    src/ui/PlayerNames.cpp
    src/ui/NewGameDialog.cpp
    src/ui/LitButton.h
    src/ui/LitButton.cpp
    src/ui/MainMenuPage.h
    src/ui/MainMenuPage.cpp
    src/ui/LanguageDialog.h
    src/ui/LanguageDialog.cpp
    src/ui/MenuBar.h
    src/ui/MenuBar.cpp
    src/ui/GameTimer.h
    src/ui/GameTimer.cpp
    src/ui/DropdownMenu.h
    src/ui/DropdownMenu.cpp
    src/ui/CoachLayer.h
    src/ui/CoachLayer.cpp
    src/ui/CoachTargets.h
    src/ui/CoachTargets.cpp
    src/ui/Overlay.h
    src/ui/Overlay.cpp
    src/ui/PauseOverlay.h
    src/ui/PauseOverlay.cpp
    src/ui/GameOverPanel.h
    src/ui/GameOverPanel.cpp
    src/ui/RoundSheet.h
    src/ui/RoundSheet.cpp
    src/ui/HistorySheet.h
    src/ui/HistorySheet.cpp
    src/ui/ScoreRace.h
    src/ui/ScoreRace.cpp
    src/ui/ScoreRaceSheet.h
    src/ui/ScoreRaceSheet.cpp
    src/ui/LastTrick.h
    src/ui/LastTrick.cpp
    src/ui/LastTrickSheet.h
    src/ui/LastTrickSheet.cpp
    src/ui/RulesSheet.h
    src/ui/RulesSheet.cpp
    src/ui/SheetSwitch.h
    src/ui/SheetSwitch.cpp
    src/ui/SettingsSheet.h
    src/ui/SettingsSheet.cpp
    src/ui/OverlayStack.h
    src/ui/OverlayStack.cpp
    src/ui/WindowMenus.h
    src/ui/WindowMenus.cpp
    src/ui/LogDock.h
    src/ui/LogDock.cpp

    src/tutorial/Coach.h
    src/tutorial/Coach.cpp
    src/tutorial/Lesson.h
    src/tutorial/Lesson.cpp
    src/tutorial/ScriptedMoveProvider.h
    src/tutorial/ScriptedMoveProvider.cpp
    src/tutorial/TutorialDeal.h
    src/tutorial/TutorialDeal.cpp
)

# C++20 because the engine demands it: romanian_whist_engine declares cxx_std_20 PUBLIC, so linking
# it raises the bar through the interface anyway. Said outright here so the tree has one answer.
# PUBLIC so main.cpp and the tests get it without repeating it.
target_compile_features(desktop_core PUBLIC cxx_std_20)

# PUBLIC so main.cpp and the tests see the headers in src/ without repeating the include path.
target_include_directories(desktop_core PUBLIC src)

# ---------------------------------------------------------------------------
# Warnings
# ---------------------------------------------------------------------------

# Errors only when asked, which CI does: a compiler upgrade should not break a local build over a
# warning nobody chose.
option(WHIST_DESKTOP_WERROR "Treat warnings in the client and its tests as errors" OFF)

set(WHIST_DESKTOP_WARNINGS
    $<$<CXX_COMPILER_ID:GNU,Clang,AppleClang>:-Wall$<SEMICOLON>-Wextra$<SEMICOLON>-Wpedantic>
    $<$<CXX_COMPILER_ID:MSVC>:/W4>)

if(WHIST_DESKTOP_WERROR)
    list(APPEND WHIST_DESKTOP_WARNINGS
        $<$<CXX_COMPILER_ID:GNU,Clang,AppleClang>:-Werror>
        $<$<CXX_COMPILER_ID:MSVC>:/WX>)
endif()

# On our targets only: the engine and Catch2 compile their own sources without these, and Catch2's
# headers are system headers. The engine's headers still get them when we include them, and its own
# CI keeps them clean.
target_compile_options(desktop_core PRIVATE ${WHIST_DESKTOP_WARNINGS})

# Svg is for QSvgRenderer, not the qsvg image plugin: the deploy step drops imageformats, so
# QPixmap(":/cards/....svg") would be null in an installed build. QSvgRenderer is a linked library
# and needs no plugin, so the card art can stay vector.
target_link_libraries(desktop_core PUBLIC Qt6::Widgets Qt6::Svg)

qt_add_executable(romanian_whist_desktop
    WIN32 MACOSX_BUNDLE
    src/main.cpp
)

target_link_libraries(romanian_whist_desktop PRIVATE desktop_core)
target_compile_options(romanian_whist_desktop PRIVATE ${WHIST_DESKTOP_WARNINGS})

# The program's own icon, which Explorer and a pinned taskbar button show on Windows, and Finder
# and the Dock on macOS. tests/IconTool.cpp paints both with the window's.
if(WIN32)
    target_sources(romanian_whist_desktop PRIVATE packaging/windows/romanian_whist_desktop.rc)
    # Ninja and Makefiles see a .rc's #include lines, not the files its ICON line reads.
    set_source_files_properties(packaging/windows/romanian_whist_desktop.rc PROPERTIES
        OBJECT_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/resources/images/icon/romanian_whist_desktop.ico)
elseif(APPLE)
    set(WHIST_BUNDLE_ICON ${CMAKE_CURRENT_SOURCE_DIR}/resources/images/icon/romanian_whist_desktop.icns)
    set_source_files_properties(${WHIST_BUNDLE_ICON} PROPERTIES MACOSX_PACKAGE_LOCATION Resources)
    target_sources(romanian_whist_desktop PRIVATE ${WHIST_BUNDLE_ICON})
    set_target_properties(romanian_whist_desktop PROPERTIES MACOSX_BUNDLE_ICON_FILE romanian_whist_desktop.icns)
endif()

# ---------------------------------------------------------------------------
# Resources
# ---------------------------------------------------------------------------

# The .qrc files are absolute paths in one variable because tests/CMakeLists.txt compiles the same
# list, and a relative path would resolve against that directory. A .qrc added here reaches both
# binaries.
set(WHIST_DESKTOP_RESOURCES
    ${CMAKE_CURRENT_SOURCE_DIR}/resources/cards.qrc
    ${CMAKE_CURRENT_SOURCE_DIR}/resources/table.qrc
    ${CMAKE_CURRENT_SOURCE_DIR}/resources/fonts.qrc
    ${CMAKE_CURRENT_SOURCE_DIR}/resources/avatars.qrc
    ${CMAKE_CURRENT_SOURCE_DIR}/resources/names.qrc
    ${CMAKE_CURRENT_SOURCE_DIR}/resources/icon.qrc
)

# qt_add_resources(<target> file.qrc) reads its argument as a resource name and embeds nothing, so
# this form takes an output variable. Embedding nothing fails silently, as QPixmap(":/cards/...")
# returning null: look for qrc_cards.cpp in the build tree; none means nothing was embedded.
qt_add_resources(APP_RESOURCES ${WHIST_DESKTOP_RESOURCES})

# The generated .cpp goes on the executable, not desktop_core: nothing references a static library's
# qrc_*.cpp (the resource registers itself from a static initializer), so a linker may drop it.
# Listing the images as sources instead only puts them in the project tree.
target_sources(romanian_whist_desktop PRIVATE ${APP_RESOURCES})

# ---------------------------------------------------------------------------
# Translations
# ---------------------------------------------------------------------------

# This stops lupdate reading the .qrc files as C++, which it otherwise does and warns about the
# apostrophes in their comments.
set_property(TARGET romanian_whist_desktop PROPERTY
    QT_EXCLUDE_SOURCES_FROM_TRANSLATION ${WHIST_DESKTOP_RESOURCES})

# Absolute because tests/CMakeLists.txt compiles the same files for the test binary, which loads
# the Romanian as main() does.
set(WHIST_DESKTOP_TS_FILES
    ${CMAKE_CURRENT_SOURCE_DIR}/i18n/romanian_whist_desktop_ro_RO.ts
)

# Embeds the compiled .qm under :/i18n/, where main.cpp looks for it, and defines the
# update_translations target.
qt_add_translations(romanian_whist_desktop
    TS_FILES ${WHIST_DESKTOP_TS_FILES}
    # Every string the player reads is in desktop_core, and the executable has only main.cpp. Left
    # to choose, lupdate also reads the tests, whose translate() calls are there to compare against.
    SOURCE_TARGETS desktop_core romanian_whist_desktop
    # Relative, so the .ts does not carry this machine's paths.
    LUPDATE_OPTIONS -locations relative
)

# ---------------------------------------------------------------------------
# Engine
# ---------------------------------------------------------------------------

# The engine, which holds all the game logic, is a git submodule (clone with --recurse-submodules).
# A missing engine is fatal rather than a warning: skipping it would only defer the failure to link
# errors that say nothing about submodules.
if(NOT EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/libs/RomanianWhistEngine/CMakeLists.txt")
    message(FATAL_ERROR
        "The Romanian Whist engine submodule is missing.\n"
        "Run: git submodule update --init --recursive")
endif()

# The engine's own WHIST_BUILD_TESTS defaults to PROJECT_IS_TOP_LEVEL, which is
# false here, so its test suite and the Catch2 fetch behind it are skipped with
# nothing to pass in.
add_subdirectory(libs/RomanianWhistEngine)

# Engine include directories arrive transitively through the PUBLIC target_include_directories on
# RomanianWhist::engine, so none is added here. PUBLIC so those headers reach main.cpp and the test
# target through desktop_core rather than being listed again on each.
target_link_libraries(desktop_core PUBLIC RomanianWhist::engine)

# ---------------------------------------------------------------------------
# Install
# ---------------------------------------------------------------------------
include(GNUInstallDirs)

install(TARGETS romanian_whist_desktop
    BUNDLE  DESTINATION .
    LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}
    RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
)

# ---------------------------------------------------------------------------
# Deployment
# ---------------------------------------------------------------------------

# Ship only what the application loads: the default deploy takes every plugin type and all of Qt's
# own translations, 88 files where about a dozen do the work. Most Qt libraries in lib/ come in with
# a plugin, so denying plugin types trims them too.
if(APPLE)
    # macdeployqt has no plugin filtering, so macOS keeps the stock, generous deployment.
    qt_generate_deploy_app_script(
        TARGET romanian_whist_desktop
        OUTPUT_SCRIPT deploy_script
        NO_UNSUPPORTED_PLATFORM_ERROR
    )
elseif(WIN32)
    # windeployqt ignores EXCLUDE_PLUGIN_TYPES and NO_TRANSLATIONS and has only --skip-plugin-types,
    # so it takes its own flags. If the application fails to start on a bare VM or over RDP, first
    # try removing --no-opengl-sw so windeployqt ships opengl32sw.dll again.
    qt_generate_deploy_script(
        TARGET romanian_whist_desktop
        OUTPUT_SCRIPT deploy_script
        # --no-system-d3d-compiler drops D3Dcompiler_47.dll (for ANGLE, which Qt 6 no longer uses)
        # and --no-opengl-sw drops opengl32sw.dll (Mesa's software OpenGL, which a widgets
        # application never needs).
        CONTENT "
qt_deploy_runtime_dependencies(
    EXECUTABLE \"$<TARGET_FILE:romanian_whist_desktop>\"
    GENERATE_QT_CONF
    DEPLOY_TOOL_OPTIONS
        --no-translations
        --skip-plugin-types generic,iconengines,imageformats,networkinformation,styles,tls
        --no-system-d3d-compiler
        --no-opengl-sw
)
")
else()
    # Only the generic deploy tool reads EXCLUDE_PLUGIN_TYPES and NO_TRANSLATIONS;
    # DEPLOY_TOOL_OPTIONS here would draw a warning.
    qt_generate_deploy_script(
        TARGET romanian_whist_desktop
        OUTPUT_SCRIPT deploy_script
        # NO_TRANSLATIONS is safe: Qt ships no Romanian catalogue and its strings are already
        # English. The wayland-* plugins are inert: the Wayland platform plugin that loads them is
        # not deployed, since Wayland desktops run the application through XWayland.
        CONTENT "
qt_deploy_runtime_dependencies(
    EXECUTABLE \"$<TARGET_FILE:romanian_whist_desktop>\"
    GENERATE_QT_CONF
    NO_TRANSLATIONS
    EXCLUDE_PLUGIN_TYPES
        egldeviceintegrations
        generic
        iconengines
        imageformats
        networkinformation
        platforminputcontexts
        platformthemes
        tls
        wayland-decoration-client
        wayland-graphics-integration-client
        wayland-shell-integration
        xcbglintegrations
)
")
endif()

# Both plugin lists are denylists, as INCLUDE_PLUGIN_TYPES only adds to the inferred types: re-read
# them after a Qt upgrade. Denying all but platforms, which must ship, also drops the GTK theme and
# the native Windows style: look there first if the application looks out of place.
install(SCRIPT ${deploy_script})

# windeployqt copies Windows' icuuc.dll from System32, a stub that forwards to icu.dll. Beside the
# executable it wins over the system copy, and Windows 10 1809 has no icu.dll to forward to, so the
# app will not start there. Versioned names (icuuc74.dll) belong to a Qt with its own ICU and stay.
if(WIN32)
    # Not in the deploy script's CONTENT: qt_generate_deploy_script is a macro, so escaped variables
    # there are evaluated at configure time. icu_stub would be empty and the removal would do
    # nothing, and CMAKE_INSTALL_PREFIX would not follow the --prefix of cmake --install.
    install(CODE "
set(icu_stub \"\$ENV{DESTDIR}\${CMAKE_INSTALL_PREFIX}/${CMAKE_INSTALL_BINDIR}/icuuc.dll\")
if(EXISTS \"\${icu_stub}\")
    message(STATUS \"Removing: \${icu_stub}\")
    file(REMOVE \"\${icu_stub}\")
endif()
")
endif()

# Qt's xcb platform plugin needs libxcb-cursor.so.0, which a stock Ubuntu desktop does not
# install, and the deploy script leaves system libraries out. Without it the app cannot open a
# window on X11 or XWayland. It is a small, stable library, so it ships in lib/.
if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    find_library(WHIST_XCB_CURSOR NAMES libxcb-cursor.so.0)
    if(WHIST_XCB_CURSOR)
        get_filename_component(xcb_cursor_file "${WHIST_XCB_CURSOR}" REALPATH)
        install(FILES "${xcb_cursor_file}" DESTINATION ${CMAKE_INSTALL_LIBDIR} RENAME libxcb-cursor.so.0)

        # Its MIT licence asks for the notice to travel with every copy. This is where Debian
        # and Ubuntu keep it.
        set(xcb_cursor_notice /usr/share/doc/libxcb-cursor0/copyright)
        if(EXISTS ${xcb_cursor_notice})
            install(FILES ${xcb_cursor_notice} DESTINATION ${CMAKE_INSTALL_DATADIR}/licenses/libxcb-cursor)
        else()
            message(WARNING "${xcb_cursor_notice} not found: libxcb-cursor ships without its licence notice.")
        endif()
    else()
        message(WARNING "libxcb-cursor.so.0 not found (apt install libxcb-cursor0): "
                        "an installed tree will not start on a desktop that lacks it.")
    endif()
endif()

# The executable and Qt import MSVCP140.dll, VCRUNTIME140.dll, msvcp140_1/_2 and vcruntime140_1,
# which a PC without the Visual C++ Redistributable lacks, so the app will not start. windeployqt
# copies them only with VCINSTALLDIR set, which CI does not set, and then just the installer.
if(MSVC)
    # App-local, next to the executable (Microsoft permits it): Windows looks there first, so these
    # copies win over an installed runtime. An installed runtime older than the compiler that built
    # the application is not supported and can crash at startup.
    set(CMAKE_INSTALL_SYSTEM_RUNTIME_DESTINATION ${CMAKE_INSTALL_BINDIR})
    # The module's whole standard set, including a few DLLs nothing here imports: they are small,
    # and new code using them cannot quietly break the zip. The module only warns when it finds no
    # redist folder, so CI's "Verify the deploy" step checks the DLLs arrived.
    include(InstallRequiredSystemLibraries)
endif()

# ---------------------------------------------------------------------------
# Tests
# ---------------------------------------------------------------------------

# Off when this project is consumed by another, so nothing downstream builds or fetches our test
# dependencies.
option(WHIST_DESKTOP_BUILD_TESTS "Build the desktop client's test suite" ${PROJECT_IS_TOP_LEVEL})

if(WHIST_DESKTOP_BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()
