# Catch2 v3.16.0 - the same tag the engine's own suite pins, so both resolve to
# one target rather than fetching two copies.
include(FetchContent)
FetchContent_Declare(
    Catch2
    GIT_REPOSITORY https://github.com/catchorg/Catch2.git
    GIT_TAG v3.16.0
)
FetchContent_MakeAvailable(Catch2)

# System headers, so a warning GCC reports inside Catch2's macros cannot fail a
# WHIST_DESKTOP_WERROR build. FetchContent's SYSTEM option needs CMake 3.25.
get_target_property(catch2_includes Catch2 INTERFACE_INCLUDE_DIRECTORIES)
set_target_properties(Catch2 PROPERTIES INTERFACE_SYSTEM_INCLUDE_DIRECTORIES "${catch2_includes}")

add_executable(desktop_tests
    HandLayoutTests.cpp
    SnapshotTests.cpp
    QtMoveProviderTests.cpp
    GameBridgeTests.cpp
    GameControllerTests.cpp
    SnapshotLogTests.cpp
    SnapshotSequenceTests.cpp
    HumanSeatTests.cpp
    BidStripTests.cpp
    NewGameTests.cpp
    GameOverTests.cpp
    RoundSheetTests.cpp
    HistorySheetTests.cpp
    LastTrickSheetTests.cpp
    MainWindowTests.cpp
    MainWindowPauseTests.cpp
    MainWindowSheetTests.cpp
    MainWindowKeyboardTests.cpp
    MainWindowMenuBarTests.cpp
    GameHoldsTests.cpp
    HandItemTests.cpp
    TrickPanelTests.cpp
    ThemeTests.cpp
    AvatarTests.cpp
    PlayerNamesTests.cpp
    FontsTests.cpp
    CardRendererTests.cpp
    DevicePixelsTests.cpp
    TableSpaceTests.cpp
    MotionTests.cpp
    TrickMotionTests.cpp
    BidBubbleTests.cpp
    ItemCursorTests.cpp
    TableTopTests.cpp
    ShadowsTests.cpp
    PanelTests.cpp
    TextRunsTests.cpp
    PictureCacheTests.cpp
    GradientsTests.cpp
    SeatLayoutTests.cpp
    TrickItemTests.cpp
    RackItemTests.cpp
    SeatItemTests.cpp
    TableSceneTests.cpp
    TableViewTests.cpp
    HudTests.cpp
    MenuBarTests.cpp
    RulesSheetTests.cpp
    SettingsSheetTests.cpp
    OverlayTests.cpp
    MainMenuPageTests.cpp
    LanguageTests.cpp
    ScoreboardTests.cpp
    ScreenshotTool.cpp
    IconTool.cpp
    ResizeTiming.cpp
    TestApp.cpp
)

# The card art, the table textures and the fonts, compiled into the test binary.
# CardRendererTests.cpp loads ":/cards/..." for real, ThemeTests.cpp loads
# ":/table/...", and TestApp.cpp registers ":/fonts/..." exactly as main() does -
# and the parent CMakeLists.txt attaches its own qt_add_resources output to the
# application target only. Resources belong to a binary, not to the desktop_core
# both binaries link.
#
# A SECOND qt_add_resources ON THE SAME .qrc, which looks like duplication and
# is the only form that works. Two tidier-looking arrangements were tried:
#
#   1. Attaching the parent's ${APP_RESOURCES} to this target - either from
#      here or from the parent after add_subdirectory(). The path resolves and
#      `cmake --build build` succeeds, which is what makes this one dangerous.
#      `cmake --build <dir> --target desktop_tests` then fails outright with
#      "No rule to make target 'qrc_cards.cpp'": the rule that GENERATES that
#      file belongs to the scope that declared it, and this directory's makefile
#      has no copy of it. The by-target build is not an edge case - it is what
#      docs/LOCAL_VERIFICATION.md uses for every sanitizer run.
#   2. Moving the resources into desktop_core, which the parent's Resources
#      block rejects on its own grounds: a static library's qrc_*.cpp is a
#      translation unit nothing references, and a linker may drop it.
#
# So the .qrc is consumed twice, once per binary, and each generated file lives
# in the scope of the target that uses it. The cost is compiling ~30 MB of
# generated source a second time; the alternative is a suite that cannot be run
# under a sanitizer.
#
# THE INPUT LIST IS SHARED; THE OUTPUT IS NOT. WHIST_DESKTOP_RESOURCES is the
# parent's list of .qrc files - plain paths, which any scope can read - while
# TEST_RESOURCES is this scope's own generated files, which is the distinction
# attempt 1 above failed on. A second copy of the list would drift, and a .qrc
# left off it is not a build error: it is a test that loads nothing and fails as
# though the code under it were broken.
qt_add_resources(TEST_RESOURCES ${WHIST_DESKTOP_RESOURCES})
target_sources(desktop_tests PRIVATE ${TEST_RESOURCES})

# THE ROMANIAN TRANSLATION, compiled again from the parent's .ts files and
# embedded where the app embeds it (:/i18n/), so a test loads it by
# language::translationResource() exactly as main() does (RomanianTranslation.h).
# Compiled HERE, for this target, for the reason the .qrc files above are: a
# generated file belongs to the scope that made it. The tests it is for check
# that every sentence said of a man or a woman shows its Romanian (PR #40's
# review, finding #4).
qt_add_lrelease(
    LRELEASE_TARGET desktop_tests_lrelease
    TS_FILES ${WHIST_DESKTOP_TS_FILES}
    QM_FILES_OUTPUT_VARIABLE TEST_QM_FILES
)
qt_add_resources(desktop_tests "desktop_tests_translations"
    PREFIX "/i18n"
    BASE "${CMAKE_CURRENT_BINARY_DIR}"
    FILES ${TEST_QM_FILES}
)
add_dependencies(desktop_tests desktop_tests_lrelease)

# QTest for touch: a tap reaches widgets only through the window system's path, which
# QTest::touchEvent drives.
find_package(Qt6 REQUIRED COMPONENTS Test)

target_link_libraries(desktop_tests PRIVATE
    desktop_core
    Qt6::Test
    Catch2::Catch2WithMain
)

target_include_directories(desktop_tests PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
)

# The same warnings the client is built with, set in the parent CMakeLists.txt.
# The test suite is where a signature gets used, so it catches a different set
# of mistakes than compiling the library alone does.
#
# Note C++20 is not requested here: it arrives through desktop_core's PUBLIC
# cxx_std_20, and stating it twice would let the two drift.
target_compile_options(desktop_tests PRIVATE ${WHIST_DESKTOP_WARNINGS})

# Cards are compared by value here as they are in the engine's suite, and half
# of those comparisons are on an optional. Catch2 renders those "{?}" whatever
# StringMaker specializations are in scope unless this is defined - and it has
# to be seen before catch_tostring.hpp, which catch_test_macros.hpp already
# pulls in, so a #define in a header of ours cannot win against include order.
target_compile_definitions(desktop_tests PRIVATE
    CATCH_CONFIG_ENABLE_OPTIONAL_STRINGMAKER
)

list(APPEND CMAKE_MODULE_PATH ${catch2_SOURCE_DIR}/extras)
include(Catch)
catch_discover_tests(desktop_tests)
