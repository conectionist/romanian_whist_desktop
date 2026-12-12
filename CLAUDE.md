# CLAUDE.md

## Never freeze the owner's computer

The owner uses this machine while you work. A command that takes every core makes it unusable,
and that is worse than any wait. **Slower is always acceptable; a frozen desktop never is.**

- **Builds:** never a bare `-j` (it means unlimited). Always `nice -n 19 cmake --build <dir> -j 2`.
  This overrides the `-j` in `docs/LOCAL_VERIFICATION.md`.
- **Tests:** `nice -n 19 ./build/tests/desktop_tests` or `nice -n 19 ctest --preset <p> -j 1`.
  Run a subset by tag (`"[rack]"`, `"[table]"`) while iterating, and the whole suite once at the end.
- **One heavy command at a time.** Never build or test several presets in one command or back to
  back without being asked. Build and test the other presets (`release`, `clang`) only when the
  owner asks, or once before a PR, one preset per command.
- **Timing runs (`[.timing]`) and sanitizer builds** only when the owner asks, one run per command.
  Don't loop them.
- **Long jobs go in the background** (`run_in_background`), still under `nice` and `-j 2`, so the
  owner can keep working and can stop them.

## Comments

- A comment says why the code is the way it is, when the code cannot say it. One to three lines.
- Never mention phases, plan sections, PR numbers, review findings, dates or who decided something.
  That is history, and history goes in the commit message.
- Never describe code that was removed or what the code used to do.
- No capitals for emphasis. Keep the warnings that prevent a crash, a deadlock or a hang, and make
  them short.
- Say a reason once, next to the code it explains. Don't send the reader to another function.

This applies to every comment you write or change. Existing comments that break it are cleaned up
in PRs of their own, one area at a time, not mixed into unrelated changes.

CI checks three of these rules in `src/` and `tests/`, and fails the PR on any. Run all three after
changing comments there:

```
python3 tools/check_comment_history.py src tests
python3 tools/check_comment_caps.py src tests
python3 tools/check_comment_length.py src tests
```

The second passes acronyms in its `ACRONYMS` list, a word that is part of an identifier or a file
name, and anything in double quotes or backticks. Put a bare macro name such as `NDEBUG` in
backticks, add a real acronym to the list, and reword anything else.

## Formatting

CI checks the C++ in `src/` and `tests/` against `.clang-format`. Before committing a change
there, run `python3 tools/format.py`. It accepts only the clang-format version it pins; install
that one with `pipx install --force clang-format==$(python3 tools/format.py --pinned-version)`.

## Static analysis

CI runs clang-tidy on `src/` and fails the PR on a hit. After changing code there, run
`nice -n 19 python3 tools/tidy.py -j 2`. It reads `build-clang`, which must hold
`ui_MainWindow.h`: configure the `clang` preset, then run
`nice -n 19 cmake --build --preset clang --target desktop_core_autogen -j 2`, and again after
`MainWindow.ui` changes. The README's "Static analysis" section says how to install the pinned
clang-tidy. Fix a hit rather than silence it; `NOLINTNEXTLINE` is for a real false positive, with
the reason.

## Branch workflow

Branches are stacked: `master` -> `claude/<name>` -> `redesign/phase-N-*`.

Phase branches are reviewed and PR'd against their parent `claude/*` branch, never `master`.
When running `/code-review` on a phase branch, diff against that parent branch (currently
`claude/zealous-lamport-zac87a`), or pass the PR number so GitHub's base branch is used.

## Changing a PR: never `gh pr edit`

`gh pr edit` always fails on this repo, with "GraphQL: Projects (classic) is being deprecated …
(repository.pullRequest.projectCards)", and changes nothing. Don't try it first. Change a PR's
description or title through the REST API from the start, with the body written to a file:

```
gh api -X PATCH repos/conectionist/romanian_whist_desktop/pulls/<N> -F body=@<file>
gh api -X PATCH repos/conectionist/romanian_whist_desktop/pulls/<N> -f title='<title>'
```

`gh pr view` and `gh pr create` work as usual.

## End of every redesign phase: show the owner side-by-side screenshots

The owner wants to see each phase's visual result without running the app. When a
`redesign/phase-N-*` phase is finished, its closing message must include these comparisons:

1. Run the screenshot tool (`tests/ScreenshotTool.cpp`) from the phase branch's `default` build:
   `WHIST_SHOTS_DIR=shots/phase-N ./build/tests/desktop_tests "[.screenshot]"`.
   It writes `table-3-players.png` … `table-6-players.png` and `bidding.png` at 1920×1080, and
   `table-empty.png`: the table alone at 1920×1034, which is exactly the mock-up's scale and place.
   It also writes `hand-1-card.png`, `hand-4-cards.png` and `hand-8-cards.png`: the table with your
   hand, at the same 1920×1034 (added in phase 7). And since phase 10, `sheet-pause.png`,
   `sheet-round.png`, `sheet-game-over.png`, `sheet-rules.png` and `sheet-settings.png` (each sheet
   over a table, 1920×1034) and `menu.png` (the main-menu page, 1920×1080). Since phase 11,
   `sheet-history.png` and `sheet-last-trick.png` too, as the other sheets are. And `sheet-rules-full.png`: the rules sheet on its full rules. Since phase 13,
   `language.png`: the language dialog at its own size. And `new-game.png`: the New Game dialog
   at its own size, with four players and every section open, and `new-game-small.png` and
   `new-game-more.png`: as it first opens, and with only More options open, and
   `new-game-large-small.png` and `new-game-large.png`: as it opens and with every section open,
   at the larger scale it takes on a 1920×1080 screen. And
   `menu-file-open.png`, `menu-game-open.png` and `menu-view-open.png`: the 1920×1080 window on
   the main-menu page with each menu bar menu open, drawn in where Qt placed it. And
   `trick-you-led.png`: a four-player trick you led, with your card and your lead rhombus on the
   felt, at 1920×1034. And `bidding-8-cards.png`: the 1920×1080 window at your first bid in a
   round of 8, with all nine bids on offer. And, with the tutorial, `tutorial-step-NN.png` and
   `tutorial-step-NN-1366.png`: the window at 1920×1080 and 1366×686 with the coach on steps 2, 6,
   12, 19, 20, 22, 26, 36, 41 and 44, and `tutorial-step-12-ro.png` and `tutorial-step-36-ro.png`
   in Romanian.
2. Pair each one with the mock-up picture of the same name in `docs/ui-redesign/screenshots/`
   (`.jpg`): client on the left, mock-up on the right, each labelled. Save the pair as
   `shots/phase-N/compare-<name>.png` (Pillow is installed). `shots/` is git-ignored, so these
   are never committed, and it is outside `build/`, so deleting a build keeps them. `table-empty.png` has no namesake: pair it with
   `table-4-players.jpg` cropped below its 46 px menu bar (y 46–1080), as `compare-table-empty.png`.
   The `hand-*.png` shots pair with their namesakes cropped the same way. Those mock-up pictures
   come from `docs/ui-redesign/mockup/source/capture_hands.py`, which takes them again if the
   mock-up changes. Add a close-up of each hand pair too: the hand is small in a whole page. The
   sheet, menu and dialog shots have no namesake (the mock-up has no pictures of them): link them
   on their own.
3. Link the comparison images in the message. Add a line or two on what moved closer to the
   mock-up and what still differs. Until phase 8 replaces the side panels, the page is expected to
   be a mix of new and old.

If a phase's screenshots are pixel-identical to the previous phase's, say so, and still link the
comparisons.

## Explaining something visual: text first, then offer a recording

When something visual needs explaining and isn't obvious, explain it in text first, with a
screenshot if that helps. Then **offer** to show it in the running app. Don't record unless the
owner says yes. The owner finds the recording very useful, and the GIF most of all, but it isn't
the default.

When the owner says yes:

1. The owner starts the app and sets up the state, or uses the one already on screen. Before
   moving the mouse, say how long the demo will take and whether it will click: a click plays a card
   in their game.
2. Find the window with `xdotool search --onlyvisible --classname romanian_whist_desktop`, then
   `xdotool getwindowgeometry <id>`. Screen coordinates are the window's position plus window
   coordinates. The window may be on the second monitor.
3. Drive it from a short Python script in the scratchpad. Move with `xdotool mousemove` in 1 px
   steps with short pauses, so hover events fire and the owner can watch it happen.
4. Record the area of interest with the real cursor. ImageMagick's `import` leaves the cursor out,
   so use ffmpeg. Stop the recording by writing `q` to its stdin. Take stills the same way, with
   `-frames:v 1` in place of the codec options:
   ```
   nice -n 19 ffmpeg -y -loglevel error -f x11grab -draw_mouse 1 -framerate 25 -video_size <w>x<h> \
       -i :0.0+<x>,<y> -c:v libx264 -preset ultrafast -pix_fmt yuv444p demo.mkv
   nice -n 19 ffmpeg -y -loglevel error -i demo.mkv \
       -vf "fps=12,scale=780:-1:flags=lanczos,split[a][b];[a]palettegen[p];[b][p]paletteuse" demo.gif
   ```
5. Put two or three labelled stills side by side with Pillow, enlarged around the spot that
   matters. Keep everything in the scratchpad, never in the repo.
6. Link the GIF and the stills, with a line for each frame on what it shows.
