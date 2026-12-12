#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>

#include "CardStringMaker.h"
#include "GameFixtures.h"
#include "RomanianTranslation.h"
#include "WindowDriving.h"

#include "engine/GameController.h"
#include "engine/Prompts.h"
#include "tutorial/Coach.h"
#include "tutorial/Lesson.h"
#include "tutorial/TutorialDeal.h"
#include "ui/LanguageDialog.h"

#include <romanian_whist/Card.h>
#include <romanian_whist/Seat.h>

#include <QCoreApplication>
#include <QObject>
#include <QRegularExpression>
#include <QString>

#include <algorithm>
#include <cstddef>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <utility>
#include <vector>

using namespace tutorial;

using Catch::Matchers::ContainsSubstring;
using romanian_whist::Card;
using romanian_whist::Rank;
using romanian_whist::Seat;
using romanian_whist::Suit;

namespace
{

struct RunningIn
{
    explicit RunningIn(language::Language language) { language::setCurrent(language); }
    ~RunningIn() { language::setCurrent(language::Language::English); }

    RunningIn(const RunningIn&) = delete;
    RunningIn& operator=(const RunningIn&) = delete;
};

std::vector<QString> fourNames()
{
    return { QStringLiteral("John"), QStringLiteral("Carol"), QStringLiteral("You"),
             QStringLiteral("Bob") };
}

std::vector<QString> namesOf(const GameDeal& deal)
{
    std::vector<QString> names;

    for(const PlayerProfile& profile : deal.profiles)
        names.push_back(QString::fromStdString(profile.name));

    return names;
}

// What the coach did while the whole lesson was played against the real stepped game, each press
// being the right one.
struct Walk
{
    std::vector<Step> steps;
    std::size_t received = 0;
    std::size_t released = 0;
    bool gameOver = false;
    bool finished = false;

    // Whether the game had run to its end while In a full game was on show.
    bool overAtFullGame = false;

    // The most steps held and not let go at once, and whether a release found nothing held.
    std::size_t mostHeld = 0;
    bool strayRelease = false;
};

// Presses on a step that asks for something else, which must all be refused and change nothing.
void pressWrongThings(Coach& coach, const Step& step, const PlayPrompt& hand)
{
    const int number = step.number;

    if(step.ending != Ending::Next)
        coach.next();

    REQUIRE(coach.current() != nullptr);
    CHECK(coach.current()->number == number);

    for(const Ending click : { Ending::LastTrick, Ending::Close, Ending::Continue, Ending::Finish })
    {
        if(click != step.ending)
            CHECK_FALSE(coach.take(click));
    }

    // A bid is wrong at every step but the one that asks for it, and then only the one bid is
    // right; likewise a card.
    for(unsigned int bet = 0; bet <= 3; bet++)
    {
        if(step.ending != Ending::Bid || step.click.front().index != static_cast<int>(bet))
            CHECK_FALSE(coach.takeBid(bet));
    }

    for(const HandEntry& entry : hand.entries)
    {
        if(step.ending != Ending::Card || !(step.click.front().card == entry.card))
            CHECK_FALSE(coach.takeCard(entry.card));
    }

    CHECK_FALSE(coach.takeCard(Card(Rank::Seven, Suit::Spades)));

    REQUIRE(coach.current() != nullptr);
    CHECK(coach.current()->number == number);
}

Walk walkTheLesson()
{
    Walk walk;

    GameController controller;
    controller.setStepped(true);
    controller.setOpenHands(true);

    Pacing pacing = fixtures::instant();
    pacing.waitAfterEachRound = true;
    controller.prepare(Seat{ kHumanSeat }, pacing);

    GameDeal deal = buildDeal(Gender::Female, 5u);
    Coach coach(namesOf(deal));

    BetPrompt betPrompt;
    PlayPrompt playPrompt;
    std::size_t held = 0;

    QObject context;

    QObject::connect(&controller, &GameController::stepReached, &coach, [&](GameStep step)
    {
        walk.received++;
        held++;
        walk.mostHeld = std::max(walk.mostHeld, held);
        coach.gameStep(step);
    });

    QObject::connect(&controller, &GameController::betRequested, &context, [&](BetPrompt prompt)
    {
        betPrompt = prompt;
        coach.betPrompted();
    });

    QObject::connect(&controller, &GameController::cardRequested, &context, [&](PlayPrompt prompt)
    {
        playPrompt = prompt;
        coach.cardPrompted(prompt);
    });

    QObject::connect(&controller, &GameController::gameOver, &context,
                     [&](std::vector<romanian_whist::Standing>,
                         std::vector<romanian_whist::Standing>) { walk.gameOver = true; });

    QObject::connect(&coach, &Coach::releaseRequested, &context, [&]
    {
        walk.released++;
        walk.strayRelease = walk.strayRelease || held == 0;

        if(held > 0)
            held--;

        controller.releaseStep();
    });

    fixtures::StopOnExit stop(controller);
    controller.start(std::move(deal));

    const auto answerCard = [&](const Card& card)
    {
        const auto at = std::ranges::find_if(playPrompt.entries,
                                             [&](const HandEntry& e) { return e.card == card; });
        REQUIRE(at != playPrompt.entries.end());

        const std::size_t slot = static_cast<std::size_t>(at - playPrompt.entries.begin());
        controller.provider()->submit(playPrompt.promptId, playPrompt.handIndex[slot]);
    };

    int expected = 1;

    while(!coach.isOver())
    {
        REQUIRE(driving::pumpUntil(10000, [&] { return coach.current() || coach.isOver(); }));

        if(coach.isOver())
            break;

        const Step step = *coach.current();
        walk.steps.push_back(step);

        REQUIRE(step.number == expected);
        REQUIRE(step.count == 45);
        expected++;

        // The step after Continue holds the game where it is, whatever the table does meanwhile.
        if(step.number == 41)
        {
            driving::pump(100);
            walk.overAtFullGame = walk.gameOver;
        }

        pressWrongThings(coach, step, playPrompt);

        const std::size_t before = walk.released;

        switch(step.ending)
        {
        case Ending::Next: coach.next(); break;

        case Ending::Bid:
            REQUIRE(coach.takeBid(lesson().humanBid()));
            controller.provider()->submit(betPrompt.promptId, lesson().humanBid());
            break;

        case Ending::Card:
            REQUIRE(coach.takeCard(*step.click.front().card));
            answerCard(*step.click.front().card);
            break;

        case Ending::LastTrick:
            REQUIRE(coach.take(Ending::LastTrick));
            coach.lastTrickShown();
            break;

        case Ending::Close: REQUIRE(coach.take(Ending::Close)); break;

        case Ending::Continue:
            REQUIRE(coach.take(Ending::Continue));
            controller.setPaused(false);
            break;

        case Ending::Finish: REQUIRE(coach.take(Ending::Finish)); break;
        }

        // One press lets go of at most the one step that was held.
        CHECK(walk.released - before <= 1);
    }

    // The game ends by itself once the coach has let its last step go.
    walk.finished = driving::pumpUntil(10000, [&] { return walk.gameOver; });

    return walk;
}

const Step& stepNumber(const Walk& walk, int number)
{
    return walk.steps.at(static_cast<std::size_t>(number) - 1);
}

bool lights(const Step& step, Part part, int seat = -1)
{
    return std::ranges::any_of(step.lit, [&](const Spot& spot)
    { return spot.part == part && (seat < 0 || spot.seat == seat); });
}

// Every name the text asks for was put in, so no placeholder is left showing.
void checkNoPlaceholderLeft(const Walk& walk)
{
    for(const Step& step : walk.steps)
    {
        INFO("step " << step.number);
        CHECK_FALSE(step.title.contains(QRegularExpression(QStringLiteral("%\\d"))));
        CHECK_FALSE(step.body.contains(QRegularExpression(QStringLiteral("%\\d"))));
    }
}

std::set<QString> placeholdersOf(const QString& text)
{
    std::set<QString> found;

    QRegularExpressionMatchIterator all =
        QRegularExpression(QStringLiteral("%\\d+")).globalMatch(text);

    while(all.hasNext())
        found.insert(all.next().captured());

    return found;
}

}

TEST_CASE("The lesson has 45 steps, and each ends as the storyboard says", "[tutorial][coach]")
{
    const std::vector<StepDef>& steps = definitions();
    REQUIRE(steps.size() == 45);

    const std::vector<std::pair<std::size_t, Ending>> asks = {
        { 12, Ending::Bid },      { 19, Ending::Card },  { 23, Ending::LastTrick },
        { 24, Ending::Close },    { 27, Ending::Card },  { 34, Ending::Card },
        { 40, Ending::Continue }, { 45, Ending::Finish }
    };

    for(std::size_t number = 1; number <= steps.size(); number++)
    {
        const auto ask = std::ranges::find(asks, number, &std::pair<std::size_t, Ending>::first);
        const Ending ending = ask != asks.end() ? ask->second : Ending::Next;

        INFO("step " << number);
        CHECK(steps[number - 1].ending == ending);
        CHECK(std::string(steps[number - 1].title) != "");
        CHECK(std::string(steps[number - 1].body) != "");
    }
}

TEST_CASE("The game is Romanian Whist in the English words, and never the bare Whist",
          "[tutorial][coach]")
{
    for(const StepDef& def : definitions())
    {
        for(const char* source : { def.title, def.body })
        {
            INFO(source);

            const QString text = QString::fromUtf8(source);
            CHECK(text.count(QStringLiteral("Whist"))
                  == text.count(QStringLiteral("Romanian Whist")));
        }
    }
}

TEST_CASE("The coach walks the whole lesson against the real game, one press at a time",
          "[tutorial][coach]")
{
    const Walk walk = walkTheLesson();

    REQUIRE(walk.steps.size() == 45);
    CHECK(walk.finished);

    // Every game step the coach received was let go once and never twice, and never two at
    // a time: the game stood in one callback at once.
    CHECK(walk.released == walk.received);
    CHECK_FALSE(walk.overAtFullGame);
    CHECK(walk.mostHeld <= 1);
    CHECK_FALSE(walk.strayRelease);

    // The words, with the seats' names put in.
    CHECK(stepNumber(walk, 1).title == "Welcome!");

    // The first steps: the deal comes before the cards are dealt, and the open cards after.
    const std::vector<QString> firstTitles = { "Welcome!",   "The players",
                                               "The rounds", "Forehead and Hidden",
                                               "The deal",   "Open cards, only here",
                                               "Your cards", "The trump" };

    for(std::size_t i = 0; i < firstTitles.size(); i++)
    {
        INFO("step " << i + 1);
        CHECK(walk.steps.at(i).title == firstTitles[i]);
    }

    CHECK_THAT(stepNumber(walk, 2).body.toStdString(),
               ContainsSubstring("John at the top, Carol on the right, Bob on the left"));
    CHECK(stepNumber(walk, 10).title == "John bids 2");
    CHECK(stepNumber(walk, 11).title == "Carol bids 0");
    CHECK(stepNumber(walk, 14).title == "Bob bids 2");
    CHECK(stepNumber(walk, 41).title == "Runs");
    CHECK_THAT(stepNumber(walk, 6).body.toStdString(),
               ContainsSubstring("cards are shown face up beside their names"));
    CHECK_THAT(stepNumber(walk, 13).body.toStdString(),
               ContainsSubstring("Here Bob bids last. John bid 2. Carol bid 0"));
    CHECK_THAT(stepNumber(walk, 20).body.toStdString(),
               ContainsSubstring("Bob holds a club and a trump"));
    checkNoPlaceholderLeft(walk);
    CHECK_THAT(stepNumber(walk, 22).body.toStdString(),
               ContainsSubstring("bid (B), tricks won (T)"));
    CHECK_THAT(stepNumber(walk, 22).body.toStdString(),
               ContainsSubstring("points (Pts) and run (Run)"));

    // What each step lights.
    CHECK(stepNumber(walk, 1).lit.empty());
    CHECK(stepNumber(walk, 2).lit.size() == 4);
    CHECK(lights(stepNumber(walk, 3), Part::RoundPanel));
    CHECK(stepNumber(walk, 4).lit.empty());

    // The deal rings the words on the round panel, and the open cards come after it.
    CHECK(lights(stepNumber(walk, 5), Part::RoundPanel));
    CHECK(lights(stepNumber(walk, 5), Part::CardsDealt));
    CHECK(stepNumber(walk, 6).lit.size() == 3);
    CHECK(lights(stepNumber(walk, 6), Part::OpenCards, 0));
    CHECK(lights(stepNumber(walk, 6), Part::OpenCards, 1));
    CHECK(lights(stepNumber(walk, 6), Part::OpenCards, 3));
    CHECK(lights(stepNumber(walk, 7), Part::Hand));
    CHECK(lights(stepNumber(walk, 8), Part::Trump));
    CHECK(lights(stepNumber(walk, 10), Part::PlayerCard, 0));
    CHECK(lights(stepNumber(walk, 10), Part::OpenCards, 0));
    CHECK(lights(stepNumber(walk, 12), Part::BidStrip));
    CHECK(lights(stepNumber(walk, 13), Part::RoundPanel));
    CHECK(lights(stepNumber(walk, 16), Part::TableCard, 0));
    CHECK_FALSE(lights(stepNumber(walk, 16), Part::LeadMark));
    CHECK(stepNumber(walk, 17).lit.size() == 1);
    CHECK(lights(stepNumber(walk, 17), Part::LeadMark));
    CHECK(lights(stepNumber(walk, 21), Part::TableCards));
    CHECK(lights(stepNumber(walk, 22), Part::Scoreboard));
    CHECK(lights(stepNumber(walk, 23), Part::LastTrickButton));
    CHECK(lights(stepNumber(walk, 24), Part::LastTrickSheet));
    CHECK(lights(stepNumber(walk, 36), Part::RoundResults));
    CHECK(lights(stepNumber(walk, 37), Part::RoundRow, 2));
    CHECK(lights(stepNumber(walk, 38), Part::RoundRow, 0));
    CHECK(lights(stepNumber(walk, 38), Part::RoundRow, 3));
    CHECK(lights(stepNumber(walk, 39), Part::RoundRow, 1));
    CHECK(lights(stepNumber(walk, 40), Part::RoundContinue));
    CHECK(lights(stepNumber(walk, 41), Part::Scoreboard));
    CHECK(lights(stepNumber(walk, 41), Part::RunColumn));
    CHECK(lights(stepNumber(walk, 42), Part::Standings));
    CHECK(lights(stepNumber(walk, 43), Part::FinalHistory));
    CHECK(lights(stepNumber(walk, 44), Part::MenuBar));
    CHECK(lights(stepNumber(walk, 45), Part::FinalNewGame));
    CHECK(lights(stepNumber(walk, 45), Part::FinalMainMenu));

    // The rings, on the card or the control each ask is about.
    const Spot& bid = stepNumber(walk, 12).click.front();
    CHECK(bid.part == Part::BidButton);
    CHECK(bid.index == 0);

    const std::vector<std::pair<int, Card>> asked = {
        { 19, Card(Rank::Queen, Suit::Clubs) },
        { 27, Card(Rank::Jack, Suit::Clubs) },
        { 34, Card(Rank::Ten, Suit::Clubs) },
    };

    for(const auto& [number, card] : asked)
    {
        INFO("step " << number);
        const Step& step = stepNumber(walk, number);

        REQUIRE(step.click.size() == 1);
        CHECK(step.click.front().part == Part::HandCard);
        CHECK(step.click.front().card == card);

        // Always the leftmost of what you still hold, so the 1 key plays it.
        CHECK(step.click.front().index == 0);
    }

    const auto ringedOpen = [&](int number, int seat, const Card& card)
    {
        const Step& step = stepNumber(walk, number);

        return std::ranges::any_of(step.lit, [&](const Spot& spot) {
            return spot.part == Part::OpenCard && spot.seat == seat && spot.card == card
                && spot.ring;
        });
    };

    CHECK(ringedOpen(18, 1, Card(Rank::King, Suit::Clubs)));
    CHECK(ringedOpen(26, 1, Card(Rank::Nine, Suit::Spades)));
    CHECK(ringedOpen(28, 3, Card(Rank::Jack, Suit::Hearts)));
}

TEST_CASE("A step that ends with Next rings all it lights unless it names a ring",
          "[tutorial][coach]")
{
    const std::vector<StepDef>& steps = definitions();

    for(std::size_t i = 0; i < steps.size(); i++)
    {
        const StepDef& step = steps[i];
        INFO("step " << i + 1);

        if(step.ending != Ending::Next)
        {
            continue;
        }

        // The steps that name a ring: the three that ring a card of the open hands, the deal, which
        // rings the cards dealt on the round panel, and the one that rings the run column.
        const bool names = i + 1 == 5 || i + 1 == 18 || i + 1 == 26 || i + 1 == 28 || i + 1 == 41;

        for(const Spot& spot : step.lit)
        {
            const bool named = spot.part == Part::OpenCard || spot.part == Part::CardsDealt
                            || spot.part == Part::RunColumn;

            CHECK(spot.ring == (!names || named));
        }
    }

    // Step 20: Bob's panel and his two cards, and the Ace on the felt.
    std::vector<Part> lit;

    for(const Spot& spot : steps[19].lit)
        lit.push_back(spot.part);

    CHECK(lit
          == std::vector<Part>{ Part::PlayerCard, Part::OpenCard, Part::OpenCard,
                                Part::TableCard });
}

TEST_CASE("A step that is not the one asked for takes no click, and Next no ask",
          "[tutorial][coach]")
{
    // The same walk, which presses every wrong thing at every step before the right one
    // (pressWrongThings()), and so reaches the last step only if each was refused.
    const Walk walk = walkTheLesson();

    CHECK(walk.steps.size() == 45);
}

TEST_CASE("The coach does nothing by itself and does nothing after it was left",
          "[tutorial][coach]")
{
    Coach coach(fourNames());

    int released = 0;
    int left = 0;
    QObject context;

    QObject::connect(&coach, &Coach::releaseRequested, &context, [&] { released++; });
    QObject::connect(&coach, &Coach::leaveRequested, &context, [&] { left++; });

    // Nothing is shown before the game has said anything, and Next has nothing to end.
    CHECK(coach.current() == nullptr);
    coach.next();
    CHECK(coach.current() == nullptr);

    coach.gameStep(GameStep{ StepKind::GameStarted });
    REQUIRE(coach.current() != nullptr);
    CHECK(coach.current()->number == 1);

    // Held until a press: no timer, no release.
    CHECK(released == 0);

    coach.leave();

    CHECK(left == 1);
    CHECK(coach.isOver());
    CHECK(coach.current() == nullptr);

    // A step reached after leaving is let go at once, and Leave said once.
    coach.gameStep(GameStep{ StepKind::RoundStarted });
    CHECK(released == 1);

    coach.leave();
    CHECK(left == 1);
}

TEST_CASE("A step after a card waits for the table to stop moving", "[tutorial][coach]")
{
    Coach coach(fourNames());

    // To step 16, John's first card: the steps before it end on Next, or on what the game says.
    const auto press = [&]
    {
        coach.next();
    };

    coach.gameStep(GameStep{ StepKind::GameStarted });
    for(int i = 0; i < 5; i++)
        press();

    coach.gameStep(GameStep{ StepKind::RoundStarted });
    for(int i = 0; i < 4; i++)
        press();

    coach.gameStep(GameStep{ StepKind::BetRequested, 0 });
    coach.gameStep(GameStep{ StepKind::BetPlaced, 0 });
    REQUIRE(coach.current() != nullptr);
    CHECK(coach.current()->number == 10);

    // The table is moving when John's bid is in: the bubble waits for it.
    press();
    coach.motion(true);
    coach.gameStep(GameStep{ StepKind::BetRequested, 1 });
    coach.gameStep(GameStep{ StepKind::BetPlaced, 1 });

    CHECK(coach.current() == nullptr);

    coach.motion(false);

    REQUIRE(coach.current() != nullptr);
    CHECK(coach.current()->number == 11);
}

TEST_CASE("A body is in paragraphs where a click is asked for, after what was led, and in the "
          "step on Forehead and Hidden",
          "[tutorial][coach]")
{
    // The breaks of each step's body: the sentence that says what to click or press is a paragraph
    // of its own.
    const std::map<std::size_t, int> breaks = { { 4, 3 },  { 12, 1 }, { 19, 2 }, { 20, 1 },
                                                { 23, 1 }, { 24, 1 }, { 27, 1 }, { 34, 1 },
                                                { 40, 1 }, { 45, 1 } };

    for(std::size_t number = 1; number <= definitions().size(); number++)
    {
        INFO("step " << number);

        const auto found = breaks.find(number);
        const int want = found != breaks.end() ? found->second : 0;

        CHECK(QString::fromUtf8(definitions()[number - 1].body).count(QStringLiteral("\n\n"))
              == want);
    }

    // The two words that head a paragraph stand alone on its first line: a line break, not a
    // paragraph, between each and what it says.
    const QString forehead = QString::fromUtf8(definitions()[3].body);

    CHECK(forehead.count(QStringLiteral("\n")) == 8);
    CHECK(forehead.contains(QStringLiteral("\n\nForehead\nNormally, ")));
    CHECK(forehead.contains(QStringLiteral("\n\nHidden\nIn a Hidden round ")));
}

TEST_CASE("Every word of the tutorial is in Romanian, with the same places for the names",
          "[tutorial][coach]")
{
    const RomanianTranslation romanian;
    const RunningIn running(language::Language::Romanian);

    const auto english = [](const char* source)
    {
        return QString::fromUtf8(source);
    };
    const auto inRomanian = [](const char* source)
    {
        return QCoreApplication::translate("tutorial", source);
    };

    for(std::size_t i = 0; i < definitions().size(); i++)
    {
        const StepDef& def = definitions()[i];
        INFO("step " << i + 1);

        for(const char* source : { def.title, def.body })
        {
            INFO(source);
            CHECK(inRomanian(source) != english(source));
            CHECK(placeholdersOf(inRomanian(source)) == placeholdersOf(english(source)));
            CHECK(inRomanian(source).count(QStringLiteral("\n\n"))
                  == english(source).count(QStringLiteral("\n\n")));

            // The game is Whist in Romanian, not Whist românesc.
            CHECK_FALSE(inRomanian(source).contains(QStringLiteral("Whist rom"),
                                                    Qt::CaseInsensitive));
        }
    }

    CHECK(Coach::nextLabel() == QString::fromUtf8("Mai departe"));
    CHECK(Coach::leaveLabel() == QString::fromUtf8("Ieși din tutorial"));
    CHECK(Coach::stepLabel(3, 45) == QString::fromUtf8("Pasul 3 din 45"));
}

TEST_CASE("The tutorial speaks Romanian with Romanian names and the scoreboard's own headings",
          "[tutorial][coach]")
{
    const RomanianTranslation romanian;
    const RunningIn running(language::Language::Romanian);

    const Walk walk = walkTheLesson();

    REQUIRE(walk.steps.size() == 45);

    CHECK(stepNumber(walk, 1).title == QString::fromUtf8("Bine ai venit!"));
    CHECK(stepNumber(walk, 10).title == QString::fromUtf8("Dănuț pariază 2"));
    CHECK(stepNumber(walk, 12).title == QString::fromUtf8("Pariul tău"));
    CHECK_THAT(stepNumber(walk, 22).body.toStdString(),
               ContainsSubstring("licitația (L), mâinile făcute (F), punctele (Pct) și seria "
                                 "(Serie)"));
    CHECK_THAT(stepNumber(walk, 2).body.toStdString(),
               ContainsSubstring("Dănuț sus, Mihai în dreapta, Adiță în stânga"));
    CHECK_THAT(stepNumber(walk, 13).body.toStdString(),
               ContainsSubstring("Adiță pariază ultimul. Dănuț a licitat 2. Mihai a licitat 0"));
    CHECK_THAT(stepNumber(walk, 20).body.toStdString(),
               ContainsSubstring("Adiță are și treflă, și atu"));

    // Each of the two special rounds is named alone on the line above what is said of it.
    CHECK(stepNumber(walk, 4).title == QString::fromUtf8("Fruntea și Neveul"));
    CHECK_THAT(stepNumber(walk, 6).body.toStdString(),
               ContainsSubstring("cărțile celorlalți jucători sunt arătate cu fața în sus"));
    CHECK_THAT(stepNumber(walk, 4).body.toStdString(),
               ContainsSubstring("\n\nFruntea\nÎn mod normal, la o rundă"));
    CHECK_THAT(stepNumber(walk, 4).body.toStdString(),
               ContainsSubstring("\n\nNeveul\nCând se joacă Neveul, nimeni"));
    CHECK(stepNumber(walk, 41).title == QString::fromUtf8("Serii"));
    checkNoPlaceholderLeft(walk);
}
