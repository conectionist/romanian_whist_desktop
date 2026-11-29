#ifndef NEW_GAME_DIALOG_H
#define NEW_GAME_DIALOG_H

#include "core/PlayerProfile.h"
#include "engine/GameController.h"
#include "paint/Avatars.h"

#include <romanian_whist/GameEngine.h>
#include <romanian_whist/Scoreboard.h>
#include <romanian_whist/Seat.h>

#include <QCoreApplication>
#include <QDialog>
#include <QString>
#include <QStringList>

#include <cstddef>
#include <cstdint>
#include <iterator>
#include <optional>
#include <random>
#include <vector>

QT_BEGIN_NAMESPACE
class QButtonGroup;
class QCheckBox;
class QComboBox;
class QFormLayout;
class QHBoxLayout;
class QLabel;
class QLineEdit;
class QPushButton;
class QRadioButton;
class QSlider;
class QSpinBox;
class QWidget;
QT_END_NAMESPACE

// Section 13's setup dialog: one modal screen rather than a wizard, because a
// terminal has one screen and a dialog does not, and seeing the whole shape of a
// game before starting it is strictly better than answering nine questions.
//
// PORTED FROM ../romanian_whist_terminal/src/SetupWizard.h - `GameConfig` is the
// shape below, and section 21.4's row for it says what changes on the way: same
// questions, same bounds, one screen. Its wizard asks its questions in sequence,
// which is the thing this dialog exists not to do.
//
// THE RECKONER LEVELS NOW COME ACROSS, and the comment here used to say they
// could not: they did not exist in this repository's engine submodule at 4.1.0,
// so offering them would have been offering a strategy that could not be built.
// They arrived with the bump to 4.1.0-6-g66c170e and all four presets are in
// BotLevel below. The one row of the terminal's enum that still does NOT port is
// its generic `AiLevel::Reckoner` - it exists there only to defer to a
// `--reckoner-preset` command-line flag, and a dialog has no equivalent to defer
// to, so the four presets are named outright instead.
//
// AND THE CYBORG, which engine 4.3.0 added and the terminal's 2.4.0 put on its
// menu as option 5, between Ducking and the Reckoner presets - so it sits there
// in BotLevel below as well, and the menu is the terminal's again, all nine rows.
//
// WHAT IT PRODUCES is a GameDeal - a GameSetup with the human seat's moveProvider
// left null, which GameController::start() fills with a SeatProvider (sections
// 4.2, 4.3), plus the observers the engine must be given before it starts. It
// does not build a QtMoveProvider, it does not touch the controller's ordering,
// and it registers nothing itself: the dialog answers questions, the controller
// does prepare, connect, start.
namespace newgame
{

// TRANSLATED, the choice the bid strip (BidStripItem.h) and the scoreboard make,
// through QCoreApplication::translate() with an explicit context at every call
// site rather than a tr() of our own - Q_DECLARE_TR_FUNCTIONS is class-only whatever
// its name suggests, and a hand-rolled wrapper hides every string from lupdate.
// Section 7 is explicit that this includes the strategy names and the
// round-count sentence, which are the two here least likely to look like UI
// text.

// Which strategy a bot plays with. THE ORDER IS SECTION 13's, which is the
// terminal wizard's, so it doubles as the combo-box index.
enum class BotLevel
{
    Random,
    FirstCard,
    LowRisk,
    Ducking,
    // INSERTED, NOT APPENDED, and this comment used to forbid exactly that. The
    // terminal wizard put the Cyborg here - option 5 on its 2.4.0 menu, between
    // Ducking and the Reckoner presets - and this order is the terminal's.
    //
    // WHAT INSERTING USED TO COST IS GONE, for two reasons that both have to stay
    // true. The static_assert below makes the enum and BotLevels agree or fail to
    // compile, so an insert made in one and not the other is caught. And nothing
    // stores a BotLevel as a NUMBER: a Config lives in MainWindow's memory, and
    // QSettings is section 20 and phase E. When phase E does store one it must
    // store something stable - the level's name, say - and not the integer.
    // Stored as an integer, every later insert would quietly re-seat the saved
    // opponents of every player who upgrades, and this enum would be append-only
    // for real.
    Cyborg,
    // The terminal's Reckoner levels, in its order too, one per engine preset.
    //
    // LETTERS, NOT DIFFICULTIES, since engine 5.0.0 renamed Easy, Medium, Hard
    // and Brutal: in play Hard was often no stronger than Easy or Medium, and
    // Brutal overbid and finished last. Each still searches more than the one
    // before it, and none is promised to play better. Terminal 2.5.0 followed.
    ReckonerAlpha,
    ReckonerBeta,
    ReckonerGamma,
    ReckonerDelta
};

// Every option in menu order, so the combo and the factory below cannot drift
// apart - the terminal's `AiLevels` array, and its reason for existing.
inline constexpr BotLevel BotLevels[] = { BotLevel::Random,
                                          BotLevel::FirstCard,
                                          BotLevel::LowRisk,
                                          BotLevel::Ducking,
                                          BotLevel::Cyborg,
                                          BotLevel::ReckonerAlpha,
                                          BotLevel::ReckonerBeta,
                                          BotLevel::ReckonerGamma,
                                          BotLevel::ReckonerDelta };

// THE COMBO'S INDEX *IS* THE ENUM'S VALUE, and until the Reckoner landed that was
// held by a comment alone. rebuildOpponentRows() writes the row with
// setCurrentIndex(static_cast<int>(level)) and refresh() reads it back with
// BotLevels[currentIndex()], so an enumerator inserted into the enum at one place
// and into BotLevels at another silently offers every player below it a strategy
// they did not pick - and there is no compiler diagnostic for it and no symptom
// short of watching a bot play a game it should not be able to play. This is that
// diagnostic, and it is what let the Cyborg be inserted rather than appended.
inline constexpr bool botLevelsAreIndexedByValue()
{
    for(std::size_t i = 0 ; i < std::size(BotLevels) ; i++)
        if(static_cast<std::size_t>(BotLevels[i]) != i)
            return false;

    return true;
}

static_assert(botLevelsAreIndexedByValue(),
              "BotLevels is indexed by the enum's own value: "
              "add a level to both, at the same place");

// Which of the levels think by sampling imagined deals. Named rather than
// inlined because the tests ask it wherever they keep the suite fast: the case
// that plays a whole game per level plays only the cheapest preset, and the
// controller case that plays the default table turns its Reckoner into that
// one. (The provider factory and the seeding rule were once named here as
// callers too. Neither has ever asked.)
bool isReckoner(BotLevel level);

// Which of the levels build a strategy that is ALSO an IGameObserver - one the
// engine has to be given before it starts, or it has nothing to play from: the
// four Reckoner presets and the Cyborg. buildDeal() does not ask this - it keeps
// whatever observer a seat comes with - so this is the statement the tests hold
// it to. Built on isReckoner(), whose switch is where a new level is forced to a
// decision; a watching level this then misses fails that same test.
bool isObserver(BotLevel level);

// The engine builds its deck from the player count and rejects anything outside
// this range by name (GameEngine::start). Section 13's rule is that a spinner
// which cannot reach an illegal value beats an error message explaining one, so
// these bound the widget rather than being checked after the fact.
inline constexpr unsigned int MinimumSeats = 2;
inline constexpr unsigned int MaximumSeats = 6;

// Long enough for any name a player would choose, and the reason there is a cap
// at all: the scoreboard and the seat panels are fixed widths that elide a name
// past them, and an unbounded one would be read as its first few letters and an
// ellipsis. The terminal's own limit is 10, set by a fixed-width seat table this
// client does not have.
inline constexpr int MaximumNameLength = 20;

struct Config
{
    // Section 13's radio pair, and NOT a mode bolted on later: this is
    // humanSeat == std::nullopt, which is phase A's entire configuration and the
    // state sections 4.3 and 6 null-check for.
    bool spectator = false;

    // Kept while watching, though nobody takes the seat, so a player who flips to
    // watching and back finds their name and gender as they left them.
    PlayerProfile human;

    // One level per opponent, in the same order - the terminal's parallel-vector
    // shape, kept because it is what the dialog's rows are. The level is beside
    // the profile, not in it: it is how a bot plays, not who it is.
    std::vector<PlayerProfile> bots;
    std::vector<BotLevel> botLevels;

    romanian_whist::GameStructure structure = romanian_whist::GameStructure::S_181;
    bool endWithForeheadAndHidden = true;
    bool all1GamesAreForehead = false;

    // Section 13's "fixed deal", which is shuffleSeed with a friendlier name. It
    // stays in the GUI because it is how a rendering change gets reviewed as a
    // diff.
    std::optional<std::uint32_t> shuffleSeed;

    // A slider position, not a duration. pacingFor() below is what turns it into
    // the three delays, so the Config stays a record of what was ASKED and the
    // mapping lives in one testable place.
    int botSpeed = 2;

    // Does section 16.1's round sheet WAIT, or show for the dwell and go?
    //
    // OFF BY DEFAULT, which is the deliberate answer rather than the lazy one: a
    // player learning the game turns this on to read every round, and most will
    // want it off once they are not.
    //
    // THE ROUND SIBLING OF SECTION 15.3's "wait for me between tricks", which is
    // still phase E's. This one is here because the sheet needs it and because
    // D1 already built the indefinite pace() both would use; the trick one is
    // not, and no disabled checkbox promises it.
    bool waitAfterEachRound = false;
};

// The defaults the dialog opens with the first time. Play again re-opens it on
// the last accepted Config instead (section 16.2).
Config defaults();

// Bots plus the human, unless nobody is playing.
unsigned int seatCount(const Config& config);

// 3*seats + 12, plus the two appended rounds. From Scoreboard::initialize():
// S_181 deals N rounds of one card, then 2..7, then N of eight, then 7..2, then
// N of one - and S_818 the same schedule read backwards, so the STRUCTURE DOES
// NOT CHANGE THE COUNT. Neither does all1GamesAreForehead, which retypes rounds
// rather than adding any.
//
// SECTION 13's MOCKUP SAYS 24 FOR THIS, with three opponents and the forehead
// checkbox ticked, and 24 is the count without the appended pair. The formula is
// the engine's; the mockup is stale.
unsigned int roundCount(const Config& config);

// HOW LONG A GAME TAKES, in whole minutes, as a rule of thumb.
//
// - WITH YOU PLAYING, your own pace is most of it: about 30 minutes for two
//   players, and 5 more for each player added, with the bots at DefaultSpeed (the
//   owner's measure, 2026-10-23). Another bot speed adds or takes off what the bots
//   then wait more or less. Worked out from the bots' pace alone, a game with you
//   in it came out at a few minutes, which it never is.
// - A WATCHED GAME goes at the bots' pace: off the bot-speed slider, and zero at
//   its instant end.
inline constexpr int playingMinutesForTwo = 30;
inline constexpr int playingMinutesPerSeat = 5;

int estimatedMinutes(const Config& config);

// Section 13's live line: "26 rounds - about 20 minutes". The count is exact and
// the time is estimatedMinutes()'s rule of thumb, which is the honest division -
// one is arithmetic over the schedule and the other is a guess.
QString summaryText(const Config& config);

// What is wrong with this config, or nothing. THE DIALOG DISABLES Deal ON IT
// rather than letting GameEngine::start() throw, which is section 13's rule and
// the reason this is a function with a right answer instead of a try/catch.
//
// STRICTER THAN THE ENGINE ON PURPOSE. The engine rejects two names equal BYTE
// FOR BYTE (no trimming, no case folding, deliberate on its side); this rejects
// them case-insensitively, following the terminal's Input::equalIgnoringCase.
// "Ana" and "ana" share nothing in the engine and everything on a scoreboard.
std::optional<QString> firstError(const Config& config);

// The slider position to the three delays. Pacing{}'s defaults are the middle
// position, so a player who touches nothing gets phase A's game.
Pacing pacingFor(int botSpeed);

// How many positions the slider has, and where the defaults sit.
inline constexpr int SlowestSpeed = 0;
inline constexpr int FastestSpeed = 4;
inline constexpr int DefaultSpeed = 2;

// THE HUMAN IS SEAT 0, or there is no human. The terminal does the same
// (TerminalRomanianWhist::buildSetup sets view.humanSeat = 0) and section 13's
// dialog implies it by asking for your name before the opponents'.
//
// C1 SEATED THE HUMAN AT 1 AND THIS REPLACES THAT. Its reason was diagnostic:
// seatlayout puts seat 0 at bottom-centre when humanSeat is -1, so a client that
// dropped the human entirely would draw a table identical to a spectator's and
// look correct. That property is now held by a test naming the seat outright
// rather than by the seat index being unusual.
std::optional<romanian_whist::Seat> humanSeatOf(const Config& config);

// The human's seat first with a NULL moveProvider - which GameController::start()
// fills, addressing it by the index humanSeatOf() returns. The two are written
// beside each other because they must agree: start() indexes with .at(), so a
// disagreement is a std::out_of_range on the GUI thread rather than a misdeal.
//
// A FIXED DEAL SEEDS THE BOTS THAT DRAW. GameSetup::shuffleSeed reaches the
// shuffle and nothing else - the engine's own header says a fully reproducible
// game additionally requires seeding every provider that draws - so a seeded
// config passes seed + index to every strategy with a seeded constructor and an
// unseeded one passes nothing. (The engine's STRATEGIES.md claims
// RandomCardStrategy "seeds a fresh std::random_device on every call", which its
// own source contradicts.)
//
// TWO STRATEGIES DRAW, NOT ONE, since the Reckoner landed - see providerFor() in
// the .cpp for which and for what a seeded Reckoner is and is not. The Cyborg is
// not a third: it draws nothing, takes no seed, and replays under a fixed deal
// without one.
//
// AND IT RETURNS THE OBSERVERS WITH THEM. A Reckoner or Cyborg seat is not a
// provider alone: the same object is an IGameObserver, and it is useless until
// the engine has been given it. See GameDeal in engine/GameController.h for the
// whole of that argument; the rule here is only that the two halves travel
// together.
GameDeal buildDeal(const Config& config);

// The combo's rows and their tooltips. The first four and the Cyborg are the
// engine's STRATEGIES.md lead table; the Reckoner's four are read off the
// ReckonerKnobs each preset's seat is built with, because the engine's prose
// about the presets claims two behaviours the engine does not have - see
// tooltipFor(). Free functions rather than a table in the widget so the test can
// read them without a window.
QString nameOf(BotLevel level);

// HOW THE AVATAR CATALOGUE NAMES A LEVEL, in an entry's "strategy" (avatars.json):
// "random", "first-card", "low-risk", "ducking", "cyborg", and each Reckoner
// preset its own - "reckoner-alpha" to "reckoner-delta" - since an avatar for one
// preset is not one for another (the owner's call, 2026-10-23). Stable text, not
// the enum's number, for the reason the enum's own comment gives.
const char* avatarStrategyOf(BotLevel level);

// WHO SITS IN EACH SEAT, as the avatar rule sees them (avatars::assign()): seat
// order, as buildDeal() deals them - you first, with no strategy, unless watching;
// then each bot with its level's.
std::vector<avatars::Wearer> wearersOf(const Config& config);
QString tooltipFor(BotLevel level);

// THE PACE CONTROLS, built here for the setup dialog and the menu bar's Settings
// alike, so that a player who has set them in one place finds the same control
// in the other - the same five positions under the same words, and the same
// newgame::pacingFor() turning them into delays. Each caller names them and
// lays them out (PR #35's review, finding #12).
//
// A SLIDER AND ITS ROW of words: `name`, then `low`, the slider from `lowest` to
// `highest` with a tick at each step, and `high`. `labelGap` is extra room after
// `name`. Settings' two rows are this one shape, the bot speed's and the card
// animations', and so is the setup dialog's (PR #38's review, finding #8).
struct SliderRow
{
    QHBoxLayout* row = nullptr;
    QSlider* slider = nullptr;
};

SliderRow buildSliderRow(QWidget* parent, const QString& name, const QString& low, const QString& high,
                         int lowest, int highest, int labelGap = 0);

// The bot speed's: "Bot speed", "Slow", the slider, "Instant".
SliderRow buildSpeedRow(QWidget* parent, int labelGap = 0);

// "Wait for me after each round": section 16.1's round sheet, held or not.
QCheckBox* buildWaitCheckBox(QWidget* parent);

} // namespace newgame

// The widget. Built in code rather than in a .ui, for two reasons. Every control
// needs a connection or a read-back here either way, and a designer file reached
// only from here would split the dialog across two files for nothing. And the
// opponent rows APPEAR AND DISAPPEAR WITH THE COUNT, so half of it does not
// exist until it is asked for.
class NewGameDialog : public QDialog
{
    Q_OBJECT

public:
    // Opened on a Config so Play again pre-fills with the last game's settings
    // (section 16.2). Held by MainWindow rather than in QSettings, which is
    // section 20 and phase E.
    explicit NewGameDialog(const newgame::Config& initial, QWidget* parent = nullptr);

    // What was asked for. The CALLER runs buildDeal() on it: a GameDeal is
    // move-only - its setup owns the providers - and spent by the move into
    // start(), so play again re-runs the build rather than reusing a stashed copy
    // (section 13). That is doubly true now that a deal can carry observers
    // pointing into the strategies it owns: the Config is the only thing worth
    // keeping between games.
    newgame::Config config() const;

private:
    // Adds and removes opponent rows to match the spinner, keeping the names and
    // levels already typed into the rows that survive.
    void rebuildOpponentRows();

    // THE BOUNDS THE SPINNER TAKES, in one place because they are set twice: once
    // when the dialog is built and again whenever the radio moves. Written out
    // twice, they were set correctly on the second path only - see the body.
    void applyOpponentRange(bool humanPlays);

    // Reads every control into `current`, then re-runs the two things that
    // depend on all of it: the summary line and whether Deal is enabled.
    void refresh();

    // A name for opponent `seat`, of this gender and level, drawn at random by the
    // owner's rules (playernames::draw()) and none another row or you have.
    QString drawName(Gender gender, newgame::BotLevel level, std::size_t seat);

    // A new name for opponent `seat` to match its gender and level, if it still
    // shows the one drawn for it.
    void redrawUntouched(std::size_t seat);

    // One opponent. Held as a struct rather than as parallel vectors of widgets
    // because a row is added and removed as a unit.
    struct Row
    {
        QLabel* number = nullptr;
        QLineEdit* name = nullptr;
        QComboBox* gender = nullptr;
        QComboBox* level = nullptr;

        // The name last drawn for this row. While the row still shows it, a new
        // gender or level draws another; once it is typed over, it is kept.
        QString drawn;
    };

    newgame::Config current;

    // What every name this dialog draws is drawn with.
    std::mt19937 random{ std::random_device{}() };

    // WHAT THE DIALOG WAS OPENED ON, kept whole and never written to. `current`
    // cannot serve: refresh() rebuilds its bot lists FROM the rows on every
    // keystroke, so by the time a row is added the config that would have filled
    // it has already been overwritten by the rows that exist.
    //
    // Read only by rebuildOpponentRows(), and that is the whole of its job: a
    // player who re-opens the dialog on the last game's settings gets that
    // game's opponents back, which is what "play again pre-filled with the same
    // settings" (section 16.2) has to mean if it means anything.
    newgame::Config initial;

    // TWO GROUPS, DECLARED RATHER THAN INFERRED. QRadioButton auto-groups with
    // every sibling sharing its PARENT, and all four radios below are children
    // of the dialog - so left to Qt, choosing a game shape unchecks "I'm
    // playing". Nothing about that looks wrong on screen; see the constructor.
    QButtonGroup* whoGroup = nullptr;
    QButtonGroup* structureGroup = nullptr;

    QRadioButton* watching = nullptr;
    QRadioButton* playing = nullptr;
    QLabel* humanNameLabel = nullptr;
    QLineEdit* humanName = nullptr;
    QComboBox* humanGender = nullptr;
    QSpinBox* opponents = nullptr;
    QLabel* opponentsHint = nullptr;
    QFormLayout* opponentRows = nullptr;
    std::vector<Row> rows;

    QRadioButton* structure181 = nullptr;
    QRadioButton* structure818 = nullptr;
    QCheckBox* foreheadAndHidden = nullptr;
    QCheckBox* allOnesForehead = nullptr;
    QLabel* summary = nullptr;

    QSlider* speed = nullptr;
    QCheckBox* waitEachRound = nullptr;
    QCheckBox* fixedDeal = nullptr;
    QSpinBox* seed = nullptr;

    QLabel* error = nullptr;
    QPushButton* deal = nullptr;
};

#endif
