#ifndef NEW_GAME_DIALOG_H
#define NEW_GAME_DIALOG_H

#include "core/PlayerProfile.h"
#include "engine/GameController.h"
#include "paint/Avatars.h"
#include "paint/Panel.h"
#include "paint/Theme.h"

#include <romanian_whist/GameEngine.h>
#include <romanian_whist/Scoreboard.h>
#include <romanian_whist/Seat.h>

#include <QCoreApplication>
#include <QDialog>
#include <QPoint>
#include <QRect>
#include <QString>
#include <QStringList>

#include <array>
#include <chrono>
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
class QResizeEvent;
class QSlider;
class QSpinBox;
class QToolButton;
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
inline constexpr std::array BotLevels = { BotLevel::Random,       BotLevel::FirstCard,
                                          BotLevel::LowRisk,      BotLevel::Ducking,
                                          BotLevel::Cyborg,       BotLevel::ReckonerAlpha,
                                          BotLevel::ReckonerBeta, BotLevel::ReckonerGamma,
                                          BotLevel::ReckonerDelta };

// The combo's index is the enum's value: rebuildOpponentRows() writes the row with
// setCurrentIndex(static_cast<int>(level)) and refresh() reads it back with
// BotLevels[currentIndex()]. Out of step, a row would play another strategy.
constexpr bool botLevelsAreIndexedByValue()
{
    for(std::size_t i = 0; i < std::size(BotLevels); i++)
        if(static_cast<std::size_t>(BotLevels[i]) != i)
            return false;

    return true;
}

static_assert(botLevelsAreIndexedByValue(), "BotLevels is indexed by the enum's own value: "
                                            "add a level to both, at the same place");

// Which of the levels think by sampling imagined deals. Named because the tests ask
// it to keep the suite fast: they play whole games only at the cheapest preset.
bool isReckoner(BotLevel level);

// Whether the level builds a strategy that is also an IGameObserver, which the engine
// must be given before it starts: the four Reckoner presets and the Cyborg. For the
// tests: buildDeal() keeps whatever observer a seat comes with, and does not ask.
bool isObserver(BotLevel level);

// The engine builds its deck from the player count and rejects anything outside
// this range (GameEngine::start). These bound the slider, so it cannot reach an
// illegal value.
inline constexpr unsigned int MinimumSeats = 2;
inline constexpr unsigned int MaximumSeats = 6;

// Long enough for any name a player would choose. Capped because the scoreboard and
// the seat panels are fixed widths that elide a name past them.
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
    // the three delays, so the Config stays a record of what was asked and the
    // mapping lives in one testable place.
    int botSpeed = 2;

    // Whether the round sheet waits for Continue, or shows for the dwell and goes.
    // On by default, so every round can be read; a player who knows the game can
    // turn it off.
    bool waitAfterEachRound = true;

    // Which of the dialog's folded sections were open when it was accepted, so New
    // Game and Play again open it as it was left. Closed at first: a new player sees
    // only their name and Deal.
    bool moreOptions = false;
    bool technicalOptions = false;
};

// The defaults the dialog opens with the first time. Play again re-opens it on the
// last accepted Config instead.
Config defaults();

// Bots plus the human, unless nobody is playing.
unsigned int seatCount(const Config& config);

// From Scoreboard::initialize(): S_181 deals N rounds of one card, 2..7, N of eight, 7..2
// and N of one, and S_818 deals N of eight, 7..2, N of one, 2..7 and N of eight. Both are
// 3N + 12 rounds, plus the two appended ones.
unsigned int roundCount(const Config& config);

// The tricks in those rounds: 10N + 54 in S_181 and 17N + 54 in S_818, plus one for each
// appended round.
unsigned int trickCount(const Config& config);

// With you playing, your own pace is most of a game: about 30 minutes for two players
// and 5 more for each player added.
inline constexpr int playingMinutesForTwo = 30;
inline constexpr int playingMinutesPerSeat = 5;

// A watched game goes at the bots' pace. This is added for each round when the game waits
// for Continue: a guess at how long you look at the round sheet.
inline constexpr std::chrono::seconds watchingPausePerRound{ 5 };

// How long a game takes, in whole minutes, as a rule of thumb.
int estimatedMinutes(const Config& config);

// The live line: "26 rounds - about 20 minutes". The count is exact, and the time
// is estimatedMinutes()'s rule of thumb.
QString summaryText(const Config& config);

// The line the dialog shows while More options is closed, in place of the setup
// under it: "You and three bots", then summaryText() on a line of its own.
QString lineupText(const Config& config);

// What is wrong with this config, or nothing. The dialog disables Deal on it, so
// GameEngine::start() never throws. Stricter than the engine on purpose: it checks names as they
// read (ends dropped, inner spaces made one) and ignores case, as "Ana" and "ana" read the same.
std::optional<QString> firstError(const Config& config);

// The slider position to the three delays. Pacing{}'s defaults are the middle
// position.
Pacing pacingFor(int botSpeed);

// How many positions the slider has, and where the defaults sit.
inline constexpr int SlowestSpeed = 0;
inline constexpr int FastestSpeed = 4;
inline constexpr int DefaultSpeed = 2;

// The human is seat 0, or there is no human, as in the terminal client.
[[nodiscard]] std::optional<romanian_whist::Seat> humanSeatOf(const Config& config);

// The seats, the human's first with a null moveProvider, which GameController::start() fills by
// the index humanSeatOf() returns: the two must agree. A fixed deal also seeds the strategies that
// draw. Names are dealt as they read, so a config must pass firstError() or the engine may throw.
[[nodiscard]] GameDeal buildDeal(const Config& config);

// The combo's rows and their tooltips. Free functions, so a test can read them
// without a window.
QString nameOf(BotLevel level);

// How the avatar catalogue names a level, in an entry's "strategy" (avatars.json):
// "random", "first-card", "low-risk", "ducking", "cyborg", and "reckoner-alpha" to
// "reckoner-delta", one per preset. Stable text, not the enum's number.
const char* avatarStrategyOf(BotLevel level);

// Who sits in each seat, as the avatar rule sees them (avatars::assign()): seat
// order, as buildDeal() deals them - you first, with no strategy, unless watching;
// then each bot with its level's.
std::vector<avatars::Wearer> wearersOf(const Config& config);

// A row's tooltip. The Reckoner's four are read off the ReckonerKnobs each preset's
// seat is built with, not the engine's prose.
QString tooltipFor(BotLevel level);

// The pace controls, built here for the setup dialog and the menu bar's Settings
// alike, so both show the same control. A slider and its row of words: `name`, then
// `low`, the slider with a tick at each step, and `high`.
struct SliderRow
{
    QHBoxLayout* row = nullptr;
    QSlider* slider = nullptr;
};

SliderRow buildSliderRow(QWidget* parent, const QString& name, const QString& low,
                         const QString& high, int lowest, int highest, int labelGap = 0);

// The bot speed's: "Bot speed", "Slow", the slider, "Instant".
SliderRow buildSpeedRow(QWidget* parent, int labelGap = 0);

// "Wait for me after each round": whether the round sheet is held.
QCheckBox* buildWaitCheckBox(QWidget* parent);

// How much larger than its least size the dialog is drawn on a screen with this much
// height to spare: 1 on a 768 px screen, and larger on a taller one, so that with every
// section open it still fits.
qreal scaleFor(int availableHeight);

} // namespace newgame

// The widget. Built in code, not in a .ui: every control needs a connection or a
// read-back here anyway, and the opponent rows appear and disappear with the count.
class NewGameDialog : public QDialog
{
    Q_OBJECT

public:
    // Opened on a Config, so Play again pre-fills with the last game's settings; nothing
    // is saved to disk. In the window's theme, dark by default as the language dialog is,
    // and unless given a scale, at scaleFor() of its parent's screen, or 1 with no parent.
    explicit NewGameDialog(const newgame::Config& initial, QWidget* parent = nullptr,
                           Theme theme = Theme::dark(), std::optional<qreal> scale = {});

    // What was asked for. The caller runs buildDeal() on it: a GameDeal is
    // move-only and spent by the move into start(), so play again builds a new one.
    // The Config is the only thing worth keeping between games.
    [[nodiscard]] newgame::Config config() const;

    // Opens with its centre, title bar included, at `centre` on the screen, as far as
    // the screen allows.
    void openAround(QPoint centre);

protected:
    // Keeps the dialog's centre where it was as a section opens or closes, and the
    // whole dialog on the screen: Qt grows a window down from its top left corner.
    void resizeEvent(QResizeEvent* event) override;

    // The room behind the dialog and a sheet's panel over it.
    void paintEvent(QPaintEvent* event) override;

    // Where openAround() asked for.
    void showEvent(QShowEvent* event) override;

private:
    // Adds and removes opponent rows to match the slider, keeping the names and
    // levels already typed into the rows that survive.
    void rebuildOpponentRows();

    // Tab in the order the dialog reads, top to bottom. Qt's own order is the order
    // the controls were made in: the rows are made last, and your name after the
    // playing and watching choice it now sits above.
    void orderTabs();

    // The bounds the slider takes, in one place because they are set twice: once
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

    // A new name for each opponent drawn with the name you have just typed as yours,
    // the way the duplicate check compares them. With More options closed the rows
    // are out of sight, and Deal would be refused for a name you cannot see.
    void redrawYourName();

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

    // Two groups, declared: QRadioButton auto-groups every sibling sharing its
    // parent, and all four radios are children of the dialog, so left to Qt choosing
    // a game shape would uncheck "I'm playing".
    QButtonGroup* whoGroup = nullptr;
    QButtonGroup* structureGroup = nullptr;

    QRadioButton* watching = nullptr;
    QRadioButton* playing = nullptr;
    QLabel* humanNameLabel = nullptr;
    QLineEdit* humanName = nullptr;
    QComboBox* humanGender = nullptr;
    QSlider* opponents = nullptr;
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
    QPushButton* cancel = nullptr;

    // `frame` moved onto the screen, as much of it as fits.
    [[nodiscard]] QRect onScreen(QRect frame) const;

    // Every size the dialog sets, at its scale.
    [[nodiscard]] int scaled(int pixels) const;

    Theme theme;
    qreal scale = 1.0;
    std::optional<QPoint> around;
    panel::Cache chrome;

    QLabel* lineup = nullptr;
    QToolButton* moreToggle = nullptr;
    QWidget* moreSection = nullptr;
    QToolButton* technicalToggle = nullptr;
    QWidget* technicalSection = nullptr;
};

#endif
