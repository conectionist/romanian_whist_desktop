# Code quality review: romanian_whist_desktop (the Qt desktop client)

A review of the desktop client as of commit `36cd64f`, December 2026. It was written without the
earlier review ([`archive/CODE_QUALITY_REVIEW_v2.1.0.md`](archive/CODE_QUALITY_REVIEW_v2.1.0.md))
and without the git history, so that its rating owes nothing to either.

Scope: `src/`, `tests/`, both CMake files, `.github/workflows/ci.yml`, `docs/`, plus the tooling
they call (`tools/`, `.clang-tidy`, `.clang-format`, `CMakePresets.json`). The engine in
`libs/RomanianWhistEngine` was read only for the API the client calls. Nothing was built or run, so
every statement about behaviour comes from reading.

## Verdict

**Overall: 8 / 10.** A careful, professional codebase with an unusually well-reasoned thread
boundary and a very large, mostly well-built test suite. It falls short of "copy this" because of
documented but unpaid duplication, a few grab-bag files and long functions, tests that lean on
fixed real-time waits and pixel literals, and some stale documentation.

| Area | Rating | In one sentence |
|---|---|---|
| Correctness | 8 | No high-severity defect found in any file of `src/`; what was found is latent or cosmetic. |
| Threading | 8.5 | One worker thread, the engine confined to it, copies across the boundary, every wait interruptible; the weak points are an unbounded join on the GUI thread and no TSan in CI. |
| Testing | 8 | 742 cases and more test code than product code, with exemplary threading tests; held back by 88 s of fixed event-loop pumps, brittle literal pins, and no coverage figure. |
| Readability | 7.5 | Consistent, well named, and commented with real reasons; dense commentary, several 100 to 200 line functions and two 1,000-line files cost it. |
| Maintainability | 7.5 | Strong tooling and honest docs; sideways module dependencies, five-fold copy-paste, about 30 test-only public accessors and a 1,600-line hand-rolled menu bar cost it. |

## How I measured

**What was read.** I read in full: `src/engine` (12 files), `src/core` (8), `src/MainWindow.*`,
`src/main.cpp`, both `CMakeLists.txt`, `CMakePresets.json`, `ci.yml`, `docs/KNOWN_ISSUES.md`,
`docs/DECISIONS.md`, `docs/LOCAL_VERIFICATION.md`, and parts of the README. Four parallel readers
covered the rest: every file of `src/table` (45), `src/ui` (42) and `src/paint` (25) in full, and
about half of `tests/` in full with the rest sampled. I re-checked against the source every defect
they reported and most of their other findings that this review cites; a few line ranges are theirs
unchecked. Where a point rests on Qt behaviour that only running could confirm, it says so.

**Lines of code against lines of comment in `src/`** (a tokenizer that handles strings, raw strings
and block comments; "mixed" is a code line with a trailing comment):

| Folder | Files | Lines | Code only | Mixed | Comment only | Blank | Comment : code |
|---|---|---|---|---|---|---|---|
| `src/` (top) | 3 | 895 | 461 | 1 | 236 | 197 | 0.51 |
| `src/core` | 8 | 445 | 260 | 7 | 68 | 110 | 0.25 |
| `src/engine` | 12 | 1,327 | 722 | 16 | 306 | 283 | 0.41 |
| `src/paint` | 25 | 3,392 | 2,063 | 11 | 598 | 720 | 0.29 |
| `src/table` | 45 | 8,692 | 5,167 | 28 | 1,591 | 1,906 | 0.31 |
| `src/ui` | 42 | 8,844 | 5,529 | 19 | 1,402 | 1,894 | 0.25 |
| **All of `src/`** | **135** | **23,595** | **14,202** | **82** | **4,201** | **5,110** | **0.29** |

So there are 14,284 lines carrying code and 4,201 lines of comment only: one comment line for every
3.4 code lines, or 23% of the non-blank lines. Headers are far denser than sources: 15 headers have
a ratio above 0.75, and `table/TableSpace.h` (1.32) and `table/SeatLayout.h` (1.12) have more
comment than code.

**Other counts.**

- Tests: 65 files, 27,976 lines; 18,292 lines carrying code, 3,706 comment only (0.20). That is
  1.28 lines of test code per line of product code.
- 742 `TEST_CASE`, 10 of them hidden tools (`[.screenshot]`, `[.timing]`, `[.icon]`), so 732 real
  cases. 3,044 `REQUIRE`, 373 `REQUIRE_FALSE`, 27 `CHECK`, 56 `SECTION`, no `REQUIRE_THROWS`.
- 247 fixed `pump(N)` calls adding up to 88,670 ms, against 36 `pumpUntil`; 21 `sleep_for`; no
  `QTest::qWait` and no `QSignalSpy`.
- In `src/`: 0 `TODO`/`FIXME`, 0 `NOLINT`, 0 `friend`, 0 `QSettings`, 3 `catch` blocks (all in
  `GameController.cpp`), 2 nested event loops (`MainWindow.cpp:180`, `main.cpp:75`), 5 raw `delete`.
- All mutexes, condition variables and the only `QThread` are in `src/engine`; no other folder has
  any threading primitive.
- 30 comments in `src/` headers mark a public member as being there for the tests.
- 149 comment lines in 58 files of `src/` cite the HTML mock-up (`page.html`, `table.js`).
- Longest functions: `NewGameDialog::NewGameDialog` 209 lines (`ui/NewGameDialog.cpp:677-885`),
  scoreboard `layOut()` 156 (`table/ScoreboardItem.cpp:236-391`), `tabletop::paintLogo()` 143
  (`table/TableTopItem.cpp:345-487`), `rackitem::render()` 137 (`table/RackItem.cpp:226-362`),
  `snapshotlog::format()` 127 (`ui/SnapshotLog.cpp:113-239`).
- Largest files: `ui/NewGameDialog.cpp` 1,048, `ui/Overlay.cpp` 1,027, `table/ScoreboardItem.cpp`
  873.

## Strengths

1. **The thread boundary is designed, not improvised.**
   - The engine is built, run and destroyed inside one function on the game thread
     (`engine/GameController.cpp:114-176`). The GUI reaches it only through `requestStop()`, under a
     mutex that also guards publishing and withdrawing the pointer (`:136-145`, `:167-170`,
     `:188-199`).
   - The window never reads the engine. Each event becomes a `std::shared_ptr<const GameSnapshot>`
     (`engine/GameBridge.h:76-78`, `GameBridge.cpp:21-46`), so no two threads can hold a mutable
     snapshot.
   - Every wait can be interrupted: `pace()` wakes on cancel, pause and a pacing change
     (`GameBridge.cpp:250-277`), and a parked provider wakes on `abandon()`
     (`engine/QtMoveProvider.cpp:57-63`, `:150-158`). Both use predicate waits, and both latch, so a
     stop that arrives before the wait is not lost.
   - A stop that lands before the engine exists is remembered and honoured when the pointer is
     published (`GameController.cpp:136-145`, `:193-195`).
   - Signals cross through a relay object that outlives the game, so a dead game's queued calls can
     be purged, and only `MetaCall` events are removed (`GameController.cpp:49-63`, `:178-184`).
   - The provider's mutex is released across the emit so a direct-connected handler cannot deadlock
     it (`QtMoveProvider.cpp:46-55`).
   - The thread is joined before anything it touches is destroyed, by declaration order and again
     explicitly (`MainWindow.h:205-207`, `MainWindow.cpp:309-316`, `GameController.cpp:21-27`).

2. **Stale and illegal input is refused at more than one layer.**
   - An answer carries the generation of the prompt it answers; any other is dropped
     (`QtMoveProvider.cpp:135-148`).
   - The provider re-validates a bid and a card even though the widget already does, and asks again
     instead of letting the engine throw (`QtMoveProvider.cpp:67-73`, `:125-131`).
   - A click maps back to the engine's hand through `handIndex`, never the display slot
     (`MainWindow.cpp:385-411`, `core/HandLayout.cpp:11-44`).
   - A hidden card is never sent to the window at all (`engine/Prompts.h:30-32`,
     `QtMoveProvider.cpp:23-31`).
   - Mouse and keyboard go through one rule (`table/HandItem.cpp:187-193`,
     `MainWindow.cpp:478-489`), and a held key acts once (`MainWindow.cpp:415-422`).

3. **Player-supplied text is treated as untrusted.** Names are forced to plain text, escaped before
   rich text, and substituted with multi-argument `arg()` so a name containing `%2` cannot be
   expanded again (`ui/Overlay.cpp:274-289`, `:646`; `ui/RoundSheet.cpp:25-27`). JSON catalogues are
   validated per entry with a warning and a skip (`ui/PlayerNames.cpp:42-97`,
   `paint/Avatars.cpp:52-62`).

4. **Logic is separated from widgets so it can be tested without a scene.** Layout, wording and
   rules are free functions in namespaces: `seatlayout::`, `handitem::cardPlacement`
   (`table/HandItem.cpp:42-70`), `bidstrip::fieldsFor/answerKey` (`table/BidStripItem.cpp:231-301`),
   `scoreboard::rowsFor`, `roundsheet::`, `newgame::`. Geometry and z-order have one home
   (`table/TableSpace.h`, stacking at `:166-204`).

5. **Compile-time guards against drift.** `static_assert`s tie a combo index to its enum and each
   tooltip to the engine's values (`ui/NewGameDialog.h:82-92`, `NewGameDialog.cpp:576-627`); a
   `static_assert` keeps `Theme` from growing a colour outside the compared struct
   (`paint/Theme.cpp:425`); switches have no `default`, so a new enumerator warns
   (`NewGameDialog.cpp:400-423`).

6. **Painting is disciplined.** Caches are bounded (32 MB `QCache` at `paint/CardRenderer.cpp:35`,
   fixed-capacity LRU at `paint/PictureCache.h:44-50`), device-pixel ratio is handled in one place
   (`paint/DevicePixels.cpp:45-74`), and value-type `Shown` structs with defaulted `==` gate
   repaints (`table/SeatItem.cpp:174-196`).

7. **The threading tests are exemplary.** A real engine on a real thread, synchronised by
   direct-connection latches and a condition variable with a deadline (`tests/GameFixtures.h:146-215`).
   Every wait is bounded and has a "rescue" so a regression fails instead of hanging
   (`tests/GameControllerTests.cpp:603-631`). Cases name the mutation they catch and guard against
   vacuous passes (`tests/GameBridgeTests.cpp:89-121`, `tests/SnapshotSequenceTests.cpp:54-59`).
   Error paths are covered: stop while parked on a bid or a card, before the engine is published,
   while paused, twice; a provider exception; stale, duplicate, illegal and out-of-range answers.

8. **Tooling and CI are strong.** Three operating systems build with warnings as errors and run the
   suite (`ci.yml:101-134`, `:365-386`, `:447-464`); ASan and UBSan run the suite with leak
   detection on (`ci.yml:502-538`); clang-tidy runs `bugprone-*`, `modernize-*` and `readability-*`
   with every opt-out explained and all warnings as errors (`.clang-tidy:5-39`), and `src/` has no
   `NOLINT`; clang-format and clang-tidy are version-pinned; the released tarball and AppImage are
   started on clean containers (`ci.yml:265-346`).

9. **The docs are honest.** `docs/DECISIONS.md` records what was decided, why, and what was turned
   down. `docs/KNOWN_ISSUES.md` records each deferred defect with its cause and a proposed fix. The
   code admits its own gaps ("No test catches this line's removal", `QtMoveProvider.cpp:61`, `:119`;
   `engine/MetaTypes.cpp:19-21`).

## Weaknesses, most important first

1. **Duplication that is known, documented and left.** `docs/KNOWN_ISSUES.md` lists several
   of these as "not scheduled", and reading confirms them.
   - The same 15 to 25 line "copy the panel, translate, paint the content" lambda is in five items:
     `table/SeatItem.cpp:262-295`, `table/TableButtonItem.cpp:178-208`,
     `table/BidStripItem.cpp:613-634`, `table/ScoreboardItem.cpp:838-866`,
     `table/TrickPanelItem.cpp:504-531`.
   - `ui/LanguageDialog.cpp:294-390` repeats `ui/MainMenuPage.cpp:133-222` (logo cache, lit-panel
     painting, event filter).
   - Two JSON readers share a loop (`paint/Avatars.cpp`, `ui/PlayerNames.cpp`).
   - Four sheets repeat the same title, meta and actions scaffold (`ui/RoundSheet.cpp:105-119`,
     `ui/GameOverPanel.cpp:64-78`, `ui/HistorySheet.cpp:39-53`, `ui/LastTrickSheet.cpp:79-100`), and
     the score-to-tone mapping is copied (`RoundSheet.cpp:173-178`, `HistorySheet.cpp:114-119`).
   - `core/Snapshot.cpp` is a hand port of a function the engine now ships itself
     (`docs/DECISIONS.md`, "Since then": the engine's `snapshotFrom()` is not used).

2. **Module boundaries leak.**
   - `ui/NewGameDialog.{h,cpp}` (323 + 1,048 lines) is a grab-bag: the `Config` model, round
     arithmetic, the pacing map, the strategy factory, `buildDeal()`, tooltips, slider builders and
     the dialog. Other files include the dialog header for non-dialog things (`ui/RulesSheet.h:4`,
     `ui/SettingsSheet.cpp:3`, `ui/PlayerNames.cpp:3`), and `MainWindow.h:10` pulls it into the
     window's header.
   - `src/ui` depends sideways on `src/table` for text helpers and the logo painter
     (`ui/RoundSheet.cpp:3-5`, `ui/MainMenuPage.cpp:4-6`, `ui/LanguageDialog.cpp:5-6`).
   - Game-setup policy (who wears which avatar) lives in the paint layer
     (`paint/Avatars.cpp:89-158`), and two UI modules include each other; both are in
     `KNOWN_ISSUES.md`.
   - `Theme` is built whole, cache included, to copy a palette (`ui/Overlay.cpp:303`, `:381`), and
     seventeen classes default-construct their own, nine as `Theme::light()` and eight as
     `Theme::dark()` (`table/TableScene.h:149` against `table/SeatItem.h:169`).

3. **The UI tests depend on real time and on literals.**
   - 247 fixed `pump(N)` calls total 88.7 s, including 19 of 2,000 ms, against 36 condition waits.
     Some assertions depend on the real 250 ms beat: `tests/MainWindowTests.cpp:209`
     (`early < gameOne + 5`) and `:219` (`later < 400`).
   - Wall-clock upper bounds: `tests/GameBridgeTests.cpp:120` and `:957` require under 100 ms, and
     `:216` requires a release within 150 ms (`tests/TestTiming.h:12`). A loaded runner can fail
     these with no defect.
   - Two cases document that their failure mode is a hang, not a message
     (`tests/MainWindowTests.cpp:88-90`). Only the ASan job passes `--timeout`
     (`ci.yml:538`); the three release jobs rely on ctest's 1,500 s default (`ci.yml:134`, `:386`,
     `:464`) and set no job timeout. **Done** (#153): a hung test fails after 120 s, and the three
     build jobs stop at 30 minutes.
   - Table, UI and paint tests pin layout against the mock-up: about 477 `REQUIRE(... == literal)`
     and 98 pixel reads. They are thorough, and a deliberate restyle will break many of them.
   - Boilerplate: a `MainWindow` is set up inline 56 times with no fixture; five near-identical
     `answerModal*` helpers return silently when the dialog or a control is missing
     (`tests/WindowDriving.h:218-339`), a pattern the same file calls wrong at `:141-143`.

4. **Verification gaps.**
   - No coverage measurement anywhere in CMake or CI, so "742 cases" has no figure behind it.
     `ui/CardArtWindow.{h,cpp}` (226 lines) is referenced by no test.
   - ThreadSanitizer is not in CI. It is a manual recipe that by its own account prints hundreds of
     Qt-internal warnings and is triaged by grep, with no suppression file
     (`docs/LOCAL_VERIFICATION.md:87-167`). For a codebase whose central risk is a thread boundary,
     this is the largest hole.
   - clang-tidy has no `clang-analyzer-*`, `performance-*` or `concurrency-*`, and never checks
     `tests/` (`.clang-tidy:20-38`, `ci.yml:610-624`).
   - The release job does not wait for ASan, clang-tidy or clang-format (`ci.yml:627`).
   - Nothing checks that the `.ts` file is current with the sources; only two tests guard gendered
     sentences. Screenshots are compared by eye, and the timing case ends in `SUCCEED()`.

5. **The GUI thread joins the game thread with no bound.** `GameController::stop()` ends in
   `thread.wait()` (`engine/GameController.cpp:211-212`), called from `closeEvent`, the destructor,
   `abandonToMenu` and `prepare()` (`MainWindow.cpp:247`, `:302`, `:313`, `:572`). The game thread
   reads the stop only at a round, bid or trick boundary, so the window is frozen for as long as one
   bot's move takes. The README describes bots that "imagine possible deals before every card", so
   that time is not obviously negligible. No test covers a slow strategy.

6. **The pause is one flag with two writers.** The game thread sets `pacingPaused` itself for a held
   round (`engine/GameBridge.cpp:193-195`), while the GUI overwrites the same flag with
   `holds.any()` on every `applyHold()` (`ui/OverlayStack.cpp:349-352`). The GUI learns of the
   round's hold only when the queued `roundScored` arrives (`OverlayStack.cpp:605-609`). An
   `applyHold()` with no reason standing, run in that gap, would release the round's hold. I could
   not construct a realistic sequence that reaches it, and the effect would be one beat played
   under the sheet, so this is a design fragility and not a demonstrated bug. The per-reason
   `GameHolds` exists only on the GUI side.

7. **Public surface shaped by the tests.** There is no `friend` and no `#ifdef`, but 30 header
   comments mark public members as being for tests (six in `table/TableScene.h:83-115`;
   `GameController::isStopRequested`, `engine/GameController.h:92-95`), and const getters hand out
   mutable children (`TableScene.h:54`, `:76`, `:119`).

8. **A 1,600-line replacement for `QMenuBar`.** `ui/MenuBar.*`, `ui/DropdownMenu.*` and
   `ui/WindowMenus.*` are 1,618 lines. The menus are still real `QMenu`s, which keeps actions and
   keyboard handling, but the menu-bar accessibility role and mnemonic underlines are lost and
   Alt+letter is rebuilt by hand (`ui/WindowMenus.cpp:78-86`). It also brings the least portable
   code in the tree: Xlib functions resolved at run time and called through hand-written prototypes
   (`ui/DropdownMenu.cpp:116-146`), and an event filter that removes posted `LayoutRequest` events to
   stop a loop (`ui/Overlay.cpp:1020-1024`).

9. **Long functions and large files.** Five functions exceed 125 lines (listed above), the dialog
   constructor at 209. `ui/Overlay.cpp` holds four classes in 1,027 lines. Two layout walks take a
   nullable painter and both measure and paint (`table/ScoreboardItem.cpp:236-391`,
   `table/TrickPanelItem.cpp:89-139`). `scoreboard::columnsFor` hides mutable function-local statics
   (`ScoreboardItem.cpp:729-736`), and `language::running` is file-scope mutable state read from
   another file (`ui/LanguageDialog.cpp:81-94`).

10. **Stale or misleading text.**
    - `docs/LOCAL_VERIFICATION.md` opens by saying CI cannot be relied on and "never ran a
      sanitizer" (`:3`, `:9`), then describes CI's ASan job (`:114`). It carries one machine's Qt
      path (`:45`), a count of "219 tests" (`:129`) where there are 742, and bare `-j` builds
      (`:48-56`).
    - `table/TableSpace.h:145-147` says the minimum viewport is "596 x 416"; the code gives 709 x 495
      and `tests/TableSpaceTests.cpp:73` pins that.
    - `paint/Shadows.cpp:56-57` names parameters `stride` and `step`; they are `lineStride` and
      `sampleStride` (`:59`).
    - `ui/GameOverPanel.h:79-81` says labels "keep the text selectable"; nothing sets a
      text-interaction flag.
    - `KNOWN_ISSUES.md:252-253` cites line numbers that have moved (`ScoreboardItem.cpp:789` is now
      `:848`).
    - Constants are camelCase 297 times and PascalCase 8 times (`ui/NewGameDialog.h`,
      `core/CardOrder.cpp:14`).

11. **Low-severity defects.**
    - Latent GUI-thread hang: the `for(;;)` in `onOneLine()` (`table/TrickPanelItem.cpp:162-174`)
      exits only when the line fits or the elided name is empty. Qt returns a one-character string
      unchanged from `elidedText`, so a one-letter name in a sentence whose fixed words alone exceed
      the panel would never end. Not reachable with the English strings; a long translation could
      reach it. Medium confidence, as it rests on Qt's behaviour. **Done** (#154): a one-letter
      name's line is returned as it is, so it cannot loop.
    - Names are trimmed for the empty test only, so "Ana" and "Ana " pass as two players and draw
      identically (`ui/NewGameDialog.cpp:350`, `:360-365`, `:1015`). **Done** (#155): a name is
      checked, stored and dealt with its ends dropped and inner spaces made one.
    - `resources/cards.qrc` embeds 52 PNG card faces (4.3 MB) that no code loads; only the SVGs are
      used (`paint/CardRenderer.cpp:23-24`, `:113`). They are compiled into the app and the test
      binary. **Done** (#97): only the SVGs are embedded; the PNGs stay in the repository for the
      mock-up.
    - A card SVG that fails to load is silent and parsed again on every paint
      (`paint/CardRenderer.cpp:247-249`), where textures and fonts warn.
    - `Ui::MainWindow` is a raw `new`/`delete` (`MainWindow.cpp:45`, `:315`). The `.ui` file's
      central widget is thrown away, and the log widget is rescued from it before the event loop
      turns (`MainWindow.cpp:69-71`, `ui/LogDock.h:27-28`): a leftover that works by ordering.
    - Preconditions of `GameController::start()` are `Q_ASSERT_X` only, so in a release build a
      second `start()` is a silent no-op (`engine/GameController.cpp:71-79`).
    - Nothing is persisted: no `QSettings`, so the language is asked on every launch and Settings
      last one run (`MainWindow.h:185-192`, `main.cpp:70-79`).

12. **Comment density and coupling to the mock-up.** The comments are good, but at 23% of non-blank
    lines, and near 1:1 in many headers, the code is sometimes hard to see between them. 149 comment
    lines cite `page.html` or `table.js`, and `paint/Fonts.h:8-9` has to explain that a quoted
    "Marcellus" means Belleza, so the comments need the mock-up beside them to be read.

## What would raise the rating by two points

1. **Close the threading holes.** Put ThreadSanitizer in CI with a suppression file for Qt's own
   reports, so a race in `engine/` fails a PR. Bound or move the join in `GameController::stop()` so
   the window cannot freeze behind a thinking bot, and test it with a slow strategy. Keep the
   round's hold and the window's holds as separate reasons inside the bridge, so no release can
   clear another's hold.
2. **Make the UI tests independent of the clock.** Replace the fixed `pump(N)` calls with condition
   waits, drop the wall-clock upper bounds or drive them with an injected clock, give every ctest
   run a per-test timeout, and put the window set-up and dialog answers in one strict fixture. The
   per-test timeout is done (#153).
3. **Measure.** Add coverage to CI with a floor, add an image comparison for the screenshot tool so
   a restyle is one approved diff and not hundreds of literals, and check in CI that the `.ts` file
   is current.
4. **Pay the debts `KNOWN_ISSUES.md` already lists.** One panel-compose helper for the five items,
   one shared page for the language dialog and the menu, one sheet scaffold, and `Wearer` and the
   name limit moved to `core/`. Split `NewGameDialog` into the model and deal builder on one side
   and the widget on the other. Use the engine's own snapshot function.
5. **Shrink the test-only surface and the long functions.** Replace the 30 "for tests" accessors
   with assertions on behaviour or one narrow test seam; break up the functions over 100 lines and
   separate measuring from painting.
6. **Tidy what misleads.** Rewrite `LOCAL_VERIFICATION.md` for the CI that exists, fix the three
   stale comments, remove the unused PNG set, replace the vestigial `.ui`, and persist the language
   and settings. The PNG set is no longer embedded (#97); its files stay for the mock-up.

Items 1 to 3 would lift threading and testing to 9 or above; items 4 to 6 would do the same for
maintainability and readability.
