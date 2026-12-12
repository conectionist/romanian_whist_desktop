#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <catch2/matchers/catch_matchers_exception.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>

#include "CardStringMaker.h"
#include "GameFixtures.h"
#include "RomanianTranslation.h"

#include "engine/GameController.h"
#include "paint/Avatars.h"
#include "tutorial/Lesson.h"
#include "tutorial/ScriptedMoveProvider.h"
#include "tutorial/TutorialDeal.h"
#include "ui/LanguageDialog.h"

#include <romanian_whist/Card.h>
#include <romanian_whist/GameEngine.h>

#include <QObject>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

using namespace romanian_whist;

using Catch::Matchers::ContainsSubstring;
using Catch::Matchers::MessageMatches;

namespace
{
const Card AceClubs{ Rank::Ace, Suit::Clubs };
const Card KingClubs{ Rank::King, Suit::Clubs };
const Card QueenClubs{ Rank::Queen, Suit::Clubs };
const Card JackClubs{ Rank::Jack, Suit::Clubs };
const Card TenClubs{ Rank::Ten, Suit::Clubs };
const Card NineClubs{ Rank::Nine, Suit::Clubs };
const Card AceSpades{ Rank::Ace, Suit::Spades };
const Card NineSpades{ Rank::Nine, Suit::Spades };
const Card SevenDiamonds{ Rank::Seven, Suit::Diamonds };
const Card EightDiamonds{ Rank::Eight, Suit::Diamonds };
const Card NineDiamonds{ Rank::Nine, Suit::Diamonds };
const Card JackHearts{ Rank::Jack, Suit::Hearts };
const Card TenHearts{ Rank::Ten, Suit::Hearts };
const Card AceHearts{ Rank::Ace, Suit::Hearts };

constexpr unsigned int kHuman = tutorial::kHumanSeat;

// Holds the language the app runs in for one case, and puts English back after it, as every other
// case asserts English and Catch2 runs them in a random order.
struct RunningIn
{
    explicit RunningIn(language::Language language) { language::setCurrent(language); }
    ~RunningIn() { language::setCurrent(language::Language::English); }

    RunningIn(const RunningIn&) = delete;
    RunningIn& operator=(const RunningIn&) = delete;
};

// What a whole game of the tutorial's deal did, as the signals told it.
struct Played
{
    bool finished = false;
    int overCount = 0;
    int failedCount = 0;
    std::string failure;

    std::vector<std::pair<unsigned int, unsigned int>> bids;
    std::vector<std::pair<unsigned int, Card>> plays;
    std::vector<std::pair<unsigned int, unsigned int>> winners;
    std::vector<Standing> standings;
    std::vector<Standing> champions;

    std::vector<BetPrompt> betPrompts;
    std::vector<PlayPrompt> playPrompts;
    std::vector<std::shared_ptr<const GameSnapshot>> frames;
    std::vector<GameStep> steps;

    // The total of `seat` when the game ended.
    int scoreOf(unsigned int seat) const
    {
        for(const Standing& standing : standings)
            if(standing.seat.index == seat)
                return standing.score;

        return 0;
    }
};

// Plays `deal` through a real controller, with you answering from `answers`: the bid, and in each
// trick the card the lesson says. Everything is read on the game thread, in the signals, and
// looked at only after the controller has stopped.
Played play(GameDeal deal, const tutorial::Lesson& answers, bool stepped, bool openHands = false)
{
    Played played;
    const unsigned int bid = answers.humanBid();
    const std::vector<Card> cards = answers.humanPlays();

    GameController controller;
    controller.setStepped(stepped);
    controller.setOpenHands(openHands);
    controller.prepare(Seat{ kHuman }, fixtures::instant());

    GameBridge* bridge = controller.bridge();
    QObject context;

    QObject::connect(bridge, &GameBridge::betRequested, &context,
                     [&played, &controller, bid](BetPrompt prompt)
    {
        const unsigned int id = prompt.promptId;
        played.betPrompts.push_back(std::move(prompt));
        controller.provider()->submit(id, bid);
    }, Qt::DirectConnection);

    QObject::connect(bridge, &GameBridge::cardRequested, &context,
                     [&played, &controller, cards](PlayPrompt prompt)
    {
        const std::size_t trick = played.playPrompts.size();

        // The card the lesson asks for, found in the hand as the prompt lays it out. Any legal
        // card when there is none, so a wrong script ends the game rather than parking it.
        std::size_t slot = fixtures::firstLegalSlot(prompt);

        for(std::size_t i = 0; trick < cards.size() && i < prompt.entries.size(); i++)
            if(prompt.entries[i].card == cards[trick])
                slot = i;

        const unsigned int id = prompt.promptId;
        const std::size_t index = prompt.handIndex[slot];
        played.playPrompts.push_back(std::move(prompt));
        controller.provider()->submit(id, index);
    }, Qt::DirectConnection);

    QObject::connect(bridge, &GameBridge::betPlaced, &context,
                     [&played](unsigned int seat, unsigned int bet)
    { played.bids.emplace_back(seat, bet); }, Qt::DirectConnection);

    QObject::connect(bridge, &GameBridge::cardPlayed, &context,
                     [&played](unsigned int seat, Card card)
    { played.plays.emplace_back(seat, card); }, Qt::DirectConnection);

    QObject::connect(bridge, &GameBridge::trickWon, &context,
                     [&played](unsigned int seat, unsigned int trick)
    { played.winners.emplace_back(seat, trick); }, Qt::DirectConnection);

    QObject::connect(bridge, &GameBridge::stateChanged, &context,
                     [&played](std::shared_ptr<const GameSnapshot> snapshot)
    { played.frames.push_back(std::move(snapshot)); }, Qt::DirectConnection);

    QObject::connect(bridge, &GameBridge::gameOver, &context,
                     [&played](std::vector<Standing> standings, std::vector<Standing> winners)
    {
        played.standings = std::move(standings);
        played.champions = std::move(winners);
    }, Qt::DirectConnection);

    fixtures::StepWatcher watcher(*bridge);
    watcher.releaseAtOnce();

    fixtures::Outcome outcome(controller);

    controller.start(std::move(deal));

    played.finished = outcome.await();
    controller.stop();

    played.overCount = outcome.overCount;
    played.failedCount = outcome.failedCount;
    played.failure = outcome.failureMessage();
    played.steps = watcher.steps();

    return played;
}

tutorial::Lesson wrongLesson(const std::string& how)
{
    tutorial::Lesson script = tutorial::lesson();

    if(how == "a card the seat does not hold")
        script.tricks[1].cards[1] = AceHearts;
    else if(how == "a script that ends before the round")
        script.tricks.pop_back();
    else if(how == "a bid the round forbids")
        script.bids[3] = 1;

    return script;
}
}

TEST_CASE("The lesson is one round of three cards, played out", "[tutorial]")
{
    const tutorial::Lesson& script = tutorial::lesson();

    REQUIRE(tutorial::kSeatCount == 4);
    REQUIRE(kHuman == 2);

    REQUIRE(script.hands.size() == 4);
    REQUIRE(script.bids == std::vector<unsigned int>{ 2, 0, 0, 2 });
    REQUIRE(script.trump == TenHearts);
    REQUIRE(script.tricks.size() == 3);

    REQUIRE(script.hands[0] == std::vector<Card>{ AceClubs, AceSpades, SevenDiamonds });
    REQUIRE(script.hands[1] == std::vector<Card>{ KingClubs, NineSpades, NineDiamonds });
    REQUIRE(script.hands[2] == std::vector<Card>{ QueenClubs, JackClubs, TenClubs });
    REQUIRE(script.hands[3] == std::vector<Card>{ NineClubs, JackHearts, EightDiamonds });

    // The tricks, each in play order from its leader.
    REQUIRE(script.tricks[0].leader == 0);
    REQUIRE(script.tricks[0].cards
            == std::vector<Card>{ AceClubs, KingClubs, QueenClubs, NineClubs });
    REQUIRE(script.tricks[1].leader == 0);
    REQUIRE(script.tricks[1].cards
            == std::vector<Card>{ AceSpades, NineSpades, JackClubs, JackHearts });
    REQUIRE(script.tricks[2].leader == 3);
    REQUIRE(script.tricks[2].cards
            == std::vector<Card>{ EightDiamonds, SevenDiamonds, NineDiamonds, TenClubs });

    SECTION("each seat plays the cards it was dealt, once each")
    {
        for(unsigned int seat = 0; seat < 4; seat++)
        {
            std::vector<Card> plays = script.playsOf(seat);
            std::vector<Card> hand = script.hands[seat];

            std::sort(plays.begin(), plays.end(),
                      [](const Card& a, const Card& b) { return a.toString() < b.toString(); });
            std::sort(hand.begin(), hand.end(),
                      [](const Card& a, const Card& b) { return a.toString() < b.toString(); });

            REQUIRE(plays == hand);
        }
    }

    SECTION("what you are expected to answer comes from the same data")
    {
        REQUIRE(script.humanBid() == 0);
        REQUIRE(script.humanPlays() == std::vector<Card>{ QueenClubs, JackClubs, TenClubs });
        REQUIRE(script.playsOf(3) == std::vector<Card>{ NineClubs, JackHearts, EightDiamonds });
    }

    SECTION("the round is the engine's own, with the hands and the trump")
    {
        const RoundSetup round = script.round();

        REQUIRE(round.cards == 3);
        REQUIRE(round.type == RoundType::Normal);
        REQUIRE(round.hands == script.hands);
        REQUIRE(round.trump == TenHearts);
    }

    SECTION("a seat the lesson says nothing of is an error, not a guess")
    {
        REQUIRE_THROWS_AS(script.bidOf(4), std::logic_error);

        tutorial::Lesson shortTrick = script;
        shortTrick.tricks[2].cards.pop_back();

        REQUIRE_THROWS_MATCHES(shortTrick.playsOf(2), std::logic_error,
                               MessageMatches(ContainsSubstring("seat 2")
                                              && ContainsSubstring("trick 3")));
    }
}

TEST_CASE("The scripted provider answers from its script, by position in the hand given",
          "[tutorial]")
{
    tutorial::ScriptedMoveProvider provider(1, "Carol", { 0u, 2u }, { KingClubs, NineSpades });

    const std::vector<Card> hand{ NineSpades, NineDiamonds, KingClubs };
    const BetContext betContext{ hand };

    REQUIRE(provider.makeBet(betContext) == 0);
    REQUIRE(provider.makeBet(betContext) == 2);

    const std::vector<Card> played;
    const PlayContext playContext{ hand, played };

    // Positions in the hand as given, not in any order of the script's own.
    REQUIRE(provider.playCard(playContext) == std::optional<std::size_t>(2));
    REQUIRE(provider.playCard(playContext) == std::optional<std::size_t>(0));
}

TEST_CASE("The scripted provider throws, naming the seat and the card, rather than choose",
          "[tutorial]")
{
    const std::vector<Card> hand{ NineSpades, NineDiamonds };
    const std::vector<Card> played;
    const PlayContext playContext{ hand, played };
    const BetContext betContext{ hand };

    SECTION("a card the seat does not hold")
    {
        tutorial::ScriptedMoveProvider provider(1, "Carol", {}, { KingClubs });

        REQUIRE_THROWS_MATCHES(provider.playCard(playContext), std::logic_error,
                               MessageMatches(ContainsSubstring("seat 1")
                                              && ContainsSubstring("Carol")
                                              && ContainsSubstring(KingClubs.toString())));
    }

    SECTION("no card left in the script")
    {
        tutorial::ScriptedMoveProvider provider(3, "Bob", {}, { NineSpades });

        REQUIRE(provider.playCard(playContext) == std::optional<std::size_t>(0));
        REQUIRE_THROWS_MATCHES(provider.playCard(playContext), std::logic_error,
                               MessageMatches(ContainsSubstring("seat 3")
                                              && ContainsSubstring("Bob")));
    }

    SECTION("no bid left in the script")
    {
        tutorial::ScriptedMoveProvider provider(0, "John", { 1u }, {});

        REQUIRE(provider.makeBet(betContext) == 1);
        REQUIRE_THROWS_MATCHES(provider.makeBet(betContext), std::logic_error,
                               MessageMatches(ContainsSubstring("seat 0")
                                              && ContainsSubstring("John")));
    }
}

TEST_CASE("The tutorial's deal has three scripted seats and one left for you", "[tutorial]")
{
    const GameDeal deal = tutorial::buildDeal(Gender::Female, 7u);

    REQUIRE(deal.setup.seats.size() == 4);
    REQUIRE(deal.profiles.size() == 4);
    REQUIRE(deal.observers.empty());

    // As newgame::buildDeal() leaves yours: the controller fills this one.
    for(unsigned int seat = 0; seat < 4; seat++)
        REQUIRE((deal.setup.seats[seat].moveProvider == nullptr) == (seat == kHuman));

    for(unsigned int seat = 0; seat < 4; seat++)
        REQUIRE(deal.setup.seats[seat].name == deal.profiles[seat].name);

    // The one round, dealt as the lesson has it, whatever the seed.
    REQUIRE(deal.setup.rounds.size() == 1);
    REQUIRE(deal.setup.rounds[0].hands == tutorial::lesson().hands);
    REQUIRE(deal.setup.rounds[0].trump == TenHearts);
    REQUIRE(deal.setup.rounds[0].type == RoundType::Normal);
    REQUIRE_FALSE(deal.setup.endWithForeheadAndHidden);
    REQUIRE_FALSE(deal.setup.all1GamesAreForehead);
}

TEST_CASE("A lesson that is not four hands is refused when the deal is built", "[tutorial]")
{
    tutorial::Lesson script = tutorial::lesson();
    script.hands.pop_back();

    REQUIRE_THROWS_AS(tutorial::buildDeal(script, Gender::Male), std::logic_error);
}

TEST_CASE("The tutorial's deal plays through with you at seat 2", "[tutorial]")
{
    // With every step released at once and without stepping: the hold is the only difference.
    const bool stepped = GENERATE(false, true);
    const std::optional<std::uint32_t> seed = GENERATE(std::optional<std::uint32_t>(),
                                                       std::optional<std::uint32_t>(11u));
    INFO("stepped " << stepped);

    const Played played = play(tutorial::buildDeal(Gender::Male, seed), tutorial::lesson(),
                               stepped);

    REQUIRE(played.finished);
    REQUIRE(played.failure == "");
    REQUIRE(played.failedCount == 0);
    REQUIRE(played.overCount == 1);

    using Pair = std::pair<unsigned int, unsigned int>;

    // The bids in the order asked, seat 0 first, and the last bidder's 1 never offered to you.
    REQUIRE(played.bids == std::vector<Pair>{ { 0, 2 }, { 1, 0 }, { 2, 0 }, { 3, 2 } });

    // Every card as scripted, in play order.
    std::vector<std::pair<unsigned int, Card>> expected;

    for(const tutorial::ScriptedTrick& trick : tutorial::lesson().tricks)
    {
        for(std::size_t i = 0; i < trick.cards.size(); i++)
        {
            const auto seat = static_cast<unsigned int>((trick.leader + i) % 4);
            expected.emplace_back(seat, trick.cards[i]);
        }
    }

    REQUIRE(played.plays == expected);

    // The engine's own winners: the highest club, the only trump, the highest diamond.
    REQUIRE(played.winners == std::vector<Pair>{ { 0, 1 }, { 3, 2 }, { 1, 3 } });

    REQUIRE(played.scoreOf(0) == -1);
    REQUIRE(played.scoreOf(1) == -1);
    REQUIRE(played.scoreOf(2) == 5);
    REQUIRE(played.scoreOf(3) == -1);

    REQUIRE(played.champions.size() == 1);
    REQUIRE(played.champions[0].seat.index == kHuman);

    // You were asked four times, and the last trick's answer was the one card you held.
    REQUIRE(played.betPrompts.size() == 1);
    REQUIRE_FALSE(played.betPrompts[0].forbiddenBet.has_value());
    REQUIRE(played.betPrompts[0].handSize == 3);
    REQUIRE(played.playPrompts.size() == 3);

    for(std::size_t trick = 0; trick < 3; trick++)
    {
        const PlayPrompt& prompt = played.playPrompts[trick];

        REQUIRE(prompt.entries.size() == 3 - trick);

        // Every card you hold was playable, in each of the three.
        REQUIRE(std::all_of(prompt.entries.begin(), prompt.entries.end(),
                            [](const HandEntry& entry) { return entry.legal; }));
    }

    // Every frame knows whose table it is.
    REQUIRE_FALSE(played.frames.empty());
    REQUIRE(std::all_of(played.frames.begin(), played.frames.end(),
                        [](const auto& frame) { return frame->humanSeat == 2; }));

    REQUIRE(played.steps.empty() == !stepped);
}

TEST_CASE("The tutorial's game can carry the other seats' cards in the open", "[tutorial]")
{
    const Played played = play(tutorial::buildDeal(Gender::Female, 3u), tutorial::lesson(), true,
                               true);

    REQUIRE(played.finished);
    REQUIRE(played.overCount == 1);
    REQUIRE_FALSE(played.frames.empty());

    bool sawHands = false;
    bool sawThinned = false;

    for(const auto& frame : played.frames)
    {
        // Yours stay yours: the rack at seat 2 is the player's own hand, which the open cards leave be.
        REQUIRE(frame->seats[kHuman].openHand.empty());

        for(const unsigned int seat : { 0u, 1u, 3u })
        {
            const SeatView& view = frame->seats[seat];

            REQUIRE(view.openHand.size() == view.cardsLeft);

            // The racks stay face down: a Normal round never fills `hand` for another seat.
            REQUIRE(view.hand.empty());

            if(view.openHand.size() == 3)
            {
                std::vector<Card> cards;

                for(const HandEntry& entry : view.openHand)
                    cards.push_back(entry.card);

                std::vector<Card> dealt = tutorial::lesson().hands[seat];

                const auto byName = [](const Card& a, const Card& b)
                {
                    return a.toString() < b.toString();
                };
                std::sort(cards.begin(), cards.end(), byName);
                std::sort(dealt.begin(), dealt.end(), byName);

                REQUIRE(cards == dealt);
                sawHands = true;
            }

            sawThinned = sawThinned || view.openHand.size() == 1;
        }
    }

    REQUIRE(sawHands);
    REQUIRE(sawThinned);
}

TEST_CASE("The bots are named and dressed for the language the tutorial starts in", "[tutorial]")
{
    const Gender humanGender = GENERATE(Gender::Male, Gender::Female);

    // The same three portraits whatever the face drawn for you.
    SECTION("in English")
    {
        const RunningIn english(language::Language::English);
        const GameDeal deal = tutorial::buildDeal(humanGender, 5u);

        REQUIRE(deal.profiles[0] == PlayerProfile{ "John", Gender::Male, "man-white-hair-hat" });
        REQUIRE(deal.profiles[1]
                == PlayerProfile{ "Carol", Gender::Female, "woman-long-brown-hair" });
        REQUIRE(deal.profiles[3] == PlayerProfile{ "Bob", Gender::Male, "man-black-hair-beard" });
        REQUIRE(deal.profiles[2].name == "You");
        REQUIRE(deal.profiles[2].gender == humanGender);
    }

    SECTION("in Romanian, where the second seat is a man")
    {
        const RomanianTranslation translation;
        const RunningIn romanian(language::Language::Romanian);
        const GameDeal deal = tutorial::buildDeal(humanGender, 5u);

        REQUIRE(deal.profiles[0]
                == PlayerProfile{ "D\xC4\x83nu\xC8\x9B", Gender::Male, "man-white-hair-hat" });
        REQUIRE(deal.profiles[1] == PlayerProfile{ "Mihai", Gender::Male, "man-hat-mustache" });
        REQUIRE(deal.profiles[3]
                == PlayerProfile{ "Adi\xC8\x9B\xC4\x83", Gender::Male, "man-black-hair-beard" });
        REQUIRE(deal.profiles[2].name == "Tu");
        REQUIRE(deal.profiles[2].gender == humanGender);

        for(unsigned int seat = 0; seat < 4; seat++)
            REQUIRE(deal.setup.seats[seat].name == deal.profiles[seat].name);
    }
}

TEST_CASE("Your face is a plain portrait for your gender that no bot wears", "[tutorial]")
{
    const Gender gender = GENERATE(Gender::Male, Gender::Female);
    const language::Language shown = GENERATE(language::Language::English,
                                              language::Language::Romanian);

    const RunningIn running(shown);

    std::vector<std::string> faces;

    for(std::uint32_t seed = 0; seed < 40; seed++)
    {
        const GameDeal deal = tutorial::buildDeal(gender, seed);
        const std::string& face = deal.profiles[kHuman].avatar;
        const avatars::Avatar* avatar = avatars::find(face);

        REQUIRE(avatar != nullptr);
        REQUIRE(avatar->strategy.empty());
        REQUIRE(avatars::suits(*avatar, gender));

        for(const unsigned int seat : { 0u, 1u, 3u })
            REQUIRE(face != deal.profiles[seat].avatar);

        // A fixed seed deals the same face again.
        REQUIRE(tutorial::buildDeal(gender, seed).profiles[kHuman].avatar == face);

        faces.push_back(face);
    }

    // Drawn, not fixed: forty seeds do not all come up with one face.
    REQUIRE(std::any_of(faces.begin(), faces.end(),
                        [&faces](const std::string& face) { return face != faces.front(); }));
}

TEST_CASE("A script that breaks the lesson ends the game with a failure that names it",
          "[tutorial]")
{
    const std::string how = GENERATE(std::string("a card the seat does not hold"),
                                     std::string("a script that ends before the round"),
                                     std::string("a bid the round forbids"));
    INFO(how);

    const tutorial::Lesson broken = wrongLesson(how);

    // Answered by the right lesson: it is the bots' script that is wrong.
    const Played played = play(tutorial::buildDeal(broken, Gender::Male), tutorial::lesson(),
                               false);

    REQUIRE(played.finished);
    REQUIRE(played.failedCount == 1);
    REQUIRE(played.overCount == 0);

    if(how == "a card the seat does not hold")
    {
        REQUIRE_THAT(played.failure, ContainsSubstring("seat 1") && ContainsSubstring("Carol")
                                         && ContainsSubstring(AceHearts.toString()));
    }
    else if(how == "a script that ends before the round")
    {
        // Seat 3 leads the last trick, so it is the first asked for a card the script lacks.
        REQUIRE_THAT(played.failure, ContainsSubstring("seat 3") && ContainsSubstring("Bob"));
    }
    else
    {
        // The engine's own refusal, which names the seat that bid.
        REQUIRE_THAT(played.failure, ContainsSubstring("Bob") && ContainsSubstring("bid 1"));
    }
}
