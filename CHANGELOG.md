# Changelog

What changed in each version of Romanian Whist, newest first, from 1.0.0, the first version you
can play. The downloads are on the
[Releases page](https://github.com/conectionist/romanian_whist_desktop/releases).

<!--
For maintainers: the version lives in `CMakeLists.txt`. The pull request that bumps it adds a
`## X.Y.Z` section here for that version. Write it for players: what they see or can do, not what
changed in the code. CI fails the pull request without it, and the release job copies the section
into the GitHub release. A section runs to the next line that starts with two hashes and a space,
so its own headings take three.
-->

## 2.9.0

**The Reckoners play better, and their four levels now rank from Alpha, the weakest, to Delta, the
strongest.**

### Changed

- **No Reckoner plays a random card or bid any more.** Each one imagines possible deals, sorts its
  choices from wrong to best, and plays the best one or settles for a lesser one, as often as its
  level says: Alpha often settles, Beta settles for a good choice when there is one, Gamma plays the
  best one most of the time, and Delta always does. None of them picks a choice it judges bad. Alpha, which played
  by rule, now imagines deals too.
- **Reckoner Gamma and Delta no longer bid far too high.**
- **The Reckoners' tooltips in New Game** say how each one plays now.
- A fixed deal with a Reckoner in it can play out differently than in 2.8.0. The other computer
  players play as before.

## 2.8.0

**Watch how the scores changed as a bar chart race, see how long your game has taken, and play
against a Cyborg that bids better.**

### Added

- **The score race:** click **Score race** on the final results to see the game again as a race of
  bars, one for each player, from zero to the final scores. The bars grow, shrink and change places
  round by round, and each shows what the round was worth, such as "+7" or "−2".
  - When five exact bids or five misses in a row pay their +10 or −10, the race stops for a moment
    and says whose they are.
  - Pause it, replay it, or go to any round with the slider or the Left and Right keys.
  - With **Card animations** Off, nothing slides: the rounds show one after another.
- **A game timer** in the middle of the menu bar shows how long your game has taken, from the deal
  to the final results. It keeps counting while the game is paused or a sheet is open.

### Changed

- **Cyborg bids better in rounds of one and two cards.** In a round of one card, it takes the bids
  before its own into account, and when it bids last and may choose, it no longer bids 0 whatever
  it holds. When it bids first in a round of two cards and has no trump, it bids 0. A fixed deal
  with a Cyborg in it can play out differently than in 2.7.0.

### Fixed

- **New Game's time estimate is right for a game you only watch.** It was too low at every number
  of players and every speed.
- **New Game's time estimate is right for an 8-1-8 game**, which has twice as many rounds of eight
  cards as a 1-8-1 game. It used to count both alike.
- **The top of a large window no longer cuts off the top player's bid bubble** with 2, 4 or 6
  players.

## 2.7.0

**A tutorial that teaches the game at the real table, and the full rules in the Rules sheet.**

### Added

- **A tutorial for new players:** click **Tutorial** on the main menu. You play one real round of
  three cards against three computer players, and a coach explains each part of the screen and
  says which bid or card to click.
  - It goes at your pace: every step waits for **Next**, or for the click it asks for.
  - Only the click it asks for works, so you cannot go wrong.
  - The other players' cards are face up, which happens only in the tutorial, so that you can
    follow what each of them does and why.
  - It covers the rounds, the deal, the trump, the bids, following suit, when you must trump, who
    wins a trick, the score and the runs.
  - It ends on the final results, where you can start a game of your own. **Leave tutorial** takes
    you back to the main menu at any step.
  - It is in English and in Romanian.
- **The full rules:** the Rules sheet now has two views, **At a glance** and **Full rules**. The
  full rules are a whole rulebook for someone who does not know the game: the cards, how a game
  goes, how a round is played, the scoring, who starts and who wins. Switch between the views with
  a click, or with the Left and Right keys. The sheet opens on the view you last looked at.

### Changed

- **The rules at a glance no longer say "You never have to overtrump."** Their line on playing
  now reads "Follow suit if you can, otherwise trump if you can."
- **The rules at a glance say what a Forehead and a Hidden round do for the whole round:** in a
  Forehead round you see everyone's card but your own, and in a Hidden round nobody sees any
  card.

## 2.6.0

**A New Game dialog that lets you start at once and looks like the rest of the game, sheets that
fit what they hold, and round results and history that are easier to read.**

### Added

- **New Game opens small:** your name, your gender, a line that says who plays and how long the
  game takes, and Deal. Everything else is under **More options**, and the fixed deal under
  **Technical options** inside it. What you set in a closed section is kept, and the sections open
  as you left them until you quit.
- **Your name has room for a long name:** 20 letters, the longest allowed, show without
  scrolling.

### Changed

- **The New Game dialog looks like the rest of the game:** a gold-framed dark panel, gold
  headings, and a green Deal. The window behind it is dimmed while it is open. On a larger screen
  it is larger, up to 1.4 times on a 1920 × 1080 screen, and from the main menu it opens over the
  game's logo.
- **The number of opponents is chosen with a slider**, with each number written under its tick.
- **"Wait for me after each round" is ticked from the start**, so each round's results stay up
  until you press Continue.
- **The sheets** (Pause, Round results, Final results, Rules, Settings and Round history) **are
  centred and only as wide as what they hold.**
- **The round results show one Result column**, such as "34 +6 → 40": the score before the round,
  the round's points in green or red, and the score after. A name too long for its column is cut
  off with "…" and shown whole when you point at it. The line about the trump and the scoring
  under the title is gone.
- **The round history reads "2 1  40" for each player:** the bid, the tricks taken, then the score
  after that round. An exact bid is green, and a missed bid has a red line across it. The Total
  row is gone: the last row holds the totals.
- **The score table's B, T, PTS and RUN columns are centred.**
- **The player cards read "1/2"** instead of "T/B: 1/2", and "?/?" before a player has bid
  instead of "No bid yet".

### Fixed

- **A sheet that scrolls in a short window, such as Last trick, is no longer cut off on the
  right.**
- **On the Settings sheet, "Slow", "Instant" and "Off" are level with their row names again.**
- **Typing a computer player's name as your own gives that player a new name** instead of
  stopping the deal.
- **In Romanian, Cancel in the New Game dialog reads "Anulează".**

## 2.5.0

**The table stays easy to read in any window, from a large screen to a small laptop, and Forehead
rounds explain themselves.**

### Added

- **A notice opens each Forehead round you play in**: you see everyone's card but your own.
  Nobody bids, the computer players included, until you press OK, Enter or Space.
- **In a Forehead round, point at a player, or at their card on the table, to see their card
  larger**, over their portrait.
- **Tabs at the window's edges** open and close the score table and the trick panel. Folded, the
  score table still shows each player's name, bid and tricks taken. Each panel opens by itself
  where there is room for it. A click on a tab is kept until you quit.

### Changed

- **Text stays a readable size in any window.** In a smaller window the table shrinks first. Then
  the top player's card and your own get slimmer, and the Round history and Last trick buttons
  show only their icons. The window can be made as small as a maximized window on a 1366 × 768
  screen, and no smaller.
- **The trump lies face up in a wooden tray in the middle of the table**, with a sash across it
  that says "Trump". In a round of 8, which has no trump, the tray says so. The score table no
  longer shows the trump, and the logo is no longer drawn on the table.
- **Played cards lie on the line to the player who played them**, close around the tray.
- **The score table is at the right edge of the window and the trick panel at the left.** With four
  or five players they sit below the players at the sides.
- **The round's details** (the round, the cards dealt, the round type and how the bids stand) have
  their own panel in the top-right corner. The Round history and Last trick buttons are in the
  top-left corner.
- **The bid strip is smaller** and sits between the trump and your hand, without the line under
  it about the bids so far. Its question and its numbers are closer in size.
- **The tricks taken and the bid on each player's card read "T/B: 1/2"** instead of
  "Taken/Bid: 1/2" ("F/L: 1/2" in Romanian), short enough for the slimmer cards.

### Fixed

- **In a very large, nearly square window, the score table no longer touches the top-right
  player's card.**

## 2.4.0

**The game shows its icon on Windows and macOS before it starts, and every download is about 4 MB
smaller.**

### Added

- **The game's icon on Windows**: the gold "Whist" medallion now shows on the program in File
  Explorer, on a shortcut and on a button pinned to the taskbar. Before, they showed a generic
  icon.
- **The game's icon on macOS**: the medallion shows on the app in Finder and in the Dock. In the
  Dock it is the size of the icons beside it, also while the game is open. On macOS 26 it sits on
  the grey rounded square that macOS draws behind a round icon.

### Changed

- **Every download is about 4 MB smaller.** The game carried a second set of card pictures that it
  never showed. The cards look the same.

## 2.3.1

**New Game reads a name as it looks, and the trick panel can no longer freeze the game.**

### Fixed

- **Names that differ only in spaces are the same name.** New Game drops the spaces at the start
  and end of a name, and makes each run of spaces inside it one. So "Ana" and "Ana " are one name,
  and New Game says "Two players cannot both be called Ana." Before, they passed as two players and
  looked the same on the table. The length limit counts the name without those spaces.
- **A letter with a diacritic is the same letter however it was typed.** An "ă" can arrive as one
  character, or as an "a" followed by a separate breve, as macOS often pastes it. The two look the
  same, and New Game now treats them as the same, so they cannot make two players of one name.
- **The trick panel no longer freezes the game on a one-letter name** whose line is too wide for
  the panel. No English or Romanian sentence is that long, so only a longer translation could cause
  it.

## 2.3.0

**The menu bar is now three menus: File, Game and View.**

### Added

- **Quit**, in the File menu, closes the game from any page.
- **Alt+F and Alt+G** open the File and Game menus, as Alt+V already opened View. While a menu is
  open, the Left and Right keys open the one beside it, and moving the mouse onto another title
  opens that one.

### Changed

- **The menu bar groups its items into three dropdown menus**, at its left. Before, New Game,
  Settings and Rules sat at the left, and View and Exit at the far right.
  - **File** holds New Game (Alt+N) and Quit.
  - **Game** holds Pause (Alt+X), Settings (Alt+S) and Rules (Alt+R).
  - **View** holds Log, with a tick while it is showing, and Card art.
- **Exit is now called Pause.** It does what Exit did: it holds the game where it is and offers
  Resume or Main menu. It is greyed out when there is no game to pause.
- In Romanian the menus are Fișier, Joc and Vizualizare.

## 2.2.1

**The Romanian text calls a computer player a robot, not a bot.**

### Changed

- In Romanian, a computer player is now a "robot". The speed slider in New Game and in Settings
  reads "Viteza roboților". When every name has been used, the next computer player is called
  "Robot 3", then "Robot 4", and so on.

## 2.2.0

**Linux gets a single-file AppImage, and the game gets an icon.**

### Added

- **A Linux AppImage**: one file to keep and start. Make it executable, then double-click it. It
  needs FUSE, which desktop distributions install. Without FUSE, start it with
  `--appimage-extract-and-run`. The tarball is still there, with the same files unpacked.
- **An icon for the game**: the gold medallion from the table, with the word "Whist". It shows on
  the game's window on every platform.

## 2.1.3

**On Linux, the game starts on a desktop that has no `libopengl0`.**

### Fixed

- Linux: the game no longer needs `libOpenGL.so.0`. A desktop without it, such as a fresh Ubuntu
  26.04, could not start the game.

## 2.1.2

**The Linux download starts on Ubuntu 22.04 and later, and the Windows zip loses a system file.**

### Fixed

- Linux: the game starts on Ubuntu 22.04, 24.04 and 26.04. The download was built on a newer system
  and needed libraries that 22.04 does not have. It is now built on 22.04, so it runs on every
  later release too.
- Linux: the download now includes `libxcb-cursor.so.0`, which Qt needs to open a window. A stock
  Ubuntu desktop does not install it, and without it the game could not open its window.
- Windows: the zip no longer includes `icuuc.dll`. It was a copy of one of Windows' own files, and
  on Windows 10 version 1809 it could stop the game from starting.

## 2.1.1

**The streak bonus and penalty pay every fifth round, not only the first time.**

### Fixed

- Five exact bids in a row earn +10, and five misses in a row cost 10. Before, only the fifth in a
  run paid, so a run of ten paid once. Now a run starts over once it pays: ten in a row pays twice,
  fifteen three times, and so on.
- The scoreboard's Run column (W3, L2) now goes up to 4 and clears once the bonus or penalty pays.
  It used to go on counting past five.
- The "four in a row" warning on the round summary comes back before every payout, not only the
  first.
- The rules sheet says the count starts over, in English and in Romanian.

## 2.1.0

**The Windows zip carries the Visual C++ runtime it needs, and the game is under the GPL-3.0.**

### Added

- The game now has a license: the GNU General Public License, version 3. Before, it had none.

### Fixed

- Windows: the zip now includes the Visual C++ runtime (`MSVCP140.dll`, `VCRUNTIME140.dll` and
  their companions) next to the game. On a PC that had never installed the Visual C++
  Redistributable, the game did not start, with "MSVCP140.dll was not found". Most PCs have it only
  because some other program installed it.

## 2.0.0

**A redesigned table, a portrait for every player, and the whole game in Romanian.**

The rules are the same as in 1.0.0. The table, the menus and the panels around it are new.

### Added

- **Romanian.** The game asks for a language when it starts, Română or English. Every menu, panel,
  dialog and the rules are in the one you pick. To skip the question, start the game with
  `--language en` or `--language ro`.
- **Players with a gender and a portrait.** In New Game you choose male or female for yourself and
  for each computer player, and the Romanian text agrees with it. Each player wears a portrait of
  their gender, picked at random for every game, and the Cyborg opponents wear cyborg faces.
  Computer players are named at random, from names that fit their gender and the language.
- **A trick panel, top left.** It says whose turn it is and what you must follow ("Your turn. You
  must follow ♦"), who led and what was led, and who is winning the trick.
- **A scoreboard, top right.** Each player's bid, tricks taken, points and streak, the trump, and
  whether the bids add up to more or fewer tricks than the round has.
- **Round history and Last trick**, as buttons at the bottom left. Round history is the score of
  every round so far, then tricks taken and bid. Last trick shows the trick that just finished and
  who won it. Round history is also on the round summary and on the final results.
- **A menu bar**: New Game, Settings, Rules, View and Exit, with Alt+N, Alt+S, Alt+R, Alt+V and
  Alt+X. Exit holds the game where it is and offers Resume or Main menu.
- **Settings**, which you can open in the middle of a game: how fast the computer players move, how
  fast the cards animate, and whether the game waits for you after each round. They apply at once,
  and to your next game.
- **Rules**: the rules at a glance, for the game on the table.
- **Card animations**: cards fly to the table, and a finished trick sweeps to its winner. In
  Settings they run Off, Quick, Normal or Slow.
- **Bid bubbles.** When a player bids, a bubble over their seat says "Bids 2", or "You bid 2".
- **Cursors.** A pointing hand over a card you may play or a bid you may make, and a "not allowed"
  sign over one you may not.

### Changed

- **A redesigned table**: a round wooden table on green felt, in a dark room. Each player's name
  panel and portrait sit outside the rim, the computer players' cards stand in racks on the rim,
  your hand is fanned along the bottom, and played cards ring a round logo.
- **The table scales smoothly with the window**, and stays sharp on high-resolution screens.
- **A new look for the main menu, the bid strip (now on the felt), the pause menu, the round
  summary and the final results.**
- **The window opens maximized.**
- **New Game's time estimate counts your own pace**, not only the computer players' speed.

## 1.0.0

**The first version you can play a whole game in.**

You sit at a round table with up to five computer opponents, or watch computer players play each
other. This version is in English only.

### Added

- **2 to 6 players.** You and up to five computer opponents, or a game you only watch.
- **Nine computer opponents to choose from**, from one that plays a random legal card to the
  Reckoners, which imagine possible deals before every card. Each seat can play a different one. In
  New Game, hover over a choice to see how it plays.
- **Both game shapes**, 1-8-1 and 8-1-8, with a forehead round and a hidden round at the end. You
  can also play every one-card round forehead.
- **The rules enforced for you.** Cards you may not play are dimmed, and the one bid the last bidder
  may not make is unavailable. Click a card or a bid, or press its number key.
- **The score in view.** A scoreboard shows each player's bid, tricks won, round score and total.
  A summary after every round warns when a streak bonus or penalty is one round away.
- **Pace it your way.** Set how quickly the computer players move, and whether the game waits for
  you after each round.
- **Pause, final results and a fixed deal.** Press Esc to pause. The final results offer Play again.
  Give a seed to deal the same game again.
