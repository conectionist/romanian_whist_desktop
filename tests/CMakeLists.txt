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
    ScoreRaceTests.cpp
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
    TableLayoutTests.cpp
    ForeheadTests.cpp
    TrickItemTests.cpp
    TrumpTrayTests.cpp
    RackItemTests.cpp
    SeatItemTests.cpp
    TableSceneTests.cpp
    TableViewTests.cpp
    HudTests.cpp
    MenuBarTests.cpp
    GameTimerTests.cpp
    RulesSheetTests.cpp
    SettingsSheetTests.cpp
    OverlayTests.cpp
    MainMenuPageTests.cpp
    LanguageTests.cpp
    ScoreboardTests.cpp
    RoundPanelTests.cpp
    OpenCardsTests.cpp
    CoachTests.cpp
    CoachLayerTests.cpp
    TutorialWindowTests.cpp
    TutorialTests.cpp
    ScreenshotTool.cpp
    ReadmePictures.cpp
    AppIconTests.cpp
    IconTool.cpp
    ResizeTiming.cpp
    TestApp.cpp
)

# The tests load the card art, table textures, fonts, avatars and names, and resources belong to a
# binary, not to desktop_core, so the parent's .qrc list is compiled again here. A copy of the list
# would drift, and a .qrc left off it is no build error, only a test that loads nothing.
qt_add_resources(TEST_RESOURCES ${WHIST_DESKTOP_RESOURCES})

# Attaching the parent's ${APP_RESOURCES} instead, here or from the parent after add_subdirectory(),
# passes a full build but fails `--target desktop_tests` (what docs/LOCAL_VERIFICATION.md builds for
# sanitizers) with "No rule to make target 'qrc_cards.cpp'": the rule belongs to the parent's scope.
target_sources(desktop_tests PRIVATE ${TEST_RESOURCES})

# The Romanian translation is compiled again from the parent's .ts files because a generated file
# belongs to the scope that made it.
qt_add_lrelease(
    LRELEASE_TARGET desktop_tests_lrelease
    TS_FILES ${WHIST_DESKTOP_TS_FILES}
    QM_FILES_OUTPUT_VARIABLE TEST_QM_FILES
)
# Embedded under :/i18n/ so a test loads it through language::translationResource() as main() does;
# the tests check that every sentence said of a man or a woman shows its Romanian.
qt_add_resources(desktop_tests "desktop_tests_translations"
    PREFIX "/i18n"
    BASE "${CMAKE_CURRENT_BINARY_DIR}"
    FILES ${TEST_QM_FILES}
)
add_dependencies(desktop_tests desktop_tests_lrelease)

# QTest for touch: a tap reaches widgets only through the window system's path, which
# QTest::touchEvent drives.
find_package(Qt6 REQUIRED COMPONENTS Test)

# C++20 is not requested here: it arrives through desktop_core's PUBLIC cxx_std_20, and stating it
# twice would let the two drift.
target_link_libraries(desktop_tests PRIVATE
    desktop_core
    Qt6::Test
    Catch2::Catch2WithMain
)

target_include_directories(desktop_tests PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
)

# The same warnings the client is built with, set in the parent CMakeLists.txt. The test suite is
# where a signature gets used, so it catches a different set of mistakes than compiling the library
# alone does.
target_compile_options(desktop_tests PRIVATE ${WHIST_DESKTOP_WARNINGS})

# Half of the card comparisons are on an optional, which Catch2 renders as "{?}" whatever
# StringMaker specializations are in scope unless this is defined. It must be seen before
# catch_tostring.hpp, which catch_test_macros.hpp pulls in, so a #define in our headers cannot win.
target_compile_definitions(desktop_tests PRIVATE
    CATCH_CONFIG_ENABLE_OPTIONAL_STRINGMAKER
)

# The executable's and the bundle's icon are read from the source tree: the app never loads them, so
# they are not embedded.
target_compile_definitions(desktop_tests PRIVATE
    WHIST_ICON_DIR="${PROJECT_SOURCE_DIR}/resources/images/icon"
)

list(APPEND CMAKE_MODULE_PATH ${catch2_SOURCE_DIR}/extras)
include(Catch)
# The slowest test takes about 8 s, under ASan too, so a hung test fails after 120 s instead of
# running until the CI job's limit.
catch_discover_tests(desktop_tests PROPERTIES TIMEOUT 120)
