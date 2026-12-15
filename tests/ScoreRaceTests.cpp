#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include "GameFixtures.h"
#include "RomanianTranslation.h"
#include "WindowDriving.h"
#include "engine/GameBridge.h"
#include "ui/GameOverPanel.h"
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
#include <QVariantAnimation>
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

// The moment `progress` of the way through the move from step `from`.
Moment moving(int from, qreal progress)
{
    return Moment{ from, progress, 0.0, 0.0 };
}

// What the game-over panel is given for a winner.
Standing standingOf(unsigned int seat, const std::string& name, int score, unsigned int place)
{
    return Standing{ romanian_whist::Seat{ seat }, name, score, place };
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
    REQUIRE(series.players[0].seatIndex == 0);
    REQUIRE(series.players[2].seatIndex == 2);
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
    REQUIRE(series.players[2].seatIndex == 2);

    // Still a frame, standing at the start.
    const Frame frame = frameAt(series, moving(0, 0.7));
    REQUIRE(frame.bars.size() == 3);
    REQUIRE(shown(frame) == std::vector<int>{ 0, 0, 0 });
    REQUIRE(frame.bars[1].slot == Approx(1.0));
    REQUIRE_FALSE(frame.bars[0].star);

    REQUIRE(fromRounds({}, {}).players.empty());
    REQUIRE(frameAt(Series{}, Moment{}).bars.empty());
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

    const QString before = QStringLiteral("Before the first round");

    REQUIRE(metaFor(series, Moment{}) == before);
    REQUIRE(metaFor(series, moving(0, 0.0)) == before);

    // The round being moved to is named from the first instant of its move, and kept through its
    // pause.
    REQUIRE(metaFor(series, moving(0, 0.001)).startsWith(QStringLiteral("Round 1 of 26")));
    REQUIRE(metaFor(series, moving(1, 0.5)) == QStringLiteral("Round 2 of 26 · 1 card"));
    REQUIRE(metaFor(series, Moment{ 2, 1.0, 0.5, 0.0 })
            == QStringLiteral("Round 3 of 26 · 2 cards"));

    // Out of range is the nearest end.
    REQUIRE(metaFor(series, moving(-1, 0.0)) == before);
    REQUIRE(metaFor(series, moving(9, 0.5)) == metaFor(series, moving(2, 0.5)));
}

TEST_CASE("The line over the chart announces the winners as the standings do, in the finale",
          "[race]")
{
    const Series series = threeSeries();
    const Schedule schedule = scheduleFor(series, motion::Pace::Normal);

    // Cristina, by herself, in first place with 20.
    REQUIRE(winners(series).size() == 1);
    REQUIRE(winners(series)[0].seat.index == 2);
    REQUIRE(winners(series)[0].name == "Cristina");
    REQUIRE(winners(series)[0].score == 20);
    REQUIRE(winners(series)[0].place == 1);

    // The panel's own sentence, which is not written a second time.
    const QString announced = gameover::winnerAnnouncement({ standingOf(2, "Cristina", 20, 1) });

    REQUIRE(announced == QStringLiteral("Cristina wins with 20 points."));
    REQUIRE(metaFor(series, momentAt(schedule.endMs(), schedule)) == announced);
    REQUIRE(metaFor(series, momentAt(schedule.endMs() - 1, schedule)) == announced);

    // Not before the finale has begun: through the last round's pause it is still the round.
    const int finale = schedule.starts.back();

    REQUIRE(metaFor(series, momentAt(finale - 1, schedule))
            == QStringLiteral("Round 3 of 26 · 2 cards"));
    REQUIRE(metaFor(series, momentAt(finale, schedule))
            == QStringLiteral("Round 3 of 26 · 2 cards"));
    REQUIRE(metaFor(series, momentAt(finale + 1, schedule)) == announced);

    // A tie names both and says so, as the panel does.
    const Series tied = fromRounds({ tiedRounds()[0], tiedRounds()[1] }, {});
    const Schedule drawn = scheduleFor(tied, motion::Pace::Normal);

    REQUIRE(winners(tied).size() == 2);

    const QString both = gameover::winnerAnnouncement({ standingOf(0, "Ana", 11, 1),
                                                        standingOf(1, "Bogdan", 11, 1) });

    REQUIRE(both == QStringLiteral("Ana and Bogdan tie for first with 11 points."));
    REQUIRE(metaFor(tied, momentAt(drawn.endMs(), drawn)) == both);

    // Nobody wins a game that has not been played.
    REQUIRE(winners(fromRounds({}, threeSeats())).empty());
    REQUIRE(winners(Series{}).empty());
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

TEST_CASE("A frame moves values and rows between two steps in a straight line", "[race]")
{
    const Series series = threeSeries();

    // From the first round to the second: Ana 5 to 11 and from second place to first, Bogdan 6 to
    // 5 and the other way.
    const Frame start = frameAt(series, moving(1, 0.0));
    REQUIRE(shown(start) == std::vector<int>{ 5, 6, -1 });
    REQUIRE(start.bars[0].slot == Approx(1.0));
    REQUIRE(start.bars[1].slot == Approx(0.0));

    const Frame middle = frameAt(series, moving(1, 0.5));
    REQUIRE(middle.bars[0].value == Approx(8.0));
    REQUIRE(middle.bars[0].shown == 8);
    REQUIRE(middle.bars[1].value == Approx(5.5));
    REQUIRE(middle.bars[0].slot == Approx(0.5));
    REQUIRE(middle.bars[1].slot == Approx(0.5));

    // Cristina keeps the last row and her bar grows.
    REQUIRE(middle.bars[2].slot == Approx(2.0));
    REQUIRE(middle.bars[2].value == Approx(1.5));

    const Frame end = frameAt(series, moving(1, 1.0));
    REQUIRE(shown(end) == std::vector<int>{ 11, 5, 4 });
    REQUIRE(end.bars[0].slot == Approx(0.0));
    REQUIRE(end.bars[1].slot == Approx(1.0));

    // At an even speed: a quarter of the way is a quarter of the distance, where an eased move
    // would have gone a sixteenth.
    REQUIRE(frameAt(series, moving(1, 0.25)).bars[0].value == Approx(5.0 + 6.0 * 0.25));
    REQUIRE(frameAt(series, moving(1, 0.75)).bars[0].value == Approx(5.0 + 6.0 * 0.75));
    REQUIRE(frameAt(series, moving(1, 0.25)).bars[0].slot == Approx(0.75));

    // Out of range is the nearest end of the move, and of the game.
    REQUIRE(shown(frameAt(series, moving(1, 7.0))) == shown(end));
    REQUIRE(shown(frameAt(series, moving(99, 1.0))) == std::vector<int>{ 16, 11, 20 });
    REQUIRE(shown(frameAt(series, moving(-4, 0.0))) == std::vector<int>{ 0, 0, 0 });
    REQUIRE(start.axis == series.axis);
}

TEST_CASE("The place changes half way, and the round on show keeps its full strength", "[race]")
{
    const Series series = threeSeries();

    // Ana is second after the first round and first after the second.
    REQUIRE(frameAt(series, moving(1, 0.0)).bars[0].place == 2);
    REQUIRE(frameAt(series, moving(1, 0.49)).bars[0].place == 2);
    REQUIRE(frameAt(series, moving(1, 0.5)).bars[0].place == 1);
    REQUIRE(frameAt(series, moving(1, 1.0)).bars[0].place == 1);

    // Nothing is shown before the first round: not in the lead-in, nor at the instant its move
    // starts.
    for(const Moment& moment : { Moment{}, moving(0, 0.0) })
    {
        for(const Bar& bar : frameAt(series, moment).bars)
        {
            REQUIRE_FALSE(bar.showsDelta);
            REQUIRE(bar.delta == 0);
        }
    }

    // From the first instant of a move, what the round moved to was worth: Ana's 6 and Bogdan's -1
    // in the second, the same at its start, half way, at its end and through the pause after it.
    for(const Moment& moment :
        { moving(1, 0.001), moving(1, 0.5), moving(1, 1.0), Moment{ 1, 1.0, 0.5, 0.0 } })
    {
        const Frame frame = frameAt(series, moment);

        REQUIRE(frame.bars[0].showsDelta);
        REQUIRE(frame.bars[0].delta == 6);
        REQUIRE(frame.bars[1].delta == -1);
    }

    // Until the next move starts, when the one before's stays: the first round's at the very start
    // of the second move.
    const Frame start = frameAt(series, moving(1, 0.0));
    REQUIRE(start.bars[0].showsDelta);
    REQUIRE(start.bars[0].delta == series.steps[1].deltas[0]);
    REQUIRE(start.bars[1].delta == series.steps[1].deltas[1]);
}

TEST_CASE("A bar glows only in the pause after a payout and across the finale", "[race]")
{
    const Series series = threeSeries();
    const Schedule schedule = scheduleFor(series, motion::Pace::Normal);

    // The third round is the one that pays, Cristina's ten: it is paused on from 2600 to 3400, and
    // the finale follows to 4600.
    REQUIRE(schedule.starts == std::vector<int>{ 500, 1200, 1900, 3400 });

    qreal brightest = 0.0;

    for(int ms = 0; ms <= schedule.endMs() + 50; ms++)
    {
        const Frame frame = frameAt(series, momentAt(ms, schedule));
        const qreal glow = frame.bars[2].glow;

        INFO("at " << ms << " ms");

        // Nobody else is paid, and nobody else wins.
        REQUIRE(frame.bars[0].glow == 0.0);
        REQUIRE(frame.bars[1].glow == 0.0);

        // Not through the moves, which is every moment before 2600.
        if(ms <= 2600)
            REQUIRE(glow == 0.0);

        REQUIRE(glow >= 0.0);
        REQUIRE(glow <= 1.0);
        brightest = std::max(brightest, glow);
    }

    // Up and down across the pause, and across the finale, and out at the end of each.
    const auto glowAt = [&](int ms)
    {
        return frameAt(series, momentAt(ms, schedule)).bars[2].glow;
    };

    REQUIRE(glowAt(2600) == 0.0);
    REQUIRE(glowAt(2800) == Approx(0.75));
    REQUIRE(glowAt(3000) == Approx(1.0));
    REQUIRE(glowAt(3399) < 0.01);
    REQUIRE(glowAt(3400) == 0.0);
    REQUIRE(glowAt(3700) == Approx(0.75));
    REQUIRE(glowAt(4000) == Approx(1.0));
    REQUIRE(glowAt(4600) == 0.0);
    REQUIRE(glowAt(99999) == 0.0);
    REQUIRE(brightest == Approx(1.0).margin(0.001));

    // The payout is what the bar is told it was paid, in the round on show.
    REQUIRE(frameAt(series, moving(2, 0.5)).bars[2].payout == 10);
    REQUIRE(frameAt(series, moving(1, 0.5)).bars[2].payout == 0);
}

TEST_CASE("A payout in a round with more after it pauses there, and glows there", "[race]")
{
    Series series = fromRounds({ threeRounds()[0], threeRounds()[1] }, {});
    series.steps[1].payouts[0] = 10;

    const Schedule schedule = scheduleFor(series, motion::Pace::Normal);

    // Ana's payout in the first round holds the race for 800 ms before the second round's move.
    REQUIRE(schedule.starts == std::vector<int>{ 500, 2000, 2700 });

    const auto glowAt = [&](int ms)
    {
        return frameAt(series, momentAt(ms, schedule)).bars[0].glow;
    };

    REQUIRE(glowAt(900) == 0.0);
    REQUIRE(glowAt(1200) == 0.0);
    REQUIRE(glowAt(1600) == Approx(1.0));
    REQUIRE(glowAt(2000) == 0.0);
    REQUIRE(glowAt(2300) == 0.0);

    // Held on the first round through it, and the second round's move after it.
    REQUIRE(stepOf(momentAt(1600, schedule)) == 1);
    REQUIRE(momentAt(2000, schedule) == moving(1, 0.0));
}

TEST_CASE("The finale stars the winners and dims the rest over its start", "[race]")
{
    const Series series = threeSeries();
    const Schedule schedule = scheduleFor(series, motion::Pace::Normal);
    const int finale = schedule.starts.back();

    const auto frameAtMs = [&](int ms)
    {
        return frameAt(series, momentAt(ms, schedule));
    };

    // Not before it: not at the end of the last move, nor through the pause after it.
    for(const int ms : { 0, 1000, 2599, 2600, 3000, finale })
    {
        const Frame frame = frameAtMs(ms);

        INFO("at " << ms << " ms");
        REQUIRE_FALSE(frame.finished);

        for(const Bar& bar : frame.bars)
        {
            REQUIRE_FALSE(bar.star);
            REQUIRE(bar.opacity == 1.0);
        }
    }

    REQUIRE_FALSE(frameAt(series, moving(1, 1.0)).bars[0].star);
    REQUIRE_FALSE(frameAt(series, moving(2, 0.99)).bars[2].star);

    // Cristina wins by herself, and the others fade to 40% over the first 400 ms of the finale.
    const Frame begun = frameAtMs(finale + 1);

    REQUIRE(begun.finished);
    REQUIRE(begun.bars[2].place == 1);
    REQUIRE(begun.bars[2].star);
    REQUIRE_FALSE(begun.bars[0].star);
    REQUIRE_FALSE(begun.bars[1].star);
    REQUIRE(begun.bars[0].opacity == Approx(1.0).margin(0.01));

    REQUIRE(frameAtMs(finale + 200).bars[0].opacity == Approx(0.7));
    REQUIRE(frameAtMs(finale + 200).bars[1].opacity == Approx(0.7));
    REQUIRE(frameAtMs(finale + 400).bars[0].opacity == Approx(0.4));
    REQUIRE(frameAtMs(finale + 800).bars[1].opacity == Approx(0.4));

    // And the winner never dims, or fades back.
    for(int ms = finale + 1; ms <= schedule.endMs() + 10; ms += 13)
        REQUIRE(frameAtMs(ms).bars[2].opacity == 1.0);

    // The end is the same, and so is a seek to the last step.
    const Frame over = frameAtMs(schedule.endMs());
    const Frame seek = frameAtMs(msForStep(series.rounds(), schedule));

    for(const Frame& frame : { over, seek })
    {
        REQUIRE(frame.finished);
        REQUIRE(frame.bars[2].star);
        REQUIRE(frame.bars[0].opacity == Approx(0.4));
        REQUIRE(frame.bars[1].opacity == Approx(0.4));

        for(const Bar& bar : frame.bars)
            REQUIRE(bar.glow == 0.0);
    }

    // A tie for first leaves both of them bright, and starred, and dims the one behind.
    const Series tied = fromRounds({ tiedRounds()[0], tiedRounds()[1] }, {});
    const Schedule drawn = scheduleFor(tied, motion::Pace::Normal);
    const Frame draw = frameAt(tied, momentAt(drawn.endMs(), drawn));

    REQUIRE(shown(draw) == std::vector<int>{ 11, 11, 4 });
    REQUIRE(draw.bars[0].star);
    REQUIRE(draw.bars[1].star);
    REQUIRE_FALSE(draw.bars[2].star);
    REQUIRE(draw.bars[0].place == 1);
    REQUIRE(draw.bars[1].place == 1);
    REQUIRE(draw.bars[2].place == 3);
    REQUIRE(draw.bars[0].opacity == 1.0);
    REQUIRE(draw.bars[1].opacity == 1.0);
    REQUIRE(draw.bars[2].opacity == Approx(0.4));

    // Both of them glow across the finale.
    const Frame midway = frameAt(tied, momentAt(drawn.starts.back() + 600, drawn));
    REQUIRE(midway.bars[0].glow == Approx(1.0));
    REQUIRE(midway.bars[1].glow == Approx(1.0));
    REQUIRE(midway.bars[2].glow == 0.0);
}

// ---- the clock ----

TEST_CASE("The schedule is a lead-in, a move a round, a pause after a payout and a finale",
          "[race]")
{
    for(const motion::Pace pace : { motion::Pace::Quick, motion::Pace::Normal, motion::Pace::Slow })
    {
        // Not what Card animations sets: only Off changes the clock.
        const Schedule schedule = scheduleFor(threeSeries(), pace);

        REQUIRE(schedule.slides);
        REQUIRE(schedule.leadInMs == 500);
        REQUIRE(schedule.moveMs == 700);
        REQUIRE(schedule.pauseMs == 800);
        REQUIRE(schedule.finaleMs == 1200);
        REQUIRE(schedule.rounds() == 3);

        // Moves back to back, 700 apart, and the third, which pays, takes 800 more before the
        // finale.
        REQUIRE(schedule.starts == std::vector<int>{ 500, 1200, 1900, 3400 });
        REQUIRE(schedule.endMs() == 4600);
    }

    // A game that pays nothing has no pause at all.
    const Series quiet = fromRounds({ threeRounds()[0], threeRounds()[1] }, {});
    const Schedule none = scheduleFor(quiet, motion::Pace::Normal);

    REQUIRE(none.starts == std::vector<int>{ 500, 1200, 1900 });
    REQUIRE(none.endMs() == 1900 + 1200);

    // And no game, no race.
    const Schedule nothing = scheduleFor(fromRounds({}, threeSeats()), motion::Pace::Normal);

    REQUIRE(nothing.rounds() == 0);
    REQUIRE(nothing.endMs() == 0);
    REQUIRE(momentAt(1234, nothing) == Moment{});
    REQUIRE(msForStep(0, nothing) == 0);
    REQUIRE(msForStep(3, nothing) == 0);
}

TEST_CASE("The clock runs the moves back to back, then the pause and the finale", "[race]")
{
    const Schedule schedule = scheduleFor(threeSeries(), motion::Pace::Normal);

    // The lead-in.
    REQUIRE(momentAt(-5, schedule) == Moment{});
    REQUIRE(momentAt(0, schedule) == Moment{});
    REQUIRE(momentAt(499, schedule) == Moment{});

    // Half way through the first move, and the second move the instant the first is over, with no
    // hold between.
    REQUIRE(momentAt(500, schedule) == moving(0, 0.0));
    REQUIRE(momentAt(500 + 350, schedule) == moving(0, 0.5));
    REQUIRE(momentAt(1199, schedule).from == 0);
    REQUIRE(momentAt(1199, schedule).progress == Approx(699.0 / 700.0));
    REQUIRE(momentAt(1200, schedule) == moving(1, 0.0));
    REQUIRE(momentAt(1900, schedule) == moving(2, 0.0));

    // The third move is over at 2600, and the race pauses on it until 3400.
    REQUIRE(momentAt(2599, schedule).progress < 1.0);
    REQUIRE(momentAt(2600, schedule) == Moment{ 2, 1.0, 0.0, 0.0 });
    REQUIRE(momentAt(3000, schedule) == Moment{ 2, 1.0, 0.5, 0.0 });
    REQUIRE(momentAt(3399, schedule).pause == Approx(799.0 / 800.0));

    // Then the finale, which is over, and stays over, at 4600.
    REQUIRE(momentAt(3400, schedule) == Moment{ 2, 1.0, 0.0, 0.0 });
    REQUIRE(momentAt(4000, schedule) == Moment{ 2, 1.0, 0.0, 0.5 });
    REQUIRE(momentAt(4599, schedule).finale < 1.0);
    REQUIRE(momentAt(4600, schedule) == Moment{ 2, 1.0, 0.0, 1.0 });
    REQUIRE(momentAt(99999, schedule) == Moment{ 2, 1.0, 0.0, 1.0 });
}

TEST_CASE("A step's time is when it is first shown settled, at every pace", "[race]")
{
    const std::vector<Series> games{ threeSeries(), fromRounds(sixRounds(), {}),
                                     fromRounds({ threeRounds()[0], threeRounds()[1] }, {}) };

    for(const motion::Pace pace :
        { motion::Pace::Off, motion::Pace::Quick, motion::Pace::Normal, motion::Pace::Slow })
    {
        for(const Series& series : games)
        {
            const Schedule schedule = scheduleFor(series, pace);
            const int rounds = series.rounds();

            int previous = -1;

            for(int step = 0; step <= rounds; step++)
            {
                INFO("step " << step << " of " << rounds);

                const int ms = msForStep(step, schedule);
                const Moment moment = momentAt(ms, schedule);
                const Frame frame = frameAt(series, moment);
                const auto& scores = series.steps[static_cast<std::size_t>(step)].scores;

                REQUIRE(ms > previous);
                previous = ms;

                // The step's own scores, at rest, whichever of the two ways it is reached.
                REQUIRE(stepOf(moment) == step);
                REQUIRE(shown(frame) == scores);

                for(const Bar& bar : frame.bars)
                    REQUIRE(bar.glow == 0.0);

                // The last of them is the finished race.
                REQUIRE(frame.finished == (step == rounds));
            }

            // The steps never go backwards, and the finale is where the race stops.
            int last = 0;

            for(int ms = -3; ms <= schedule.endMs() + 100; ms++)
            {
                const int step = stepOf(momentAt(ms, schedule));

                REQUIRE(step >= last);
                last = step;
            }

            REQUIRE(last == rounds);
        }
    }
}

TEST_CASE("At Off nothing slides and nothing glows, and the pace is the same", "[race]")
{
    const Series series = threeSeries();
    const Schedule still = scheduleFor(series, motion::Pace::Off);
    const Schedule animated = scheduleFor(series, motion::Pace::Normal);

    REQUIRE_FALSE(still.slides);
    REQUIRE(still.finaleMs == 0);

    // A round takes what its move would, 700 ms, and a payout round 800 more: the rounds start
    // when they would, and the race ends with the last of them.
    REQUIRE(still.starts == animated.starts);
    REQUIRE(still.endMs() == 3400);
    REQUIRE(animated.endMs() == still.endMs() + 1200);

    for(int ms = 0; ms <= still.endMs() + 50; ms++)
    {
        const Moment moment = momentAt(ms, still);
        const Frame frame = frameAt(series, moment);
        const Step& step = series.steps[static_cast<std::size_t>(stepOf(moment))];

        INFO("at " << ms << " ms");

        // The lead-in, or a round that is settled: never between two.
        REQUIRE((moment.progress == 0.0 || moment.progress == 1.0));
        REQUIRE(moment.pause == 0.0);

        for(std::size_t i = 0; i < frame.bars.size(); i++)
        {
            const int rank = static_cast<int>(std::ranges::find(step.order, static_cast<int>(i))
                                              - step.order.begin());

            REQUIRE(frame.bars[i].value == step.scores[i]);
            REQUIRE(frame.bars[i].slot == rank);
            REQUIRE(frame.bars[i].glow == 0.0);
        }
    }

    // Anywhere in the second round's time it is that round, settled.
    for(const int into : { 0, 1, 350, 699 })
    {
        REQUIRE(shown(frameAt(series, momentAt(1200 + into, still)))
                == std::vector<int>{ 11, 5, 4 });
    }

    // The last round, which pays, is on show for its 1500 ms with nobody dimmed, and then the end
    // is all there at once: the winner starred and the others dimmed, without a glow.
    for(const int ms : { 1900, 2600, 3000, 3399 })
    {
        REQUIRE_FALSE(frameAt(series, momentAt(ms, still)).finished);
        REQUIRE(frameAt(series, momentAt(ms, still)).bars[0].opacity == 1.0);
    }

    const Frame done = frameAt(series, momentAt(3400, still));

    REQUIRE(done.finished);
    REQUIRE(done.bars[2].star);
    REQUIRE(done.bars[2].opacity == 1.0);
    REQUIRE(done.bars[0].opacity == Approx(0.4));
    REQUIRE(done.bars[1].opacity == Approx(0.4));
    REQUIRE(done.bars[2].glow == 0.0);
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
    const Schedule schedule = scheduleFor(series, motion::Pace::Normal);
    const Moment over = momentAt(schedule.endMs(), schedule);
    const Frame done = frameAt(series, over);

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

    // The finale's winners are the engine's, and are told as the panel tells them.
    const std::vector<Standing> told = scorerace::winners(series);

    REQUIRE(told.size() == winners.size());

    for(std::size_t i = 0; i < told.size(); i++)
    {
        REQUIRE(told[i].seat.index == winners[i].seat.index);
        REQUIRE(told[i].name == winners[i].name);
        REQUIRE(told[i].score == winners[i].score);
        REQUIRE(told[i].place == winners[i].place);
    }

    REQUIRE(metaFor(series, over) == gameover::winnerAnnouncement(winners));
}

// ---- the sheet ----

TEST_CASE("The race opens playing, and a seek shows a round settled and pauses", "[race]")
{
    ScoreRaceSheet sheet;
    sheet.showRace(threeSeries(), motion::Pace::Normal);

    QSlider* slider = sliderOf(sheet);
    QPushButton* play = playOf(sheet);
    ScoreRaceChart* chart = chartOf(sheet);
    const Schedule schedule = scheduleFor(chart->series(), motion::Pace::Normal);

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
    REQUIRE(chart->moment() == momentAt(msForStep(2, schedule), schedule));

    sheet.seekStep(0);

    REQUIRE(metaOf(sheet) == QStringLiteral("Before the first round"));
    REQUIRE(shown(chart->frame()) == std::vector<int>{ 0, 0, 0 });

    // Past either end is the end, which is the finished race: the winner announced, the others
    // dimmed and nothing glowing.
    sheet.seekStep(99);
    REQUIRE(sheet.step() == 3);
    REQUIRE(metaOf(sheet) == QStringLiteral("Cristina wins with 20 points."));
    REQUIRE(chart->frame().finished);
    REQUIRE(chart->frame().bars[2].star);
    REQUIRE(chart->frame().bars[0].opacity == Approx(0.4));

    for(const Bar& bar : chart->frame().bars)
        REQUIRE(bar.glow == 0.0);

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

    const Schedule schedule = scheduleFor(chartOf(sheet)->series(), motion::Pace::Normal);
    REQUIRE(chartOf(sheet)->moment() == momentAt(msForStep(2, schedule), schedule));

    // Left and Right on the play button, where the keyboard starts.
    QTest::keyClick(play, Qt::Key_Left);
    REQUIRE(sheet.step() == 1);
    REQUIRE(chartOf(sheet)->moment() == momentAt(msForStep(1, schedule), schedule));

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

TEST_CASE("The sheet shows the payout pause, the finale and the end as the clock reaches them",
          "[race]")
{
    ScoreRaceSheet sheet;
    sheet.showRace(threeSeries(), motion::Pace::Normal);

    ScoreRaceChart* chart = chartOf(sheet);
    QPushButton* play = playOf(sheet);
    QVariantAnimation* clock = driving::requireChild<QVariantAnimation>(sheet, "raceClock");
    const Schedule schedule = scheduleFor(chart->series(), motion::Pace::Normal);

    REQUIRE(driving::requireChild<QLabel>(sheet, "raceTitle")->text()
            == QStringLiteral("Score race"));
    REQUIRE(sheet.isPlaying());
    REQUIRE(clock->duration() == schedule.endMs());

    // The clock is moved by hand, so that nothing waits on time. In the third round's pause: the
    // round is still named, its streak line is up, and Cristina's bar glows.
    clock->setCurrentTime(3000);

    REQUIRE(metaOf(sheet) == QStringLiteral("Round 3 of 26 · 2 cards"));
    REQUIRE(streakOf(sheet) == QStringLiteral("Cristina hit five in a row: +10."));
    REQUIRE_FALSE(chart->frame().finished);
    REQUIRE(chart->frame().bars[2].glow == Approx(1.0));
    REQUIRE(chart->frame().bars[0].glow == 0.0);
    REQUIRE(sheet.step() == 3);

    // In the finale: the winner announced, the others dimmed and the winner glowing, and the
    // button still says Pause, because the race is not over.
    clock->setCurrentTime(4000);

    REQUIRE(metaOf(sheet) == QStringLiteral("Cristina wins with 20 points."));
    REQUIRE(chart->frame().finished);
    REQUIRE(chart->frame().bars[2].star);
    REQUIRE(chart->frame().bars[2].glow == Approx(1.0));
    REQUIRE(chart->frame().bars[0].opacity == Approx(0.4));
    REQUIRE(sheet.isPlaying());
    REQUIRE(play->text() == QStringLiteral("Pause"));

    // Replay is offered only once the finale is over.
    clock->setCurrentTime(schedule.endMs() - 1);

    REQUIRE(sheet.isPlaying());
    REQUIRE(play->text() == QStringLiteral("Pause"));

    clock->setCurrentTime(schedule.endMs());

    REQUIRE_FALSE(sheet.isPlaying());
    REQUIRE(play->text() == QStringLiteral("Replay"));
    REQUIRE(chart->frame().finished);
    REQUIRE(chart->frame().bars[2].glow == 0.0);
    REQUIRE(chart->frame().bars[0].opacity == Approx(0.4));
}

TEST_CASE("The sheet at Off shows each round settled and the finish all at once", "[race]")
{
    ScoreRaceSheet sheet;
    sheet.showRace(threeSeries(), motion::Pace::Off);

    ScoreRaceChart* chart = chartOf(sheet);
    QVariantAnimation* clock = driving::requireChild<QVariantAnimation>(sheet, "raceClock");

    // 700 ms a round and 800 more for the third's payout, and no finale after it.
    REQUIRE(clock->duration() == 3400);

    clock->setCurrentTime(1500);
    REQUIRE(metaOf(sheet) == QStringLiteral("Round 2 of 26 · 1 card"));
    REQUIRE(shown(chart->frame()) == std::vector<int>{ 11, 5, 4 });

    clock->setCurrentTime(3000);
    REQUIRE(metaOf(sheet) == QStringLiteral("Round 3 of 26 · 2 cards"));
    REQUIRE_FALSE(chart->frame().finished);

    for(const Bar& bar : chart->frame().bars)
    {
        REQUIRE(bar.glow == 0.0);
        REQUIRE(bar.opacity == 1.0);
    }

    clock->setCurrentTime(3400);
    REQUIRE_FALSE(sheet.isPlaying());
    REQUIRE(metaOf(sheet) == QStringLiteral("Cristina wins with 20 points."));
    REQUIRE(chart->frame().finished);
    REQUIRE(chart->frame().bars[0].opacity == Approx(0.4));
    REQUIRE(chart->frame().bars[2].opacity == 1.0);
    REQUIRE(chart->frame().bars[2].glow == 0.0);
}

TEST_CASE("The line over the chart keeps its height when a long announcement comes", "[race]")
{
    const RomanianTranslation romanian;

    // Six players level on points: the longest announcement a game has, which wraps.
    Series series = fromRounds(sixRounds(), {});
    Step& last = series.steps.back();
    last.scores.assign(6, 15);
    last.places.assign(6, 1);

    QWidget page;
    page.resize(1920, 1034);

    ScoreRaceSheet sheet(&page);
    sheet.showRace(series, motion::Pace::Normal);
    sheet.pause();
    page.show();
    driving::pump(50);

    QLabel* meta = driving::requireChild<QLabel>(sheet, "raceMeta");

    sheet.seekStep(2);
    driving::pump(50);

    const QRect before = sheet.sheetRect();
    const int line = meta->height();

    sheet.seekStep(3);
    driving::pump(50);

    REQUIRE(meta->text().contains(QStringLiteral("Florin")));
    REQUIRE(meta->height() == line);
    REQUIRE(sheet.sheetRect() == before);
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

        // Between two steps, in a payout's pause, and in the finale with the others half dimmed.
        for(const Moment& moment :
            { moving(2, 0.5), Moment{ 2, 1.0, 0.5, 0.0 }, Moment{ 2, 1.0, 0.0, 0.1 } })
        {
            chartOf(sheet)->setMoment(moment);
            REQUIRE_FALSE(chartOf(sheet)->grab().isNull());
        }
    }
}

TEST_CASE("The race's own words are said in Romanian", "[race]")
{
    const RomanianTranslation romanian;

    ScoreRaceSheet sheet;
    sheet.showRace(threeSeries(), motion::Pace::Normal);

    REQUIRE(driving::requireChild<QLabel>(sheet, "raceTitle")->text()
            == QString::fromUtf8("Cursa scorurilor"));
    REQUIRE(driving::requireChild<QPushButton>(sheet, "closeRace")->text()
            == QString::fromUtf8("Închide"));

    // Playing, paused, and at the end.
    REQUIRE(playOf(sheet)->text() == QString::fromUtf8("Pauză"));

    sheet.seekStep(2);
    REQUIRE(playOf(sheet)->text() == QString::fromUtf8("Redă"));
    REQUIRE(metaOf(sheet) == QString::fromUtf8("Runda 2 din 26 · 1 carte"));

    // The winner is announced in the panel's own Romanian, and the last round's streak stays.
    sheet.seekStep(3);
    REQUIRE(playOf(sheet)->text() == QString::fromUtf8("Redă din nou"));
    REQUIRE(metaOf(sheet) == QString::fromUtf8("Cristina câștigă cu 20 de puncte."));
    REQUIRE(metaOf(sheet) == gameover::winnerAnnouncement({ standingOf(2, "Cristina", 20, 1) }));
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
