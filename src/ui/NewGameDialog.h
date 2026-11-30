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

// The setup dialog: one modal screen with the terminal wizard's questions and
// bounds. It produces a Config. buildDeal() makes the GameDeal from it, with the
// human seat's moveProvider left null for GameController::start() to fill.
namespace newgame
{

// Translated through QCoreApplication::translate() with an explicit context at
// every call site: Q_DECLARE_TR_FUNCTIONS is class-only, and a hand-rolled wrapper
// hides every string from lupdate.

// Which strategy a bot plays with. The order is the terminal wizard's, and it
// doubles as the combo-box index.
enum class BotLevel
{
    Random,
    FirstCard,
    LowRisk,
    Ducking,
    // Between Ducking and the Reckoner presets, as on the terminal's menu. Never
    // save a BotLevel as its number: a later insert would change every saved
    // opponent. Save its name.
    Cyborg,
    // The terminal's Reckoner levels, in its order, one per engine preset. Letters,
    // not difficulties: each searches more than the one before it, and none is
    // promised to play better.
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

// The combo's index is the enum's value: rebuildOpponentRows() writes the row with
// setCurrentIndex(static_cast<int>(level)) and refresh() reads it back with
// BotLevels[currentIndex()]. Out of step, a row would play another strategy.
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

// Which of the levels think by sampling imagined deals. Named because the tests ask
// it to keep the suite fast: they play whole games only at the cheapest preset.
bool isReckoner(BotLevel level);

// Which of the levels build a strategy that is ALSO an IGameObserver - one the
// engine has to be given before it starts, or it has nothing to play from: the
// four Reckoner presets and the Cyborg. buildDeal() does not ask this - it keeps
// whatever observer a seat comes with - so this is the statement the tests hold
// it to. Built on isReckoner(), whose switch is where a new level is forced to a
// decision; a watching level this then misses fails that same test.
bool isObserver(BotLevel level);

// The engine builds its deck from the player count and rejects anything outside
// this range (GameEngine::start). These bound the spinner, so it cannot reach an
// illegal value.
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
    // Watching and not playing: humanSeat == std::nullopt, a game with no human
    // seat.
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

    // A fixed deal: shuffleSeed with a friendlier name. It stays in the GUI because
    // it is how a rendering change gets reviewed as a diff.
    std::optional<std::uint32_t> shuffleSeed;

    // A slider position, not a duration. pacingFor() below is what turns it into
    // the three delays, so the Config stays a record of what was ASKED and the
    // mapping lives in one testable place.
    int botSpeed = 2;

    // Whether the round sheet waits for Continue, or shows for the dwell and goes.
    // Off by default: a player learning the game turns it on to read every round.
    bool waitAfterEachRound = false;
};

// The defaults the dialog opens with the first time. Play again re-opens it on the
// last accepted Config instead.
Config defaults();

// Bots plus the human, unless nobody is playing.
unsigned int seatCount(const Config& config);

// 3*seats + 12, plus the two appended rounds. From Scoreboard::initialize(): S_181
// deals N rounds of one card, then 2..7, then N of eight, then 7..2, then N of one,
// and S_818 the same backwards, so the structure does not change the count.
unsigned int roundCount(const Config& config);

// How long a game takes, in whole minutes, as a rule of thumb. With you playing,
// your own pace is most of it: about 30 minutes for two players and 5 more for each
// player added. A watched game goes at the bots' pace.
inline constexpr int playingMinutesForTwo = 30;
inline constexpr int playingMinutesPerSeat = 5;

int estimatedMinutes(const Config& config);

// The live line: "26 rounds - about 20 minutes". The count is exact, and the time
// is estimatedMinutes()'s rule of thumb.
QString summaryText(const Config& config);

// What is wrong with this config, or nothing. The dialog disables Deal on it, so
// GameEngine::start() never throws. Stricter than the engine on purpose: it ignores
// case in names, since "Ana" and "ana" read the same on a scoreboard.
std::optional<QString> firstError(const Config& config);

// The slider position to the three delays. Pacing{}'s defaults are the middle
// position.
Pacing pacingFor(int botSpeed);

// How many positions the slider has, and where the defaults sit.
inline constexpr int SlowestSpeed = 0;
inline constexpr int FastestSpeed = 4;
inline constexpr int DefaultSpeed = 2;

// The human is seat 0, or there is no human, as in the terminal client.
std::optional<romanian_whist::Seat> humanSeatOf(const Config& config);

// The seats, the human's first with a null moveProvider, which
// GameController::start() fills by the index humanSeatOf() returns: the two must
// agree. A fixed deal also seeds the strategies that draw.
GameDeal buildDeal(const Config& config);

// The combo's rows and their tooltips. The first four and the Cyborg are the
// engine's STRATEGIES.md lead table; the Reckoner's four are read off the
// ReckonerKnobs each preset's seat is built with, because the engine's prose
// about the presets claims two behaviours the engine does not have - see
// tooltipFor(). Free functions rather than a table in the widget so the test can
// read them without a window.
QString nameOf(BotLevel level);

// How the avatar catalogue names a level, in an entry's "strategy" (avatars.json):
// "random", "first-card", "low-risk", "ducking", "cyborg", and "reckoner-alpha" to
// "reckoner-delta", one per preset. Stable text, not the enum's number.
const char* avatarStrategyOf(BotLevel level);

// WHO SITS IN EACH SEAT, as the avatar rule sees them (avatars::assign()): seat
// order, as buildDeal() deals them - you first, with no strategy, unless watching;
// then each bot with its level's.
std::vector<avatars::Wearer> wearersOf(const Config& config);
QString tooltipFor(BotLevel level);

// The pace controls, built here for the setup dialog and the menu bar's Settings
// alike, so both show the same control. A slider and its row of words: `name`, then
// `low`, the slider with a tick at each step, and `high`.
struct SliderRow
{
    QHBoxLayout* row = nullptr;
    QSlider* slider = nullptr;
};

SliderRow buildSliderRow(QWidget* parent, const QString& name, const QString& low, const QString& high,
                         int lowest, int highest, int labelGap = 0);

// The bot speed's: "Bot speed", "Slow", the slider, "Instant".
SliderRow buildSpeedRow(QWidget* parent, int labelGap = 0);

// "Wait for me after each round": whether the round sheet is held.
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
    // Opened on a Config, so Play again pre-fills with the last game's settings.
    // MainWindow holds it; nothing is saved to disk.
    explicit NewGameDialog(const newgame::Config& initial, QWidget* parent = nullptr);

    // What was asked for. The caller runs buildDeal() on it: a GameDeal is
    // move-only and spent by the move into start(), so play again builds a new one.
    // The Config is the only thing worth keeping between games.
    newgame::Config config() const;

private:
    // Adds and removes opponent rows to match the spinner, keeping the names and
    // levels already typed into the rows that survive.
    void rebuildOpponentRows();

    // The bounds the spinner takes, in one place because they are set twice: once
    // when the dialog is built and again whenever the radio moves.
    void applyOpponentRange(bool humanPlays);

    // Reads every control into `current`, then re-runs the two things that
    // depend on all of it: the summary line and whether Deal is enabled.
    void refresh();

    // A name for opponent `seat`, of this gender and level, drawn at random
    // (playernames::draw()), and none that another row or you have.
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

    // What the dialog was opened on, kept whole and never written to. `current`
    // cannot serve: refresh() rebuilds its bot lists from the rows on every
    // keystroke. rebuildOpponentRows() reads it for the last game's opponents.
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
