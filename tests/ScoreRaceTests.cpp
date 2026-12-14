#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include "GameFixtures.h"
#include "RomanianTranslation.h"
#include "WindowDriving.h"
#include "engine/GameBridge.h"
#include "ui/ScoreRace.h"
#include "ui/ScoreRaceSheet.h"

#include <romanian_whist/GameEngine.h>

#include <QCoreApplication>
#include <QKeyEvent>
#include <QLabel>
#include <QPixmap>
#include <QPushButton>
#include <QScrollArea>
#include <QScrollBar>
#include <QSlider>
#include <QString>
#include <QTest>
#include <QWidget>

#include <algorithm>
#include <cstddef>
#include <string>
#include <utility>
#include <vector>

using Catch::Approx;
using romanian_whist::Standing;
using namespace scorerace;

// The replay of a game's scores: the model, which has the right answers without a widget, then the
// sheet. Nothing here waits on a clock: the sheet is moved with seekStep() and the model by the
// millisecond.
namespace
{
RoundSeatResult seatResult(const std::string& name, unsigned int index, unsigned int bet,
                           unsigned int taken, int roundScore, int totalScore, bool human = false)
{
    RoundSeatResult seat;
    seat.name = name;
    seat.seatIndex = index;
    seat.isHuman = human;
    seat.hasBet = true;
    seat.bet = bet;
    seat.tricksWon = taken;
    seat.roundScore = roundScore;
    seat.totalScore = totalScore;
    return seat;
}

RoundResult roundOf(unsigned int number, unsigned int cards, std::vector<RoundSeatResult> seats)
{
    RoundResult result;
    result.roundNumber = number;
    result.roundCount = 26;
    result.trickCount = cards;
    result.seats = std::move(seats);
    return result;
}

// Three rounds of a three-seat game. Ana, who is you, hits all three; Bogdan misses the second;
// Cristina misses the first and is paid a streak's ten in the third. The scores after each round
// are 5, 6, -1, then 11, 5, 4, then 16, 11, 20, so the lead changes hands twice.
std::vector<RoundResult> threeRounds()
{
    return { roundOf(1, 1,
                     { seatResult("Ana", 0, 0, 0, 5, 0, true), seatResult("Bogdan", 1, 1, 1, 6, 0),
                       seatResult("Cristina", 2, 1, 0, -1, 0) }),
             roundOf(2, 1,
                     { seatResult("Ana", 0, 1, 1, 6, 5, true), seatResult("Bogdan", 1, 0, 1, -1, 6),
                       seatResult("Cristina", 2, 0, 0, 5, -1) }),
             roundOf(3, 2,
                     { seatResult("Ana", 0, 0, 0, 5, 11, true), seatResult("Bogdan", 1, 1, 1, 6, 5),
                       seatResult("Cristina", 2, 1, 1, 16, 4) }) };
}

SeatView viewOf(unsigned int index, const std::string& name, const std::string& avatar)
{
    SeatView view;
    view.name = name;
    view.seatIndex = index;
    view.avatar = avatar;
    return view;
}

// The table's seats, in an order that is not the seat order, so a face found by position and not
// by seat would be the wrong one.
std::vector<SeatView> threeSeats()
{
    return { viewOf(2, "Cristina", "woman-long-red-hair"),
             viewOf(0, "Ana", "woman-long-brown-hair"), viewOf(1, "Bogdan", "man-hat-mustache") };
}

Series threeSeries()
{
    return fromRounds(threeRounds(), threeSeats());
}

// Two rounds in which Ana and Bogdan are level after the second, behind Cristina's lead in the
// first: 5, 6, 5, then 11, 11, 4. Bogdan led after the first, so a tie keeps him ahead.
std::vector<RoundResult> tiedRounds()
{
    return { roundOf(1, 1,
                     { seatResult("Ana", 0, 0, 0, 5, 0), seatResult("Bogdan", 1, 1, 1, 6, 0),
                       seatResult("Cristina", 2, 0, 0, 5, 0) }),
             roundOf(2, 1,
                     { seatResult("Ana", 0, 1, 1, 6, 5), seatResult("Bogdan", 1, 0, 0, 5, 6),
                       seatResult("Cristina", 2, 1, 0, -1, 5) }),
             roundOf(3, 2,
                     { seatResult("Ana", 0, 0, 0, 5, 11), seatResult("Bogdan", 1, 1, 0, -1, 11),
                       seatResult("Cristina", 2, 0, 0, 5, 4) }) };
}

// Six seats of three rounds, one of whom is paid a streak's ten and another loses ten.
std::vector<RoundResult> sixRounds()
{
    std::vector<RoundResult> rounds;
    const char* const names[] = { "Ana", "Bogdan", "Cristina", "Dan", "Elena", "Florin" };

    for(unsigned int r = 1; r <= 3; r++)
    {
        std::vector<RoundSeatResult> seats;

        for(unsigned int i = 0; i < 6; i++)
        {
            int score = 5;

            // A payout of +10 for Ana and of -10 for Bogdan, in the last round.
            if(r == 3 && i == 0)
                score = 15;

            if(r == 3 && i == 1)
                score = -12;

            seats.push_back(seatResult(names[i], i, i == 1 && r == 3 ? 2 : 0, 0, score,
                                       static_cast<int>(r - 1) * 5, i == 0));
        }

        rounds.push_back(roundOf(r, r, std::move(seats)));
    }

    return rounds;
}

ScoreRaceChart* chartOf(ScoreRaceSheet& sheet)
{
    return driving::requireChild<ScoreRaceChart>(sheet, "raceChart");
}

QPushButton* playOf(ScoreRaceSheet& sheet)
{
    return driving::requireChild<QPushButton>(sheet, "racePlay");
}

QSlider* sliderOf(ScoreRaceSheet& sheet)
{
    return driving::requireChild<QSlider>(sheet, "raceSlider");
}

QString metaOf(ScoreRaceSheet& sheet)
{
    return driving::requireChild<QLabel>(sheet, "raceMeta")->text();
}

QString streakOf(ScoreRaceSheet& sheet)
{
    return driving::requireChild<QLabel>(sheet, "raceStreak")->text();
}

// The bars' whole numbers in player order.
std::vector<int> shown(const Frame& frame)
{
    std::vector<int> numbers;

    for(const Bar& bar : frame.bars)
        numbers.push_back(bar.shown);

    return numbers;
}
}

// ---- the series ----

TEST_CASE("The series starts at nothing and each step is the score after its round", "[race]")
{
    const Series series = threeSeries();

    REQUIRE(series.rounds() == 3);
    REQUIRE(series.steps.size() == 4);

    // Before the first round everyone is at nothing and in seat order.
    REQUIRE(series.steps[0].scores == std::vector<int>{ 0, 0, 0 });
    REQUIRE(series.steps[0].order == std::vector<int>{ 0, 1, 2 });
    REQUIRE(series.steps[0].roundNumber == 0);

    // The total before a round plus its worth, which carries a streak's ten. The totals alone are
    // one round behind: 0, 5, 11 for Ana, never the 5, 11, 16 she scored.
    REQUIRE(series.steps[1].scores == std::vector<int>{ 5, 6, -1 });
    REQUIRE(series.steps[2].scores == std::vector<int>{ 11, 5, 4 });
    REQUIRE(series.steps[3].scores == std::vector<int>{ 16, 11, 20 });

    REQUIRE(series.steps[3].deltas == std::vector<int>{ 5, 6, 16 });
    REQUIRE(series.steps[3].payouts == std::vector<int>{ 0, 0, 10 });

    REQUIRE(series.steps[3].roundNumber == 3);
    REQUIRE(series.steps[3].roundCount == 26);
    REQUIRE(series.steps[3].trickCount == 2);
}

TEST_CASE("The players are named by the rounds and shown with the table's faces", "[race]")
{
    const Series series = threeSeries();

    REQUIRE(series.players.size() == 3);
    REQUIRE(series.players[0].name == QStringLiteral("Ana"));
    REQUIRE(series.players[0].isHuman);
    REQUIRE_FALSE(series.players[1].isHuman);

    // By seat, not by place in the list: the table lists Cristina first.
    REQUIRE(series.players[0].avatar == "woman-long-brown-hair");
    REQUIRE(series.players[1].avatar == "man-hat-mustache");
    REQUIRE(series.players[2].avatar == "woman-long-red-hair");

    // A seat the table does not have draws the bare box.
    const Series faceless = fromRounds(threeRounds(),
                                       { viewOf(0, "Ana", "woman-long-brown-hair") });
    REQUIRE(faceless.players[0].avatar == "woman-long-brown-hair");
    REQUIRE(faceless.players[1].avatar.empty());
}

TEST_CASE("Before any round the race is the table's players at nothing", "[race]")
{
    const Series series = fromRounds({}, threeSeats());

    REQUIRE(series.rounds() == 0);
    REQUIRE(series.players.size() == 3);

    // In seat order, though the table listed Cristina, seat 2, first.
    REQUIRE(series.players[0].name == QStringLiteral("Ana"));
    REQUIRE(series.players[1].name == QStringLiteral("Bogdan"));
    REQUIRE(series.players[2].name == QStringLiteral("Cristina"));

    // Still a frame, standing at the start.
    const Frame frame = frameAt(series, 0, 0.7);
    REQUIRE(frame.bars.size() == 3);
    REQUIRE(shown(frame) == std::vector<int>{ 0, 0, 0 });
    REQUIRE(frame.bars[1].slot == Approx(1.0));
    REQUIRE_FALSE(frame.bars[0].star);

    REQUIRE(fromRounds({}, {}).players.empty());
    REQUIRE(frameAt(Series{}, 0, 0.0).bars.empty());
}

TEST_CASE("A seat a round does not name keeps its score", "[race]")
{
    std::vector<RoundResult> rounds = threeRounds();
    rounds[1].seats.pop_back();

    const Series series = fromRounds(rounds, {});

    REQUIRE(series.steps[2].scores == std::vector<int>{ 11, 5, -1 });
    REQUIRE(series.steps[2].deltas == std::vector<int>{ 6, -1, 0 });
}

// ---- order, places and the axis ----

TEST_CASE("A tie keeps the order the step before had", "[race]")
{
    REQUIRE(order({ 0, 1, 2 }, { 5, 5, 0 }) == std::vector<int>{ 0, 1, 2 });
    REQUIRE(order({ 1, 0, 2 }, { 5, 5, 0 }) == std::vector<int>{ 1, 0, 2 });

    // Strictly ahead is what passes.
    REQUIRE(order({ 0, 1 }, { 3, 3 }) == std::vector<int>{ 0, 1 });
    REQUIRE(order({ 0, 1 }, { 3, 4 }) == std::vector<int>{ 1, 0 });
    REQUIRE(order({ 0, 1, 2 }, { 5, 6, 6 }) == std::vector<int>{ 1, 2, 0 });

    // Through a game: Bogdan leads after the first round, Ana catches him in the second and he stays
    // in front, and she passes him in the third.
    const Series series = fromRounds(tiedRounds(), {});

    REQUIRE(series.steps[0].order == std::vector<int>{ 0, 1, 2 });
    REQUIRE(series.steps[1].order == std::vector<int>{ 1, 0, 2 });
    REQUIRE(series.steps[2].order == std::vector<int>{ 1, 0, 2 });
    REQUIRE(series.steps[3].order == std::vector<int>{ 0, 1, 2 });
}

TEST_CASE("A place is one more than the players strictly ahead", "[race]")
{
    // The engine's rule: 50, 40, 40, 30 are first, second, second and fourth.
    REQUIRE(places({ 50, 40, 40, 30 }) == std::vector<unsigned int>{ 1, 2, 2, 4 });
    REQUIRE(places({ 40, 50, 30, 40 }) == std::vector<unsigned int>{ 2, 1, 4, 2 });
    REQUIRE(places({ 0, 0, 0 }) == std::vector<unsigned int>{ 1, 1, 1 });
    REQUIRE(places({ -3, 2 }) == std::vector<unsigned int>{ 2, 1 });
}

TEST_CASE("The axis runs from zero or the lowest score to the highest, and is never empty",
          "[race]")
{
    Step low;
    low.scores = { -3, 4, 0 };

    Step high;
    high.scores = { 9, 2, 0 };

    // No score below zero: the axis starts there.
    REQUIRE(axis({ high }).lo == 0);
    REQUIRE(axis({ high }).hi == 9);

    // One at -3 over the whole game, whichever step it was at.
    REQUIRE(axis({ low, high }).lo == -3);
    REQUIRE(axis({ low, high }).hi == 9);
    REQUIRE(axis({ high, low }) == axis({ low, high }));

    // A game of no points, and one nobody scored above zero in, still has a scale.
    Step none;
    none.scores = { 0, 0 };
    REQUIRE(axis({ none }) == Axis{ 0, 1 });

    Step down;
    down.scores = { -3, -3 };
    REQUIRE(axis({ down }).lo == -3);
    REQUIRE(axis({ down }).hi > axis({ down }).lo);

    // From a game: Cristina's -1 is the lowest, and her 20 the highest.
    REQUIRE(threeSeries().axis == Axis{ -1, 20 });
}

TEST_CASE("A score below zero costs the scale only its own length, not a band of room", "[race]")
{
    Series level = fromRounds(sixRounds(), {});
    level.axis = Axis{ 0, 25 };

    Series dipped = level;
    dipped.axis = Axis{ -2, 25 };

    ScoreRaceChart chart;
    chart.resize(sheet::contentWidth, 6 * 44);

    chart.setSeries(level);
    const ScoreRaceChart::Scale flat = chart.scale();

    chart.setSeries(dipped);
    const ScoreRaceChart::Scale below = chart.scale();

    // The scale starts at the same place, just after the labels, and the zero line is two points
    // along it: no band is left for what would stand at a bar's left end.
    REQUIRE(flat.from > 0.0);
    REQUIRE(below.from == Approx(flat.from));
    REQUIRE(flat.zero == Approx(flat.from));
    REQUIRE(below.zero - below.from == Approx(2.0 * below.perPoint));
    REQUIRE(below.zero - below.from < 0.05 * chart.width());

    // The bars still have the room they had, less the length of the points below zero.
    REQUIRE(below.perPoint > 0.0);
    REQUIRE(below.perPoint < flat.perPoint);
    REQUIRE(below.perPoint > 0.9 * flat.perPoint);

    // And the highest score still leaves its tip room inside the chart.
    REQUIRE(below.zero + 25.0 * below.perPoint == Approx(flat.zero + 25.0 * flat.perPoint));
    REQUIRE(below.zero + 25.0 * below.perPoint < chart.width());
}

TEST_CASE("A streak's payout is what a score holds beyond the bid's own worth", "[race]")
{
    // An exact bid of 1 is worth 6, and the fifth in a row pays ten more.
    REQUIRE(payoutOf(seatResult("Ana", 0, 1, 1, 16, 4)) == 10);

    // A miss of two costs 2, and the fifth in a row costs ten more.
    REQUIRE(payoutOf(seatResult("Ana", 0, 2, 0, -12, 4)) == -10);
    REQUIRE(payoutOf(seatResult("Ana", 0, 0, 2, -12, 4)) == -10);

    // Most rounds pay none, of one card or of eight.
    REQUIRE(payoutOf(seatResult("Ana", 0, 1, 1, 6, 4)) == 0);
    REQUIRE(payoutOf(seatResult("Ana", 0, 0, 1, -1, 4)) == 0);
    REQUIRE(payoutOf(seatResult("Ana", 0, 3, 3, 8, 4)) == 0);
    REQUIRE(payoutOf(seatResult("Ana", 0, 3, 5, -2, 4)) == 0);

    // A seat that never bid was not paid for it.
    RoundSeatResult none = seatResult("Ana", 0, 0, 0, 0, 4);
    none.hasBet = false;
    REQUIRE(payoutOf(none) == 0);
}

// ---- the words ----

TEST_CASE("The line over the chart names the round shown", "[race]")
{
    const Series series = threeSeries();

    REQUIRE(metaFor(series, 0) == QStringLiteral("Before the first round"));
    REQUIRE(metaFor(series, 2) == QStringLiteral("Round 2 of 26 · 1 card"));
    REQUIRE(metaFor(series, 3) == QStringLiteral("Round 3 of 26 · 2 cards"));

    // Out of range is the nearest end.
    REQUIRE(metaFor(series, -1) == metaFor(series, 0));
    REQUIRE(metaFor(series, 9) == metaFor(series, 3));
}

TEST_CASE("The streak line names whoever was paid or fined", "[race]")
{
    const Series series = threeSeries();

    REQUIRE(streakLines(series, 0).isEmpty());
    REQUIRE(streakLines(series, 2).isEmpty());
    REQUIRE(streakLines(series, 3)
            == QStringList{ QStringLiteral("Cristina hit five in a row: +10.") });

    // A fine takes the minus sign the sheets write, and a seat order of lines for two seats.
    const Series six = fromRounds(sixRounds(), {});

    REQUIRE(streakLines(six, 3)
            == QStringList{ QStringLiteral("Ana hit five in a row: +10."),
                            QStringLiteral("Bogdan missed five in a row: −10.") });
    REQUIRE(streakLines(six, 9).isEmpty());
}

// ---- a frame ----

TEST_CASE("A frame moves values and rows between two steps on an eased clock", "[race]")
{
    const Series series = threeSeries();

    // From the first round to the second: Ana 5 to 11 and from second place to first, Bogdan 6 to
    // 5 and the other way.
    const Frame start = frameAt(series, 1, 0.0);
    REQUIRE(shown(start) == std::vector<int>{ 5, 6, -1 });
    REQUIRE(start.bars[0].slot == Approx(1.0));
    REQUIRE(start.bars[1].slot == Approx(0.0));

    const Frame middle = frameAt(series, 1, 0.5);
    REQUIRE(middle.bars[0].value == Approx(8.0));
    REQUIRE(middle.bars[0].shown == 8);
    REQUIRE(middle.bars[1].value == Approx(5.5));
    REQUIRE(middle.bars[0].slot == Approx(0.5));
    REQUIRE(middle.bars[1].slot == Approx(0.5));

    // Cristina keeps the last row and her bar grows.
    REQUIRE(middle.bars[2].slot == Approx(2.0));
    REQUIRE(middle.bars[2].value == Approx(1.5));

    const Frame end = frameAt(series, 1, 1.0);
    REQUIRE(shown(end) == std::vector<int>{ 11, 5, 4 });
    REQUIRE(end.bars[0].slot == Approx(0.0));
    REQUIRE(end.bars[1].slot == Approx(1.0));

    // In and out slowly, which a quarter of the way shows: a sixteenth, not a quarter.
    REQUIRE(eased(0.5) == Approx(0.5));
    REQUIRE(eased(0.25) == Approx(0.0625));
    REQUIRE(frameAt(series, 1, 0.25).bars[0].value == Approx(5.0 + 6.0 * 0.0625));

    // Out of range is the nearest end of the move, and of the game.
    REQUIRE(shown(frameAt(series, 1, 7.0)) == shown(end));
    REQUIRE(shown(frameAt(series, 99, 1.0)) == std::vector<int>{ 16, 11, 20 });
    REQUIRE(shown(frameAt(series, -4, 0.0)) == std::vector<int>{ 0, 0, 0 });
    REQUIRE(start.axis == series.axis);
}

TEST_CASE("The place changes half way and the round's score fades in over the move", "[race]")
{
    const Series series = threeSeries();

    // Ana is second after the first round and first after the second.
    REQUIRE(frameAt(series, 1, 0.0).bars[0].place == 2);
    REQUIRE(frameAt(series, 1, 0.49).bars[0].place == 2);
    REQUIRE(frameAt(series, 1, 0.5).bars[0].place == 1);
    REQUIRE(frameAt(series, 1, 1.0).bars[0].place == 1);

    // What the round was worth is the one being moved to: Ana's 6, and Bogdan's -1.
    REQUIRE(frameAt(series, 1, 0.5).bars[0].delta == 6);
    REQUIRE(frameAt(series, 1, 0.5).bars[1].delta == -1);

    REQUIRE(frameAt(series, 1, 0.0).bars[0].deltaAlpha == Approx(0.0));
    REQUIRE(frameAt(series, 1, 0.5).bars[0].deltaAlpha == Approx(0.5));
    REQUIRE(frameAt(series, 1, 1.0).bars[0].deltaAlpha == Approx(1.0));
}

TEST_CASE("A bar glows for a payout while it moves and never at rest", "[race]")
{
    const Series series = threeSeries();

    // Cristina's ten comes in the third round, the move from step 2.
    REQUIRE(frameAt(series, 2, 0.0).bars[2].payout == 10);
    REQUIRE(frameAt(series, 2, 0.0).bars[2].glow == Approx(0.0));
    REQUIRE(frameAt(series, 2, 0.5).bars[2].glow == Approx(1.0));
    REQUIRE(frameAt(series, 2, 1.0).bars[2].glow == Approx(0.0));

    // Nobody else's bar, and not in a round that paid nothing.
    REQUIRE(frameAt(series, 2, 0.5).bars[0].glow == Approx(0.0));
    REQUIRE(frameAt(series, 1, 0.5).bars[2].glow == Approx(0.0));
}

TEST_CASE("Every winner of the settled final frame is starred", "[race]")
{
    const Series series = threeSeries();

    // Cristina wins by herself, once she has got there.
    const Frame done = frameAt(series, 2, 1.0);
    REQUIRE(done.bars[2].place == 1);
    REQUIRE(done.bars[2].star);
    REQUIRE_FALSE(done.bars[0].star);
    REQUIRE_FALSE(done.bars[1].star);

    REQUIRE_FALSE(frameAt(series, 2, 0.99).bars[2].star);
    REQUIRE_FALSE(frameAt(series, 1, 1.0).bars[0].star);

    // A tie for first is starred twice.
    const Series tied = fromRounds({ tiedRounds()[0], tiedRounds()[1] }, {});
    const Frame draw = frameAt(tied, 1, 1.0);

    REQUIRE(shown(draw) == std::vector<int>{ 11, 11, 4 });
    REQUIRE(draw.bars[0].star);
    REQUIRE(draw.bars[1].star);
    REQUIRE_FALSE(draw.bars[2].star);
    REQUIRE(draw.bars[0].place == 1);
    REQUIRE(draw.bars[1].place == 1);
    REQUIRE(draw.bars[2].place == 3);
}

// ---- the clock ----

TEST_CASE("The clock has a lead-in, then a move and a hold for each round", "[race]")
{
    for(const motion::Pace pace : { motion::Pace::Quick, motion::Pace::Normal, motion::Pace::Slow })
    {
        // Not what Card animations sets: only Off changes the clock.
        const Timing timing = timingFor(pace);

        REQUIRE(timing.leadInMs == 500);
        REQUIRE(timing.moveMs == 600);
        REQUIRE(timing.holdMs == 300);
    }

    const Timing timing = timingFor(motion::Pace::Normal);

    REQUIRE(momentAt(0, 3, timing) == Moment{ 0, 0.0 });
    REQUIRE(momentAt(499, 3, timing) == Moment{ 0, 0.0 });

    // Half way through the first move, then in its hold, then at the start of the second move.
    REQUIRE(momentAt(500 + 300, 3, timing) == Moment{ 0, 0.5 });
    REQUIRE(momentAt(500 + 600, 3, timing) == Moment{ 0, 1.0 });
    REQUIRE(momentAt(500 + 899, 3, timing) == Moment{ 0, 1.0 });
    REQUIRE(momentAt(500 + 900, 3, timing) == Moment{ 1, 0.0 });

    // The race ends with its last move, and stays there.
    REQUIRE(msForStep(3, timing) == 500 + 2 * 900 + 600);
    REQUIRE(momentAt(msForStep(3, timing), 3, timing) == settledAt(3));
    REQUIRE(momentAt(99999, 3, timing) == settledAt(3));

    // No rounds, no race.
    REQUIRE(momentAt(1234, 0, timing) == Moment{});
    REQUIRE(msForStep(0, timing) == 0);
}

TEST_CASE("A step's time is the moment it is settled, at every pace", "[race]")
{
    for(const motion::Pace pace :
        { motion::Pace::Off, motion::Pace::Quick, motion::Pace::Normal, motion::Pace::Slow })
    {
        const Timing timing = timingFor(pace);

        for(const int rounds : { 1, 3, 24 })
        {
            for(int step = 0; step <= rounds; step++)
            {
                INFO("step " << step << " of " << rounds);

                const Moment settled = settledAt(step);

                REQUIRE(stepOf(settled) == step);
                REQUIRE(momentAt(msForStep(step, timing), rounds, timing) == settled);
            }

            // One millisecond before, the move to a step is still going (or at Off, the step
            // before it is on show), and the steps never go backwards.
            for(int step = 1; step <= rounds; step++)
            {
                const int before = stepOf(momentAt(msForStep(step, timing) - 1, rounds, timing));

                REQUIRE(before >= step - 1);
                REQUIRE(before <= step);
            }
        }
    }
}

TEST_CASE("At Off the bars jump, so a moment inside a round is that round settled", "[race]")
{
    const Timing still = timingFor(motion::Pace::Off);

    REQUIRE(still.moveMs == 0);
    REQUIRE(still.holdMs == 900);

    const Series series = threeSeries();

    // Anywhere in the second round's slot, never between two steps.
    for(const int into : { 0, 1, 450, 899 })
    {
        const Moment moment = momentAt(still.leadInMs + 900 + into, 3, still);

        REQUIRE(moment == settledAt(2));
        REQUIRE(shown(frameAt(series, moment.from, moment.progress))
                == std::vector<int>{ 11, 5, 4 });
    }

    // And no glow anywhere in the race, which would have nothing to swell over.
    for(int ms = 0; ms <= msForStep(3, still) + 100; ms += 7)
    {
        const Moment moment = momentAt(ms, 3, still);

        for(const Bar& bar : frameAt(series, moment.from, moment.progress).bars)
            REQUIRE(bar.glow == Approx(0.0));
    }

    // Where it moves, a bar glows at some moment of the move.
    const Timing moving = timingFor(motion::Pace::Normal);
    qreal brightest = 0.0;

    for(int ms = 0; ms <= msForStep(3, moving); ms++)
    {
        const Moment moment = momentAt(ms, 3, moving);
        brightest = std::max(brightest, frameAt(series, moment.from, moment.progress).bars[2].glow);
    }

    REQUIRE(brightest > 0.9);
}

// ---- a game ----

TEST_CASE("The race of a played game ends on the engine's own standings", "[race]")
{
    // A game played through the bridge, as the window plays one, so that the rounds are the ones the
    // window keeps and the standings what the game-over panel shows.
    using namespace romanian_whist;

    GameEngine engine;
    engine.start(fixtures::buildSetup(4, 42u));

    GameBridge bridge(std::nullopt, fixtures::instant());

    std::vector<RoundResult> rounds;
    std::vector<Standing> standings;
    std::vector<Standing> winners;

    QObject::connect(&bridge, &GameBridge::roundScored,
                     [&rounds](RoundResult result) { rounds.push_back(std::move(result)); });
    QObject::connect(&bridge, &GameBridge::gameOver,
                     [&](std::vector<Standing> table, std::vector<Standing> best)
    {
        standings = std::move(table);
        winners = std::move(best);
    });

    engine.addObserver(&bridge);
    engine.run();

    REQUIRE_FALSE(rounds.empty());
    REQUIRE(standings.size() == 4);
    REQUIRE_FALSE(winners.empty());

    for(const RoundResult& round : rounds)
    {
        for(const RoundSeatResult& seat : round.seats)
        {
            const int payout = payoutOf(seat);

            INFO("round " << round.roundNumber << ", " << seat.name);
            REQUIRE((payout == 0 || payout == 10 || payout == -10));
        }
    }

    const Series series = fromRounds(rounds, {});

    REQUIRE(series.rounds() == static_cast<int>(rounds.size()));

    const Step& last = series.steps.back();
    const Frame done = frameAt(series, series.rounds() - 1, 1.0);

    for(const Standing& standing : standings)
    {
        const std::size_t seat = standing.seat.index;

        INFO(standing.name);
        REQUIRE(series.players[seat].name == QString::fromStdString(standing.name));
        REQUIRE(last.scores[seat] == standing.score);
        REQUIRE(last.places[seat] == standing.place);
        REQUIRE(done.bars[seat].shown == standing.score);
        REQUIRE(done.bars[seat].place == standing.place);

        // The star is the panel's: every winner of the engine's list, and nobody else.
        const bool won = std::ranges::any_of(winners, [&standing](const Standing& winner)
        { return winner.seat.index == standing.seat.index; });

        REQUIRE(done.bars[seat].star == won);
    }

    // The leader of the last step is in first place.
    REQUIRE(last.places[static_cast<std::size_t>(last.order.front())] == 1);
}

// ---- the sheet ----

TEST_CASE("The race opens playing, and a seek shows a round settled and pauses", "[race]")
{
    ScoreRaceSheet sheet;
    sheet.showRace(threeSeries(), motion::Pace::Normal);

    QSlider* slider = sliderOf(sheet);
    QPushButton* play = playOf(sheet);
    ScoreRaceChart* chart = chartOf(sheet);

    // One step a round and one for the start.
    REQUIRE(slider->minimum() == 0);
    REQUIRE(slider->maximum() == 3);

    REQUIRE(sheet.isPlaying());
    REQUIRE(play->text() == QStringLiteral("Pause"));

    sheet.seekStep(2);

    REQUIRE_FALSE(sheet.isPlaying());
    REQUIRE(sheet.step() == 2);
    REQUIRE(slider->value() == 2);
    REQUIRE(play->text() == QStringLiteral("Play"));
    REQUIRE(metaOf(sheet) == QStringLiteral("Round 2 of 26 · 1 card"));
    REQUIRE(shown(chart->frame()) == std::vector<int>{ 11, 5, 4 });
    REQUIRE(chart->moment() == settledAt(2));

    sheet.seekStep(0);

    REQUIRE(metaOf(sheet) == QStringLiteral("Before the first round"));
    REQUIRE(shown(chart->frame()) == std::vector<int>{ 0, 0, 0 });

    // Past either end is the end.
    sheet.seekStep(99);
    REQUIRE(sheet.step() == 3);
    sheet.seekStep(-5);
    REQUIRE(sheet.step() == 0);
}

TEST_CASE("The play button says Play, Pause or Replay, and does it", "[race]")
{
    ScoreRaceSheet sheet;
    sheet.showRace(threeSeries(), motion::Pace::Normal);

    QPushButton* play = playOf(sheet);

    REQUIRE(sheet.isPlaying());
    REQUIRE(play->text() == QStringLiteral("Pause"));

    play->click();
    REQUIRE_FALSE(sheet.isPlaying());
    REQUIRE(play->text() == QStringLiteral("Play"));

    play->click();
    REQUIRE(sheet.isPlaying());
    REQUIRE(play->text() == QStringLiteral("Pause"));

    sheet.pause();
    REQUIRE(play->text() == QStringLiteral("Play"));

    // At the end it offers the whole race again, and plays it from the start.
    sheet.seekStep(3);
    REQUIRE(play->text() == QStringLiteral("Replay"));

    play->click();
    REQUIRE(sheet.isPlaying());
    REQUIRE(play->text() == QStringLiteral("Pause"));
    REQUIRE(sheet.step() == 0);
    REQUIRE(metaOf(sheet) == QStringLiteral("Before the first round"));

    // Resumed from where it was paused, not from the start.
    sheet.seekStep(2);
    REQUIRE(play->text() == QStringLiteral("Play"));
    play->click();
    REQUIRE(sheet.isPlaying());
    REQUIRE(sheet.step() >= 2);
}

TEST_CASE("The slider and the arrow keys move the race and pause it", "[race]")
{
    QWidget page;
    page.resize(1920, 1034);

    ScoreRaceSheet sheet(&page);
    sheet.showRace(threeSeries(), motion::Pace::Normal);
    page.show();
    QCoreApplication::processEvents();

    QSlider* slider = sliderOf(sheet);
    QPushButton* play = playOf(sheet);

    REQUIRE(sheet.isPlaying());

    // A player's drag or key, which the slider reports as a change of value.
    slider->setValue(2);

    REQUIRE_FALSE(sheet.isPlaying());
    REQUIRE(metaOf(sheet) == QStringLiteral("Round 2 of 26 · 1 card"));
    REQUIRE(chartOf(sheet)->moment() == settledAt(2));

    // Left and Right on the play button, where the keyboard starts.
    QTest::keyClick(play, Qt::Key_Left);
    REQUIRE(sheet.step() == 1);
    REQUIRE(chartOf(sheet)->moment() == settledAt(1));

    QTest::keyClick(play, Qt::Key_Right);
    QTest::keyClick(play, Qt::Key_Right);
    REQUIRE(sheet.step() == 3);

    // The ends hold.
    QTest::keyClick(play, Qt::Key_Right);
    REQUIRE(sheet.step() == 3);

    sheet.seekStep(0);
    QTest::keyClick(play, Qt::Key_Left);
    REQUIRE(sheet.step() == 0);
    REQUIRE_FALSE(sheet.isPlaying());
}

TEST_CASE("Enter and Space on the play button play and pause", "[race]")
{
    QWidget page;
    page.resize(1920, 1034);

    ScoreRaceSheet sheet(&page);
    sheet.showRace(threeSeries(), motion::Pace::Normal);
    page.show();
    sheet.show();
    sheet.focusDefault();
    QCoreApplication::processEvents();

    QPushButton* play = playOf(sheet);

    // The keyboard starts on it.
    REQUIRE(page.focusWidget() == play);
    REQUIRE(sheet.isPlaying());

    QTest::keyClick(play, Qt::Key_Return);
    REQUIRE_FALSE(sheet.isPlaying());

    QTest::keyClick(play, Qt::Key_Space);
    REQUIRE(sheet.isPlaying());

    QTest::keyClick(play, Qt::Key_Enter);
    REQUIRE_FALSE(sheet.isPlaying());
}

TEST_CASE("A race that is closed is paused, and opens again from the start", "[race]")
{
    QWidget page;
    page.resize(1920, 1034);

    ScoreRaceSheet sheet(&page);
    sheet.hide();
    page.show();

    sheet.showRace(threeSeries(), motion::Pace::Normal);
    sheet.show();
    QCoreApplication::processEvents();

    REQUIRE(sheet.isPlaying());

    sheet.hide();
    REQUIRE_FALSE(sheet.isPlaying());

    sheet.seekStep(3);
    REQUIRE(sheet.step() == 3);

    sheet.showRace(threeSeries(), motion::Pace::Normal);
    sheet.show();

    REQUIRE(sheet.isPlaying());
    REQUIRE(sheet.step() == 0);
    REQUIRE(metaOf(sheet) == QStringLiteral("Before the first round"));
}

TEST_CASE("A game with no round has nothing to play", "[race]")
{
    QWidget page;
    page.resize(1920, 1034);

    ScoreRaceSheet sheet(&page);
    sheet.showRace(fromRounds({}, threeSeats()), motion::Pace::Normal);
    page.show();
    QCoreApplication::processEvents();

    REQUIRE(sliderOf(sheet)->maximum() == 0);
    REQUIRE_FALSE(sliderOf(sheet)->isEnabled());
    REQUIRE_FALSE(playOf(sheet)->isEnabled());
    REQUIRE_FALSE(sheet.isPlaying());
    REQUIRE(metaOf(sheet) == QStringLiteral("Before the first round"));

    sheet.play();
    REQUIRE_FALSE(sheet.isPlaying());

    // And it paints.
    REQUIRE_FALSE(chartOf(sheet)->grab().isNull());
}

TEST_CASE("The streak line shows for a payout and the sheet does not move for it", "[race]")
{
    QWidget page;
    page.resize(1920, 1034);

    ScoreRaceSheet sheet(&page);
    sheet.showRace(fromRounds(sixRounds(), {}), motion::Pace::Normal);
    page.show();
    driving::pump(50);

    QLabel* line = driving::requireChild<QLabel>(sheet, "raceStreak");

    sheet.seekStep(1);
    REQUIRE(line->text().isEmpty());
    REQUIRE(line->isVisible());

    const QRect quiet = sheet.sheetRect();
    const int room = line->height();
    REQUIRE(room > 0);

    // Two seats were paid or fined, so two lines, in a room the first round already had.
    sheet.seekStep(3);
    driving::pump(50);

    REQUIRE(streakOf(sheet)
            == QStringLiteral("Ana hit five in a row: +10.\n"
                              "Bogdan missed five in a row: −10."));
    REQUIRE(line->height() == room);
    REQUIRE(sheet.sheetRect() == quiet);

    // A round that pays nothing says nothing, in a game that pays in another.
    sheet.showRace(threeSeries(), motion::Pace::Normal);
    sheet.pause();
    sheet.seekStep(2);
    driving::pump(50);
    REQUIRE(streakOf(sheet).isEmpty());
    REQUIRE(line->isVisible());

    // A game that never pays has no line at all.
    sheet.showRace(fromRounds({ threeRounds()[0], threeRounds()[1] }, {}), motion::Pace::Normal);
    sheet.pause();
    driving::pump(50);
    REQUIRE_FALSE(line->isVisible());
}

TEST_CASE("The race sheet stays on the page, and fits it unscrolled when there is room", "[race]")
{
    for(const QSize size : { QSize(1920, 1034), QSize(709, 495) })
    {
        INFO(size.width() << " x " << size.height());

        QWidget page;
        page.resize(size);

        ScoreRaceSheet sheet(&page);
        sheet.showRace(fromRounds(sixRounds(), {}), motion::Pace::Normal);
        sheet.pause();
        page.show();
        driving::pump(50);

        const QRect inside = page.rect().adjusted(sheet::pageMargin, sheet::pageMargin,
                                                  -sheet::pageMargin, -sheet::pageMargin);

        REQUIRE(inside.contains(sheet.sheetRect()));
        REQUIRE(sheet.sheetRect().width() <= sheet::width);

        QScrollArea* scroll = driving::requireChild<QScrollArea>(sheet);
        const bool roomy = size.height() > 1000;

        REQUIRE((scroll->verticalScrollBar()->maximum() == 0) == roomy);

        // The chart has all of the sheet's content when the sheet is full width, and a row a
        // player.
        if(roomy)
        {
            REQUIRE(sheet.sheetRect().width() == sheet::width);
            REQUIRE(chartOf(sheet)->width() == sheet::contentWidth);
            REQUIRE(chartOf(sheet)->height() == 6 * 44);
        }

        // Painted with a bar below zero, a payout glowing and the final stars, as it is at the
        // three places a race is looked at.
        for(const int step : { 0, 2, 3 })
        {
            sheet.seekStep(step);
            REQUIRE_FALSE(chartOf(sheet)->grab().isNull());
        }

        chartOf(sheet)->setMoment(Moment{ 2, 0.5 });
        REQUIRE_FALSE(chartOf(sheet)->grab().isNull());
    }
}

TEST_CASE("The race's own words are said in Romanian", "[race]")
{
    const RomanianTranslation romanian;

    ScoreRaceSheet sheet;
    sheet.showRace(threeSeries(), motion::Pace::Normal);

    REQUIRE(driving::requireChild<QLabel>(sheet, "raceTitle")->text()
            == QString::fromUtf8("Scorurile, rundă cu rundă"));
    REQUIRE(driving::requireChild<QPushButton>(sheet, "closeRace")->text()
            == QString::fromUtf8("Închide"));

    // Playing, paused, and at the end.
    REQUIRE(playOf(sheet)->text() == QString::fromUtf8("Pauză"));

    sheet.seekStep(2);
    REQUIRE(playOf(sheet)->text() == QString::fromUtf8("Redă"));
    REQUIRE(metaOf(sheet) == QString::fromUtf8("Runda 2 din 26 · 1 carte"));

    sheet.seekStep(3);
    REQUIRE(playOf(sheet)->text() == QString::fromUtf8("Redă din nou"));
    REQUIRE(metaOf(sheet) == QString::fromUtf8("Runda 3 din 26 · 2 cărți"));
    REQUIRE(streakOf(sheet) == QString::fromUtf8("Cristina a nimerit de cinci ori la rând: +10."));

    sheet.seekStep(0);
    REQUIRE(metaOf(sheet) == QString::fromUtf8("Înainte de prima rundă"));

    const Series six = fromRounds(sixRounds(), {});
    REQUIRE(streakLines(six, 3)
            == QStringList{ QString::fromUtf8("Ana a nimerit de cinci ori la rând: +10."),
                            QString::fromUtf8("Bogdan a greșit de cinci ori la rând: −10.") });
}

TEST_CASE("The race's Close asks to close", "[race]")
{
    ScoreRaceSheet sheet;
    sheet.showRace(threeSeries(), motion::Pace::Normal);

    int asked = 0;
    QObject::connect(&sheet, &ScoreRaceSheet::closeRequested, [&asked] { asked++; });

    QPushButton* close = driving::requireChild<QPushButton>(sheet, "closeRace");
    REQUIRE(close->isDefault());

    close->click();
    REQUIRE(asked == 1);
}
