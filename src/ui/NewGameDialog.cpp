#include "NewGameDialog.h"

#include "paint/Avatars.h"
#include "paint/DevicePixels.h"
#include "paint/Fonts.h"
#include "ui/LanguageDialog.h"
#include "ui/Overlay.h"
#include "ui/PlayerNames.h"

#include <romanian_whist/AiMoveProvider.h>
#include <romanian_whist/strategies/CyborgStrategy.h>
#include <romanian_whist/strategies/DuckingStrategy.h>
#include <romanian_whist/strategies/FirstCardStrategy.h>
#include <romanian_whist/strategies/LowRiskStrategy.h>
#include <romanian_whist/strategies/RandomCardStrategy.h>
#include <romanian_whist/strategies/ReckonerStrategy.h>
#include <romanian_whist/strategies/reckoner/ReckonerKnobs.h>

#include <QBoxLayout>
#include <QButtonGroup>
#include <QCheckBox>
#include <QComboBox>
#include <QFormLayout>
#include <QFrame>
#include <QGuiApplication>
#include <QLabel>
#include <QLineEdit>
#include <QPainter>
#include <QPushButton>
#include <QRadioButton>
#include <QResizeEvent>
#include <QScreen>
#include <QShowEvent>
#include <QSlider>
#include <QSpinBox>
#include <QStyle>
#include <QStyleOptionSlider>
#include <QToolButton>

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <memory>
#include <random>
#include <utility>

using namespace romanian_whist;

namespace
{
// A bot's gender when nothing has chosen one: either, at random. Its name is then
// drawn to match (playernames::draw()).
Gender randomGender(std::mt19937& random)
{
    return std::bernoulli_distribution(0.5)(random) ? Gender::Female : Gender::Male;
}

// A gender drop-down: Male, then Female, at the enum's own values, which is what
// genderOf() reads back.
QComboBox* genderBox(QWidget* parent, Gender gender)
{
    QComboBox* box = new QComboBox(parent);
    box->addItem(QCoreApplication::translate("NewGameDialog", "Male"));
    box->addItem(QCoreApplication::translate("NewGameDialog", "Female"));
    box->setCurrentIndex(static_cast<int>(gender));
    return box;
}

Gender genderOf(const QComboBox* box)
{
    return box->currentIndex() == static_cast<int>(Gender::Female) ? Gender::Female : Gender::Male;
}

// The first three are the terminal client's quick game, two bots that remember the
// round and a simple one, but with the Reckoner at Beta: its Gamma is often no
// stronger and samples over three times the deals. A fourth is Gamma.
newgame::BotLevel defaultLevel(int index)
{
    static constexpr std::array levels = { newgame::BotLevel::ReckonerBeta,
                                           newgame::BotLevel::Cyborg, newgame::BotLevel::LowRisk,
                                           newgame::BotLevel::ReckonerGamma };

    return levels[static_cast<std::size_t>(index) % std::size(levels)];
}

// A seat's provider and, for the levels that also watch the game, the observer that
// has to reach the engine before it starts. Two fields, as a Reckoner or Cyborg
// strategy is both: the IStrategy that moves for the seat, and an IGameObserver.
struct BuiltSeat
{
    std::unique_ptr<IMoveProvider> provider;
    IGameObserver* observer = nullptr;
};

// A strategy that also watches, as a seat: the engine's makeReckonerSeat() and
// makeCyborgSeat() less their addObserver(), which GameController's run slot makes.
// setPlayerName(), not setSeat(): a seat set here would hide a missed registration.
template<typename Strategy>
BuiltSeat makeWatchingSeat(std::unique_ptr<Strategy> strategy, const std::string& name)
{
    strategy->setPlayerName(name);

    // Taken from Strategy*, before the move. The two bases sit at different addresses,
    // so an upcast from the wrong one hands the engine the wrong vtable; handed a
    // unique_ptr<IStrategy>, this line does not compile.
    IGameObserver* observer = strategy.get();

    return BuiltSeat{ std::make_unique<AiMoveProvider>(std::move(strategy)), observer };
}

// A Reckoner seat, from one of the engine's knob tables.
BuiltSeat makeReckoner(const std::string& name, const reckoner::ReckonerKnobs& knobs,
                       std::optional<std::uint32_t> seed)
{
    return makeWatchingSeat(std::make_unique<ReckonerStrategy>(knobs, seed), name);
}

// A Cyborg whose name matches no seat throws from onGameStarted(); buildDeal() gives
// it and the SeatSetup the same `name`. No knobs and no seed: the Cyborg ships at
// the engine's defaults, and it draws nothing.
BuiltSeat makeCyborg(const std::string& name)
{
    return makeWatchingSeat(std::make_unique<CyborgStrategy>(), name);
}

// One seat, from a level. Two strategies draw: RandomCardStrategy and
// ReckonerStrategy each seed an mt19937 once from the seed, or from
// std::random_device with none. A seeded seat replays only with the same opponents.
BuiltSeat providerFor(newgame::BotLevel level, const std::string& name,
                      std::optional<std::uint32_t> seed)
{
    switch(level)
    {
    case newgame::BotLevel::Random:
        return BuiltSeat{
            std::make_unique<AiMoveProvider>(seed ? std::make_unique<RandomCardStrategy>(*seed)
                                                  : std::make_unique<RandomCardStrategy>()),
            nullptr
        };

    case newgame::BotLevel::FirstCard:
        return BuiltSeat{ std::make_unique<AiMoveProvider>(std::make_unique<FirstCardStrategy>()),
                          nullptr };

    case newgame::BotLevel::LowRisk:
        return BuiltSeat{ std::make_unique<AiMoveProvider>(std::make_unique<LowRiskStrategy>()),
                          nullptr };

    case newgame::BotLevel::Ducking:
        return BuiltSeat{ std::make_unique<AiMoveProvider>(std::make_unique<DuckingStrategy>()),
                          nullptr };

    case newgame::BotLevel::Cyborg: return makeCyborg(name);

    // The knobs overload, not the ReckonerPreset one, so the mapping from a row
    // of this client's menu to a table of the engine's numbers is visible at the
    // call site rather than one enum deep.
    case newgame::BotLevel::ReckonerAlpha:
        return makeReckoner(name, reckoner::ReckonerKnobs::alpha(), seed);

    case newgame::BotLevel::ReckonerBeta:
        return makeReckoner(name, reckoner::ReckonerKnobs::beta(), seed);

    case newgame::BotLevel::ReckonerGamma:
        return makeReckoner(name, reckoner::ReckonerKnobs::gamma(), seed);

    case newgame::BotLevel::ReckonerDelta:
        return makeReckoner(name, reckoner::ReckonerKnobs::delta(), seed);
    }

    // Unreachable for any enumerator above, and not an assert: a switch with no
    // default warns when a new level is added, which is the diagnostic wanted -
    // this is only here because a scoped enum can hold a value none of them name.
    return BuiltSeat{ std::make_unique<AiMoveProvider>(std::make_unique<LowRiskStrategy>()),
                      nullptr };
}

// A name as it reads: the ends dropped, each inner run of spaces made one, and a letter with a
// diacritic in one form, since it can come as one character or as a letter and a combining mark.
// A name is what it reads as.
QString readName(const QString& typed)
{
    return typed.simplified().normalized(QString::NormalizationForm_C);
}

std::string readName(const std::string& typed)
{
    return readName(QString::fromStdString(typed)).toStdString();
}

// Every name in the config, in seat order, for the checks.
QStringList allNames(const newgame::Config& config)
{
    QStringList names;

    if(!config.spectator)
        names.push_back(readName(QString::fromStdString(config.human.name)));

    for(const PlayerProfile& bot : config.bots)
        names.push_back(readName(QString::fromStdString(bot.name)));

    return names;
}

// A knob that is a probability or a weight, as the whole percent a tooltip
// quotes it at.
QString percent(float fraction)
{
    return QString::number(qRound(fraction * 100.0f));
}

// Gamma's tooltip and Delta's, which differ only in their numbers - so one
// sentence, and the two cannot drift apart in wording. What it says in words is
// checked where each is called, since a parameter cannot be static_asserted.
QString searchingTooltip(const reckoner::ReckonerKnobs& knobs)
{
    return QCoreApplication::translate("newgame",
                                       "Weighs %1 imagined deals before each card, never plays at "
                                       "random, and counts %2% of every point an opponent scores "
                                       "against its own, %3% of the leader's.")
        .arg(QString::number(knobs.K_play), percent(knobs.lambdaDefault),
             percent(knobs.lambdaLeader));
}

// A count of bots in words, as lineupText() says it: two to six.
QString botCountWord(std::size_t count)
{
    switch(count)
    {
    case 2:  return QCoreApplication::translate("newgame", "two", "bots");
    case 3:  return QCoreApplication::translate("newgame", "three", "bots");
    case 4:  return QCoreApplication::translate("newgame", "four", "bots");
    case 5:  return QCoreApplication::translate("newgame", "five", "bots");
    case 6:  return QCoreApplication::translate("newgame", "six", "bots");
    default: return QString::number(count);
    }
}

// Above Deal and Cancel, and between them.
constexpr int buttonGap = 12;

// How far More options' controls stand in from its heading: past the arrow, under
// the heading's words.
constexpr int sectionIndent = 18;

// The dialog's text: the panels' least size, which keeps the dialog with every section
// open inside a 768 px screen in the app's fonts.
constexpr int textPixels = 15;

// The dialog's tallest, every section open, at scale 1: what a 768 px screen leaves
// after its panels and the title bar. On a taller screen the dialog grows to fill as
// much, up to the largest scale; more would only spread it out.
constexpr int tallestAtLeast = 688;
constexpr int titleBarRoom = 48;
constexpr qreal largestScale = 1.4;

// The sheets' button words, a size smaller here: beside the dialog's smaller text, at
// the sheets' size they stood out too far.
constexpr qreal buttonWords = 0.9;

// The room shown round the panel, and the panel's padding inside its frame.
constexpr int panelInset = 12;
constexpr int panelPaddingX = 28;
constexpr int panelPaddingY = 10;

// Words drawn in one colour of the panel's, over the dialog's palette.
void tint(QWidget* widget, QPalette::ColorRole role, const QColor& colour)
{
    QPalette palette = widget->palette();
    palette.setColor(role, colour);
    widget->setPalette(palette);
}

// A folded section's heading: an arrow and bold gold words, pressed to open or close
// it. Not checkable, since a checked tool button is drawn pressed in: the arrow says
// whether the section is open.
QToolButton* foldButton(const QString& text, bool open, const QColor& colour, QWidget* parent)
{
    QToolButton* button = new QToolButton(parent);
    button->setText(text);
    button->setArrowType(open ? Qt::DownArrow : Qt::RightArrow);
    button->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    button->setAutoRaise(true);

    QFont font = parent->font();
    font.setBold(true);
    button->setFont(font);
    tint(button, QPalette::ButtonText, colour);

    return button;
}

// A heading inside More options, as a sheet's labels are, in gold over a rule.
void addHeading(QBoxLayout* stack, const QString& text, const Theme::TablePalette& table,
                qreal scale, QWidget* parent)
{
    QFont font = sheet::fontFor(sheet::Role::Label);
    font.setPixelSize(static_cast<int>(std::lround(font.pixelSize() * scale)));
    font.setLetterSpacing(QFont::AbsoluteSpacing, font.letterSpacing() * scale);

    QLabel* heading = new QLabel(text, parent);
    heading->setFont(font);
    tint(heading, QPalette::WindowText, table.gold);

    QFrame* rule = new QFrame(parent);
    rule->setFrameShape(QFrame::HLine);
    rule->setFrameShadow(QFrame::Plain);
    tint(rule, QPalette::WindowText, table.panelBorder);

    stack->addWidget(heading);
    stack->addWidget(rule);
}

bool isOpen(const QToolButton* fold)
{
    return fold->arrowType() == Qt::DownArrow;
}

// Opens a closed section and closes an open one, and says which it now is.
bool flip(QToolButton* fold)
{
    const bool open = !isOpen(fold);
    fold->setArrowType(open ? Qt::DownArrow : Qt::RightArrow);
    return open;
}

}

newgame::Config newgame::defaults()
{
    Config config;

    // Not "You": the field holds a name to replace, not a label.
    config.human = PlayerProfile{ QCoreApplication::translate("newgame", "Player").toStdString(),
                                  Gender::Male };

    // Three, as in the terminal's quick game: with the human, four seats and 26
    // rounds. Each a man or a woman at random, named to match
    // (playernames::draw()). The dialog names every row again when it opens.
    std::mt19937 random(std::random_device{}());
    QStringList taken{ QString::fromStdString(config.human.name) };

    for(int i = 0; i < 3; i++)
    {
        const Gender gender = randomGender(random);
        const BotLevel level = defaultLevel(i);
        const QString name = playernames::draw(avatars::Wearer{ gender, avatarStrategyOf(level) },
                                               language::current(), playernames::catalogue(), taken,
                                               i + 1, random);

        taken.push_back(name);
        config.bots.push_back(PlayerProfile{ name.toStdString(), gender });
        config.botLevels.push_back(level);
    }

    config.botSpeed = DefaultSpeed;

    return config;
}

unsigned int newgame::seatCount(const Config& config)
{
    return static_cast<unsigned int>(config.bots.size()) + (config.spectator ? 0u : 1u);
}

unsigned int newgame::roundCount(const Config& config)
{
    // Scoreboard::initialize(), read as arithmetic: N one-card rounds, 2..7,
    // N eight-card rounds, 7..2, N one-card rounds - which is 3N + 12 whichever
    // end it starts from - and then the appended forehead and hidden pair.
    return 3u * seatCount(config) + 12u + (config.endWithForeheadAndHidden ? 2u : 0u);
}

namespace
{

// Every trick the game deals, from roundCount()'s schedule: N rounds of one card,
// 2..7, N of eight, 7..2 and N of one - 10N + 54 tricks whichever end it starts
// from - and the appended Forehead and Hidden rounds, one each.
unsigned int trickCount(const newgame::Config& config)
{
    return 10u * newgame::seatCount(config) + 54u + (config.endWithForeheadAndHidden ? 2u : 0u);
}

// What the game spends waiting on the bots in a game you play, at `pacing`: a beat
// after each bot's bid and one as the bidding ends, a beat before each bot's card,
// and the dwell after each trick, and after each round unless the game waits there.
std::chrono::milliseconds botWaiting(const newgame::Config& config, const Pacing& pacing)
{
    const long long bots = static_cast<long long>(config.bots.size());
    const long long rounds = newgame::roundCount(config);
    const long long tricks = trickCount(config);

    const long long beats = rounds * (bots + 1) + tricks * bots;
    const long long dwells = tricks + (config.waitAfterEachRound ? 0 : rounds);

    return pacing.beat * beats + pacing.trickDwell * dwells;
}

}

int newgame::estimatedMinutes(const Config& config)
{
    // With you at the table, your pace is most of the game: about 30 minutes for
    // two players and 5 more for each player added, with the bots at the default
    // speed. Another speed adds or takes off what the bots then wait more or less.
    if(!config.spectator)
    {
        const int seats = static_cast<int>(seatCount(config));
        const std::chrono::milliseconds measured =
            std::chrono::minutes(playingMinutesForTwo
                                 + playingMinutesPerSeat * std::max(seats - 2, 0));

        const std::chrono::milliseconds total = measured
                                              + botWaiting(config, pacingFor(config.botSpeed))
                                              - botWaiting(config, pacingFor(DefaultSpeed));

        // To the nearest minute: the measure is in whole minutes, and truncating
        // would take one off it for a few seconds the bots save.
        return static_cast<int>(std::lround(static_cast<double>(total.count()) / 60000.0));
    }

    // A watched game is the bots' pace: a rule of thumb off the slider. The
    // schedule runs 1..8 and back, so it averages about four tricks a round at any
    // table size. Each trick costs one spectator beat per seat plus one dwell.
    const Pacing pacing = pacingFor(config.botSpeed);

    constexpr int averageTricksPerRound = 4;

    const auto perTrick = pacing.spectatorBeat * seatCount(config) + pacing.trickDwell;
    const auto total = perTrick * averageTricksPerRound * roundCount(config);

    return static_cast<int>(std::chrono::duration_cast<std::chrono::minutes>(total).count());
}

QString newgame::lineupText(const Config& config)
{
    const std::size_t bots = config.bots.size();
    QString who;

    // No "1-8-1" here: a new player does not know the term, and does not need it to start.
    if(config.spectator)
        who = QCoreApplication::translate("newgame", "You watch %1 bots play")
                  .arg(botCountWord(bots));
    else if(bots == 1)
        who = QCoreApplication::translate("newgame", "You and one bot");
    else
        who = QCoreApplication::translate("newgame", "You and %1 bots").arg(botCountWord(bots));

    return who + QLatin1Char('\n') + summaryText(config);
}

QString newgame::summaryText(const Config& config)
{
    // The honest division of this line: its round count is exact arithmetic over
    // the engine's schedule, and its minutes are a guess (estimatedMinutes()).
    const unsigned int rounds = roundCount(config);
    const int minutes = estimatedMinutes(config);

    // "%n rounds", not "%n round(s)": with no translator loaded translate() returns
    // the source as written, and the count is never 1. A sentence of its own when the
    // estimate rounds to nothing: "about 0 minutes" is worse than saying nothing.
    if(minutes < 1)
        return QCoreApplication::translate("newgame", "%n rounds", "", static_cast<int>(rounds));

    // %n for the minutes too: an estimate is often past 19, where Romanian says "25
    // de minute". One minute is "a minute", in English as in Romanian.
    const QString count = QCoreApplication::translate("newgame", "%n rounds", "",
                                                      static_cast<int>(rounds));

    if(minutes == 1)
        return QCoreApplication::translate("newgame", "%1 - about a minute").arg(count);

    return QCoreApplication::translate("newgame", "%1 - about %n minutes", "", minutes).arg(count);
}

std::optional<QString> newgame::firstError(const Config& config)
{
    const QStringList names = allNames(config);

    // The slider clamps the count, so reaching this means it was bypassed, which
    // the tests do: buildDeal() is callable without a dialog.
    if(seatCount(config) < MinimumSeats || seatCount(config) > MaximumSeats)
        return QCoreApplication::translate("newgame", "A game needs between %1 and %2 players.")
            .arg(QString::number(MinimumSeats), QString::number(MaximumSeats));

    for(const QString& name : names)
    {
        // A name of spaces reads as empty, but the engine would accept it and then print a blank
        // plaque.
        if(name.isEmpty())
            return QCoreApplication::translate("newgame", "Every player needs a name.");

        if(name.size() > MaximumNameLength)
            return QCoreApplication::translate("newgame", "Names are at most %1 characters.")
                .arg(QString::number(MaximumNameLength));
    }

    // Case-insensitive, which is stricter than the engine. Quadratic over at most
    // six names, and it reports the first offender.
    for(int i = 0; i < names.size(); i++)
        for(int j = i + 1; j < names.size(); j++)
            if(names.at(i).compare(names.at(j), Qt::CaseInsensitive) == 0)
                return QCoreApplication::translate("newgame",
                                                   "Two players cannot both be called %1.")
                    .arg(names.at(j));

    return std::nullopt;
}

Pacing newgame::pacingFor(int botSpeed)
{
    // Multiples of Pacing{}'s own defaults, not five hand-written triples, so the
    // middle position is those defaults and they stay the single source of the
    // three numbers.
    static constexpr std::array factors = { 2.0, 1.5, 1.0, 0.5, 0.0 };

    const int clamped = std::clamp(botSpeed, SlowestSpeed, FastestSpeed);
    const double factor = factors[static_cast<std::size_t>(clamped)];

    const Pacing defaults;

    const auto scale = [factor](std::chrono::milliseconds base)
    {
        return std::chrono::milliseconds(static_cast<long long>(static_cast<double>(base.count())
                                                                * factor));
    };

    return Pacing{ scale(defaults.beat), scale(defaults.spectatorBeat),
                   scale(defaults.trickDwell) };
}

std::optional<Seat> newgame::humanSeatOf(const Config& config)
{
    if(config.spectator)
        return std::nullopt;

    return Seat{ 0u };
}

bool newgame::isReckoner(BotLevel level)
{
    switch(level)
    {
    case BotLevel::ReckonerAlpha:
    case BotLevel::ReckonerBeta:
    case BotLevel::ReckonerGamma:
    case BotLevel::ReckonerDelta: return true;

    case BotLevel::Random:
    case BotLevel::FirstCard:
    case BotLevel::LowRisk:
    case BotLevel::Ducking:
    // Watches, but does not sample - which is why isObserver() names it on its
    // own rather than taking it from here.
    case BotLevel::Cyborg: return false;
    }

    // Every enumerator is named above, so this is the same unreachable tail
    // providerFor() carries and for the same reason: no default:, so a level added
    // without a decision here is a warning rather than a silent false.
    return false;
}

// From isReckoner(), not a switch of its own, so a new level is decided once, in
// isReckoner()'s switch, which warns until it is.
bool newgame::isObserver(BotLevel level)
{
    return isReckoner(level) || level == BotLevel::Cyborg;
}

GameDeal newgame::buildDeal(const Config& config)
{
    GameDeal deal;
    GameSetup& setup = deal.setup;

    // First, and with a null provider: GameController::start() fills exactly this
    // seat. The profiles are pushed beside each seat, so seat i is profile i.
    if(!config.spectator)
    {
        PlayerProfile human = config.human;
        human.name = readName(human.name);

        setup.seats.push_back(SeatSetup{ human.name, nullptr });
        deal.profiles.push_back(std::move(human));
    }

    for(std::size_t i = 0; i < config.bots.size(); i++)
    {
        // The seed varies per seat, so two bots at one table do not draw the same
        // stream. By seat, not by bot row: the same row is seeded differently when you
        // watch than when you play, as your seat comes first.
        const std::optional<std::uint32_t> seed =
            config.shuffleSeed
                ? std::optional<std::uint32_t>(*config.shuffleSeed
                                               + static_cast<std::uint32_t>(setup.seats.size()))
                : std::nullopt;

        PlayerProfile profile = config.bots.at(i);
        profile.name = readName(profile.name);

        BuiltSeat built = providerFor(config.botLevels.at(i), profile.name, seed);

        // Collected before the provider is moved away, and only for a seat that
        // watches: runGame() asserts the list holds no nulls.
        if(built.observer != nullptr)
            deal.observers.push_back(built.observer);

        setup.seats.push_back(SeatSetup{ profile.name, std::move(built.provider) });
        deal.profiles.push_back(std::move(profile));
    }

    // Every seat's face, chosen now, so each game gets new ones: at random among
    // the player's gender, or the bot's strategy's own (avatars::assign()). A fixed
    // deal deals the same faces, seeded from the same number as the shuffle.
    {
        std::mt19937 random(config.shuffleSeed ? *config.shuffleSeed : std::random_device{}());
        const std::vector<std::string> faces = avatars::assign(wearersOf(config),
                                                               avatars::catalogue(), random);

        for(std::size_t seat = 0; seat < deal.profiles.size(); seat++)
            deal.profiles[seat].avatar = faces.at(seat);
    }

    setup.structure = config.structure;
    setup.endWithForeheadAndHidden = config.endWithForeheadAndHidden;
    setup.all1GamesAreForehead = config.all1GamesAreForehead;
    setup.shuffleSeed = config.shuffleSeed;

    return deal;
}

const char* newgame::avatarStrategyOf(BotLevel level)
{
    switch(level)
    {
    case BotLevel::Random:        return "random";
    case BotLevel::FirstCard:     return "first-card";
    case BotLevel::LowRisk:       return "low-risk";
    case BotLevel::Ducking:       return "ducking";
    case BotLevel::Cyborg:        return "cyborg";
    case BotLevel::ReckonerAlpha: return "reckoner-alpha";
    case BotLevel::ReckonerBeta:  return "reckoner-beta";
    case BotLevel::ReckonerGamma: return "reckoner-gamma";
    case BotLevel::ReckonerDelta: return "reckoner-delta";
    }

    // Unreachable for any enumerator above; the switch warns when one is added.
    return "";
}

std::vector<avatars::Wearer> newgame::wearersOf(const Config& config)
{
    std::vector<avatars::Wearer> wearers;

    if(!config.spectator)
        wearers.push_back(avatars::Wearer{ config.human.gender, std::string() });

    for(std::size_t i = 0; i < config.bots.size(); i++)
        wearers.push_back(avatars::Wearer{
            config.bots[i].gender,
            i < config.botLevels.size() ? avatarStrategyOf(config.botLevels[i]) : std::string() });

    return wearers;
}

QString newgame::nameOf(BotLevel level)
{
    switch(level)
    {
    case BotLevel::Random:    return QCoreApplication::translate("newgame", "Random");
    case BotLevel::FirstCard: return QCoreApplication::translate("newgame", "First card");
    case BotLevel::LowRisk:   return QCoreApplication::translate("newgame", "Low risk");
    case BotLevel::Ducking:   return QCoreApplication::translate("newgame", "Ducking");

    // The terminal wizard's strings verbatim, parenthesised preset and all, so a
    // player who knows one client reads the other.
    case BotLevel::Cyborg:        return QCoreApplication::translate("newgame", "Cyborg");
    case BotLevel::ReckonerAlpha: return QCoreApplication::translate("newgame", "Reckoner (Alpha)");
    case BotLevel::ReckonerBeta:  return QCoreApplication::translate("newgame", "Reckoner (Beta)");
    case BotLevel::ReckonerGamma: return QCoreApplication::translate("newgame", "Reckoner (Gamma)");
    case BotLevel::ReckonerDelta: return QCoreApplication::translate("newgame", "Reckoner (Delta)");
    }

    return QString();
}

QString newgame::tooltipFor(BotLevel level)
{
    // The engine's STRATEGIES.md lead table, one row each, except the Reckoner's
    // four: it says Alpha remembers one trick and Delta solves the last two, and
    // the engine does neither. Theirs come from the knobs the seat is built with.
    switch(level)
    {
    case BotLevel::Random:
        return QCoreApplication::translate(
            "newgame", "Bids a random legal number and plays a random legal card.");
    case BotLevel::FirstCard:
        return QCoreApplication::translate(
            "newgame", "Bids 0, or 1 when 0 is barred, and plays the first legal "
                       "card in its hand.");
    case BotLevel::LowRisk:
        return QCoreApplication::translate("newgame",
                                           "Bids the tricks its hand will take anyway, then wins "
                                           "cheaply while it owes them.");
    case BotLevel::Ducking:
        return QCoreApplication::translate("newgame",
                                           "Bids 0 come what may, and sheds its highest cards "
                                           "whenever they cannot win.");
    case BotLevel::Cyborg:
        return QCoreApplication::translate(
            "newgame", "Bids the count with the best expected score, from exact "
                       "odds on every card, and re-plans every trick which cards "
                       "win and which go.");

    // No sabotage clause: with no deals imagined there are no rollouts for the
    // lambdas to weigh. No bid clause either, though Alpha's bidNoise is 0.20:
    // RolloutEngine::chooseBid() returns before its noise when K_bid is 0.
    case BotLevel::ReckonerAlpha:
    {
        constexpr reckoner::ReckonerKnobs knobs = reckoner::ReckonerKnobs::alpha();
        static_assert(knobs.K_play == 0 && knobs.K_bid == 0,
                      "the tooltip says it imagines no deals, and has no bid noise to quote");
        static_assert(knobs.epsilon > 0.0f, "the tooltip says it plays a random card");

        return QCoreApplication::translate(
                   "newgame", "Imagines no deals and plays by rule, but plays a random "
                              "legal card %1% of the time.")
            .arg(percent(knobs.epsilon));
    }

    // No leader clause, because Beta weighs the score leader like everyone else.
    case BotLevel::ReckonerBeta:
    {
        constexpr reckoner::ReckonerKnobs knobs = reckoner::ReckonerKnobs::beta();
        static_assert(knobs.K_play > 0,
                      "the tooltip says it imagines deals, and weighs opponents in them");
        static_assert(knobs.lambdaLeader == knobs.lambdaDefault,
                      "the tooltip gives no leader weight");
        static_assert(knobs.epsilon > 0.0f && knobs.bidNoise > 0.0f,
                      "the tooltip says it plays at random");
        static_assert(
            knobs.K_bid > 0,
            "the tooltip says it nudges its bid, which chooseBid() does only after sampling");

        // "by up to one", not "one off": bid noise, when it fires, adds -1, 0 or +1.
        return QCoreApplication::translate(
                   "newgame", "Weighs %1 imagined deals before each card and counts %2% "
                              "of every point an opponent scores against its own, but "
                              "plays a random legal card %3% of the time and nudges its "
                              "bid by up to one %4% of the time.")
            .arg(QString::number(knobs.K_play), percent(knobs.lambdaDefault),
                 percent(knobs.epsilon), percent(knobs.bidNoise));
    }

    case BotLevel::ReckonerGamma:
    {
        constexpr reckoner::ReckonerKnobs knobs = reckoner::ReckonerKnobs::gamma();
        static_assert(knobs.K_play > 0,
                      "the tooltip says it imagines deals, and weighs opponents in them");
        static_assert(knobs.epsilon == 0.0f && knobs.bidNoise == 0.0f,
                      "the tooltip says it never plays at random");

        return searchingTooltip(knobs);
    }

    case BotLevel::ReckonerDelta:
    {
        constexpr reckoner::ReckonerKnobs knobs = reckoner::ReckonerKnobs::delta();
        static_assert(knobs.K_play > 0,
                      "the tooltip says it imagines deals, and weighs opponents in them");
        static_assert(knobs.epsilon == 0.0f && knobs.bidNoise == 0.0f,
                      "the tooltip says it never plays at random");

        return searchingTooltip(knobs);
    }
    }

    return QString();
}

// ---- the widget ----

namespace
{

// A slider with each step's number written under its tick, for a count with few
// values: the number is read at a glance, where a spin box hides the others.
class NumberedSlider : public QSlider
{
public:
    explicit NumberedSlider(QWidget* parent) : QSlider(Qt::Horizontal, parent)
    {
        setPageStep(1);
        setTickInterval(1);
        setTickPosition(QSlider::TicksBelow);
    }

    // The numbers' band, and as much again for the bar, which is centred in what is
    // left: its ticks stand clear of the numbers, and it is level with the row's label.
    // Only here, since QSlider::minimumSizeHint() starts from this sizeHint().
    [[nodiscard]] QSize sizeHint() const override
    {
        return QSlider::sizeHint() + QSize(0, 2 * numberBand());
    }

    // A label beside the slider, held level with its bar. The label sits at the
    // top of the row, and only a laid out, styled slider knows where its bar is.
    void levelWith(QLabel* label) { level = label; }

protected:
    // The slider is laid out above the numbers. Qt reads this rectangle for the
    // mouse as well as for painting, so a click on the groove still lands on it.
    void initStyleOption(QStyleOptionSlider* option) const override
    {
        QSlider::initStyleOption(option);
        option->rect.setHeight(option->rect.height() - numberBand());
    }

    void resizeEvent(QResizeEvent* event) override
    {
        QSlider::resizeEvent(event);

        if(level == nullptr)
            return;

        QStyleOptionSlider option;
        initStyleOption(&option);
        const int bar = style()
                            ->subControlRect(QStyle::CC_Slider, &option, QStyle::SC_SliderHandle,
                                             this)
                            .center()
                            .y();
        const int top = std::max(0, bar - level->fontMetrics().height() / 2);

        // Only on a change: new margins lay the row out again.
        if(level->contentsMargins().top() != top)
            level->setContentsMargins(0, top, 0, 0);
    }

    void paintEvent(QPaintEvent* event) override
    {
        QSlider::paintEvent(event);

        QStyleOptionSlider option;
        initStyleOption(&option);
        const QRect groove = style()->subControlRect(QStyle::CC_Slider, &option,
                                                     QStyle::SC_SliderGroove, this);
        const QRect handle = style()->subControlRect(QStyle::CC_Slider, &option,
                                                     QStyle::SC_SliderHandle, this);
        const int span = groove.width() - handle.width();

        QPainter painter(this);
        painter.setPen(palette().color(isEnabled() ? QPalette::Active : QPalette::Disabled,
                                       QPalette::WindowText));

        for(int step = minimum(); step <= maximum(); step++)
        {
            QFont font = this->font();
            font.setBold(step == value());
            painter.setFont(font);

            const int centre = groove.x() + handle.width() / 2
                             + QStyle::sliderPositionFromValue(minimum(), maximum(), step, span);
            const QRect cell(centre - numberBand(), option.rect.bottom() + 1, 2 * numberBand(),
                             numberBand());
            painter.drawText(cell, Qt::AlignCenter, QString::number(step));
        }
    }

private:
    [[nodiscard]] int numberBand() const { return fontMetrics().height(); }

    QLabel* level = nullptr;
};

}

newgame::SliderRow newgame::buildSliderRow(QWidget* parent, const QString& name, const QString& low,
                                           const QString& high, int lowest, int highest,
                                           int labelGap)
{
    SliderRow built;

    built.slider = new QSlider(Qt::Horizontal, parent);
    built.slider->setRange(lowest, highest);
    built.slider->setPageStep(1);
    built.slider->setTickPosition(QSlider::TicksBelow);

    built.row = new QHBoxLayout;
    built.row->addWidget(new QLabel(name, parent));

    if(labelGap > 0)
        built.row->addSpacing(labelGap);

    built.row->addWidget(new QLabel(low, parent));
    built.row->addWidget(built.slider, 1);
    built.row->addWidget(new QLabel(high, parent));

    return built;
}

newgame::SliderRow newgame::buildSpeedRow(QWidget* parent, int labelGap)
{
    return buildSliderRow(parent, QCoreApplication::translate("newgame", "Bot speed"),
                          QCoreApplication::translate("newgame", "Slow"),
                          QCoreApplication::translate("newgame", "Instant"), SlowestSpeed,
                          FastestSpeed, labelGap);
}

QCheckBox* newgame::buildWaitCheckBox(QWidget* parent)
{
    return new QCheckBox(QCoreApplication::translate("newgame", "Wait for me after each round"),
                         parent);
}

qreal newgame::scaleFor(int availableHeight)
{
    const qreal fits = static_cast<qreal>(availableHeight - titleBarRoom)
                     / static_cast<qreal>(tallestAtLeast);
    return std::clamp(fits, 1.0, largestScale);
}

NewGameDialog::NewGameDialog(const newgame::Config& _initial, QWidget* parent, Theme _theme,
                             std::optional<qreal> _scale)
    : QDialog(parent), current(_initial), initial(_initial), theme(std::move(_theme))
{
    setWindowTitle(tr("New Game"));

    if(_scale)
        scale = *_scale;
    else if(parent != nullptr)
        scale = newgame::scaleFor(parent->screen()->availableGeometry().height());

    // Dressed as a sheet: its panel, its colours and its fonts. First, so that every
    // control made below takes them.
    setPalette(sheet::paletteFor(palette(), theme.table));

    QFont text = fonts::body();
    text.setPixelSize(scaled(textPixels));
    setFont(text);

    // Modal, and safe to be: over a running game the window holds the game, and
    // Cancel hands it back where it stood.
    setModal(true);

    QVBoxLayout* stack = new QVBoxLayout(this);

    // The dialog takes the size of what is open, and shrinks again when a section closes.
    stack->setSizeConstraint(QLayout::SetFixedSize);
    stack->setContentsMargins(scaled(panelInset + panelPaddingX),
                              scaled(panelInset + panelPaddingY),
                              scaled(panelInset + panelPaddingX),
                              scaled(panelInset + panelPaddingY));

    // The style's spacing between controls, grown with the rest. The rows inside take
    // it from their parent layout; a section's own layout is given it below.
    int spacing = style()->pixelMetric(QStyle::PM_LayoutVerticalSpacing);
    if(spacing < 0)
        spacing = style()->layoutSpacing(QSizePolicy::DefaultType, QSizePolicy::DefaultType,
                                         Qt::Vertical);
    spacing = scaled(spacing);
    stack->setSpacing(spacing);

    watching = new QRadioButton(tr("I'm watching"), this);
    watching->setObjectName("watching");

    playing = new QRadioButton(tr("I'm playing"), this);
    playing->setObjectName("playing");

    whoGroup = new QButtonGroup(this);
    whoGroup->addButton(playing);
    whoGroup->addButton(watching);

    humanName = new QLineEdit(this);
    humanName->setMaxLength(newgame::MaximumNameLength);

    // A long name, as long as a name may be, shows whole without scrolling, with room
    // for the field's frame and the cursor.
    humanName->setMinimumWidth(
        humanName->fontMetrics().horizontalAdvance(QStringLiteral("Alexandru-Constantin"))
        + humanName->fontMetrics().height());

    // Named, as every control a test reaches for is: findChildren<QLineEdit*> also
    // returns the line edit inside every QSpinBox, so a test indexing that list
    // would type a bot name into the seed box.
    humanName->setObjectName("humanName");
    humanNameLabel = new QLabel(tr("Your name"), this);

    humanGender = genderBox(this, current.human.gender);
    humanGender->setObjectName("humanGender");

    // Your name and gender stay in sight with every section closed: the gender is
    // your face at the table, and in Romanian the words the table says about you.
    QFormLayout* yours = new QFormLayout;
    QHBoxLayout* humanRow = new QHBoxLayout;
    humanRow->addWidget(humanName);
    humanRow->addWidget(humanGender);
    yours->addRow(humanNameLabel, humanRow);
    stack->addLayout(yours);

    lineup = new QLabel(this);
    lineup->setObjectName("lineup");
    lineup->setAlignment(Qt::AlignCenter);
    tint(lineup, QPalette::WindowText, theme.table.muted);
    stack->addWidget(lineup);

    // ---- more options ----

    // As they were left, each on its own: Technical options can be left open inside a
    // closed More options. A fixed deal opens both, so a seed in use is in sight.
    const bool fixedDealOn = current.shuffleSeed.has_value();
    const bool technicalOpen = current.technicalOptions || fixedDealOn;
    const bool moreOpen = current.moreOptions || fixedDealOn;

    moreToggle = foldButton(tr("More options"), moreOpen, theme.table.gold, this);
    moreToggle->setObjectName("moreOptions");
    stack->addWidget(moreToggle, 0, Qt::AlignLeft);

    moreSection = new QWidget(this);
    moreSection->setObjectName("moreSection");
    QVBoxLayout* const outer = stack;
    stack = new QVBoxLayout(moreSection);
    stack->setContentsMargins(scaled(sectionIndent), 0, 0, 0);
    stack->setSpacing(spacing);
    outer->addWidget(moreSection);

    QHBoxLayout* who = new QHBoxLayout;
    who->addWidget(playing);
    who->addWidget(watching);
    who->addStretch(1);
    stack->addLayout(who);

    QFormLayout* top = new QFormLayout;

    NumberedSlider* const numbered = new NumberedSlider(this);
    opponents = numbered;
    opponents->setObjectName("opponents");

    // Wide enough that the numbers under the ticks stand well apart.
    opponents->setFixedWidth(opponents->fontMetrics().horizontalAdvance(QLatin1Char('0')) * 28);
    opponentsHint = new QLabel(this);
    numbered->levelWith(opponentsHint);

    QHBoxLayout* countRow = new QHBoxLayout;
    countRow->addWidget(opponents);
    countRow->addWidget(opponentsHint, 0, Qt::AlignTop);
    countRow->addStretch(1);
    top->addRow(new QLabel(tr("Opponents"), this), countRow);
    stack->addLayout(top);

    opponentRows = new QFormLayout;
    stack->addLayout(opponentRows);

    // ---- shape ----

    addHeading(stack, tr("Shape of the game"), theme.table, scale, this);

    structure181 = new QRadioButton(tr("1-8-1 - counts up from one card and back down"), this);
    structure181->setObjectName("structure181");
    structure818 = new QRadioButton(tr("8-1-8 - the other way round"), this);
    structure818->setObjectName("structure818");

    structureGroup = new QButtonGroup(this);
    structureGroup->addButton(structure181);
    structureGroup->addButton(structure818);

    stack->addWidget(structure181);
    stack->addWidget(structure818);

    foreheadAndHidden = new QCheckBox(tr("End with a forehead round and a hidden round"), this);
    foreheadAndHidden->setObjectName("foreheadAndHidden");
    allOnesForehead = new QCheckBox(tr("Play every one-card round forehead"), this);
    allOnesForehead->setObjectName("allOnesForehead");
    stack->addWidget(foreheadAndHidden);
    stack->addWidget(allOnesForehead);

    summary = new QLabel(this);
    summary->setAlignment(Qt::AlignCenter);
    stack->addWidget(summary);

    // ---- pace ----

    addHeading(stack, tr("Pace"), theme.table, scale, this);

    const newgame::SliderRow speedRow = newgame::buildSpeedRow(this);
    speed = speedRow.slider;
    speed->setObjectName("speed");
    stack->addLayout(speedRow.row);

    // The round sheet, held or not. At Instant the trick dwell is zero, so with
    // this unticked the sheet flashes and is gone: a player who wants to read it
    // has this box.
    waitEachRound = newgame::buildWaitCheckBox(this);
    waitEachRound->setObjectName("waitEachRound");
    stack->addWidget(waitEachRound);

    fixedDeal = new QCheckBox(tr("Fixed deal, seed"), this);
    fixedDeal->setObjectName("fixedDeal");
    seed = new QSpinBox(this);
    seed->setObjectName("seed");

    // A plain int range over a uint32 field. shuffleSeed is 32-bit and a
    // QSpinBox is not, and a player typing a seed wants a number they can read
    // back off a bug report rather than the whole space.
    seed->setRange(0, 999999);
    seed->setValue(42);

    // ---- technical options ----

    // Inside More options: a seed is for testing and replaying, not for someone who
    // came to change a bot's level. It opens beside its heading, so the dialog with
    // every section open still fits a 768 px screen.
    technicalToggle = foldButton(tr("Technical options"), technicalOpen, theme.table.gold, this);
    technicalToggle->setObjectName("technicalOptions");

    technicalSection = new QWidget(this);
    technicalSection->setObjectName("technicalSection");
    QHBoxLayout* seedRow = new QHBoxLayout(technicalSection);
    seedRow->setContentsMargins(0, 0, 0, 0);
    seedRow->setSpacing(spacing);
    seedRow->addWidget(fixedDeal);
    seedRow->addWidget(seed);

    // While More options is open the seed's room is kept, shown or not, so opening
    // Technical options does not make the dialog jump wider.
    const auto holdTechnicalRoom = [this](bool hold)
    {
        QSizePolicy policy = technicalSection->sizePolicy();
        policy.setRetainSizeWhenHidden(hold);
        technicalSection->setSizePolicy(policy);
    };

    const QString seedNote = tr("The same seed deals the same cards every time: to test "
                                "something, or to play a game again.");
    fixedDeal->setToolTip(seedNote);
    seed->setToolTip(seedNote);

    QHBoxLayout* technical = new QHBoxLayout;
    technical->addWidget(technicalToggle);
    technical->addWidget(technicalSection);
    technical->addStretch(1);
    stack->addLayout(technical);

    stack = outer;

    // ---- the verdict ----

    error = new QLabel(this);
    error->setObjectName("dealError");
    error->setWordWrap(true);

    // Plain text, because the message quotes a name as read, and a name can hold markup
    // characters: Qt's default reads anything that looks like markup as rich text.
    error->setTextFormat(Qt::PlainText);
    tint(error, QPalette::WindowText, theme.table.bad);

    // A clear gap above Deal and Cancel, so they read as the dialog's and not as the
    // last section's.
    stack->addSpacing(scaled(buttonGap));
    stack->addWidget(error);

    // A sheet's buttons, centred, the green one last.
    SheetButton* quiet = new SheetButton(tr("Cancel"), SheetButton::Kind::Quiet, this);
    SheetButton* green = new SheetButton(tr("Deal"), SheetButton::Kind::Primary, this);
    quiet->setColours(theme.table);
    green->setColours(theme.table);
    quiet->setScale(scale, buttonWords);
    green->setScale(scale, buttonWords);
    cancel = quiet;
    cancel->setObjectName("cancel");
    deal = green;
    deal->setObjectName("deal");
    deal->setDefault(true);

    QHBoxLayout* actions = new QHBoxLayout;
    actions->setSpacing(scaled(buttonGap));
    actions->addStretch(1);
    actions->addWidget(cancel);
    actions->addWidget(deal);
    actions->addStretch(1);
    stack->addLayout(actions);

    connect(cancel, &QPushButton::clicked, this, &QDialog::reject);
    connect(deal, &QPushButton::clicked, this, &QDialog::accept);

    // The initial state, then the wiring, so setting the controls up does not run
    // refresh() against a half-built dialog: every setter below fires its signal.
    playing->setChecked(!current.spectator);
    watching->setChecked(current.spectator);
    humanName->setText(QString::fromStdString(current.human.name));
    structure181->setChecked(current.structure == GameStructure::S_181);
    structure818->setChecked(current.structure == GameStructure::S_818);
    foreheadAndHidden->setChecked(current.endWithForeheadAndHidden);
    allOnesForehead->setChecked(current.all1GamesAreForehead);
    speed->setValue(current.botSpeed);
    waitEachRound->setChecked(current.waitAfterEachRound);
    fixedDeal->setChecked(current.shuffleSeed.has_value());

    if(current.shuffleSeed)
        seed->setValue(static_cast<int>(*current.shuffleSeed % 1000000u));

    // From the config: a watched game may have six bots and a played one five. The
    // radio's handler does the same on every later change, but it is not connected
    // yet when this runs.
    applyOpponentRange(!current.spectator);
    opponents->setValue(static_cast<int>(current.bots.size()));

    const auto onChange = [this]
    {
        refresh();
    };

    connect(playing, &QRadioButton::toggled, this, [this](bool on)
    {
        applyOpponentRange(on);
        humanNameLabel->setEnabled(on);
        humanName->setEnabled(on);
        humanGender->setEnabled(on);
        refresh();
    });

    connect(humanName, &QLineEdit::textChanged, this, [this]
    {
        redrawYourName();
        refresh();
    });
    connect(humanGender, &QComboBox::currentIndexChanged, this, onChange);
    connect(opponents, &QSlider::valueChanged, this, [this]
    {
        rebuildOpponentRows();
        refresh();
    });
    connect(structure181, &QRadioButton::toggled, this, onChange);
    connect(foreheadAndHidden, &QCheckBox::toggled, this, onChange);
    connect(allOnesForehead, &QCheckBox::toggled, this, onChange);
    connect(speed, &QSlider::valueChanged, this, onChange);
    connect(waitEachRound, &QCheckBox::toggled, this, onChange);
    connect(fixedDeal, &QCheckBox::toggled, this, [this](bool on)
    {
        seed->setEnabled(on);
        refresh();
    });
    connect(seed, &QSpinBox::valueChanged, this, onChange);

    // Closing a section keeps what was set in it: Deal deals what the controls hold,
    // shown or not.
    connect(moreToggle, &QToolButton::clicked, this, [this, holdTechnicalRoom]
    {
        const bool open = flip(moreToggle);
        moreSection->setVisible(open);
        technicalToggle->setVisible(open);
        technicalSection->setVisible(open && isOpen(technicalToggle));
        holdTechnicalRoom(open);
        lineup->setVisible(!open);
        refresh();
    });
    connect(technicalToggle, &QToolButton::clicked, this, [this]
    {
        const bool open = flip(technicalToggle);
        technicalSection->setVisible(open);
        refresh();
    });

    moreSection->setVisible(moreOpen);
    lineup->setVisible(!moreOpen);
    technicalToggle->setVisible(moreOpen);
    technicalSection->setVisible(technicalOpen);
    holdTechnicalRoom(moreOpen);

    seed->setEnabled(fixedDeal->isChecked());
    humanNameLabel->setEnabled(!current.spectator);
    humanName->setEnabled(!current.spectator);
    humanGender->setEnabled(!current.spectator);

    rebuildOpponentRows();
    refresh();
}

newgame::Config NewGameDialog::config() const
{
    return current;
}

void NewGameDialog::applyOpponentRange(bool humanPlays)
{
    // A watched game has no human seat, so it needs two bots at minimum and may
    // have six; a played one already has the human, so one bot is enough and five
    // is the ceiling. The slider cannot reach an illegal value.
    opponents->setRange(humanPlays ? 1 : static_cast<int>(newgame::MinimumSeats),
                        static_cast<int>(newgame::MaximumSeats) - (humanPlays ? 1 : 0));
}

void NewGameDialog::rebuildOpponentRows()
{
    const int wanted = opponents->value();

    // Names and levels already typed survive, which is why this adds and removes
    // rows and does not rebuild them.
    while(std::cmp_greater(rows.size(), wanted))
    {
        Row row = rows.back();
        rows.pop_back();

        opponentRows->removeRow(row.number); // deletes the row's widgets
    }

    while(std::cmp_less(rows.size(), wanted))
    {
        const int index = static_cast<int>(rows.size());

        Row row;
        row.number = new QLabel(tr("%1.").arg(index + 1), this);

        row.name = new QLineEdit(this);
        row.name->setMaxLength(newgame::MaximumNameLength);
        row.name->setObjectName(QStringLiteral("botName%1").arg(index));

        // The opponent this seat had when the dialog opened, its gender and level,
        // from `initial` and not `current`, which refresh() rebuilds from the rows.
        // Its name is drawn afresh each time (playernames::draw()).
        const std::size_t seat = static_cast<std::size_t>(index);

        PlayerProfile profile;
        profile.gender = seat < initial.bots.size() ? initial.bots.at(seat).gender
                                                    : randomGender(random);

        row.gender = genderBox(this, profile.gender);
        row.gender->setObjectName(QStringLiteral("botGender%1").arg(index));

        row.level = new QComboBox(this);
        row.level->setObjectName(QStringLiteral("botLevel%1").arg(index));

        for(const newgame::BotLevel level : newgame::BotLevels)
        {
            row.level->addItem(newgame::nameOf(level));
            row.level->setItemData(row.level->count() - 1, newgame::tooltipFor(level),
                                   Qt::ToolTipRole);
        }

        // The level from the same seat of the same config as the gender. The index is
        // the enum's own value, which BotLevels is ordered by.
        row.level->setCurrentIndex(seat < initial.botLevels.size()
                                       ? static_cast<int>(initial.botLevels.at(seat))
                                       : static_cast<int>(defaultLevel(index)));

        // The name last, once the gender and the level it is drawn for are known.
        row.drawn = drawName(profile.gender, newgame::BotLevels[row.level->currentIndex()], seat);
        row.name->setText(row.drawn);

        // A new gender or level draws a new name to match, unless the row's name is
        // no longer the one drawn for it: a name typed in is the player's to keep.
        connect(row.name, &QLineEdit::textChanged, this, [this] { refresh(); });
        connect(row.gender, &QComboBox::currentIndexChanged, this, [this, seat]
        {
            redrawUntouched(seat);
            refresh();
        });
        connect(row.level, &QComboBox::currentIndexChanged, this, [this, seat]
        {
            redrawUntouched(seat);
            refresh();
        });

        QHBoxLayout* line = new QHBoxLayout;
        line->addWidget(row.name);
        line->addWidget(row.gender);
        line->addWidget(new QLabel(tr("plays"), this));
        line->addWidget(row.level);

        opponentRows->addRow(row.number, line);
        rows.push_back(row);
    }

    orderTabs();
}

void NewGameDialog::orderTabs()
{
    std::vector<QWidget*> order{ humanName, humanGender, moreToggle, playing, watching, opponents };

    for(const Row& row : rows)
        order.insert(order.end(), { row.name, row.gender, row.level });

    order.insert(order.end(),
                 { structure181, structure818, foreheadAndHidden, allOnesForehead, speed,
                   waitEachRound, technicalToggle, fixedDeal, seed, cancel, deal });

    for(std::size_t i = 1; i < order.size(); i++)
        QWidget::setTabOrder(order[i - 1], order[i]);
}

QString NewGameDialog::drawName(Gender gender, newgame::BotLevel level, std::size_t seat)
{
    // Every name at the table but this row's: yours while you play, and the other
    // rows as they now read. Read, or a drawn name could collide with "Ana " and raise a
    // duplicate error the player did not cause.
    QStringList taken;

    if(playing->isChecked())
        taken.push_back(readName(humanName->text()));

    for(std::size_t other = 0; other < rows.size(); other++)
        if(other != seat)
            taken.push_back(readName(rows[other].name->text()));

    return playernames::draw(avatars::Wearer{ gender, newgame::avatarStrategyOf(level) },
                             language::current(), playernames::catalogue(), taken,
                             static_cast<int>(seat) + 1, random);
}

void NewGameDialog::redrawUntouched(std::size_t seat)
{
    Row& row = rows.at(seat);

    if(readName(row.name->text()) != row.drawn)
        return;

    row.drawn = drawName(genderOf(row.gender), newgame::BotLevels[row.level->currentIndex()], seat);
    row.name->setText(row.drawn);
}

void NewGameDialog::paintEvent(QPaintEvent*)
{
    QPainter painter(this);
    const qreal ratio = devicePixelRatioF();

    // The room behind, as the language dialog and the menu page have it, and a sheet's
    // panel on it with its drop shadow.
    painter.drawPixmap(0, 0, theme.room(size(), ratio));

    const int inset = scaled(panelInset);
    const QRectF frame = QRectF(rect()).adjusted(inset, inset, -inset, -inset);
    const panel::Picture made = chrome.picture(frame.size(), theme.table, panel::State::Plain,
                                               ratio);

    if(!made.pixmap.isNull())
        painter.drawPixmap(devicepixels::snapped(painter, frame.topLeft() + made.offset),
                           made.pixmap);
}

void NewGameDialog::resizeEvent(QResizeEvent* event)
{
    QDialog::resizeEvent(event);

    // Only a dialog on screen moves: the first size is placed by Qt as it shows.
    if(!isVisible() || !event->oldSize().isValid())
        return;

    // The frame round the dialog, title bar included, grew with it by the same amount.
    const QSize grown = event->size() - event->oldSize();
    QRect frame = frameGeometry();
    frame.moveCenter(frame.center() - QPoint(grown.width() / 2, grown.height() / 2));

    move(onScreen(frame).topLeft());
}

void NewGameDialog::openAround(QPoint centre)
{
    around = centre;
}

void NewGameDialog::showEvent(QShowEvent* event)
{
    QDialog::showEvent(event);

    // Placed here, at the size it shows at, which the style settles only as it shows,
    // and before it is on the screen.
    if(!around || event->spontaneous())
        return;

    // Its frame is not known before it is up: its window's, from the same window
    // manager, title bar and borders.
    QMargins margins;
    if(const QWidget* window = parentWidget() != nullptr ? parentWidget()->window() : nullptr)
    {
        const QRect inner = window->geometry();
        const QRect outer = window->frameGeometry();
        margins = QMargins(inner.left() - outer.left(), inner.top() - outer.top(),
                           outer.right() - inner.right(), outer.bottom() - inner.bottom());
    }

    // A frameless window, full screen or under a tiling manager, has no title bar to
    // measure, but the dialog still gets one.
    if(margins.top() == 0)
        margins.setTop(titleBarRoom);

    QRect frame(QPoint(), size().grownBy(margins));
    frame.moveCenter(*around);

    // The inside's place, not the frame's: before it is up, an X11 window manager puts
    // the inside where the frame was asked for, a title bar too high.
    setGeometry(onScreen(frame).marginsRemoved(margins));
    around.reset();
}

QRect NewGameDialog::onScreen(QRect frame) const
{
    const QScreen* where = QGuiApplication::screenAt(frame.center());
    if(where == nullptr)
        where = screen();
    if(where == nullptr)
        return frame;

    const QRect room = where->availableGeometry();

    // The top and left win on a screen too small for the dialog, so its title bar
    // stays in reach to move it.
    if(frame.bottom() > room.bottom())
        frame.moveBottom(room.bottom());
    if(frame.right() > room.right())
        frame.moveRight(room.right());
    if(frame.top() < room.top())
        frame.moveTop(room.top());
    if(frame.left() < room.left())
        frame.moveLeft(room.left());

    return frame;
}

int NewGameDialog::scaled(int pixels) const
{
    return static_cast<int>(std::lround(pixels * scale));
}

void NewGameDialog::redrawYourName()
{
    if(!playing->isChecked())
        return;

    const QString yours = readName(humanName->text());

    for(std::size_t seat = 0; seat < rows.size(); seat++)
        if(readName(rows[seat].name->text()).compare(yours, Qt::CaseInsensitive) == 0)
            redrawUntouched(seat);
}

void NewGameDialog::refresh()
{
    current.spectator = watching->isChecked();

    // Names are stored as read. The line edits keep what was typed: writing the read text back
    // would eat a space as it is typed.
    current.human = PlayerProfile{ readName(humanName->text()).toStdString(),
                                   genderOf(humanGender) };

    current.bots.clear();
    current.botLevels.clear();

    for(const Row& row : rows)
    {
        current.bots.push_back(PlayerProfile{ readName(row.name->text()).toStdString(),
                                              genderOf(row.gender) });
        current.botLevels.push_back(newgame::BotLevels[row.level->currentIndex()]);
    }

    current.structure = structure181->isChecked() ? GameStructure::S_181 : GameStructure::S_818;
    current.endWithForeheadAndHidden = foreheadAndHidden->isChecked();
    current.all1GamesAreForehead = allOnesForehead->isChecked();
    current.botSpeed = speed->value();
    current.waitAfterEachRound = waitEachRound->isChecked();
    current.shuffleSeed =
        fixedDeal->isChecked()
            ? std::optional<std::uint32_t>(static_cast<std::uint32_t>(seed->value()))
            : std::nullopt;

    opponentsHint->setText(tr("(%1-%2 at the table)")
                               .arg(QString::number(newgame::MinimumSeats),
                                    QString::number(newgame::MaximumSeats)));

    current.moreOptions = isOpen(moreToggle);
    current.technicalOptions = isOpen(technicalToggle);

    summary->setText(newgame::summaryText(current));
    lineup->setText(newgame::lineupText(current));

    // Marked and disabled, not reported after the fact: the message names the
    // offending value, and Deal cannot be pressed while one stands.
    const std::optional<QString> wrong = newgame::firstError(current);
    error->setText(wrong.value_or(QString()));

    // Hidden while empty, or it keeps a gap above Deal for no message.
    error->setVisible(wrong.has_value());
    deal->setEnabled(!wrong.has_value());
}
