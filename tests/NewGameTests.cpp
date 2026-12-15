#include <catch2/catch_test_macros.hpp>

#include "GameFixtures.h"
#include "RomanianTranslation.h"
#include "WindowDriving.h"

#include "paint/Avatars.h"
#include "paint/Theme.h"
#include "ui/LanguageDialog.h"
#include "ui/NewGameDialog.h"
#include "ui/PlayerNames.h"

#include <romanian_whist/AiMoveProvider.h>
#include <romanian_whist/GameEngine.h>
#include <romanian_whist/IGameObserver.h>
#include <romanian_whist/IMoveProvider.h>
#include <romanian_whist/RoundType.h>
#include <romanian_whist/strategies/CyborgStrategy.h>
#include <romanian_whist/strategies/FirstCardStrategy.h>
#include <romanian_whist/strategies/ReckonerStrategy.h>
#include <romanian_whist/strategies/reckoner/ReckonerKnobs.h>

#include <QComboBox>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QRadioButton>
#include <QRegularExpression>
#include <QScreen>
#include <QSlider>
#include <QSpinBox>
#include <QStyle>
#include <QStyleOptionSlider>
#include <QToolButton>

#include <iterator>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <utility>
#include <vector>

using namespace romanian_whist;
using driving::requireChild;

// The part with a right answer is tested without a window, and the window after it. The dialog's
// answers reach GameEngine::start(), which throws five different ways by name, and each of those
// would be a crash on the GUI thread rather than a message.
namespace
{
// The opponents' names, as the cases below compare them.
QStringList namesOf(const std::vector<PlayerProfile>& players)
{
    QStringList names;

    for(const PlayerProfile& player : players)
        names.push_back(QString::fromStdString(player.name));

    return names;
}

// Opponents with these names, every one Male: the cases that use it are about
// names, not genders.
std::vector<PlayerProfile> named(const QStringList& names)
{
    std::vector<PlayerProfile> players;

    for(const QString& name : names)
        players.push_back(PlayerProfile{ name.toStdString(), Gender::Male });

    return players;
}

// Whether bot `i`'s name is one the list gives a bot of its gender and level, in the app's
// language: one of its strategy's own names, or an ordinary one (which it gets when its strategy
// has none, or none free).
bool drawnFor(const newgame::Config& config, std::size_t i)
{
    const PlayerProfile& bot = config.bots.at(i);
    const QString name = QString::fromStdString(bot.name);
    const std::string strategy = newgame::avatarStrategyOf(config.botLevels.at(i));

    for(const playernames::Name& entry : playernames::catalogue())
        if(entry.name == name && (entry.strategy.empty() || entry.strategy == strategy)
           && playernames::suits(entry, bot.gender, language::current()))
            return true;

    return false;
}

// The app's language for one case's lifetime, then English again: Catch2 runs the
// cases in a random order, and English is what every other case expects.
struct RunningIn
{
    explicit RunningIn(language::Language language) { language::setCurrent(language); }
    ~RunningIn() { language::setCurrent(language::Language::English); }
};

newgame::Config playingConfig(int opponents = 3)
{
    newgame::Config config;
    config.human = PlayerProfile{ "Dan", Gender::Male };

    static const char* names[] = { "Ana", "Bogdan", "Cristina", "Elena", "Florin", "Gabi" };
    REQUIRE(opponents <= static_cast<int>(std::size(names)));

    for(int i = 0; i < opponents; i++)
    {
        config.bots.push_back(PlayerProfile{ names[i], Gender::Male });
        config.botLevels.push_back(newgame::BotLevel::LowRisk);
    }

    // Not waiting after a round, so the estimates below count each round's dwell; the cases
    // about waiting turn it on.
    config.waitAfterEachRound = false;

    return config;
}

newgame::Config watchingConfig(int bots = 4)
{
    newgame::Config config = playingConfig(bots);
    config.spectator = true;
    return config;
}

// Fills the human's seat the way GameController::start() does, so a setup built for a player can be
// handed to a real engine. Not a SeatProvider, because there is no QtMoveProvider here to forward
// to; only the engine's null check is under test.
class NullProvider : public IMoveProvider
{
public:
    unsigned int makeBet(const BetContext&) override { return 0; }
    std::optional<std::size_t> playCard(const PlayContext&) override { return 0; }
};

// Every bid and every card of a game, in the order the engine took them - what a
// replay has to match, and what equal standings alone do not prove.
class PlayRecorder : public IGameObserver
{
public:
    std::string log;

    void onBetPlaced(const GameEngine&, Seat seat, unsigned int bet) override
    {
        log += "b" + std::to_string(seat.index) + ":" + std::to_string(bet) + " ";
    }

    void onCardPlayed(const GameEngine&, Seat seat, const Card& card) override
    {
        log += "c" + std::to_string(seat.index) + ":" + card.toString() + " ";
    }
};

// Starts an engine on a deal as GameController::runGame() does: observers first, then the setup. A
// Reckoner or Cyborg strategy never registered as an observer throws std::logic_error from its
// first decision, on the game thread, so every site goes through this, even those that need none.
void startWith(GameEngine& engine, GameDeal deal)
{
    for(IGameObserver* observer : deal.observers)
        engine.addObserver(observer);

    // The setup's providers move into the engine here, so the deal this function destroys on its
    // way out holds nothing the engine is using.
    engine.start(std::move(deal.setup));
}
}

TEST_CASE("The round and trick counts are the engine's own schedule", "[new-game]")
{
    // What matters is not the arithmetic but that it agrees with the engine, which is why this
    // case builds a real game of each structure and asks it.
    for(const GameStructure structure : { GameStructure::S_181, GameStructure::S_818 })
    {
        for(int opponents = 1; opponents <= 5; opponents++)
        {
            for(const bool appended : { true, false })
            {
                newgame::Config config = playingConfig(opponents);
                config.structure = structure;
                config.endWithForeheadAndHidden = appended;

                GameDeal deal = newgame::buildDeal(config);
                deal.setup.seats.at(0).moveProvider = std::make_unique<NullProvider>();

                GameEngine engine;
                startWith(engine, std::move(deal));

                unsigned int tricks = 0;

                for(unsigned int i = 0; i < engine.getRoundCount(); i++)
                    tricks += engine.getRound(i).getTrickCount();

                INFO((structure == GameStructure::S_818 ? "8-1-8" : "1-8-1")
                     << ", opponents " << opponents << ", appended " << appended);
                REQUIRE(newgame::roundCount(config) == engine.getRoundCount());
                REQUIRE(newgame::trickCount(config) == tricks);
            }
        }
    }
}

TEST_CASE("The structure and the forehead rule do not change the round count", "[new-game]")
{
    // S_818 deals its blocks in another order, and all1GamesAreForehead retypes rounds, so
    // neither adds any and the formula names neither: a roundCount() that consulted either would
    // pass with the defaults and fail here.
    newgame::Config config = playingConfig();

    const unsigned int base = newgame::roundCount(config);

    config.structure = GameStructure::S_818;
    REQUIRE(newgame::roundCount(config) == base);

    config.all1GamesAreForehead = true;
    REQUIRE(newgame::roundCount(config) == base);

    // And the one flag that does change it, so this case cannot pass by the function ignoring its
    // argument altogether.
    config.endWithForeheadAndHidden = false;
    REQUIRE(newgame::roundCount(config) == base - 2);
}

TEST_CASE("A watched game counts no seat for the human", "[new-game]")
{
    newgame::Config config = watchingConfig(4);

    REQUIRE(newgame::seatCount(config) == 4);
    REQUIRE(newgame::roundCount(config) == 3 * 4 + 12 + 2);

    config.spectator = false;
    REQUIRE(newgame::seatCount(config) == 5);
}

TEST_CASE("The human is seat 0, and only when there is one", "[new-game]")
{
    // seatlayout puts seat 0 at the bottom when humanSeat is -1, so a client that dropped the human
    // entirely would still draw the same table and look correct. The seat is asserted outright
    // instead.
    const newgame::Config playing = playingConfig();

    REQUIRE(newgame::humanSeatOf(playing).has_value());
    REQUIRE(newgame::humanSeatOf(playing)->index == 0);

    REQUIRE_FALSE(newgame::humanSeatOf(watchingConfig()).has_value());
}

TEST_CASE("buildDeal() leaves the human's provider null and no other", "[new-game]")
{
    // GameController::start() fills the one null seat by the index humanSeatOf() returns: past the
    // table that throws std::out_of_range on the GUI thread, and on a bot's seat it would give the
    // human that seat. Any other null seat makes GameEngine::start() throw, naming the seat.
    const newgame::Config config = playingConfig(3);
    const GameSetup setup = newgame::buildDeal(config).setup;

    REQUIRE(setup.seats.size() == 4);
    REQUIRE(setup.seats.at(0).name == "Dan");
    REQUIRE(setup.seats.at(0).moveProvider == nullptr);

    for(std::size_t i = 1; i < setup.seats.size(); i++)
    {
        INFO("seat " << i << " (" << setup.seats.at(i).name << ")");
        REQUIRE(setup.seats.at(i).moveProvider != nullptr);
    }

    // The index the controller will use, against the setup it will use it on.
    REQUIRE(newgame::humanSeatOf(config)->index < setup.seats.size());
}

TEST_CASE("A watched game leaves no seat for the controller to fill", "[new-game]")
{
    // The spectator half, asserted separately: a buildDeal() that always left seat 0 null would
    // pass the player cases and then hand GameEngine::start() a null seat in a game with no
    // provider to fill it.
    GameDeal deal = newgame::buildDeal(watchingConfig(4));

    REQUIRE(deal.setup.seats.size() == 4);

    for(const SeatSetup& seat : deal.setup.seats)
    {
        INFO("seat " << seat.name);
        REQUIRE(seat.moveProvider != nullptr);
    }

    // Straight into a real engine with nothing added, which is exactly what
    // MainWindow does for a watched game.
    GameEngine engine;
    REQUIRE_NOTHROW(startWith(engine, std::move(deal)));
}

TEST_CASE("The deal carries a profile per seat in seat order", "[new-game]")
{
    // Seat i is profile i, which is all GameBridge has to go on when it stamps a gender onto each
    // seat: nothing matches them by name afterwards. So the two lists come out of buildDeal() side
    // by side, with the human first.
    SECTION("a seated game")
    {
        newgame::Config config = playingConfig(3);
        config.human.gender = Gender::Female;
        config.bots[1].gender = Gender::Female;

        const GameDeal deal = newgame::buildDeal(config);

        REQUIRE(deal.profiles.size() == deal.setup.seats.size());
        REQUIRE(deal.profiles.at(0).name == config.human.name);
        REQUIRE(deal.profiles.at(0).gender == config.human.gender);

        for(std::size_t seat = 0; seat < deal.setup.seats.size(); seat++)
            REQUIRE(deal.profiles.at(seat).name == deal.setup.seats.at(seat).name);

        // Name and gender as the config has them; the avatar is the deal's own.
        for(std::size_t bot = 0; bot < config.bots.size(); bot++)
        {
            REQUIRE(deal.profiles.at(bot + 1).name == config.bots.at(bot).name);
            REQUIRE(deal.profiles.at(bot + 1).gender == config.bots.at(bot).gender);
        }
    }

    SECTION("a watched game, where bot i is seat i")
    {
        newgame::Config config = watchingConfig(4);
        config.bots[0].gender = Gender::Female;

        const GameDeal deal = newgame::buildDeal(config);

        REQUIRE(deal.profiles.size() == config.bots.size());

        for(std::size_t bot = 0; bot < config.bots.size(); bot++)
        {
            REQUIRE(deal.profiles.at(bot).name == config.bots.at(bot).name);
            REQUIRE(deal.profiles.at(bot).gender == config.bots.at(bot).gender);
        }
    }
}

TEST_CASE("Every seat of a dealt game wears a face of its own gender", "[new-game]")
{
    // A face is chosen as the game is dealt, at random (avatars::assign()): New Game's settings
    // carry no face, the deal does.
    newgame::Config config = newgame::defaults();

    REQUIRE(config.human.avatar.empty());
    for(const PlayerProfile& bot : config.bots)
        REQUIRE(bot.avatar.empty());

    // Two men and two women, you among the men, pinned because the defaults' bots are a man or a
    // woman at random. The catalogue has faces enough of each gender for this table, so no two
    // seats share one.
    config.human.gender = Gender::Male;
    config.bots.at(0).gender = Gender::Female;
    config.bots.at(1).gender = Gender::Male;
    config.bots.at(2).gender = Gender::Female;
    for(int deal = 0; deal < 20; deal++)
    {
        const GameDeal dealt = newgame::buildDeal(config);
        std::set<std::string> faces;

        // You at seat 0, with no strategy; then the bots with their levels'.
        const std::vector<avatars::Wearer> seated = newgame::wearersOf(config);

        for(std::size_t seat = 0; seat < dealt.profiles.size(); seat++)
        {
            const PlayerProfile& profile = dealt.profiles[seat];

            INFO("deal " << deal << ", " << profile.name << " wears " << profile.avatar);

            const avatars::Avatar* avatar = avatars::find(profile.avatar);
            REQUIRE(avatar != nullptr);
            REQUIRE(avatars::suits(*avatar, profile.gender));

            // Its strategy's own face, or an ordinary one - never another's.
            REQUIRE((avatar->strategy.empty() || avatar->strategy == seated.at(seat).strategy));

            faces.insert(profile.avatar);
        }

        REQUIRE(faces.size() == dealt.profiles.size());
    }
}

TEST_CASE("Each level has its own name in the avatar catalogue", "[new-game]")
{
    // An avatar dedicated to a strategy names it by these (avatars.json's "strategy"). Each
    // Reckoner preset is a strategy of its own, so no two levels may share a name.
    std::set<std::string> names;

    for(const newgame::BotLevel level : newgame::BotLevels)
    {
        const std::string name = newgame::avatarStrategyOf(level);

        INFO("level " << newgame::nameOf(level).toStdString());
        REQUIRE_FALSE(name.empty());
        REQUIRE(names.insert(name).second);
    }

    REQUIRE(std::string(newgame::avatarStrategyOf(newgame::BotLevel::Cyborg)) == "cyborg");
    REQUIRE(std::string(newgame::avatarStrategyOf(newgame::BotLevel::ReckonerAlpha))
            == "reckoner-alpha");
}

TEST_CASE("The avatar rule sees every seat's gender and strategy in seat order", "[new-game]")
{
    // What buildDeal() hands avatars::assign(): you first with no strategy, so no
    // bot's dedicated face is ever yours; then each bot with its level's.
    newgame::Config config = playingConfig(3);
    config.human.gender = Gender::Female;
    config.bots[1].gender = Gender::Female;
    config.botLevels = { newgame::BotLevel::Cyborg, newgame::BotLevel::ReckonerBeta,
                         newgame::BotLevel::Random };

    const std::vector<avatars::Wearer> seated = newgame::wearersOf(config);

    REQUIRE(seated.size() == 4);
    REQUIRE(seated[0].gender == Gender::Female);
    REQUIRE(seated[0].strategy.empty());
    REQUIRE(seated[1].gender == Gender::Male);
    REQUIRE(seated[1].strategy == "cyborg");
    REQUIRE(seated[2].gender == Gender::Female);
    REQUIRE(seated[2].strategy == "reckoner-beta");
    REQUIRE(seated[3].strategy == "random");

    // Watching, bot i is seat i.
    config.spectator = true;
    const std::vector<avatars::Wearer> watched = newgame::wearersOf(config);

    REQUIRE(watched.size() == 3);
    REQUIRE(watched[0].strategy == "cyborg");
}

TEST_CASE("A Cyborg bot wears a cyborg face and nobody else does", "[new-game]")
{
    // The cyborg art (avatars.json, "strategy": "cyborg"), for men and for women: dealt from New
    // Game, a Cyborg of either gender wears one, and the other bots and you never do.
    newgame::Config config = playingConfig(4);
    config.bots[0].gender = Gender::Male;
    config.bots[2].gender = Gender::Female;
    config.botLevels = { newgame::BotLevel::Cyborg, newgame::BotLevel::LowRisk,
                         newgame::BotLevel::Cyborg, newgame::BotLevel::Ducking };

    for(int deal = 0; deal < 20; deal++)
    {
        const GameDeal dealt = newgame::buildDeal(config);

        for(std::size_t seat = 0; seat < dealt.profiles.size(); seat++)
        {
            const avatars::Avatar* avatar = avatars::find(dealt.profiles[seat].avatar);
            REQUIRE(avatar != nullptr);

            const bool cyborg = seat == 1 || seat == 3;

            INFO("deal " << deal << ", seat " << seat << " wears " << avatar->id);
            REQUIRE((avatar->strategy == "cyborg") == cyborg);
            REQUIRE(avatars::suits(*avatar, dealt.profiles[seat].gender));
        }
    }
}

TEST_CASE("A fixed deal deals the same faces every time", "[new-game]")
{
    // The screenshot tool deals fixed games, and its pictures must come out the same twice, so a
    // rendering change can be reviewed as a diff.
    newgame::Config config = newgame::defaults();
    config.shuffleSeed = 42u;

    const auto faces = [&]
    {
        std::vector<std::string> worn;

        for(const PlayerProfile& profile : newgame::buildDeal(config).profiles)
            worn.push_back(profile.avatar);

        return worn;
    };

    REQUIRE(faces() == faces());
}

TEST_CASE("A setup the dialog would produce is one the engine accepts", "[new-game]")
{
    // At both ends of the clamp. GameEngine::start() throws five ways by name (already started,
    // seat count out of range, an empty name, a null provider, a duplicate name), and each would
    // reach the GUI thread as an exception rather than a message.
    for(int opponents = 1; opponents <= 5; opponents++)
    {
        newgame::Config config = playingConfig(opponents);

        INFO("opponents " << opponents);
        REQUIRE_FALSE(newgame::firstError(config).has_value());

        GameDeal deal = newgame::buildDeal(config);
        deal.setup.seats.at(0).moveProvider = std::make_unique<NullProvider>();

        GameEngine engine;
        REQUIRE_NOTHROW(startWith(engine, std::move(deal)));
    }
}

TEST_CASE("A seated game from the dialog reaches game over", "[new-game]")
{
    // A bot fills the human's seat, so this asks only whether the schedule completes from this
    // dialog's setup, including the last two rounds, a Forehead and a Hidden one, where a hand
    // driven from snapshots stops working: the snapshot's hand is empty in a blind round.
    for(int opponents = 1; opponents <= 5; opponents++)
    {
        newgame::Config config = playingConfig(opponents);
        config.shuffleSeed = 42u;

        GameDeal deal = newgame::buildDeal(config);

        // Exactly the seat humanSeatOf() names, and it is null - which is the
        // agreement start() relies on and indexes with .at().
        const std::size_t seat = newgame::humanSeatOf(config)->index;
        REQUIRE(deal.setup.seats.at(seat).moveProvider == nullptr);

        deal.setup.seats.at(seat).moveProvider =
            std::make_unique<AiMoveProvider>(std::make_unique<FirstCardStrategy>());

        GameEngine engine;
        startWith(engine, std::move(deal));
        engine.run();

        INFO("opponents " << opponents);
        REQUIRE(engine.getStatus() == GameStatus::Finished);
        REQUIRE(engine.getCurrentRoundIndex() == newgame::roundCount(config) - 1);

        // The schedule really did end with the appended pair, so the loop above
        // cannot pass by never reaching them.
        REQUIRE(engine.getRound(newgame::roundCount(config) - 2).getRoundType()
                == RoundType::Forehead);
        REQUIRE(engine.getRound(newgame::roundCount(config) - 1).getRoundType()
                == RoundType::Hidden);
    }
}

TEST_CASE("A name the engine would reject disables Deal first", "[new-game]")
{
    newgame::Config config = playingConfig();
    REQUIRE_FALSE(newgame::firstError(config).has_value());

    SECTION("an empty name")
    {
        config.bots[1].name = "";
        REQUIRE(newgame::firstError(config).has_value());
    }

    SECTION("a name of nothing but spaces")
    {
        // Accepted by the engine and empty to a reader, which is why the check trims.
        config.human.name = "   ";
        REQUIRE(newgame::firstError(config).has_value());
    }

    SECTION("a duplicate differing only in spaces")
    {
        // One name on a scoreboard, and two to the engine, which compares byte for byte.
        config.human.name = "Ana";
        config.bots[0].name = "Ana ";
        REQUIRE(newgame::firstError(config).has_value());

        config.human.name = "Dan";
        config.bots[0].name = " Ana";
        config.bots[1].name = "Ana  ";
        REQUIRE(newgame::firstError(config).has_value());

        config.bots[0].name = "Ana Maria";
        config.bots[1].name = "Ana  Maria";
        REQUIRE(newgame::firstError(config).has_value());
    }

    SECTION("a duplicate in two forms of one letter")
    {
        // "Ană", with the breve in the letter and as a combining mark after an a: one name to a
        // reader.
        config.human.name = "An\xC4\x83";
        config.bots[0].name = "Ana\xCC\x86";
        REQUIRE(newgame::firstError(config).has_value());
    }

    SECTION("a name at the cap with spaces around it")
    {
        config.human.name = " " + std::string(newgame::MaximumNameLength, 'x') + " ";
        REQUIRE_FALSE(newgame::firstError(config).has_value());
    }

    SECTION("a duplicate, byte for byte")
    {
        config.bots[1].name = config.bots[0].name;
        REQUIRE(newgame::firstError(config).has_value());
    }

    SECTION("a duplicate differing only in case")
    {
        // Stricter than the engine on purpose: GameEngine::start() compares byte for byte and would
        // accept this, but two seats reading Ana and ana share nothing there and everything on a
        // scoreboard.
        config.bots[1].name = QString::fromStdString(config.bots[0].name).toUpper().toStdString();
        REQUIRE(newgame::firstError(config).has_value());
    }

    SECTION("the human colliding with a bot")
    {
        config.human.name = config.bots[2].name;
        REQUIRE(newgame::firstError(config).has_value());
    }

    SECTION("a name past the cap")
    {
        config.human.name = std::string(newgame::MaximumNameLength + 1, 'x');
        REQUIRE(newgame::firstError(config).has_value());
    }
}

TEST_CASE("buildDeal() deals every name as it reads", "[new-game]")
{
    // A Config built by hand reaches buildDeal() without the dialog's reading of its names.
    newgame::Config config = playingConfig();
    config.human.name = "  Dan ";
    config.bots[0].name = " " + std::string(newgame::MaximumNameLength, 'x') + " ";
    config.bots[1].name = "Ana   Maria";
    config.bots[2].name = "Ana\xCC\x86";

    const std::vector<std::string> read = { "Dan", std::string(newgame::MaximumNameLength, 'x'),
                                            "Ana Maria", "An\xC4\x83" };

    const GameDeal deal = newgame::buildDeal(config);

    REQUIRE(deal.setup.seats.size() == read.size());
    REQUIRE(deal.profiles.size() == read.size());

    for(std::size_t seat = 0; seat < read.size(); seat++)
    {
        INFO("seat " << seat);
        REQUIRE(deal.setup.seats[seat].name == read[seat]);
        REQUIRE(deal.profiles[seat].name == read[seat]);
    }
}

TEST_CASE("A table too small or too large is refused", "[new-game]")
{
    // Unreachable through the slider, which is clamped - and worth checking
    // anyway, because buildDeal() and firstError() are callable without one and
    // the engine's own range check is a throw rather than a message.
    newgame::Config tooSmall = playingConfig(0);
    REQUIRE(newgame::firstError(tooSmall).has_value());

    newgame::Config tooLarge = playingConfig(5);
    tooLarge.bots.push_back(PlayerProfile{ "Gheorghe", Gender::Male });
    tooLarge.botLevels.push_back(newgame::BotLevel::Ducking);
    REQUIRE(newgame::seatCount(tooLarge) == 7);
    REQUIRE(newgame::firstError(tooLarge).has_value());
}

TEST_CASE("The bot-speed slider runs from slow to instant", "[new-game]")
{
    const Pacing slowest = newgame::pacingFor(newgame::SlowestSpeed);
    const Pacing fastest = newgame::pacingFor(newgame::FastestSpeed);

    REQUIRE(slowest.beat > fastest.beat);
    REQUIRE(slowest.trickDwell > fastest.trickDwell);
    REQUIRE(fastest.beat == std::chrono::milliseconds(0));

    // The middle position is Pacing{}, so a player who touches nothing gets its defaults, and those
    // three numbers live in exactly one place.
    const Pacing middle = newgame::pacingFor(newgame::DefaultSpeed);
    const Pacing defaults;

    REQUIRE(middle.beat == defaults.beat);
    REQUIRE(middle.spectatorBeat == defaults.spectatorBeat);
    REQUIRE(middle.trickDwell == defaults.trickDwell);

    // Monotonic across every position, not only at the ends.
    for(int i = newgame::SlowestSpeed; i < newgame::FastestSpeed; i++)
    {
        INFO("position " << i);
        REQUIRE(newgame::pacingFor(i).beat >= newgame::pacingFor(i + 1).beat);
    }

    // Out of range is clamped rather than indexing off the table.
    REQUIRE(newgame::pacingFor(-5).beat == slowest.beat);
    REQUIRE(newgame::pacingFor(99).beat == fastest.beat);
}

TEST_CASE("The summary line names the round count it computed", "[new-game]")
{
    // The live line: its minutes are a rule of thumb and not worth an assertion, but its count is
    // roundCount()'s, which is pinned against a real engine, so this catches the two ways the label
    // goes wrong without looking wrong: coming back empty, and not being built from roundCount().
    newgame::Config config = playingConfig(3);

    REQUIRE(newgame::summaryText(config).contains(QString::number(newgame::roundCount(config))));

    // It moves with the thing it reports, so it cannot be a fixed string that happens to contain
    // the right number.
    config.endWithForeheadAndHidden = false;
    REQUIRE(newgame::summaryText(config).contains(QString::number(newgame::roundCount(config))));

    // And a watched game at the instant end of the slider, with no wait after a round -
    // the one estimate that rounds to nothing - still says something, rather than
    // promising a game of about zero minutes.
    config = watchingConfig();
    config.botSpeed = newgame::FastestSpeed;
    REQUIRE(newgame::estimatedMinutes(config) == 0);
    REQUIRE_FALSE(newgame::summaryText(config).isEmpty());
    REQUIRE(newgame::summaryText(config).contains(QString::number(newgame::roundCount(config))));
    REQUIRE_FALSE(newgame::summaryText(config).contains(QStringLiteral("minute")));

    // Not "26 round(s)": the parenthesised plural only resolves through a translator, so an
    // untranslated build would print it verbatim.
    REQUIRE_FALSE(newgame::summaryText(config).contains(QStringLiteral("(s)")));
}

// With a person at the table their own pace is most of a game: about 30 minutes for two players and
// 5 more for each player added, with the bots at the default speed. The bots' pace alone would come
// to a few minutes.
TEST_CASE("A game you play in is about 30 minutes for two and 5 more a player", "[new-game]")
{
    for(int opponents = 1; opponents <= 5; opponents++)
    {
        newgame::Config config = playingConfig(opponents);
        config.botSpeed = newgame::DefaultSpeed;

        const int expected = 30 + 5 * (opponents - 1);

        INFO(opponents << " opponents");
        REQUIRE(newgame::estimatedMinutes(config) == expected);
        REQUIRE(newgame::summaryText(config).contains(
            QStringLiteral("about %1 minutes").arg(expected)));
    }
}

// The bots wait before every card and after every trick, and the slider sets how long. What a speed
// adds or takes off is what the bots then wait more or less than at the default, so the more bots,
// the wider the spread.
TEST_CASE("A game you play in is longer with slower bots", "[new-game]")
{
    for(int opponents = 1; opponents <= 5; opponents++)
    {
        newgame::Config config = playingConfig(opponents);

        INFO(opponents << " opponents");

        for(int speed = newgame::SlowestSpeed; speed < newgame::FastestSpeed; speed++)
        {
            config.botSpeed = speed;
            const int slower = newgame::estimatedMinutes(config);

            config.botSpeed = speed + 1;

            INFO("bot speed " << speed);
            REQUIRE(slower >= newgame::estimatedMinutes(config));
        }

        config.botSpeed = newgame::DefaultSpeed;
        const int measured = newgame::estimatedMinutes(config);

        config.botSpeed = newgame::SlowestSpeed;
        REQUIRE(newgame::estimatedMinutes(config) > measured);

        config.botSpeed = newgame::FastestSpeed;
        REQUIRE(newgame::estimatedMinutes(config) < measured);
    }

    // Worked out by hand from the schedule: 32 rounds and 116 tricks for six players, a beat of 700
    // ms and a dwell of 1.2 s at the default, twice that at the slowest and nothing at Instant. The
    // bots wait about 12 minutes at the default, so 62 at the slowest and 38 at Instant.
    newgame::Config six = playingConfig(5);

    six.botSpeed = newgame::SlowestSpeed;
    REQUIRE(newgame::estimatedMinutes(six) == 62);

    six.botSpeed = newgame::FastestSpeed;
    REQUIRE(newgame::estimatedMinutes(six) == 38);

    // And two players, with one bot, move least: 33 and 27.
    newgame::Config two = playingConfig(1);

    two.botSpeed = newgame::SlowestSpeed;
    REQUIRE(newgame::estimatedMinutes(two) == 33);

    two.botSpeed = newgame::FastestSpeed;
    REQUIRE(newgame::estimatedMinutes(two) == 27);
}

// Waiting after each round holds the result until you go on, so there is no dwell there. By hand,
// six players at the default: 772 beats of 700 ms and 116 trick dwells of 1.2 s are 679.6 s, so 61
// minutes at the slowest and 39 at Instant, against 62 and 38 with the round dwells.
TEST_CASE("Waiting after each round leaves the round's dwell out of the estimate", "[new-game]")
{
    newgame::Config six = playingConfig(5);
    six.waitAfterEachRound = true;

    six.botSpeed = newgame::DefaultSpeed;
    REQUIRE(newgame::estimatedMinutes(six) == 50);

    six.botSpeed = newgame::SlowestSpeed;
    REQUIRE(newgame::estimatedMinutes(six) == 61);

    six.botSpeed = newgame::FastestSpeed;
    REQUIRE(newgame::estimatedMinutes(six) == 39);
}

// By hand, six players in 8-1-8, waiting after each round: 32 rounds and 158 tricks are 982 beats
// of 700 ms and 158 dwells of 1.2 s, 877 s at the default. The bots wait twice that at the slowest
// and nothing at Instant, about 15 minutes either way.
TEST_CASE("A game you play in counts the tricks of an 8-1-8 game", "[new-game]")
{
    newgame::Config six = playingConfig(5);
    six.structure = GameStructure::S_818;
    six.waitAfterEachRound = true;

    six.botSpeed = newgame::DefaultSpeed;
    REQUIRE(newgame::estimatedMinutes(six) == 50);

    six.botSpeed = newgame::SlowestSpeed;
    REQUIRE(newgame::estimatedMinutes(six) == 65);

    six.botSpeed = newgame::FastestSpeed;
    REQUIRE(newgame::estimatedMinutes(six) == 35);
}

TEST_CASE("A watched game's estimate follows the bot speed", "[new-game]")
{
    newgame::Config config = watchingConfig(5);

    // Never longer at a faster position, and nothing at the instant end.
    for(int speed = newgame::SlowestSpeed; speed < newgame::FastestSpeed; speed++)
    {
        config.botSpeed = speed;
        const int slower = newgame::estimatedMinutes(config);

        config.botSpeed = speed + 1;

        INFO("bot speed " << speed);
        REQUIRE(slower >= newgame::estimatedMinutes(config));
    }

    config.botSpeed = newgame::SlowestSpeed;
    REQUIRE(newgame::estimatedMinutes(config) > 0);

    config.botSpeed = newgame::FastestSpeed;
    REQUIRE(newgame::estimatedMinutes(config) == 0);

    // Well under the game a person plays in: the bots alone are quick.
    config.botSpeed = newgame::DefaultSpeed;
    REQUIRE(newgame::estimatedMinutes(config) < newgame::estimatedMinutes(playingConfig(5)));
}

// Against whole games timed at each speed, from two bots to six: 5.6, 7.3, 9.2, 11.3 and 13.6
// minutes at the slowest, and 1.4, 1.8, 2.3, 2.8 and 3.4 one step short of Instant.
TEST_CASE("A watched game's estimate is the time the game takes", "[new-game]")
{
    static constexpr int minutes[][5] = {
        { 6, 7, 9, 11, 14 }, { 4, 5, 7, 8, 10 }, { 3, 4, 5, 6, 7 },
        { 1, 2, 2, 3, 3 },   { 0, 0, 0, 0, 0 },
    };

    for(int speed = newgame::SlowestSpeed; speed <= newgame::FastestSpeed; speed++)
    {
        for(int bots = 2; bots <= 6; bots++)
        {
            newgame::Config config = watchingConfig(bots);
            config.botSpeed = speed;

            INFO(bots << " bots at speed " << speed);
            REQUIRE(newgame::estimatedMinutes(config) == minutes[speed][bots - 2]);
        }
    }
}

// 8-1-8 has the same rounds but two blocks of eight cards, so 17 tricks a seat against 10.
TEST_CASE("A watched game's estimate counts the tricks of an 8-1-8 game", "[new-game]")
{
    static constexpr int minutes[][5] = {
        { 6, 9, 11, 14, 17 }, { 5, 6, 8, 11, 13 }, { 3, 4, 6, 7, 9 },
        { 2, 2, 3, 4, 4 },    { 0, 0, 0, 0, 0 },
    };

    for(int speed = newgame::SlowestSpeed; speed <= newgame::FastestSpeed; speed++)
    {
        for(int bots = 2; bots <= 6; bots++)
        {
            newgame::Config config = watchingConfig(bots);
            config.structure = GameStructure::S_818;
            config.botSpeed = speed;

            INFO(bots << " bots at speed " << speed);
            REQUIRE(newgame::estimatedMinutes(config) == minutes[speed][bots - 2]);
        }
    }
}

// The wait swaps each round's dwell for the time you take to press Continue, 5 seconds a round. By
// hand, four bots at the default: 26 rounds and 96 tricks are 514 beats of 250 ms, 96 dwells of
// 1.2 s and 26 waits of 5 s, 373.7 s. At Instant the 130 s of waits are all there is.
TEST_CASE("A watched game that waits after each round counts the waits", "[new-game]")
{
    newgame::Config four = watchingConfig(4);
    four.waitAfterEachRound = true;

    four.botSpeed = newgame::DefaultSpeed;
    REQUIRE(newgame::estimatedMinutes(four) == 6);

    four.botSpeed = newgame::FastestSpeed;
    REQUIRE(newgame::estimatedMinutes(four) == 2);
}

TEST_CASE("A fixed deal seeds the bots that draw, so the game repeats", "[new-game]")
{
    // GameSetup::shuffleSeed reaches only the shuffle, so a fixed deal must seed the providers that
    // draw too (RandomCardStrategy and the Reckoner). Asserted as a whole game, bid for bid and
    // card for card: a provider has nothing to ask, and equal standings do not prove equal play.
    const auto transcript = [](std::optional<std::uint32_t> seed)
    {
        newgame::Config config = watchingConfig(3);
        config.shuffleSeed = seed;

        for(auto& level : config.botLevels)
            level = newgame::BotLevel::Random;

        // One seat is given no seed at all: the Cyborg draws nothing, so buildDeal() hands it
        // nothing, and this replay is what says that is enough, not a seat the fixed deal forgot.
        config.botLevels.at(1) = newgame::BotLevel::Cyborg;

        // Declared before the engine, so the engine - which keeps a pointer to
        // it - is destroyed first.
        PlayRecorder recorder;

        GameEngine engine;
        engine.addObserver(&recorder);
        startWith(engine, newgame::buildDeal(config));
        engine.run();

        // An empty log would compare equal to itself, and say nothing.
        REQUIRE_FALSE(recorder.log.empty());

        std::string result = recorder.log;
        for(const Standing& standing : engine.getStandings())
            result += standing.name + ":" + std::to_string(standing.score) + " ";

        return result;
    };

    REQUIRE(transcript(42u) == transcript(42u));

    // A different seed is a different game, so the equality above cannot pass by the seed being
    // ignored entirely.
    REQUIRE(transcript(42u) != transcript(4242u));
}

TEST_CASE("Every bot level names a strategy that can be built", "[new-game]")
{
    // ReckonerAlpha carries the full game for all four presets: its K_play and K_bid are 0, so it
    // samples nothing. A retune that gives it a search fails the build here instead of running
    // rollouts under three sanitizers.
    static_assert(reckoner::ReckonerKnobs::alpha().K_play == 0
                      && reckoner::ReckonerKnobs::alpha().K_bid == 0,
                  "the comment above relies on Alpha sampling nothing");

    // The list doubles as the combo's index, so a level added without a provider case would be a
    // table of names that silently plays something else: every level has to name something
    // buildable, and what it builds has to reach a seat.
    for(const newgame::BotLevel level : newgame::BotLevels)
    {
        newgame::Config config = watchingConfig(2);

        for(auto& each : config.botLevels)
            each = level;

        config.shuffleSeed = 42u;

        INFO("level " << newgame::nameOf(level).toStdString());
        REQUIRE_FALSE(newgame::nameOf(level).isEmpty());
        REQUIRE_FALSE(newgame::tooltipFor(level).isEmpty());

        const GameDeal deal = newgame::buildDeal(config);

        REQUIRE(deal.setup.seats.size() == 2);
        for(const SeatSetup& seat : deal.setup.seats)
        {
            INFO("seat " << seat.name);
            REQUIRE(seat.moveProvider != nullptr);
        }

        // The Reckoner presets are one code path and four tables of numbers, and the engine's suite
        // plays Gamma (200 deals per card) and Delta (400) in full: Alpha stands in for them here.
        // The Cyborg samples nothing, so it plays its whole game.
        if(newgame::isReckoner(level) && level != newgame::BotLevel::ReckonerAlpha)
            continue;

        GameEngine engine;
        startWith(engine, newgame::buildDeal(config));
        engine.run();

        REQUIRE(engine.getStatus() == GameStatus::Finished);
    }
}

TEST_CASE("Every Reckoner tooltip quotes the knobs its seat is built with", "[new-game]")
{
    // tooltipFor() reads each preset's figures off the same ReckonerKnobs that providerFor() builds
    // its seat with. A tooltip that read a neighbour's table, or a figure typed in by hand, would
    // still read well and be wrong, and a retune is when nobody rereads one.
    struct Preset
    {
        newgame::BotLevel level;
        reckoner::ReckonerKnobs knobs;
    };

    using Knobs = reckoner::ReckonerKnobs;

    const Preset presets[] = { { newgame::BotLevel::ReckonerAlpha, Knobs::alpha() },
                               { newgame::BotLevel::ReckonerBeta, Knobs::beta() },
                               { newgame::BotLevel::ReckonerGamma, Knobs::gamma() },
                               { newgame::BotLevel::ReckonerDelta, Knobs::delta() } };

    const auto percent = [](float fraction)
    {
        return QStringLiteral("%1%").arg(qRound(fraction * 100.0f));
    };

    // As a whole figure, so Beta's 5% cannot pass by sitting inside its 15%, nor a sample count
    // inside a percentage.
    const auto quotes = [](const QString& tooltip, const QString& figure)
    {
        return tooltip.contains(QRegularExpression(
            QStringLiteral("(?<!\\d)%1(?![\\d%])").arg(QRegularExpression::escape(figure))));
    };

    for(const Preset& preset : presets)
    {
        const QString tooltip = newgame::tooltipFor(preset.level);

        INFO("level " << newgame::nameOf(preset.level).toStdString());
        INFO("tooltip " << tooltip.toStdString());

        QStringList figures;

        // Only the figures a player can feel: the deals it imagines, how often it plays or bids at
        // random, and the weight it gives an opponent's points. A zero is skipped, because its
        // sentence says "no" or "never" instead.
        if(preset.knobs.epsilon > 0.0f)
            figures << percent(preset.knobs.epsilon);

        // Bid noise only where the engine rolls it: RolloutEngine::chooseBid() returns before its
        // noise when K_bid is 0, so at Alpha the knob is inert whatever it holds.
        const bool bidNoiseActs = preset.knobs.bidNoise > 0.0f && preset.knobs.K_bid > 0;

        if(bidNoiseActs)
            figures << percent(preset.knobs.bidNoise);

        // The weights act only inside rollouts, so a preset that imagines no deals has none to
        // quote, whatever its lambdas hold.
        if(preset.knobs.K_play > 0)
        {
            figures << QString::number(preset.knobs.K_play);

            for(const float weight : { preset.knobs.lambdaDefault, preset.knobs.lambdaLeader })
                if(weight > 0.0f)
                    figures << percent(weight);
        }

        // Something has to be checked, so a preset cannot pass by quoting nothing.
        REQUIRE_FALSE(figures.isEmpty());

        for(const QString& figure : figures)
        {
            INFO("figure " << figure.toStdString());
            REQUIRE(quotes(tooltip, figure));
        }

        // And not the noise it never rolls, unless another knob shares the figure, in which case
        // the tooltip has to quote it anyway.
        const QString inert = percent(preset.knobs.bidNoise);

        if(preset.knobs.bidNoise > 0.0f && !bidNoiseActs && !figures.contains(inert))
        {
            INFO("inert figure " << inert.toStdString());
            REQUIRE_FALSE(quotes(tooltip, inert));
        }
    }
}

TEST_CASE("A Reckoner or Cyborg seat comes with an observer and the others come with none",
          "[new-game]")
{
    // A Reckoner or Cyborg seat is one object, a provider and an observer, and useless as the first
    // unless registered as the second: it plays from a memory only the engine's callbacks fill.
    // Unregistered, nothing says so until its first decision throws std::logic_error.
    for(const newgame::BotLevel level : newgame::BotLevels)
    {
        newgame::Config config = watchingConfig(3);

        for(auto& each : config.botLevels)
            each = level;

        const GameDeal deal = newgame::buildDeal(config);

        INFO("level " << newgame::nameOf(level).toStdString());
        REQUIRE(deal.observers.size() == (newgame::isObserver(level) ? 3u : 0u));

        for(IGameObserver* observer : deal.observers)
        {
            // A dynamic_cast, not a null check: a strategy's IStrategy and IGameObserver subobjects
            // sit at different addresses, so an upcast from the wrong one is non-null with the
            // wrong vtable. To the level's own type, so a Cyborg row that built a Reckoner fails.
            if(level == newgame::BotLevel::Cyborg)
                REQUIRE(dynamic_cast<CyborgStrategy*>(observer) != nullptr);
            else
                REQUIRE(dynamic_cast<ReckonerStrategy*>(observer) != nullptr);
        }
    }

    // A mixed table too, because every case above sets one level across all three seats, so a
    // buildDeal() that pushed an observer per seat rather than per watching seat would pass all
    // nine. Both kinds that watch sit at it, each right after a seat that does not.
    newgame::Config mixed = watchingConfig(4);
    mixed.botLevels = { newgame::BotLevel::LowRisk, newgame::BotLevel::ReckonerGamma,
                        newgame::BotLevel::Ducking, newgame::BotLevel::Cyborg };

    const GameDeal deal = newgame::buildDeal(mixed);

    // In seat order, which is the order buildDeal() collects them in.
    REQUIRE(deal.observers.size() == 2);
    REQUIRE(dynamic_cast<ReckonerStrategy*>(deal.observers.at(0)) != nullptr);
    REQUIRE(dynamic_cast<CyborgStrategy*>(deal.observers.at(1)) != nullptr);
}

TEST_CASE("Every combo row is the level its index names", "[new-game]")
{
    // The widget half of NewGameDialog.h's static_assert: rebuildOpponentRows() sets a row's index
    // to the level's value and refresh() reads it back through BotLevels, so the enum, the array
    // and the combo's rows have to agree.
    for(std::size_t i = 0; i < std::size(newgame::BotLevels); i++)
        REQUIRE(static_cast<std::size_t>(newgame::BotLevels[i]) == i);

    NewGameDialog dialog(newgame::defaults());

    QComboBox* level = dialog.findChild<QComboBox*>("botLevel0");
    REQUIRE(level != nullptr);
    REQUIRE(level->count() == static_cast<int>(std::size(newgame::BotLevels)));

    // Every row reads back as the level whose name it shows, which is the drift
    // the index arithmetic above cannot catch on its own.
    for(int i = 0; i < level->count(); i++)
    {
        INFO("row " << i);
        REQUIRE(level->itemText(i) == newgame::nameOf(newgame::BotLevels[i]));
    }
}

TEST_CASE("The dialog opens on a Reckoner at Beta, the Cyborg and LowRisk", "[new-game]")
{
    // The terminal's quick game, but with the Reckoner at Beta: its Gamma is often no stronger and
    // samples over three times the deals. Pinned because nothing else would notice defaults()
    // drift: every other case that opens on it overrides its levels or only counts them.
    const newgame::Config config = newgame::defaults();

    REQUIRE_FALSE(config.spectator);
    REQUIRE(config.botLevels
            == std::vector<newgame::BotLevel>{ newgame::BotLevel::ReckonerBeta,
                                               newgame::BotLevel::Cyborg,
                                               newgame::BotLevel::LowRisk });
    REQUIRE(newgame::roundCount(config) == 26);

    // A fourth row is a Reckoner at Gamma, not a second copy of the first seat's Beta.
    NewGameDialog dialog(config);

    QSlider* count = dialog.findChild<QSlider*>("opponents");
    REQUIRE(count != nullptr);

    count->setValue(4);

    REQUIRE(dialog.config().botLevels.size() == 4);
    REQUIRE(dialog.config().botLevels.at(3) == newgame::BotLevel::ReckonerGamma);
}

TEST_CASE("The dialog's rows follow the opponent count", "[new-game]")
{
    // The widget half, constructible because TestApp is a QApplication on the offscreen platform.
    // Changing the count adds a row with a pre-filled default name.
    NewGameDialog dialog(newgame::defaults());

    // Against defaults() rather than a literal, because this case is about the rows following the
    // slider, not about how many the dialog opens with: a literal would break whenever the default
    // table changes.
    REQUIRE(dialog.config().bots.size() == newgame::defaults().bots.size());

    // By name, not by position in findChildren(): every QSpinBox owns an editable QLineEdit of its
    // own, so a positional lookup over the line edits can land on one the dialog did not create,
    // such as the seed box's.
    QSlider* count = dialog.findChild<QSlider*>("opponents");
    REQUIRE(count != nullptr);

    count->setValue(5);
    REQUIRE(dialog.config().bots.size() == 5);

    // The names already there survive, which a rebuild would lose: rebuildOpponentRows() adds and
    // removes rows rather than clearing them.
    const QStringList before = namesOf(dialog.config().bots);

    count->setValue(4);
    const QStringList after = namesOf(dialog.config().bots);

    REQUIRE(after.size() == 4);
    for(int i = 0; i < after.size(); i++)
        REQUIRE(after.at(i) == before.at(i));

    // No row is left blank, which would disable Deal for a reason the player did
    // not cause.
    for(const QString& name : namesOf(dialog.config().bots))
        REQUIRE_FALSE(name.isEmpty());
}

TEST_CASE("Every row of the largest table is pre-filled with a real name", "[new-game]")
{
    // The largest table is a watched one, six bots where a played game has five, and the sixth row
    // must not fall back to a "Bot 6" placeholder. The dialog stays dealable too: a placeholder
    // that collided with another name would disable Deal.
    NewGameDialog dialog(newgame::defaults());

    QRadioButton* watch = dialog.findChild<QRadioButton*>("watching");
    QSlider* count = dialog.findChild<QSlider*>("opponents");
    QPushButton* deal = dialog.findChild<QPushButton*>("deal");
    REQUIRE(watch != nullptr);
    REQUIRE(count != nullptr);
    REQUIRE(deal != nullptr);

    watch->setChecked(true);
    count->setValue(static_cast<int>(newgame::MaximumSeats));

    const newgame::Config config = dialog.config();
    REQUIRE(config.bots.size() == newgame::MaximumSeats);

    for(const QString& name : namesOf(config.bots))
    {
        INFO("name " << name.toStdString());
        REQUIRE_FALSE(name.isEmpty());
        REQUIRE_FALSE(name.startsWith(QStringLiteral("Bot ")));
    }

    REQUIRE_FALSE(newgame::firstError(config).has_value());
    REQUIRE(deal->isEnabled());
}

TEST_CASE("Reopening on a config offers back the game it describes", "[new-game]")
{
    // Play again opens the dialog on the last game's config, so the opponent rows must read it too,
    // or refresh() would write defaults back over it. Each row keeps its gender and level and gets
    // a new name to match.
    newgame::Config config = newgame::defaults();

    config.bots = { { "Zoltan", Gender::Female }, { "Yvette", Gender::Male } };
    config.botLevels = { newgame::BotLevel::Ducking, newgame::BotLevel::Random };

    NewGameDialog dialog(config);

    const newgame::Config offered = dialog.config();

    REQUIRE(offered.botLevels == config.botLevels);
    REQUIRE(offered.bots.size() == 2);

    for(std::size_t i = 0; i < offered.bots.size(); i++)
    {
        INFO("row " << i << ": " << offered.bots[i].name);
        REQUIRE(offered.bots[i].gender == config.bots[i].gender);
        REQUIRE(drawnFor(offered, i));
    }

    // The rows themselves, not only what config() computes from them: the player has to see the
    // game they are being offered.
    QComboBox* firstGender = dialog.findChild<QComboBox*>("botGender0");
    QComboBox* firstLevel = dialog.findChild<QComboBox*>("botLevel0");
    REQUIRE(firstGender != nullptr);
    REQUIRE(firstLevel != nullptr);

    REQUIRE(firstGender->currentIndex() == static_cast<int>(Gender::Female));
    REQUIRE(newgame::BotLevels[firstLevel->currentIndex()] == newgame::BotLevel::Ducking);

    // A seat the config never had still gets a name rather than a blank, which would disable Deal
    // for a reason the player did not cause.
    QSlider* count = dialog.findChild<QSlider*>("opponents");
    REQUIRE(count != nullptr);

    count->setValue(3);

    const newgame::Config grown = dialog.config();
    REQUIRE(grown.bots.size() == 3);
    REQUIRE(grown.bots.at(0).name == offered.bots.at(0).name);
    REQUIRE(drawnFor(grown, 2));
    REQUIRE_FALSE(newgame::firstError(grown).has_value());
}

TEST_CASE("The default table's bots are named to match their genders", "[new-game]")
{
    // A gender is chosen, never read off the name: each bot is a man or a woman at random, and its
    // name is drawn to match. You start as Male, as "Player" ("Jucător") is masculine.
    for(int open = 0; open < 20; open++)
    {
        const newgame::Config config = newgame::defaults();

        REQUIRE(config.human.gender == Gender::Male);
        REQUIRE(config.bots.size() == 3);

        QStringList names;

        for(std::size_t i = 0; i < config.bots.size(); i++)
        {
            INFO(config.bots[i].name);
            REQUIRE(drawnFor(config, i));
            names.push_back(QString::fromStdString(config.bots[i].name));
        }

        REQUIRE(names.removeDuplicates() == 0);
        REQUIRE_FALSE(newgame::firstError(config).has_value());
    }
}

TEST_CASE("A Romanian game draws Romanian names and an English one English", "[new-game]")
{
    // In the list for that language, or for any: a name can be in both, as Laura is.
    const auto listedIn = [](const PlayerProfile& bot, language::Language language)
    {
        for(const playernames::Name& entry : playernames::catalogue())
            if(entry.name == QString::fromStdString(bot.name)
               && (!entry.language || *entry.language == language))
                return true;

        return false;
    };

    for(int open = 0; open < 10; open++)
    {
        {
            const RunningIn romanian(language::Language::Romanian);

            for(const PlayerProfile& bot : newgame::defaults().bots)
            {
                INFO(bot.name);
                REQUIRE(listedIn(bot, language::Language::Romanian));
            }
        }

        for(const PlayerProfile& bot : newgame::defaults().bots)
        {
            INFO(bot.name);
            REQUIRE(listedIn(bot, language::Language::English));
        }
    }
}

TEST_CASE("The dialog shows and returns every seat's gender", "[new-game]")
{
    newgame::Config config = newgame::defaults();
    config.human.gender = Gender::Female;
    config.bots = { { "Zoltan", Gender::Male }, { "Yvette", Gender::Female } };
    config.botLevels = { newgame::BotLevel::Ducking, newgame::BotLevel::Random };

    NewGameDialog dialog(config);

    QComboBox* yours = dialog.findChild<QComboBox*>("humanGender");
    QComboBox* first = dialog.findChild<QComboBox*>("botGender0");
    QComboBox* second = dialog.findChild<QComboBox*>("botGender1");
    REQUIRE(yours != nullptr);
    REQUIRE(first != nullptr);
    REQUIRE(second != nullptr);

    // What the player sees: Male is the first item, Female the second.
    REQUIRE(yours->currentIndex() == 1);
    REQUIRE(first->currentIndex() == 0);
    REQUIRE(second->currentIndex() == 1);

    REQUIRE(dialog.config().human == config.human);
    REQUIRE(dialog.config().bots.at(0).gender == Gender::Male);
    REQUIRE(dialog.config().bots.at(1).gender == Gender::Female);

    // And a choice made in the dialog is what it deals - with a name to match,
    // drawn again for a row that still showed the one drawn for it.
    first->setCurrentIndex(1);
    yours->setCurrentIndex(0);

    REQUIRE(dialog.config().bots.at(0).gender == Gender::Female);
    REQUIRE(drawnFor(dialog.config(), 0));
    REQUIRE(dialog.config().human.gender == Gender::Male);
}

TEST_CASE("A row's gender outlives the count changing and new rows are named to match",
          "[new-game]")
{
    newgame::Config config = newgame::defaults();
    config.bots = { { "A", Gender::Female }, { "B", Gender::Male }, { "C", Gender::Female } };

    NewGameDialog dialog(config);

    QSlider* count = dialog.findChild<QSlider*>("opponents");
    REQUIRE(count != nullptr);

    // A row added past the config is a man or a woman at random, named to match.
    count->setValue(5);

    for(std::size_t i = 0; i < 5; i++)
    {
        INFO("row " << i << ": " << dialog.config().bots.at(i).name);
        REQUIRE(drawnFor(dialog.config(), i));
    }

    // A gender changed on a row that survives the count going down and back up
    // stays changed.
    QComboBox* first = dialog.findChild<QComboBox*>("botGender0");
    REQUIRE(first != nullptr);
    first->setCurrentIndex(0);

    count->setValue(1);
    count->setValue(3);

    REQUIRE(dialog.config().bots.size() == 3);
    REQUIRE(dialog.config().bots.at(0).gender == Gender::Male);

    // The rows removed and added again take their gender from the config the dialog opened on, as a
    // removed row's level does, with fresh names.
    REQUIRE(dialog.config().bots.at(1).gender == Gender::Male);
    REQUIRE(dialog.config().bots.at(2).gender == Gender::Female);
    REQUIRE(drawnFor(dialog.config(), 1));
    REQUIRE(drawnFor(dialog.config(), 2));
}

TEST_CASE("A name typed into a row is kept when its gender or level changes", "[new-game]")
{
    // A name you typed is yours: only a name the dialog drew is drawn again.
    NewGameDialog dialog(newgame::defaults());

    QLineEdit* name = dialog.findChild<QLineEdit*>("botName0");
    QComboBox* gender = dialog.findChild<QComboBox*>("botGender0");
    QComboBox* level = dialog.findChild<QComboBox*>("botLevel0");
    REQUIRE(name != nullptr);
    REQUIRE(gender != nullptr);
    REQUIRE(level != nullptr);

    name->setText(QStringLiteral("Zoltan"));

    gender->setCurrentIndex(gender->currentIndex() == 0 ? 1 : 0);
    level->setCurrentIndex(level->currentIndex() == 0 ? 1 : 0);

    REQUIRE(name->text() == QStringLiteral("Zoltan"));
    REQUIRE(dialog.config().bots.at(0).name == "Zoltan");
}

TEST_CASE("Every time New Game opens its bots get fresh names that never repeat", "[new-game]")
{
    // Five women at one table, and you named as one of the list's women: the names drawn are five
    // different ones, none of them yours, and they change from one opening to the next.
    newgame::Config config = newgame::defaults();
    config.human.name = "Emma";
    config.bots = std::vector<PlayerProfile>(5, PlayerProfile{ "x", Gender::Female });
    config.botLevels = std::vector<newgame::BotLevel>(5, newgame::BotLevel::LowRisk);

    std::set<std::string> everDrawn;

    for(int open = 0; open < 10; open++)
    {
        NewGameDialog dialog(config);
        const newgame::Config drawn = dialog.config();

        QStringList names;

        for(std::size_t i = 0; i < drawn.bots.size(); i++)
        {
            const PlayerProfile& bot = drawn.bots[i];

            INFO("open " << open << ": " << bot.name);
            REQUIRE(drawnFor(drawn, i));
            REQUIRE(QString::fromStdString(bot.name).compare(QStringLiteral("Emma"),
                                                             Qt::CaseInsensitive)
                    != 0);

            names.push_back(QString::fromStdString(bot.name));
            everDrawn.insert(bot.name);
        }

        REQUIRE(names.removeDuplicates() == 0);
        REQUIRE_FALSE(newgame::firstError(drawn).has_value());
    }

    REQUIRE(everDrawn.size() > 5);
}

TEST_CASE("Your gender is greyed out with your name while watching", "[new-game]")
{
    NewGameDialog dialog(newgame::defaults());

    QRadioButton* watch = dialog.findChild<QRadioButton*>("watching");
    QRadioButton* play = dialog.findChild<QRadioButton*>("playing");
    QComboBox* yours = dialog.findChild<QComboBox*>("humanGender");
    REQUIRE(watch != nullptr);
    REQUIRE(play != nullptr);
    REQUIRE(yours != nullptr);

    REQUIRE(yours->isEnabled());

    watch->setChecked(true);
    REQUIRE_FALSE(yours->isEnabled());

    play->setChecked(true);
    REQUIRE(yours->isEnabled());

    // A dialog opened on a watched game starts with it greyed.
    newgame::Config watched = watchingConfig(4);
    NewGameDialog opened(watched);
    QComboBox* openedGender = opened.findChild<QComboBox*>("humanGender");
    REQUIRE(openedGender != nullptr);
    REQUIRE_FALSE(openedGender->isEnabled());
}

TEST_CASE("The slider opens on the range its own game allows", "[new-game]")
{
    // The radio's handler is not connected yet when the constructor sets the first range, so
    // nothing re-applies it. A watched game of six is the largest table: clamped to the played
    // ceiling of five, the dialog would offer a different game from the one it was opened on.
    newgame::Config config = newgame::defaults();
    config.spectator = true;
    config.bots = named({ "A", "B", "C", "D", "E", "F" });
    config.botLevels = std::vector<newgame::BotLevel>(6, newgame::BotLevel::Random);

    NewGameDialog dialog(config);

    QSlider* count = dialog.findChild<QSlider*>("opponents");
    REQUIRE(count != nullptr);

    REQUIRE(count->value() == static_cast<int>(newgame::MaximumSeats));
    REQUIRE(dialog.config().bots.size() == newgame::MaximumSeats);

    // And the floor is the watched one, so the slider cannot reach a table the engine would
    // refuse: the control makes the illegal value unreachable instead of a message explaining it.
    REQUIRE(count->minimum() == static_cast<int>(newgame::MinimumSeats));
}

TEST_CASE("The dialog refuses to deal a game the engine would reject", "[new-game]")
{
    NewGameDialog dialog(newgame::defaults());

    QPushButton* deal = dialog.findChild<QPushButton*>("deal");
    QLineEdit* first = dialog.findChild<QLineEdit*>("botName0");
    QLineEdit* second = dialog.findChild<QLineEdit*>("botName1");

    REQUIRE(deal != nullptr);
    REQUIRE(first != nullptr);
    REQUIRE(second != nullptr);
    REQUIRE(deal->isEnabled());

    // Two names the same, typed rather than set on the Config, so this goes through the same
    // textChanged path a player does.
    first->setText(second->text());
    REQUIRE_FALSE(deal->isEnabled());

    first->setText("Someone else");
    REQUIRE(deal->isEnabled());

    // Differing only in case, which the engine would accept and a scoreboard
    // could not tell apart.
    first->setText(second->text().toUpper());
    REQUIRE_FALSE(deal->isEnabled());

    first->setText("Someone else");
    REQUIRE(deal->isEnabled());

    // And an empty one, which is the other thing GameEngine::start() throws on.
    first->setText("");
    REQUIRE_FALSE(deal->isEnabled());
}

TEST_CASE("The dialog's error shows a name as plain text, never as markup", "[new-game]")
{
    // The message quotes the name, and a label left at Qt's default format would read "<b>Ana</b>"
    // as Ana in bold, with the tags gone.
    NewGameDialog dialog(newgame::defaults());

    QLabel* error = dialog.findChild<QLabel*>("dealError");
    QLineEdit* first = dialog.findChild<QLineEdit*>("botName0");
    QLineEdit* second = dialog.findChild<QLineEdit*>("botName1");

    REQUIRE(error != nullptr);
    REQUIRE(first != nullptr);
    REQUIRE(second != nullptr);

    first->setText(QStringLiteral("<b>Ana</b>"));
    second->setText(QStringLiteral("<b>Ana</b>"));

    REQUIRE(error->textFormat() == Qt::PlainText);
    REQUIRE(error->text().contains(QStringLiteral("<b>Ana</b>")));
}

TEST_CASE("The dialog reads a name without stray spaces and leaves the field as typed",
          "[new-game]")
{
    NewGameDialog dialog(newgame::defaults());

    QLineEdit* human = requireChild<QLineEdit>(dialog, "humanName");
    QLineEdit* bot = requireChild<QLineEdit>(dialog, "botName0");

    human->setText(QStringLiteral("  Ana  "));
    bot->setText(QStringLiteral("  Emma  "));

    REQUIRE(dialog.config().human.name == "Ana");
    REQUIRE(human->text() == QStringLiteral("  Ana  "));
    REQUIRE(dialog.config().bots.at(0).name == "Emma");
    REQUIRE(bot->text() == QStringLiteral("  Emma  "));

    human->setText(QStringLiteral("Ana   Maria"));

    REQUIRE(dialog.config().human.name == "Ana Maria");
}

TEST_CASE("A space typed after a drawn name does not make it a typed one", "[new-game]")
{
    NewGameDialog dialog(newgame::defaults());

    QLineEdit* name = requireChild<QLineEdit>(dialog, "botName0");
    QComboBox* gender = requireChild<QComboBox>(dialog, "botGender0");

    name->setText(name->text() + QStringLiteral(" "));
    gender->setCurrentIndex(gender->currentIndex() == 0 ? 1 : 0);

    // Drawn again, so the field holds the new name and not the old one with its space.
    REQUIRE(drawnFor(dialog.config(), 0));
    REQUIRE(name->text() == QString::fromStdString(dialog.config().bots.at(0).name));
}

TEST_CASE("The dialog refuses two names that differ only in spaces", "[new-game]")
{
    NewGameDialog dialog(newgame::defaults());

    QLabel* error = requireChild<QLabel>(dialog, "dealError");
    QPushButton* deal = requireChild<QPushButton>(dialog, "deal");
    QLineEdit* human = requireChild<QLineEdit>(dialog, "humanName");
    QLineEdit* bot = requireChild<QLineEdit>(dialog, "botName0");

    bot->setText(QStringLiteral("Ana"));
    human->setText(QStringLiteral("Dan"));
    REQUIRE(error->text().isEmpty());
    REQUIRE(deal->isEnabled());

    human->setText(QStringLiteral("Ana "));

    REQUIRE(error->text() == QStringLiteral("Two players cannot both be called Ana."));
    REQUIRE_FALSE(deal->isEnabled());
}

TEST_CASE("Watching removes the human's seat from the dialog's answer", "[new-game]")
{
    // Watching is not a mode bolted on: it is humanSeat == std::nullopt, a game with no human seat.
    NewGameDialog dialog(newgame::defaults());

    REQUIRE_FALSE(dialog.config().spectator);
    REQUIRE(newgame::humanSeatOf(dialog.config()).has_value());

    QRadioButton* watch = dialog.findChild<QRadioButton*>("watching");
    REQUIRE(watch != nullptr);
    watch->setChecked(true);

    REQUIRE(dialog.config().spectator);
    REQUIRE_FALSE(newgame::humanSeatOf(dialog.config()).has_value());

    // The count's floor moves with it: two bots watched, one played, since no human seat makes up
    // the pair. It also fails when Qt groups all four radios: checking a structure radio unchecks
    // "I'm playing", the one the range follows, so switching to watching moves nothing.
    QSlider* count = dialog.findChild<QSlider*>("opponents");
    REQUIRE(count != nullptr);
    REQUIRE(count->minimum() == static_cast<int>(newgame::MinimumSeats));
    REQUIRE(count->maximum() == static_cast<int>(newgame::MaximumSeats));
}

// The speed row's label is longer in Romanian, and the slider beside it takes
// whatever the row has left. A watched game of six bots is the tallest the
// dialog gets.
TEST_CASE("In Romanian the New Game dialog's speed row keeps its slider and fits a small screen",
          "[new-game]")
{
    const RomanianTranslation romanian;

    // Every section open: the tallest the dialog gets.
    newgame::Config config = playingConfig();
    config.moreOptions = true;
    config.technicalOptions = true;
    NewGameDialog dialog(config);

    QRadioButton* watch = dialog.findChild<QRadioButton*>("watching");
    QSlider* count = dialog.findChild<QSlider*>("opponents");
    REQUIRE(watch != nullptr);
    REQUIRE(count != nullptr);

    watch->setChecked(true);
    count->setValue(static_cast<int>(newgame::MaximumSeats));

    dialog.show();
    QCoreApplication::processEvents();

    REQUIRE(dialog.findChild<QLineEdit*>(QStringLiteral("botName%1").arg(newgame::MaximumSeats - 1))
            != nullptr);

    bool found = false;

    for(const QLabel* label : dialog.findChildren<QLabel*>())
        found = found || label->text() == QStringLiteral("Viteza roboților");

    REQUIRE(found);

    // At least 40 px from each stop to the next, so each is easy to hit with the
    // mouse. Measured from the handle, since the stops span the groove less it.
    QSlider* speed = dialog.findChild<QSlider*>(QStringLiteral("speed"));
    REQUIRE(speed != nullptr);

    QStyleOptionSlider option;
    option.initFrom(speed);
    option.orientation = speed->orientation();
    option.minimum = speed->minimum();
    option.maximum = speed->maximum();
    option.tickPosition = speed->tickPosition();

    const auto handleAt = [&option, speed](int value)
    {
        option.sliderPosition = value;
        option.sliderValue = value;
        return speed->style()
            ->subControlRect(QStyle::CC_Slider, &option, QStyle::SC_SliderHandle, speed)
            .center()
            .x();
    };

    for(int value = speed->minimum(); value < speed->maximum(); value++)
    {
        INFO("from stop " << value << ", slider " << speed->width() << " px");
        REQUIRE(handleAt(value + 1) - handleAt(value) >= 40);
    }

    // The size hint leaves out the title bar, and the screen loses its taskbar
    // or panels: 80 px for the two together. The smallest Mac screen sold today is
    // 800 px tall, and macOS's sliders and spin boxes are a little taller.
#ifdef Q_OS_MACOS
    const int screenHeight = 800;
#else
    const int screenHeight = 768;
#endif
    INFO("dialog " << dialog.sizeHint().width() << "x" << dialog.sizeHint().height());
    REQUIRE(dialog.sizeHint().width() <= 1366);
    REQUIRE(dialog.sizeHint().height() <= screenHeight - 80);
}

TEST_CASE("The New Game dialog grows on a taller screen and still fits it", "[new-game]")
{
    // A 768 px screen less its panels, and smaller, keep the least size.
    REQUIRE(newgame::scaleFor(736) == 1.0);
    REQUIRE(newgame::scaleFor(600) == 1.0);

    // Between, it grows with the screen, up to the largest.
    REQUIRE(newgame::scaleFor(880) > 1.0);
    REQUIRE(newgame::scaleFor(880) < newgame::scaleFor(1048));
    REQUIRE(newgame::scaleFor(2000) == newgame::scaleFor(1048));

    // A 1920 x 1080 screen less a top bar: in Romanian, with every section open and six
    // players, it still fits with room for the title bar.
    const RomanianTranslation romanian;
    const int available = 1048;

    newgame::Config config = playingConfig();
    config.moreOptions = true;
    config.technicalOptions = true;
    NewGameDialog dialog(config, nullptr, Theme::dark(), newgame::scaleFor(available));

    QRadioButton* watch = dialog.findChild<QRadioButton*>("watching");
    QSlider* count = dialog.findChild<QSlider*>("opponents");
    REQUIRE(watch != nullptr);
    REQUIRE(count != nullptr);

    watch->setChecked(true);
    count->setValue(static_cast<int>(newgame::MaximumSeats));

    dialog.show();
    QCoreApplication::processEvents();

    REQUIRE(dialog.font().pixelSize() > 15);

    INFO("dialog " << dialog.sizeHint().width() << "x" << dialog.sizeHint().height());
    REQUIRE(dialog.sizeHint().height() <= available - 48);
}

TEST_CASE("A name as long as a name may be shows whole in Your name", "[new-game]")
{
    NewGameDialog dialog(newgame::defaults());
    dialog.show();
    QCoreApplication::processEvents();

    QLineEdit* name = dialog.findChild<QLineEdit*>("humanName");
    REQUIRE(name != nullptr);

    const QString longest = QStringLiteral("Alexandru-Constantin");
    REQUIRE(longest.size() == newgame::MaximumNameLength);

    // Typed in, the cursor at its end: had the field scrolled to keep the cursor in
    // view, its left edge would no longer be at the first letter.
    name->setText(longest);
    name->setCursorPosition(static_cast<int>(longest.size()));
    REQUIRE(name->cursorPositionAt(QPoint(name->contentsRect().left() + 4, name->height() / 2))
            == 0);
}

TEST_CASE("The dialog opens on your name, your gender and the line-up, and nothing more",
          "[new-game]")
{
    NewGameDialog dialog(newgame::defaults());

    for(const char* shown : { "humanName", "humanGender", "lineup", "moreOptions", "deal" })
    {
        INFO(shown);
        QWidget* widget = dialog.findChild<QWidget*>(shown);
        REQUIRE(widget != nullptr);
        REQUIRE(widget->isVisibleTo(&dialog));
    }

    for(const char* hidden : { "moreSection", "technicalOptions", "technicalSection", "seed" })
    {
        INFO(hidden);
        QWidget* widget = dialog.findChild<QWidget*>(hidden);
        REQUIRE(widget != nullptr);
        REQUIRE_FALSE(widget->isVisibleTo(&dialog));
    }

    const QLabel* lineup = dialog.findChild<QLabel*>("lineup");
    REQUIRE(lineup != nullptr);
    REQUIRE(lineup->text().startsWith(QStringLiteral("You and three bots\n26 rounds")));
    REQUIRE_FALSE(dialog.config().moreOptions);
    REQUIRE_FALSE(dialog.config().technicalOptions);
}

TEST_CASE("More options opens the rest, and closing it keeps what was set there", "[new-game]")
{
    NewGameDialog dialog(newgame::defaults());

    QToolButton* more = dialog.findChild<QToolButton*>("moreOptions");
    QWidget* section = dialog.findChild<QWidget*>("moreSection");
    QLabel* lineup = dialog.findChild<QLabel*>("lineup");
    QSlider* count = dialog.findChild<QSlider*>("opponents");
    REQUIRE(more != nullptr);
    REQUIRE(section != nullptr);
    REQUIRE(lineup != nullptr);
    REQUIRE(count != nullptr);

    more->click();
    REQUIRE(section->isVisibleTo(&dialog));
    REQUIRE_FALSE(lineup->isVisibleTo(&dialog));
    REQUIRE(dialog.config().moreOptions);

    count->setValue(5);

    more->click();
    REQUIRE_FALSE(section->isVisibleTo(&dialog));
    REQUIRE(lineup->isVisibleTo(&dialog));
    REQUIRE_FALSE(dialog.config().moreOptions);
    REQUIRE(dialog.config().bots.size() == 5);
    REQUIRE(lineup->text().startsWith(QStringLiteral("You and five bots\n")));
}

TEST_CASE("Technical options shows only with More options, and a fixed deal opens both",
          "[new-game]")
{
    newgame::Config config = newgame::defaults();
    config.shuffleSeed.reset();

    SECTION("Closed, it opens on a click and stays closed while More options is")
    {
        NewGameDialog dialog(config);

        QToolButton* more = dialog.findChild<QToolButton*>("moreOptions");
        QToolButton* technical = dialog.findChild<QToolButton*>("technicalOptions");
        QWidget* section = dialog.findChild<QWidget*>("technicalSection");
        REQUIRE(more != nullptr);
        REQUIRE(technical != nullptr);
        REQUIRE(section != nullptr);

        more->click();
        REQUIRE(technical->isVisibleTo(&dialog));
        REQUIRE_FALSE(section->isVisibleTo(&dialog));

        technical->click();
        REQUIRE(section->isVisibleTo(&dialog));
        REQUIRE(dialog.config().technicalOptions);

        more->click();
        REQUIRE_FALSE(technical->isVisibleTo(&dialog));
        REQUIRE_FALSE(section->isVisibleTo(&dialog));

        // Reopened as it was left.
        more->click();
        REQUIRE(section->isVisibleTo(&dialog));
    }

    SECTION("A fixed deal is never hidden")
    {
        config.shuffleSeed = 7u;
        NewGameDialog dialog(config);

        QWidget* section = dialog.findChild<QWidget*>("technicalSection");
        QWidget* seed = dialog.findChild<QWidget*>("seed");
        REQUIRE(section != nullptr);
        REQUIRE(seed != nullptr);
        REQUIRE(section->isVisibleTo(&dialog));
        REQUIRE(seed->isVisibleTo(&dialog));
    }
}

TEST_CASE("New Game reopens with the sections as they were left", "[new-game]")
{
    NewGameDialog first(newgame::defaults());

    QToolButton* more = first.findChild<QToolButton*>("moreOptions");
    REQUIRE(more != nullptr);
    more->click();

    NewGameDialog again(first.config());
    QWidget* section = again.findChild<QWidget*>("moreSection");
    QWidget* technical = again.findChild<QWidget*>("technicalSection");
    REQUIRE(section != nullptr);
    REQUIRE(technical != nullptr);
    REQUIRE(section->isVisibleTo(&again));
    REQUIRE_FALSE(technical->isVisibleTo(&again));
}

TEST_CASE("The line-up says who plays, in words, and never the game's shape", "[new-game]")
{
    newgame::Config config = newgame::defaults();
    config.bots = named({ "Ana" });
    config.botLevels = { newgame::BotLevel::LowRisk };
    REQUIRE(newgame::lineupText(config).startsWith(QStringLiteral("You and one bot\n")));

    const newgame::Config watched = watchingConfig(4);
    REQUIRE(newgame::lineupText(watched).startsWith(QStringLiteral("You watch four bots play\n")));

    REQUIRE_FALSE(newgame::lineupText(newgame::defaults()).contains(QStringLiteral("1-8-1")));
    REQUIRE(newgame::lineupText(newgame::defaults())
                .endsWith(newgame::summaryText(newgame::defaults())));
}

TEST_CASE("The opponents slider's height is set in one place", "[new-game]")
{
    NewGameDialog dialog(newgame::defaults());

    QSlider* count = dialog.findChild<QSlider*>("opponents");
    REQUIRE(count != nullptr);

    // The layout takes the larger of the two, so a minimum of its own would change the height.
    REQUIRE(count->minimumSizeHint().height() == count->sizeHint().height());
}

TEST_CASE("More options closed over an open Technical options reopens closed", "[new-game]")
{
    newgame::Config config = newgame::defaults();
    config.shuffleSeed.reset();
    NewGameDialog first(config);

    QToolButton* more = first.findChild<QToolButton*>("moreOptions");
    QToolButton* technical = first.findChild<QToolButton*>("technicalOptions");
    REQUIRE(more != nullptr);
    REQUIRE(technical != nullptr);

    more->click();
    technical->click();
    more->click();

    NewGameDialog again(first.config());
    QWidget* section = again.findChild<QWidget*>("moreSection");
    QToolButton* reopened = again.findChild<QToolButton*>("moreOptions");
    REQUIRE(section != nullptr);
    REQUIRE(reopened != nullptr);
    REQUIRE_FALSE(section->isVisibleTo(&again));

    // Technical options is still open inside it, as it was left.
    reopened->click();
    QWidget* seed = again.findChild<QWidget*>("technicalSection");
    REQUIRE(seed != nullptr);
    REQUIRE(seed->isVisibleTo(&again));
}

TEST_CASE("Typing a bot's drawn name as yours draws the bot another", "[new-game]")
{
    NewGameDialog dialog(newgame::defaults());

    QLineEdit* yours = dialog.findChild<QLineEdit*>("humanName");
    QLineEdit* bot = dialog.findChild<QLineEdit*>("botName0");
    QPushButton* deal = dialog.findChild<QPushButton*>("deal");
    REQUIRE(yours != nullptr);
    REQUIRE(bot != nullptr);
    REQUIRE(deal != nullptr);

    const QString drawn = bot->text();
    yours->setText(drawn.toLower());

    REQUIRE(bot->text().compare(drawn, Qt::CaseInsensitive) != 0);
    REQUIRE(deal->isEnabled());

    // A name you typed into the row is yours to keep, and the clash is reported instead.
    bot->setText(QStringLiteral("Zamfira"));
    yours->setText(QStringLiteral("Zamfira"));
    REQUIRE(bot->text() == QStringLiteral("Zamfira"));
    REQUIRE_FALSE(deal->isEnabled());
}

TEST_CASE("Opening More options near the bottom of the screen keeps the dialog on it", "[new-game]")
{
    newgame::Config config = newgame::defaults();
    config.shuffleSeed.reset();
    NewGameDialog dialog(config);

    dialog.show();
    QCoreApplication::processEvents();

    const QRect room = dialog.screen()->availableGeometry();
    dialog.move(room.left() + 40, room.bottom() - dialog.frameGeometry().height() - 10);
    QCoreApplication::processEvents();

    QToolButton* more = dialog.findChild<QToolButton*>("moreOptions");
    REQUIRE(more != nullptr);
    more->click();
    QCoreApplication::processEvents();

    INFO("dialog " << dialog.frameGeometry().y() << " to " << dialog.frameGeometry().bottom()
                   << ", screen to " << room.bottom());
    REQUIRE(dialog.height() > 300);
    REQUIRE(room.contains(dialog.frameGeometry()));
}

TEST_CASE("Tab goes through the dialog top to bottom", "[new-game]")
{
    newgame::Config config = newgame::defaults();
    config.moreOptions = true;
    config.technicalOptions = true;
    NewGameDialog dialog(config);

    QWidget* start = dialog.findChild<QWidget*>("humanName");
    REQUIRE(start != nullptr);

    // The named controls in the order Tab reaches them, once round.
    QStringList reached;
    QWidget* at = start;

    do
    {
        if(!at->objectName().isEmpty() && !reached.contains(at->objectName()))
            reached << at->objectName();
        at = at->nextInFocusChain();
    }
    while(at != start);

    const QStringList expected{ "humanName",    "humanGender", "moreOptions",   "playing",
                                "watching",     "opponents",   "botName0",      "botGender0",
                                "botLevel0",    "botName2",    "botLevel2",     "structure181",
                                "structure818", "speed",       "waitEachRound", "technicalOptions",
                                "fixedDeal",    "seed",        "cancel",        "deal" };

    qsizetype last = -1;

    for(const QString& name : expected)
    {
        INFO(name.toStdString() << " in " << reached.join(QStringLiteral(", ")).toStdString());
        const qsizetype index = reached.indexOf(name);
        REQUIRE(index > last);
        last = index;
    }
}
