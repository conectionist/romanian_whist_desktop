cmake_minimum_required(VERSION 3.21)

project(romanian_whist_desktop
    VERSION 2.3.0
    DESCRIPTION "Qt desktop client for Romanian Whist"
    LANGUAGES CXX)

# ---------------------------------------------------------------------------
# Qt
# ---------------------------------------------------------------------------
# Qt 6 only. The engine is C++20 and the client is written against Qt 6 APIs, so a Qt 5
# fallback would only half-support a configuration nothing is tested against.
#
# Svg is linked for QSvgRenderer, not for the qsvg imageformat plugin: the
# deploy step below (see EXCLUDE_PLUGIN_TYPES / --skip-plugin-types) deliberately
# drops iconengines and imageformats, so QPixmap(":/cards/....svg") would come
# back null in an installed build. Rasterizing through QSvgRenderer sidesteps
# that plugin entirely - Svg is a linked library, not a plugin - so the card
# art can stay vector without reopening the plugin trimming above.
#
# 6.7 IS THE FLOOR because the translation steps below need it:
# qt_add_translations(SOURCE_TARGETS), QT_EXCLUDE_SOURCES_FROM_TRANSLATION and
# tests/CMakeLists.txt's qt_add_lrelease(LRELEASE_TARGET) all arrived in 6.7.
# Before it they do not fail with a version message: the older signatures read
# these keywords as file or target names (PR #42's review, finding #1).
#
# Qt6::Gui passes OpenGL::GL on to us. Its default, libglvnd's libOpenGL and libGLX, ends up in
# the executable's DT_NEEDED although nothing here calls OpenGL, and many desktops lack libOpenGL.
# libGL is already needed by Qt's own libraries, so the linker drops it from ours.
set(OpenGL_GL_PREFERENCE LEGACY)
find_package(Qt6 6.7 REQUIRED COMPONENTS Widgets LinguistTools Svg)
if(CMAKE_SYSTEM_NAME STREQUAL "Linux" AND NOT OPENGL_gl_LIBRARY)
    message(WARNING "libGL.so not found (apt install libgl-dev): the executable will need "
                    "libOpenGL.so.0, which many desktops lack.")
endif()

# Turns on AUTOMOC and AUTOUIC and the rest of the modern defaults, so they do
# not have to be set one at a time. NOT AUTORCC - see the card art below, where
# that gap is the second of the three silent ways to embed no resources at all.
qt_standard_project_setup(REQUIRES 6.7)

# MSVC compiles one .cpp per cl.exe invocation by default, leaving the rest of
# a multi-core CI runner idle during the build - this is what made CI's Build
# step take 9+ minutes on a 4-core/8-thread machine. /MP lets cl.exe compile
# multiple files from one project in parallel. Set here, before any
# add_subdirectory(), so it also reaches the engine submodule and Catch2 -
# unlike WHIST_DESKTOP_WARNINGS below, this changes nothing about compiler
# output, only how many files compile at once.
if(MSVC)
    add_compile_options(/MP)
endif()

# ---------------------------------------------------------------------------
# Application
# ---------------------------------------------------------------------------
# Everything but main(), so the tests have something to link against - the
# executable is then just an entry point. Copied from romanian_whist_terminal,
# whose CMakeLists.txt splits terminal_core out for exactly this reason.
#
# qt_add_library rather than add_library so the Qt tooling treats it as a Qt
# target: AUTOMOC and AUTOUIC are on globally via qt_standard_project_setup()
# above, and MainWindow needs both - Q_OBJECT for the first, the .ui for the
# second.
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
    src/table/CardItem.h
    src/table/CardItem.cpp
    src/table/RackItem.h
    src/table/RackItem.cpp
    src/table/SeatItem.h
    src/table/SeatItem.cpp
    src/table/TrickItem.h
    src/table/TrickItem.cpp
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
    src/ui/DropdownMenu.h
    src/ui/DropdownMenu.cpp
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
    src/ui/LastTrick.h
    src/ui/LastTrick.cpp
    src/ui/LastTrickSheet.h
    src/ui/LastTrickSheet.cpp
    src/ui/RulesSheet.h
    src/ui/RulesSheet.cpp
    src/ui/SettingsSheet.h
    src/ui/SettingsSheet.cpp
    src/ui/OverlayStack.h
    src/ui/OverlayStack.cpp
    src/ui/WindowMenus.h
    src/ui/WindowMenus.cpp
    src/ui/LogDock.h
    src/ui/LogDock.cpp
)

# C++20 because the engine demands it: romanian_whist_engine declares
# target_compile_features(... PUBLIC cxx_std_20), so linking it raises the bar
# through the interface anyway. Said outright here so the tree has one answer.
#
# PUBLIC on both this and the include directory, so main.cpp and the tests see
# the sources without repeating either.
target_compile_features(desktop_core PUBLIC cxx_std_20)

target_include_directories(desktop_core PUBLIC src)

# ---------------------------------------------------------------------------
# Warnings
# ---------------------------------------------------------------------------
# On our targets only. The engine and Catch2 compile their own sources without
# these, and Catch2's headers are system headers. The engine's headers still get
# them when we include them, and its own CI keeps them clean.
#
# Errors only when asked, which CI does: a compiler upgrade should not break a
# local build over a warning nobody chose.
option(WHIST_DESKTOP_WERROR "Treat warnings in the client and its tests as errors" OFF)

set(WHIST_DESKTOP_WARNINGS
    $<$<CXX_COMPILER_ID:GNU,Clang,AppleClang>:-Wall$<SEMICOLON>-Wextra$<SEMICOLON>-Wpedantic>
    $<$<CXX_COMPILER_ID:MSVC>:/W4>)

if(WHIST_DESKTOP_WERROR)
    list(APPEND WHIST_DESKTOP_WARNINGS
        $<$<CXX_COMPILER_ID:GNU,Clang,AppleClang>:-Werror>
        $<$<CXX_COMPILER_ID:MSVC>:/WX>)
endif()

target_compile_options(desktop_core PRIVATE ${WHIST_DESKTOP_WARNINGS})

target_link_libraries(desktop_core PUBLIC Qt6::Widgets Qt6::Svg)

qt_add_executable(romanian_whist_desktop
    WIN32 MACOSX_BUNDLE
    src/main.cpp
)

target_link_libraries(romanian_whist_desktop PRIVATE desktop_core)
target_compile_options(romanian_whist_desktop PRIVATE ${WHIST_DESKTOP_WARNINGS})

# ---------------------------------------------------------------------------
# Resources
# ---------------------------------------------------------------------------
# The 52 card faces live in resources/images/cards/{png,svg}/ and are listed by
# resources/cards.qrc, which aliases each one to a flat name under the /cards
# prefix. So the source path is resources/images/cards/png/ace_of_spades.png and
# the runtime path is :/cards/ace_of_spades.png (and likewise ace_of_spades.svg
# for the vector set) - moving the files on disk does not move the URLs.
#
# Two more .qrc files follow the same pattern, both added by the table redesign
# (docs/ui-redesign/): resources/table.qrc puts the wood and felt textures under
# /table, and resources/fonts.qrc puts the three bundled typefaces and their
# licences under /fonts. A fourth, resources/avatars.qrc, puts the seat portraits
# and their catalogue under /avatars, and a fifth, resources/names.qrc, the names
# New Game draws under /names. A sixth, resources/icon.qrc, puts the application's
# icon under /icon. Everything below applies to all six - they are one call because
# they share every one of its pitfalls.
#
# Compiled in explicitly, because there are three silent ways to embed nothing
# here and this call has none of them:
#
#   1. Listing the .png files themselves as target sources - which is what
#      "Add Existing Files" in Qt Creator does - only puts them in the project
#      tree. Nothing embeds them.
#   2. Listing the .qrc as a target source embeds it only if AUTORCC is on, and
#      qt_standard_project_setup() turns on AUTOMOC and AUTOUIC but NOT AUTORCC.
#   3. qt_add_resources(<TARGET> resources/cards.qrc) reads its second argument
#      as a resource NAME, not a file - the target form wants PREFIX and FILES -
#      so it builds an empty resource and generates nothing.
#
# All three configure and build cleanly, run no rcc step, and show up first as
# QPixmap(":/cards/...") returning null at runtime with nothing on stderr.
#
# This is the form that actually consumes a .qrc: an output variable, then the
# .qrc files, with the generated .cpp put into the target by hand. It does not
# depend on AUTORCC. If cards ever stop appearing, look for qrc_cards.cpp in the
# build tree - no such file means nothing was embedded. Likewise qrc_table.cpp
# for the textures, qrc_fonts.cpp for the typefaces, qrc_avatars.cpp for the
# portraits, qrc_names.cpp for the names and qrc_icon.cpp for the icon.
#
# The list is a variable because tests/CMakeLists.txt consumes the same one (see
# below), and absolute because that directory would resolve a relative path
# against itself. A .qrc added here reaches both binaries.
set(WHIST_DESKTOP_RESOURCES
    ${CMAKE_CURRENT_SOURCE_DIR}/resources/cards.qrc
    ${CMAKE_CURRENT_SOURCE_DIR}/resources/table.qrc
    ${CMAKE_CURRENT_SOURCE_DIR}/resources/fonts.qrc
    ${CMAKE_CURRENT_SOURCE_DIR}/resources/avatars.qrc
    ${CMAKE_CURRENT_SOURCE_DIR}/resources/names.qrc
    ${CMAKE_CURRENT_SOURCE_DIR}/resources/icon.qrc
)
qt_add_resources(APP_RESOURCES ${WHIST_DESKTOP_RESOURCES})
target_sources(romanian_whist_desktop PRIVATE ${APP_RESOURCES})

# The TESTS need the same blob, and it is not inherited. CardRenderer lives in
# desktop_core, but resources are not a library property: the generated
# qrc_cards.cpp is a translation unit, and this executable is the only target it
# was put into. So desktop_tests would link a CardRenderer whose art is not
# there, and every card would come back null - the same symptom as all three
# failures above, from a fourth cause.
#
# tests/CMakeLists.txt therefore calls qt_add_resources AGAIN, on the same .qrc
# files (WHIST_DESKTOP_RESOURCES above), for its own target. That looks
# redundant and is not - see the comment there, which records the two ways of
# sharing this one that were tried and failed.
#
# NOT by moving this into desktop_core, which is the obvious-looking fix. A
# static library's qrc_*.cpp is a translation unit nothing references - the
# resource registers itself from a static initializer - and a linker is entitled
# to drop it. That is silent-embedding failure number four, and it would be
# hidden behind a build that still worked for the executable.

# ---------------------------------------------------------------------------
# Translations
# ---------------------------------------------------------------------------
# Embeds the compiled .qm under :/i18n/, which is where main.cpp looks for it.
# Also defines an update_translations target that refreshes the .ts from source.
#
# SOURCE_TARGETS NAMES THE LIBRARY. The executable's only source is main.cpp, and
# every string the player reads is in desktop_core; left to choose, lupdate also
# reads the tests, whose translate() calls are there to compare against, and the
# engine, which has none. Locations are relative so the .ts does not carry this
# machine's paths.
#
# AND NOT THE .qrc FILES, which lupdate otherwise reads as C++ and warns about the
# apostrophes in their comments.
set_property(TARGET romanian_whist_desktop PROPERTY
    QT_EXCLUDE_SOURCES_FROM_TRANSLATION ${WHIST_DESKTOP_RESOURCES})

# THE .ts FILES, absolute for the reason WHIST_DESKTOP_RESOURCES is:
# tests/CMakeLists.txt compiles them again for the test binary, which loads the
# Romanian as main() does.
set(WHIST_DESKTOP_TS_FILES
    ${CMAKE_CURRENT_SOURCE_DIR}/i18n/romanian_whist_desktop_ro_RO.ts
)

qt_add_translations(romanian_whist_desktop
    TS_FILES ${WHIST_DESKTOP_TS_FILES}
    SOURCE_TARGETS desktop_core romanian_whist_desktop
    LUPDATE_OPTIONS -locations relative
)

# ---------------------------------------------------------------------------
# Engine
# ---------------------------------------------------------------------------
# All game logic lives in the engine repository, consumed as a git submodule,
# exactly as romanian_whist_terminal does it:
#
#     git clone --recurse-submodules git@github.com:conectionist/romanian_whist_desktop.git
#
# Cloned without --recurse-submodules? Run:
#
#     git submodule update --init --recursive
#
# A missing engine is fatal rather than a warning: there is no useful build
# without it, and skipping it would only defer the failure to link errors that
# say nothing about submodules.
if(NOT EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/libs/RomanianWhistEngine/CMakeLists.txt")
    message(FATAL_ERROR
        "The Romanian Whist engine submodule is missing.\n"
        "Run: git submodule update --init --recursive")
endif()

# The engine's own WHIST_BUILD_TESTS defaults to PROJECT_IS_TOP_LEVEL, which is
# false here, so its test suite and the Catch2 fetch behind it are skipped with
# nothing to pass in.
add_subdirectory(libs/RomanianWhistEngine)

# Engine include directories arrive transitively through the PUBLIC
# target_include_directories on RomanianWhist::engine, so there is no include
# path to add here.
#
# PUBLIC here in turn, so those headers reach main.cpp and the test target
# through desktop_core rather than being listed again on each.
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
# Ships only what the application actually loads. The default
# qt_generate_deploy_app_script() is deliberately generous - it deploys every
# plugin type Qt knows about plus the whole of Qt's own translation catalogue,
# which here came to 88 files where about a dozen do the work.
#
# The excess is not arbitrary; it follows a chain worth understanding before
# changing any of this. The executable itself links only Qt6Widgets and
# Qt6Core. Every other library in lib/ is there because some *plugin* needed it:
# Qt6Network arrives only because of the tls and networkinformation plugins,
# Qt6Svg only because of the SVG image format and icon engine, Qt6WaylandClient
# only because of the wayland-* plugins. So the plugin list is the real input -
# restrict it and the libraries follow on their own, because the deploy tool
# computes the closure from what it deployed.
#
# The wayland-* plugins deserve a specific mention, since they are the clearest
# case of shipping something inert: they can only ever be loaded by the Wayland
# *platform* plugin, which the default deployment does not include. On a Wayland
# desktop this application runs through XWayland via the xcb platform plugin,
# which is exactly what it did before this change - dropping them costs nothing.
#
# The translations directory is a separate confusion worth naming: it holds
# *Qt's* own strings (the text on standard dialog buttons), not this
# application's. The Romanian translation is compiled into the binary by
# qt_add_translations() above and is unaffected by NO_TRANSLATIONS. Qt ships no
# Romanian catalogue at all - there is no qt_ro.qm - and Qt's built-in strings
# are already English, so an English-only catalogue would be a no-op too.
#
# Each platform needs saying differently, because the options below are only
# honoured on the code path that reads them:
#
#   Linux   the "generic" deploy tool, which is the only one that reads
#           EXCLUDE_PLUGIN_TYPES and NO_TRANSLATIONS. Passing DEPLOY_TOOL_OPTIONS
#           here would draw a warning, hence the separate branch.
#   Windows windeployqt, which ignores those keywords entirely and has to be
#           told in its own flags. Two of those flags are not about plugins:
#           windeployqt ships D3Dcompiler_47.dll and opengl32sw.dll by default,
#           together 24 MB of a 54 MB tree. The first is for ANGLE, which Qt 6
#           no longer uses at all. The second is Mesa's software OpenGL, a
#           fallback for machines with no usable GL driver - a widgets
#           application paints through the raster engine and never asks for a GL
#           context, so it goes too. If Windows users on bare VMs or over RDP
#           ever report the application failing to start, --no-opengl-sw is the
#           first thing to put back.
#   macOS   macdeployqt, which has no plugin filtering at all. Nothing here can
#           trim it, so it keeps the stock behaviour and stays generous.
#
# Both lists are denylists, and that is a limitation of Qt rather than a choice.
# There is no "deploy only these" form: INCLUDE_PLUGIN_TYPES reads as though it
# were one, but Qt6CoreDeploySupport.cmake ADDS it to the types inferred from the
# linked modules rather than replacing them, so passing it changes nothing here.
# windeployqt likewise offers only --skip-plugin-types. The consequence is that a
# future Qt introducing a new plugin type will deploy it until it is named below,
# so these lists are worth re-reading after a Qt upgrade. The platforms type is
# absent from both deliberately: it is the one that must ship, and Qt deploys it
# separately no matter what these lists say.
#
# Note that dropping every plugin type but platforms also drops the ones that
# affect how the application LOOKS rather than whether it runs: the GTK platform
# theme on Linux and the native style plugin on Windows. That is the intended
# trade - "only what it needs" - but it is the line to revisit first if the
# application ever looks out of place on either desktop.
if(APPLE)
    qt_generate_deploy_app_script(
        TARGET romanian_whist_desktop
        OUTPUT_SCRIPT deploy_script
        NO_UNSUPPORTED_PLATFORM_ERROR
    )
elseif(WIN32)
    qt_generate_deploy_script(
        TARGET romanian_whist_desktop
        OUTPUT_SCRIPT deploy_script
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
    qt_generate_deploy_script(
        TARGET romanian_whist_desktop
        OUTPUT_SCRIPT deploy_script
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

install(SCRIPT ${deploy_script})

# windeployqt copies Windows' own icuuc.dll from System32: a stub that forwards to icu.dll,
# which Windows 10 1809 does not have. Beside the executable it would win over the system copy.
# Versioned names such as icuuc74.dll belong to a Qt that ships its own ICU and are kept.
# This is not in the deploy script's CONTENT because qt_generate_deploy_script is a macro,
# which expands the escaped variables there at configure time, while they are still empty.
if(WIN32)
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

# The Visual C++ runtime, which windeployqt leaves out. The executable and
# every Qt DLL import MSVCP140.dll and VCRUNTIME140.dll (and their _1 and _2
# companions). A Windows PC that never installed the Visual C++ Redistributable
# does not have them, and the application then fails to start with
# "MSVCP140.dll was not found". windeployqt only handles the runtime when
# VCINSTALLDIR is set, which CI does not do, and even then it copies just the
# vc_redist.x64.exe installer, which nobody runs from an unzipped folder.
#
# CMake's own module finds the DLLs in the compiler's redist folder and installs
# them next to the executable, which Microsoft permits ("app-local"
# deployment). Windows looks in the application's folder first, so these copies
# win even on a PC with an older runtime installed. That matters as much as the
# missing case: a runtime older than the compiler that built the application is
# not supported, and is known to crash at startup.
#
# The module installs its standard set, which includes a few DLLs nothing here
# imports yet (concrt140, msvcp140_atomic_wait, msvcp140_codecvt_ids). They are
# small, and keeping them means new code using those parts of the library
# cannot quietly break the zip. If the module cannot find the redist folder it
# only warns and installs nothing, so CI's "Verify the deploy" step checks that
# the DLLs arrived.
if(MSVC)
    set(CMAKE_INSTALL_SYSTEM_RUNTIME_DESTINATION ${CMAKE_INSTALL_BINDIR})
    include(InstallRequiredSystemLibraries)
endif()

# ---------------------------------------------------------------------------
# Tests
# ---------------------------------------------------------------------------
# Off when this project is consumed by another, exactly as the engine's
# WHIST_BUILD_TESTS is - so nothing downstream builds or fetches our test
# dependencies. Same shape romanian_whist_terminal uses.
option(WHIST_DESKTOP_BUILD_TESTS "Build the desktop client's test suite" ${PROJECT_IS_TOP_LEVEL})

if(WHIST_DESKTOP_BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()
