# Online play: the implementation plan

> **Status: proposed. Nothing is built.** The decisions in [section 7](#7-decisions-with-defaults)
> have defaults. D1 needs the owner's answer before the first release with online play; the rest can
> be settled when their phase starts.

This plan is for whoever builds online play into the desktop client: the owner, or an agent picking
the work up cold. It says what to build, in what order, what will go wrong if it is done the obvious
way, and how to tell each phase is done. When a phase is finished, its outcome is written under it.
When all are, the plan moves to [`archive/`](archive/README.md) and what still applies goes into
[`DECISIONS.md`](DECISIONS.md).

**Read first, in this order**

1. This file.
2. [`PROTOCOL.md`](https://github.com/conectionist/romanian_whist_server/blob/master/protocol/PROTOCOL.md)
   in `romanian_whist_server`: every message, and what a client must do with it. Where this plan and
   the protocol differ, the protocol wins.
3. [`DECISIONS.md`](DECISIONS.md): above all, that the window reads only copies, that a blind card is
   never sent to the window, and that what the game waits on is never a `QDialog`.
4. The web app, [`romanian_whist_web`](https://github.com/conectionist/romanian_whist_web), which has
   done all of this once. Section 5 names the files each phase can follow.

## Contents

1. [Summary](#1-summary)
2. [Rules for every phase](#2-rules-for-every-phase)
3. [How it fits the client](#3-how-it-fits-the-client)
4. [Traps](#4-traps)
5. [Phases](#5-phases)
6. [Testing](#6-testing)
7. [Decisions, with defaults](#7-decisions-with-defaults)
8. [Not in this plan](#8-not-in-this-plan)

---

## 1. Summary

**What.** A Play online button on the main menu. A player makes a table or joins one by its code or
link, waits in a lobby, and plays at the table the client already has, against people on the web app
or on this client.

**How.** The server runs the game and applies every rule. The client opens one WebSocket to it, turns
its messages into the structs the table already draws from, and sends back bids and cards. No engine
and no game thread are involved.

**Why it is a medium job and not a large one.**

- The server exists, and version 2 of its protocol covers everything here.
- The table, the sheets and the fan read `GameSnapshot`, `BetPrompt`, `PlayPrompt` and `RoundResult`,
  never the engine. The server's snapshot has nearly the same fields.
- The window hears a game through nine signals and answers it in two places.

Most of the work is the lobby, which the client has nothing like yet.

| Phase | Size | What a player could do after it |
|---|---|---|
| [0. The connection in the packages](#phase-0-the-connection-in-the-packages--s) | S | Nothing new |
| [1. The protocol](#phase-1-the-protocol--m) | M | Nothing new |
| [2. A game at the table](#phase-2-a-game-at-the-table--m) | M | Join a table by code from the command line, and play it |
| [3. When things go wrong](#phase-3-when-things-go-wrong--m) | M | Drop, come back, run out of time, be replaced |
| [4. The lobby](#phase-4-the-lobby--l) | L | Everything, from the main menu |
| [5. The release](#phase-5-the-release--s) | S | Download it |

Sizes are relative. Phases 0 to 3 change nothing a player sees, so each can be merged and released
with the rest of the client while the work goes on.

## 2. Rules for every phase

1. **Solo play stays offline.** The client opens no connection until the player chooses Play online.
2. **The client applies no rule of the game online.** Legal cards, the barred bid, the winner of a
   trick and every score come from the server. The one exception is the final ranking after a return to
   a game that is over, which the server does not send again (trap 15).
3. **The local game does not change.** The existing tests pass without edits, other than the ones a
   renamed type forces.
4. **A message the client does not know is ignored,** and so is a field it does not know. The server
   adds both within a version (`stillHere` came that way), and an installed client cannot be reloaded.
   A value it does not know never costs it the message: an unknown level is shown as a computer player
   with no level named, an unknown presence as `here`, an unknown error code as a general sentence, and
   an unknown event only draws its snapshot.
5. **Text from other people is plain text,** everywhere, tooltips included.
6. **Every new string is in English and Romanian** when its phase closes. The web app's Romanian for
   the same sentences is in its `src/i18n/ro.page.json`.

## 3. How it fits the client

### The seam

`MainWindow` connects to nine `GameController` signals. One is for local play only: `stepReached`, for
the tutorial. It answers through `controller.provider()->submit()` in `onBidChosen()` and
`onCardPicked()`.

So the two kinds of game share a small base class, `GameSource`, and the window listens to it:

```
                    GameSource   signals: stateChanged, betRequested, cardRequested,
                        |                 roundScored, gameOver, gameStopped, gameFailed,
                        |                 foreheadRoundHeld,
                        |                 gameBegan (new), promptWithdrawn (new)
                        |        answer(promptId, choice), releaseForeheadRound()
            +-----------+-----------+
      GameController           OnlineGame
      engine, game thread      WebSocket, GUI thread
```

`GameController` keeps `prepare()`, `start()`, `stop()` and the rest: they are about the engine, and
`OnlineGame` has no use for them. `OnlineGame` lives on the GUI thread, so it needs no mutex, no queued
metatypes and no purge of queued signals.

- **`gameBegan`** tells the window to clear what belongs to the last game. Today only
  `MainWindow::startGame()` does that: the prompts, the fan, the table's motion, the sheets, the history
  and the table's state. That part moves into a function of its own, which `startGame()` and
  `gameBegan` both use.
- **`foreheadRoundHeld`** asks for the Forehead notice. The local game waits behind it. `OnlineGame`
  raises it when a Forehead round starts, and holds nothing on the server: it only keeps your
  `betRequested` back until `releaseForeheadRound()`, so that the bid strip comes after the notice.

### New code, in `src/online/`

| File | What it does |
|---|---|
| `Messages` | The protocol's messages as structs, read from and written to JSON with `QJsonDocument`. No state, no socket |
| `TableState` | What the server last said: the table, the snapshot, the history, the open prompt, the hold. Messages are applied to it one at a time. No socket and no widget, so it is tested as data |
| `Convert` | From the server's structs to `GameSnapshot`, `BetPrompt`, `PlayPrompt`, `RoundResult` and `Standing` |
| `Connection` | The `QWebSocket`: `hello`, the token, reconnecting |
| `OnlineGame` | The `GameSource`: owns the three above, raises the signals, sends the answers |

The screens go in `src/ui/`, beside the sheets they resemble.

### From messages to signals

| From the server | To the window |
|---|---|
| `game` with `gameStarted` | `gameBegan`, before anything else |
| `game`, any event | `stateChanged`, first, as `GameBridge::publish()` does |
| `game` with `roundStarted`, in a Forehead round | then `foreheadRoundHeld` |
| `game` with `roundScored` | then `roundScored` |
| `game` with `gameOver` | then `gameOver` |
| `game` with `gameStopped` | `gameFailed`, **not** `gameStopped`: see [trap 1](#4-traps) |
| `prompt`, kind `bet` | `betRequested` |
| `prompt`, kind `play` | `cardRequested` |
| `promptClosed` by `computer` | `promptWithdrawn`: the strip, the fan and the trick panel let go, and the Forehead notice goes |
| `sync` | `gameBegan`, since a `sync` replaces everything. Then the table is redrawn whole, with its history and last trick, then the `sync`'s prompt. A prompt that was open before and is not in the `sync` is gone: the computer may have answered it |
| `tableState` with the state `closed` | A signal of its own: the table is gone, and nothing more comes from it |
| Any other `tableState`, `held`, `stillHere`, `restarting`, `error` | Signals of `OnlineGame`'s own, for the lobby and the notices |

### What conversion has to get right

- **`SeatView::isHuman` means "you"**, not "a person". Online it is `seat == snapshot.you`.
- **Names come with the snapshot; gender and portrait come from `tableState.seats`.**
- **A round result has no names, no seat numbers and no "you".** Its seats are in table order, so all
  three come from the position and the snapshot. In a `sync` that goes for every round of the history.
- **Rounds are 0-based on the wire** and 1-based in `GameSnapshot` and `RoundResult`.
- **Your own cards go to `GameSnapshot::hand`, never to your `SeatView::hand`,** which is for the
  other seats in a Forehead round.
- **Hands arrive in the engine's order.** `layOutHand()` puts them in display order and gives the
  positions that `PlayPrompt::handIndex` needs. The index sent back is the server's, not the slot's.
- **A blind prompt has `handSize` and no `hand`.** Then `entries` is empty, `handIndex` counts up from
  0, and `blind` is true. No card is made up to fill the gap.
- **`RoundResult::held` comes from the table's `waitAfterRound`.** The `held` message arrives after
  `roundScored`, too late for the sheet.

## 4. Traps

Each was found by reading the code as it is now. The last column is the phase that deals with it.

| | Trap | What to do | Phase |
|---|---|---|---|
| 1 | **The server's `gameStopped` would close the application.** `MainWindow::onGameStopped()` closes the window for any stop it did not start itself. The server sends `gameStopped` when a game fails | Raise `gameFailed` instead, which shows the failure panel | 2 |
| 2 | **Released builds could not connect, though a developer's could.** `CMakeLists.txt` leaves Qt's `tls` plugins out of the Linux and Windows packages. `wss://` needs them | Ship them, and make CI check | 0 |
| 3 | **Qt WebSockets is not installed,** on the owner's machine or in CI | Add it to both | 0 |
| 4 | **Opening a sheet holds the game.** The pause menu, Rules, Settings, History, Last trick, New Game and the Forehead notice all do. Online the game goes on, and so does the turn timer | `holdChanged` goes nowhere online, and each of those gets its online behaviour | 2 |
| 5 | **The round sheet would stay up after the game moved on.** `dropUnwaitedRoundSheet()` leaves a held sheet alone, because locally only Continue ends the hold. Online it ends by itself after 30 s | Hide the sheet when the game's next message arrives | 2 |
| 6 | **A prompt can be taken back.** Locally it stays until it is answered. Online the turn timer runs out and the computer moves | `promptWithdrawn` | 2 |
| 7 | **Rules would describe the wrong game.** `showRules()` reads `lastConfig`, the last local game's setup | Online, build the `newgame::Config` from the table's settings | 2 |
| 8 | **New Game and Play again would start a local game over the online table, and Main menu would leave it without telling the server.** The last two are on the results panel, so a finished game does not make them safe | New Game and Play again are greyed while at a table. Every way to the main menu sends `leaveTable` | 2 |
| 9 | **History and Last trick would be empty after a reconnect.** `OverlayStack` fills them from signals as they pass | A way to hand it the `sync`'s `history` and `lastTrick` | 3 |
| 10 | **A name with markup in it would be drawn as markup in a tooltip.** The sheets' labels are plain text already, but `SheetTable` gives long names to `setToolTip()`, which guesses. Locally you type the names yourself; online others do | Escape what goes into a tooltip | 2 |
| 11 | **The client saves nothing today,** and `QSettings` needs an organisation name, which `main()` does not set | Set it, and check that the window class and the `.desktop` match still hold | 1 |
| 12 | **An old client stops working when the protocol changes.** The server accepts only its own version, and an installed client cannot reload itself as the web app does | [D1](#7-decisions-with-defaults) | 5 |
| 13 | **A second game at the same table would start on the first one's leftovers:** the results panel still up, Esc and Pause dead, and a history of both games. The host can start one at any time, and no `startGame()` runs here to clear the window | `gameBegan` | 2 |
| 14 | **Showing that someone went away could make your cards unclickable.** Presence arrives in `tableState`, and the name panels are drawn from the snapshot, so raising `stateChanged` is the obvious way to redraw them. But `render()` always disarms the fan, and no new `prompt` follows to arm it | Presence reaches the name panels by a way of its own, never through `stateChanged` | 3 |
| 15 | **A game that ended while you were away would show no results.** Standings come only with the `gameOver` event, and a `sync` has none | Rank the snapshot's totals, as the web app's `resultFromSnapshot()` does | 3 |

## 5. Phases

**Branches** follow the repository's stacked workflow: a parent, `claude/online`, off `master`, and
`online/phase-N-<name>` off that. Each phase is a pull request against the parent.

**A phase closes when** its "Done when" list is met, CI passes, a cold review has been answered and the
owner approves. Phases with something to see also link screenshots from `tests/ScreenshotTool.cpp`.

### Phase 0: The connection in the packages — S

First, because it is the one part that can work on every developer's machine and fail for every player.

**Needs from the owner:** Qt WebSockets added to `~/Qt/6.11.2` with Qt's Maintenance Tool.

**Work**

- `WebSockets` in `find_package(Qt6 ...)`, linked to `desktop_core`.
- `modules: qtwebsockets` in the five CI jobs that install Qt: Linux, Windows, macOS, `asan-linux` and
  `clang-tidy`. CI uses Qt 6.10.3, not the 6.11 used locally.
- `tls` taken off both plugin denylists in `CMakeLists.txt`, Linux and Windows. macOS has no denylist.
- A hidden command-line option, `--check-online`. It connects to the server, says `hello`, prints the
  server's version or the reason it could not, and exits with 0 only after a `welcome`. It runs before
  the language dialog, which would otherwise wait for an answer.
- The "Verify the deploy" steps fail when there is no TLS plugin in the package. The Linux smoke test
  also checks that the packaged client has working TLS on all three Ubuntu versions. That needs the
  system's OpenSSL added to its package list ([D4](#7-decisions-with-defaults)).
- `libgssapi-krb5-2` in that list too. Qt WebSockets brings in Qt Network, which cannot load without it,
  and then the client does not start at all, solo play included. The list stands for what a stock Ubuntu
  desktop has, so check first that all three have this library. If one does not, the package ships it,
  as it ships `libxcb-cursor`.

**Done when**

- `--check-online` gets a `welcome` from `wss://online.ewhist.ro/ws` out of the **packaged** Linux,
  Windows and macOS builds. One run of it in the Windows and macOS CI jobs is enough, and is then
  taken out: a pull request should not fail because the live server is down. The Windows step needs
  `shell: bash`: PowerShell, the default there, does not wait for a program with a window, so the step
  would pass whatever happened.
- The growth of each package is written down.

### Phase 1: The protocol — M

No change on screen.

**Work**

- The protocol's samples, copied into `tests/protocol/` by a small script that records the server's
  commit ([D3](#7-decisions-with-defaults)).
- `Messages`, `TableState`, `Convert` and `Connection`.
- `Connection`:
  - it sends `hello` with the protocol version, the saved token and `language::current()`, and waits
    for `welcome`, then `sync`;
  - it pings the server every 10 seconds, and counts the connection as lost after 20 seconds with
    nothing heard. A network that goes quiet closes no socket, so nothing else would say so. The server
    answers pings by itself, and they do not count against its message limit;
  - after a drop it tries again in 1, 2, 4, 8 and then every 15 seconds;
  - it does not try again after `openElsewhere`, or two clients would take the seat from each other
    for ever, nor after `version`;
  - it waits 30 seconds after `rateLimited` with `connections`;
  - if the server cannot read the saved token, it drops the token and asks once without it.
- The token saved with `QSettings`, under the server's address, so that a test server's token is never
  sent to the real one.
- `--server <url>`, for a local server. The default is `wss://online.ewhist.ro/ws`.

**Follow:** the web app's `src/net/` (`connection.ts`, `decode.ts`), `src/play/store.ts` and
`src/play/model.ts`, which already aims for the shape of `GameSnapshot`. But not `decode.ts`'s
strictness: it refuses a message for any field or value it does not know, which is right for a web app
released with its server and breaks rule 4 here.

**Done when**

- Every sample decodes. So does one with an added field, one of an unknown type, and one each with an
  unknown level, presence, event and error code.
- Each line of [What conversion has to get right](#what-conversion-has-to-get-right) has a test.
- A blind prompt and the snapshot around it are shown to carry no card of yours.
- `Connection` is tested against a `QWebSocketServer` inside the test: the first `hello`, a drop and a
  return with the token, a server that goes quiet without closing, and each case above where it must
  not simply try again.

### Phase 2: A game at the table — M

The first online game, with the lobby left to the web app. This is where the plan is proved or not.

**Work**

- `GameSource`, with `GameController` moved under it. This is a commit of its own, with no change in
  behaviour and every existing test passing.
- `OnlineGame`, and `--join <code>` on the command line. Someone makes the table on the web app, the
  client joins it, and the host starts the game. The option stays useful later, so no screen is built
  here to be thrown away.
- `--name <name>` beside it, since the server seats nobody without a name, a gender and a portrait that
  suits it. Until phase 4 the gender is New Game's default and the portrait is the first in the
  catalogue that suits it. `PlayerProfile::avatar` is empty until a local game is dealt, and the server
  refuses an empty one.
- Traps 1, 4, 5, 6, 7, 8, 10 and 13:
  - **Esc and Pause** raise "Leave the table?", with Stay and Leave table. Leaving sends `leaveTable`
    and returns to the main menu. So does Main menu on the results panel, without asking.
  - **Rules, History and Last trick** open over the game, which goes on behind them.
  - **Settings** shows the animation speed alone ([D6](#7-decisions-with-defaults)).
  - **The Forehead notice** is shown and holds nothing on the server
    ([D7](#7-decisions-with-defaults)).
  - **Continue** on the round sheet sends `continue`.
  - **Closing the window** keeps your seat ([D5](#7-decisions-with-defaults)).
- After `leaveTable`, whatever still arrives from that game is dropped, until the first of these:
  - a `sync` with no table: you have left;
  - a `sync` with a table: the connection was lost before the server heard you, and you have your seat
    again, so `leaveTable` is sent once more;
  - an `error`: leaving was refused, and the table is shown again;
  - the table's `closed`.

**Done when**

- A whole game of 1-8-1 is played against a person on the web app, its Forehead and Hidden rounds
  included.
- A second game is played at the same table, after a local one in the same window, and neither leaves
  anything behind.
- Every row of the trap table marked 2 has a test.
- It is known whether messages that arrive in a burst need a queue. Play at Instant speed, and once
  with the connection held back for a few seconds. The result is written in the outcome
  ([D8](#7-decisions-with-defaults)).

### Phase 3: When things go wrong — M

**Work**

- **Coming back.** What a `sync` shows depends on what happened meanwhile:
  - the game goes on: the table is redrawn with no animation, `OverlayStack` gets the history and the
    last trick (trap 9), and the open prompt comes back, if there still is one;
  - the game is over: the results panel, with the ranking worked out here (trap 15);
  - you are at no table: the main menu, with a notice that says so.
- **A table the server closed,** after five minutes with nobody there: back to the main menu, with the
  same notice. Every prompt and sheet of its game goes.
- **Notices,** which the client has nothing like: one strip of them at the top of the table, in the
  panels' style. They say that:
  - the connection was lost and is being tried again;
  - someone went away, came back, left, or was replaced by a computer player;
  - the game is waiting for someone, with the seconds left;
  - the server is restarting, and until when games may go on.
- **"Are you still there?"** A notice with a button that sends `back`. Any other message sent in time
  is an answer too, so playing a card takes the notice down.
- **Taking your seat back.** Once a computer player has your seat, for this or any other reason, you get
  no more prompts. So a second notice stays up for as long as that lasts: "A computer player is playing
  for you", with an I'm back button that also sends `back`.
- **Your turn's countdown:** a ring round your name panel for the last 15 seconds, as the web app has.
- **Who is here,** on the name panels: away, or a computer player standing in. It is said in words or
  by a shape as well as by colour, as [`DECISIONS.md`](DECISIONS.md) requires. Trap 14 is here.
- **Time** is counted from when a message arrived, since the server sends the milliseconds left and
  not a time of day.

**Follow:** the web app's `src/lobby/notices.ts` and `src/net/stillHere.ts`.

**Done when** each of these has been done against a local server, and looks right:

- the network is cut for 10 seconds on your turn, and you come back to the same prompt;
- it is cut for a minute, and you take your seat back from the computer player;
- it goes quiet without closing, by a firewall rule that drops the packets, and the notice is up within
  20 seconds;
- it is cut during the last trick, and you come back to the results;
- the client is killed, started again, and is back in the game;
- your turn runs out;
- someone else goes away on your turn, and you can still play your card;
- "Are you still there?" goes unanswered, and I'm back gives you the seat again;
- the table is closed by the server, with `online_idle_ms` set short in its `config.json`;
- the same seat is opened from a second client;
- the server is stopped while a game runs.

### Phase 4: The lobby — L

**Work**

- **The main menu:** Play online, between New Game and Tutorial.
- **Play online:** your name, gender and portrait, then Create a table, or a code and Join. The code
  field also takes a whole link, in either case and with spaces. Your profile is saved.
- **Create a table:** the parts of New Game that apply, with a turn timer and the level that stands in
  for someone who leaves. It has no fixed deal, which the server refuses online. Each seat is open or a
  computer player.
- **The lobby:**
  - the code and the link, with Copy link;
  - the seats, with who is host, who is you and who is away;
  - for everyone, Take this seat and Leave table;
  - for the host, what each seat holds, Fill open seats, the settings and Start game, with the reason
    when it cannot start.
- **After a game:** the results, with Back to the table in place of Play again. The host can start
  another. If the host leaves, the lobby follows the server's word on who hosts now.
- **The server's refusals,** each as a sentence: a table that is full or does not exist, a name that is
  taken or not accepted, a busy server, and so on.

These are sheets and not dialogs, for the reason in [`DECISIONS.md`](DECISIONS.md): while one is open,
the server goes on talking. `NewGameDialog`'s rows are the look to match, but its 1,576 lines are a
dialog for a local game. Take what can be shared out of it into parts both use, in a commit of its own,
instead of copying it.

**Follow:** the web app's `src/lobby/` (`onlineSheet.ts`, `createTableSheet.ts`, `lobbySheet.ts`,
`online.ts`, `profile.ts`) and its `errorText()` in `notices.ts`.

**Done when**

- Two desktop clients and one web app make, fill, start, play and replay a table without the command
  line.
- Every screen works by keyboard alone, and Tab stays inside it, as in the other sheets.
- The screenshot tool takes each new screen, in English and in Romanian, and the owner has seen them.

### Phase 5: The release — S

**Work**

- D1 settled, and its rule written into `PROTOCOL.md`, in the server's repository.
- On `version`, a panel that says a new version is needed, with a link to the Releases page.
- The README: Play online among the features, its pictures, and what the client connects to and when.
  The server's README names the desktop client among its clients.
- `DECISIONS.md` gets what outlives this plan. `CHANGELOG.md` gets the version's section.

**Done when** a game has been played between the released Linux and Windows packages on the live
server, and the macOS package has passed `--check-online`.

## 6. Testing

- **By unit tests:** decoding, the table's state, conversion and the connection. None of them needs a
  server or the network, so they run in CI on all three systems.
- **In the window:** `OnlineGame` takes messages from a test as it does from the socket. The protocol's
  samples, played in order, drive a real `MainWindow`.
- **By hand, against a local server.** The server's image runs alone, and its debug page at
  <http://127.0.0.1:8080> can host a table:

  ```
  docker run --rm -p 127.0.0.1:8080:8080 ghcr.io/conectionist/romanian_whist_server
  ./build/romanian_whist_desktop --language en --server ws://127.0.0.1:8080/ws
  ```

- **Two clients on one machine** share a saved token, so the second would take the first one's seat.
  Give the second a settings folder of its own: `XDG_CONFIG_HOME=$(mktemp -d)`.
- **Not against the live server** while developing. It allows one address 30 new tables an hour, and
  refuses more joins after 10 with a wrong code.
- Builds and tests follow `CLAUDE.md`: `nice -n 19`, `-j 2`, one heavy command at a time.

## 7. Decisions, with defaults

| | Question | Default, and why | Turned down |
|---|---|---|---|
| **D1** | What happens to installed clients when the protocol changes? **The owner's call, before phase 5** | The server goes on accepting the previous version for a set time after a new one, and a client that is too old is told to update. Changes that only add things keep the same version, as now. It costs nothing until version 3; from then on the server must speak two versions for that time | Only the newest version, as today: simpler for the server, but on the day of the change every installed client stops working online |
| **D2** | Which WebSocket library? | Qt WebSockets: the same event loop, TLS and packaging as the rest of Qt | A third-party library, which would bring its own thread and its own TLS |
| **D3** | How do the protocol's samples get here? | Copied, with the server's commit recorded | The server as a submodule, as the web app has it. CI here checks submodules out recursively, so every job would also fetch Drogon |
| **D4** | Whose OpenSSL on Linux? | The system's, which gets its security updates from the distribution | Our own in the package, which we would have to release again for every OpenSSL fix |
| **D5** | What does closing the window do during an online game? | What closing the browser tab does. You are away, a computer player takes over after 30 seconds, and Play online brings you back to your seat | Leaving the table at once, which makes a closed window impossible to undo |
| **D6** | What does Settings show at an online table? | The animation speed. The computer players' speed and the wait after each round belong to the table, and the host sets them in the lobby | Showing them greyed |
| **D7** | What does the Forehead notice do online? | It stays until OK and the bid strip comes after it, while the turn timer runs. It goes by itself if the turn runs out | No notice, as on the web app: but the strip takes the notice's place on the table, and a first Forehead round needs explaining |
| **D8** | Do messages wait for the animations? | No, until phase 2 shows they must. The server leaves the same pauses between moves as the local game | The web app's queue from the start (`src/play/queue.ts`), which is the fallback |

## 8. Not in this plan

- **Solo games on the server.** The client has its own engine, and plays solo with no network.
- **Watching an online table.** The protocol has no such thing.
- **Opening a table's link straight into the client,** from a browser or a chat. Pasting it works.
- **Chat, accounts, rankings and finding strangers to play with.** The server has none of them.
- **Updating the client by itself.** D1 is easier with it, but it is a project of its own.
