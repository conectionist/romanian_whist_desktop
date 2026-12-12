# Decisions

A few decisions that the code, the tests or the other documents still lean on. Each entry says what
was decided, why, and what was turned down. They were checked against the code when they were
written down.

The long reasoning is in the finished plans in [`archive/`](archive/README.md), which are not
maintained. This file is not a history; `git log` is. Change an entry when the code stops following
it.

---

## The client is Qt 6 only

**What was decided.** The client is written for Qt 6, 6.7 or newer, and has no Qt 5 fallback
(`find_package(Qt6 6.7 ...)` in `CMakeLists.txt`).

**Why.** The engine is C++20 and the client is written against Qt 6 APIs, so a Qt 5 fallback would
only half-support a configuration nothing is tested against. 6.7 is the floor because
`qt_add_translations(SOURCE_TARGETS)`, `QT_EXCLUDE_SOURCES_FROM_TRANSLATION` and
`qt_add_lrelease(LRELEASE_TARGET)` arrived in it. Before it CMake reads their keywords as file or
target names and gives no version error.

**What was turned down.** A Qt 5 fallback, which another early proposal for the client kept. That
proposal is not in the archive; `archive/QT_CLIENT_PLAN_proposal1.md` names it in the last paragraph
of Appendix B, and states the rule in section 1.

## The engine runs on its own thread, and the window reads only copies

**What was decided.** `GameEngine::run()` runs on a worker thread. When the engine reports an
event, the game thread copies what the screen needs into a `GameSnapshot` and sends it to the window
as a `std::shared_ptr<const GameSnapshot>`. A widget reads a snapshot or a prompt, never the engine.
The pointer is to a const copy, so sending it costs a reference count and no two threads can hold a
snapshot that one of them may change. A prompt (`BetPrompt`,
`PlayPrompt`) is what the engine is waiting on, and it carries what answering needs. For a card that
is the legal cards and `handIndex`, the position in the engine's hand of each card on screen, so a
click on one card cannot play another.

**Why.** The engine has no locking, so a window thread reading a hand while the game thread changes
it is a data race. The way back from a click travels with the prompt and not with the snapshot,
because a snapshot's hand has no legality and is empty in the rounds that end every default game, so
it could never be what a click is answered from.

**What was turned down.** Letting the window drive the engine turn by turn on one thread: the engine
has no step call, only `start()`, `run()`, `playRound()` and `requestStop()`, and inverting it means
re-deriving its stop rules as a state machine. Calling `run()` on the window's thread with a nested
event loop while it waits for a click: that loop delivers every pending event, including a close
that destroys the window while engine frames are still on the stack. Keeping `handIndex` from the
last snapshot instead of sending it with the prompt. Sending the snapshot by value, a whole copy on
every publish (`archive/QT_CLIENT_PLAN_proposal1.md`, sections 2, 3, 4.4 and 21.1).

## The snapshot's tests check the sequence, not a diff against the terminal

**What was decided.** `tests/SnapshotSequenceTests.cpp` plays a seeded game through `GameBridge` and
checks invariants over the whole sequence of snapshots it publishes, such as one winning card on the
table and cards leaving a hand as they reach the table. It does not diff the client's log against
the terminal client's output for the same seed, which the first plan asked for.

**Why.** The two outputs do not line up: the terminal redraws the whole screen on each event, about
19,000 lines for a seeded game against about 1,300 for the client, so a diff needs a normalising
step nobody specified. A diff also ties the client to a terminal it is meant to differ from, and it
needs the terminal repository at run time, which this repository does not have as a submodule or in
CI, so it could never be a CI check.

**What was turned down.** The transcript diff (`archive/PHASE_A_PLAN.md`, "Why A6 changed").

## The snapshot function is the client's own copy, and a test pins it

**What was decided.** `refreshFromEngine()` (`src/core/Snapshot.cpp`) is a hand port of the terminal
client's `GameView.cpp` and lives in this repository. `tests/SnapshotTests.cpp` runs it on a seeded
engine at known points of a game and asserts the fields against literals.

**Why.** Two copies of one function in two repositories drift unless something catches it. A test
that compared the two would need the terminal. Pinning this copy in literals means a change made to
match a terminal fix has to be made on purpose, and a change made by accident fails.

**What was turned down.** Comparing the two implementations. Moving the snapshot into the engine
first: the plan was to write the client's own and promote the engine-derived fields once two real
copies could be compared (`archive/QT_CLIENT_PLAN_proposal1.md`, section 9).

**Since then.** Engine 5.1.0 added its own `GameSnapshot` and `snapshotFrom()`
(`libs/RomanianWhistEngine/include/romanian_whist/Snapshot.h`). The client does not use them. Using
them would replace `refreshFromEngine()` and this test.

**The open hands.** The tutorial shows every hand, and that is a field of its own, `SeatView::openHand`,
filled when the caller sets `GameSnapshot::openHands`. `SeatView::hand` keeps its meaning, and a rack
draws faces for a non-empty `hand` only, so the open cards cannot turn a rack face up. With the flag
off, the default, this copy and the terminal's agree and the pinned tests are as they were.

## In a Forehead or Hidden round your own card is never sent to the window

**What was decided.** The window never receives the card the player may not see. `BetPrompt::hand`
is empty, the snapshot's hand is empty (`canSeeHand()` says no), and the play prompt carries no
entries. It carries `blind` and `handIndex`, which names no card and whose size is how many backs to
draw. On the player's turn those are drawn as face-down backs, and clicking one plays the card.

**Why.** The engine passes the real hand because it has no other to give. A prompt that never
carries it cannot leak it through a tooltip, a debug overlay or a later refactor. The back is still
a button: there is one card and no decision, but the click is what lets the engine go on, and a
widget that drew nothing would stall the last two rounds of every default game.

**What was turned down.** Sending the hand and not drawing it
(`archive/QT_CLIENT_PLAN_proposal1.md`, section 17).

## What the game waits on is a panel in the window, not a QDialog

**What was decided.** The bid strip and the pause menu are not dialogs and are never run with
`exec()`. The strip is an item on the table (`BidStripItem`) and the pause menu a child widget over
the window (`PauseOverlay`).

**Why.** The game thread can wait in `makeBet()` for as long as the player takes. A modal
`QDialog::exec()` runs a nested event loop for that whole time, so `MainWindow::closeEvent` does not
run, `stop()` is never called and the game thread is never woken: the window cannot be closed. A
modal window also makes Qt drop the window-system events the title bar sends. The pause menu began
as a modal dialog, and the title bar's close button did nothing while it was up.

**What was turned down.** A modal dialog with the close routed around it, `QDialog::reject()` on
the window's close and then `stop()`, in that order. Each dialog would need that wiring, and a panel
needs none (`archive/QT_CLIENT_PLAN_proposal1.md`, section 4.4).

**What is still a dialog.** `LanguageDialog`, asked before the main window exists (`src/main.cpp`),
and `NewGameDialog`, which the player opens and which holds a running game while it is up
(`MainWindow::showNewGameDialog()`).

## Colour is never the only cue

**What was decided.** Whatever colour says, something else says too. The seat to move has a gold
ring and a "▸" before its name. The T/B (taken/bid) pill is green, amber or red and also reads
"1/2". A streak on the scoreboard is green or red and also reads "W2" or "L3". A card
you can play is lit and also lifts under the cursor; one you cannot is dimmed and stays down.

**Why.** A player who cannot tell the colours apart has to be able to read the table. The plan
lists this with accessibility, and the redesign kept it.

**What was turned down.** A cue carried by colour alone
(`archive/QT_CLIENT_PLAN_proposal1.md`, sections 18 and 20).

## Headings are Belleza, where the mock-up has Marcellus

**What was decided.** The client sets names, titles and buttons in Belleza. The mock-up keeps
Marcellus, and comments that quote `page.html`'s "Marcellus" mean Belleza (`src/paint/Fonts.h`).

**Why.** The Romanian translation needs ș and ț (U+0219, U+021B), and Marcellus has only the
cedilla forms ş and ţ, so Qt drew those two letters in another face inside a heading. Marcellus's 0
and 1 also read as O and I on the bid buttons and in "Round 10 of 32". Belleza has both letters and
lining digits, is flared like Marcellus and about as wide, so the sizes stayed.

**What was turned down.** Marcellus in the client. Five other faces, set in the running app: Forum,
Tenor Sans, EB Garamond, Spectral and Cinzel. The mock-up stays in Marcellus because it is the
approved target (`archive/ui-redesign/IMPLEMENTATION_PLAN.md`, section 2.3).
