# Romanian Whist

A desktop version of [Romanian Whist](https://en.wikipedia.org/wiki/Romanian_whist), the
trick-taking card game where the whole point is to say exactly how many tricks you will take, then
take exactly that many. Play against computer opponents, or sit back and watch them play each other.

It runs on Linux, Windows and macOS, in English or Romanian.

The game's website is [ewhist.ro](https://ewhist.ro). It is also played in a browser, at
[online.ewhist.ro](https://online.ewhist.ro).

![Bidding, then playing the first three tricks of a round](docs/readme/gameplay.gif)

## Features

- **2 to 6 players** at a round table, with you and up to five computer opponents.
- **Nine computer opponents to choose from**, from one that plays a random legal card to Reckoners
  that imagine possible deals before every card. Each seat can play a different one.
- **Play or watch.** Take a seat, or watch a game between computer players.
- **Both game shapes:** 1-8-1 (one card up to eight and back down) and 8-1-8 (the other way round).
- **Forehead and hidden rounds.** In a forehead round you see everyone's card but your own; in a
  hidden round nobody sees anything before bidding. Add one of each at the end of the game, or
  play every one-card round forehead.
- **The rules are enforced for you.** Cards you may not play are greyed out, and the one bid the
  last bidder may not make is unavailable.
- **The score is always in view**, with each player's bid, tricks taken, points and streak, plus a
  full round-by-round history and the last trick on demand.
- **Pace it your way.** Set how quickly the computer players move, how fast cards animate, and
  whether the game waits for you after each round.
- **Fixed deals.** Give a seed, under the New Game dialog's technical options, to deal the same
  game again.
- **English and Romanian.**

## The tutorial

New to the game? Click **Tutorial** on the main menu. It is one real round of three cards, played
at the real table against three computer players, with a coach that tells you what each part of
the screen is and which card or bid to click next. Only the click it asks for works, so you cannot
go wrong, and the cards of the others are face up. It teaches the bids, following suit, trumps and
the score, then the round's results, and ends on the final results, where you can start a game or
go back to the menu. **Leave tutorial** in the coach's bubble takes you back at any step. It runs
in English and in Romanian.

<p align="center">
  <img src="docs/readme/tutorial.png" alt="The tutorial's coach asking for your bid, with the bid strip, your hand and the trump lit" width="640">
</p>

## Screenshots

### Starting a game

The game opens on a menu. **New Game** asks only for your name, and **Deal** starts the game.
**More options** opens the opponents, the shape of the game and the pace, and **Technical
options** holds the fixed deal.

<p align="center">
  <img src="docs/readme/main-menu.png" alt="The main menu, with New Game, Tutorial and Quit" width="640">
</p>

<p align="center">
  <img src="docs/readme/new-game.png" alt="The New Game dialog as it first opens: your name, and Deal">
  <img src="docs/readme/new-game-options.png" alt="The New Game dialog with every section open: the opponents, the shape of the game, the pace and the fixed deal">
</p>

### At the table

<table>
  <tr>
    <td width="50%"><img src="docs/readme/bidding.png" alt="Bidding at the start of an 8-card round"></td>
    <td width="50%"><img src="docs/readme/your-turn.png" alt="Your turn: the cards you may not play are greyed out"></td>
  </tr>
  <tr>
    <td>Bidding: how many tricks will you take?</td>
    <td>Your turn: you must follow diamonds, so the other cards are greyed out.</td>
  </tr>
  <tr>
    <td><img src="docs/readme/table-6-players.png" alt="Six players at the table, with five cards down and your turn to play"></td>
    <td><img src="docs/readme/round-history.png" alt="The bid, tricks taken and score of every round of a game so far"></td>
  </tr>
  <tr>
    <td>Six players at the table: five cards are down, and it is your turn.</td>
    <td>Round history: each player's bid, tricks taken and score after every round.</td>
  </tr>
  <tr>
    <td><img src="docs/readme/forehead-notice.png" alt="The notice that opens a forehead round"></td>
    <td><img src="docs/readme/forehead-round.png" alt="A forehead round: everyone's card is visible but your own"></td>
  </tr>
  <tr>
    <td>A forehead round opens with a notice.</td>
    <td>Then you bid seeing everyone's card but your own.</td>
  </tr>
  <tr>
    <td colspan="2" align="center"><img src="docs/readme/final-results.png" alt="The final results of a game" width="50%"></td>
  </tr>
  <tr>
    <td colspan="2" align="center">Final results: the winner has the star.</td>
  </tr>
</table>

### Watching the computer play

![Six computer players playing an 8-card round](docs/readme/watching.gif)

### In Romanian

The menus, the table, the scoreboard, the dialogs and the rules are all in Romanian.

![Bidding and playing two tricks in Romanian](docs/readme/ro/gameplay.gif)

<table>
  <tr>
    <td width="50%"><img src="docs/readme/ro/bidding.png" alt="Bidding in Romanian"></td>
    <td width="50%"><img src="docs/readme/ro/round-summary.png" alt="The end-of-round summary in Romanian"></td>
  </tr>
  <tr>
    <td>Bidding (<i>Licitație</i>).</td>
    <td>The end-of-round summary.</td>
  </tr>
  <tr>
    <td><img src="docs/readme/ro/rules.png" alt="The rules in Romanian"></td>
    <td><img src="docs/readme/ro/final-results.png" alt="The final results in Romanian"></td>
  </tr>
  <tr>
    <td>The rules (<i>Reguli</i>).</td>
    <td>Final results (<i>Rezultate finale</i>).</td>
  </tr>
</table>

## How to play

Each round, every player is dealt the same number of cards, and the next card off the deck is
turned up as trump (8-card rounds have no trump). Then everyone bids how many tricks they will
take. **The last bidder may not make the bids add up to the number of tricks**, so somebody is
always going to be wrong.

During play you must follow the suit that was led if you can. If you can't, you must play a trump
if you have one. The highest trump wins the trick, or the highest card of the suit led if no trump
was played.

| At the end of a round | Points |
|---|---|
| You took exactly what you bid | 5 + your bid |
| You missed | minus the difference |
| 5th exact bid in a row | +10 bonus |
| 5th miss in a row | −10 |

One-card rounds don't count towards those streaks. The highest total at the end of the game wins.

The full rules are under **Rules** in the app, and in the engine's
[rules document](https://github.com/conectionist/romanian_whist_engine/blob/master/docs/RULES.md).

## The computer players

| Opponent | How it plays |
|---|---|
| Random | Bids a random legal number and plays a random legal card. |
| First card | Bids 0 (or 1 when 0 is barred) and plays the first legal card in its hand. |
| Low risk | Bids the tricks its hand will take anyway, then wins them cheaply. |
| Ducking | Bids 0 no matter what, and gets rid of its high cards whenever they can't win. |
| Cyborg | Works out exact odds for every card, bids the count with the best expected score, and re-plans every trick. |
| Reckoner (Alpha) | Imagines possible deals before each card and bid, ignores the other players' points, and often settles for a choice that isn't the best. |
| Reckoner (Beta, Gamma, Delta) | Imagines possible deals before each card and bid, and when it picks a card, counts part of every point an opponent scores against its own. Beta settles for a good choice rather than the best when there is one, Gamma plays the best one most of the time, and Delta always does. From Alpha to Delta, each plays stronger than the one before. |

In the New Game dialog, open **More options** and hover over a choice in an opponent's list for
the details.

## Download

Get the latest version from the [Releases page](https://github.com/conectionist/romanian_whist_desktop/releases/latest):

| System | File | To start it |
|---|---|---|
| Linux | `romanian_whist_desktop-<version>-linux-x86_64.AppImage` | Make it executable, then double-click it. |
| Linux | `romanian_whist_desktop-<version>-linux.tar.gz` | Unpack it and run `bin/romanian_whist_desktop`. |
| Windows | `romanian_whist_desktop-<version>-windows.zip` | Unzip it and run `bin\romanian_whist_desktop.exe`. |
| macOS | `romanian_whist_desktop-<version>-macos.tar.gz` | Unpack it and open `romanian_whist_desktop.app`. |

Everything the game needs is in the archive; there is nothing to install. The builds aren't
code-signed, so Windows and macOS may warn you the first time you open them.

On Linux, the AppImage is one file to keep and start. The tarball ships the same files, unpacked, for
when you want to see everything in it. A browser doesn't keep the AppImage executable, so make it
executable first, in its Properties or with `chmod +x romanian_whist_desktop-*.AppImage`. The
AppImage needs FUSE, which desktop distributions install. Without it, start the AppImage with
`--appimage-extract-and-run`.

The game asks for a language when it starts. To skip the question, start it with
`--language en` or `--language ro`.

What changed in each version is in [CHANGELOG.md](CHANGELOG.md).

## Building from source

You need:

- a C++20 compiler (GCC, Clang or MSVC)
- CMake 3.21 or newer
- Qt 6.7 or newer, with the Widgets, Svg and Linguist Tools components

The game logic lives in the
[Romanian Whist engine](https://github.com/conectionist/romanian_whist_engine), which is a git
submodule, so clone with `--recurse-submodules`:

```bash
git clone --recurse-submodules https://github.com/conectionist/romanian_whist_desktop.git
cd romanian_whist_desktop
```

If you already cloned without it, run `git submodule update --init --recursive`.

Then configure, build and run. Point `CMAKE_PREFIX_PATH` at your Qt installation if CMake doesn't
find it by itself:

```bash
cmake --preset release -DCMAKE_PREFIX_PATH=/path/to/Qt/6.x/gcc_64
cmake --build --preset release
./build-release/romanian_whist_desktop
```

The `default` preset makes a debug build in `build/` instead. To run the tests:

```bash
ctest --preset release --output-on-failure
```

### Formatting

CI checks that the C++ in `src/` and `tests/` matches `.clang-format`. Versions of clang-format
lay code out differently, so `tools/format.py` runs only the version it pins. Install that version
once, from the repository root, with [pipx](https://pipx.pypa.io/):

```bash
pipx install --force "clang-format==$(python3 tools/format.py --pinned-version)"
```

On Ubuntu, `sudo apt install pipx && pipx ensurepath` installs pipx itself. Open a new terminal
afterwards.

Then, before committing:

```bash
python3 tools/format.py           # format src/ and tests/ in place
python3 tools/format.py --check   # what CI runs: lists the files that would change
```

If `clang-format --version` shows a different version, another clang-format comes first on your
`PATH`. Point the script at pipx's with `CLANG_FORMAT=~/.local/bin/clang-format`.

The commit that reformatted the code is listed in `.git-blame-ignore-revs`. GitHub's blame view
skips it. For `git blame` to skip it too, run this once per clone:

```bash
git config blame.ignoreRevsFile .git-blame-ignore-revs
```

### Static analysis

CI runs clang-tidy on `src/` with the checks in `.clang-tidy`, and fails on a hit. Versions of
clang-tidy have different checks, so `tools/tidy.py` runs only the version it pins. Install it once
with pipx, as for clang-format above:

```bash
pipx install --force "clang-tidy==$(python3 tools/tidy.py --pinned-version)"
```

clang-tidy reads the compile commands from a build directory. `MainWindow.cpp` includes
`ui_MainWindow.h`, which the build writes from `MainWindow.ui`. Configure the `clang` preset and
build the target that writes it. That target builds the engine first. Build it again after
`MainWindow.ui` changes:

```bash
cmake --preset clang -DCMAKE_PREFIX_PATH=/path/to/Qt/6.x/gcc_64
cmake --build --preset clang --target desktop_core_autogen
```

Then, before opening a PR:

```bash
python3 tools/tidy.py                         # every .cpp under src/
python3 tools/tidy.py src/core/CardOrder.cpp  # only this file, and the headers it includes
```

A full run takes a couple of minutes at two files at a time. `-j N` changes that, and `-p DIR`
reads another build directory. If another clang-tidy comes first on your `PATH`, point the script
at pipx's with `CLANG_TIDY=~/.local/bin/clang-tidy`.

Fix a hit rather than silence it. For a false positive, put `// NOLINTNEXTLINE(check-name)` above
the line, with the reason. `.clang-tidy` lists the checks that are off and why.

### Regenerating the README's pictures

The pictures in `docs/readme/` come from real games played off screen by a tool in the test
binary, so no window opens and the mouse is left alone. After a change to how the game looks,
build the tests and run the script from the repository root. It needs `ffmpeg` for the three GIFs:

```bash
nice -n 19 cmake --build build --target desktop_tests -j 2
python3 tools/readme_pictures.py                 # every picture
python3 tools/readme_pictures.py --only stills   # the stills alone
```

The stills are the same on every run, so one that changes shows a change in the game. The GIFs
are not: they are recorded at the pace of play. The three weigh about 7 MB together, and every
remake adds that much to the repository again, so remake them only when they need it.

### Project layout

```
src/core/     game state as the window sees it, hand layout and card order
src/engine/   runs the engine on its own thread and passes moves and updates across
src/table/    the table: seats, cards, hands, tricks and the scoreboard
src/paint/    drawing: card faces, textures, fonts, shadows and the theme
src/ui/       main menu, New Game dialog, settings, rules, history and the other sheets
resources/    card art, table textures, fonts, portraits and player names
i18n/         the Romanian translation
tests/        Catch2 tests, and the tools that take the screenshots and the README's pictures
tools/        scripts: formatting, static analysis, comment checks and the pictures above
docs/         known issues, local checks, decisions, the redesign mock-up and archived plans
```

## Related projects

- [romanian_whist_engine](https://github.com/conectionist/romanian_whist_engine): the game engine
  this client is built on. It holds the rules, the scoring and the computer players.
- [romanian_whist_terminal](https://github.com/conectionist/romanian_whist_terminal): the same game
  in a terminal.
- [romanian_whist_web](https://github.com/conectionist/romanian_whist_web): the same game in a
  browser, played at [online.ewhist.ro](https://online.ewhist.ro) on the
  [server](https://github.com/conectionist/romanian_whist_server).
- [romanian_whist_site](https://github.com/conectionist/romanian_whist_site): the game's website,
  [ewhist.ro](https://ewhist.ro).

## Credits

- **Card art:** [Vector Playing Cards](https://opengameart.org/content/playing-cards-vector-png)
  by Byron Knoll, released into the public domain.
- **Player portraits:** generated with AI image tools (ChatGPT, Meta AI, Lumo and Claude).
- **Fonts:** Alegreya Sans, Belleza and Cinzel Decorative, under the SIL Open Font License. Each
  font's licence is next to it in [resources/fonts/](resources/fonts/).
- **libxcb-cursor:** shipped in the Linux release's `lib/`, under the MIT licence. Its notice is
  in the release's `share/licenses/libxcb-cursor/`.

## License

The desktop client is licensed under the [GNU General Public License v3.0](LICENSE).

The engine it is built on is licensed under the
[GNU Affero General Public License v3.0](https://github.com/conectionist/romanian_whist_engine/blob/master/LICENSE).
