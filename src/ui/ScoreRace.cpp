#include "ScoreRace.h"

#include "table/RoundText.h"
#include "ui/RoundSheet.h"

#include <QCoreApplication>
#include <QEasingCurve>

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <limits>
#include <numeric>

namespace
{
// The lead-in before the first move, then a move and a hold for each round.
constexpr int leadInMs = 500;
constexpr int moveMs = 600;
constexpr int holdMs = 300;

// With the bars jumping, the hold is the move's time and the hold's together.
constexpr int stillHoldMs = 900;

std::vector<scorerace::Player> playersFor(const std::vector<RoundResult>& rounds,
                                          const std::vector<SeatView>& seats)
{
    std::vector<scorerace::Player> players;

    // Before the first round the table's names will do, as the history's headings do, in seat
    // order whichever order the table lists its seats in.
    if(rounds.empty())
    {
        std::vector<SeatView> ordered = seats;
        std::ranges::sort(ordered, {}, &SeatView::seatIndex);

        for(const SeatView& seat : ordered)
            players.push_back({ QString::fromStdString(seat.name), seat.avatar, seat.isHuman });

        return players;
    }

    for(const RoundSeatResult& seat : rounds.front().seats)
    {
        const auto view = std::ranges::find(seats, seat.seatIndex, &SeatView::seatIndex);

        players.push_back({ QString::fromStdString(seat.name),
                            view == seats.end() ? std::string() : view->avatar, seat.isHuman });
    }

    return players;
}

scorerace::Step firstStep(std::size_t count, const std::vector<RoundResult>& rounds)
{
    scorerace::Step step;
    step.roundCount = rounds.empty() ? 0 : rounds.front().roundCount;
    step.scores.assign(count, 0);
    step.deltas.assign(count, 0);
    step.payouts.assign(count, 0);

    step.order.resize(count);
    std::iota(step.order.begin(), step.order.end(), 0);

    step.places = scorerace::places(step.scores);

    return step;
}

scorerace::Step stepAfter(const RoundResult& round, const scorerace::Step& before)
{
    scorerace::Step step;
    step.roundNumber = round.roundNumber;
    step.roundCount = round.roundCount;
    step.trickCount = round.trickCount;

    // A seat the round does not name keeps the score it had.
    step.scores = before.scores;
    step.deltas.assign(before.scores.size(), 0);
    step.payouts.assign(before.scores.size(), 0);

    for(std::size_t i = 0; i < before.scores.size() && i < round.seats.size(); i++)
    {
        const RoundSeatResult& seat = round.seats[i];

        step.scores[i] = seat.totalScore + seat.roundScore;
        step.deltas[i] = seat.roundScore;
        step.payouts[i] = scorerace::payoutOf(seat);
    }

    step.order = scorerace::order(before.order, step.scores);
    step.places = scorerace::places(step.scores);

    return step;
}

int rankOf(const std::vector<int>& order, int player)
{
    return static_cast<int>(std::ranges::find(order, player) - order.begin());
}

qreal between(qreal from, qreal to, qreal t)
{
    return from + (to - from) * t;
}
}

int scorerace::payoutOf(const RoundSeatResult& seat)
{
    // A seat that never bid scored nothing, so nothing of it is a payout.
    if(!seat.hasBet)
        return 0;

    const int bet = static_cast<int>(seat.bet);
    const int taken = static_cast<int>(seat.tricksWon);
    const int base = bet == taken ? 5 + bet : -std::abs(bet - taken);

    return seat.roundScore - base;
}

std::vector<int> scorerace::order(const std::vector<int>& previous, const std::vector<int>& scores)
{
    std::vector<int> ranked = previous;

    // Stable, so players level on points keep the places they had.
    std::ranges::stable_sort(ranked, [&scores](int a, int b)
    { return scores[static_cast<std::size_t>(a)] > scores[static_cast<std::size_t>(b)]; });

    return ranked;
}

std::vector<unsigned int> scorerace::places(const std::vector<int>& scores)
{
    std::vector<unsigned int> placed;

    for(const int score : scores)
    {
        const auto ahead = std::ranges::count_if(scores,
                                                 [score](int other) { return other > score; });

        placed.push_back(1 + static_cast<unsigned int>(ahead));
    }

    return placed;
}

scorerace::Axis scorerace::axis(const std::vector<Step>& steps)
{
    int lowest = 0;
    int highest = std::numeric_limits<int>::min();

    for(const Step& step : steps)
    {
        for(const int score : step.scores)
        {
            lowest = std::min(lowest, score);
            highest = std::max(highest, score);
        }
    }

    // Wider than nothing, or a game of no points would have no scale to draw on.
    return { lowest, std::max(highest, lowest + 1) };
}

scorerace::Series scorerace::fromRounds(const std::vector<RoundResult>& rounds,
                                        const std::vector<SeatView>& seats)
{
    Series series;
    series.players = playersFor(rounds, seats);
    series.steps.push_back(firstStep(series.players.size(), rounds));

    for(const RoundResult& round : rounds)
        series.steps.push_back(stepAfter(round, series.steps.back()));

    series.axis = axis(series.steps);

    return series;
}

QString scorerace::metaFor(const Series& series, int step)
{
    const int shown = std::clamp(step, 0, series.rounds());

    if(shown == 0)
        return QCoreApplication::translate("scorerace", "Before the first round");

    const Step& round = series.steps[static_cast<std::size_t>(shown)];

    // One arg() taking all three: a name or a word with a %2 in it is not filled in.
    return QCoreApplication::translate("scorerace", "Round %1 of %2 · %3")
        .arg(QString::number(round.roundNumber), QString::number(round.roundCount),
             infostrip::cardsText(round.trickCount));
}

QStringList scorerace::streakLines(const Series& series, int step)
{
    QStringList lines;

    if(step < 1 || step > series.rounds())
        return lines;

    const Step& round = series.steps[static_cast<std::size_t>(step)];

    for(std::size_t i = 0; i < series.players.size() && i < round.payouts.size(); i++)
    {
        const int payout = round.payouts[i];

        if(payout == 0)
            continue;

        const QString amount = roundsheet::signedScore(payout);
        const QString& name = series.players[i].name;

        lines.append(payout > 0
                         ? QCoreApplication::translate("scorerace", "%1 hit five in a row: %2.")
                               .arg(name, amount)
                         : QCoreApplication::translate("scorerace", "%1 missed five in a row: %2.")
                               .arg(name, amount));
    }

    return lines;
}

qreal scorerace::eased(qreal progress)
{
    static const QEasingCurve curve(QEasingCurve::InOutCubic);

    return curve.valueForProgress(std::clamp(progress, 0.0, 1.0));
}

scorerace::Frame scorerace::frameAt(const Series& series, int from, qreal progress)
{
    Frame frame;
    frame.axis = series.axis;

    if(series.steps.empty())
        return frame;

    // A game with no round is its one step, standing still.
    const int rounds = series.rounds();
    const int first = std::clamp(from, 0, std::max(0, rounds - 1));
    const Step& before = series.steps[static_cast<std::size_t>(first)];
    const Step& after = series.steps[static_cast<std::size_t>(rounds > 0 ? first + 1 : 0)];

    const qreal along = std::clamp(progress, 0.0, 1.0);
    const qreal t = rounds > 0 ? eased(along) : 0.0;

    // Only once the last move is over: a star on a bar still on its way would say it won.
    const bool finished = rounds > 0 && first + 1 == rounds && along >= 1.0;

    for(std::size_t i = 0; i < series.players.size(); i++)
    {
        const int player = static_cast<int>(i);

        Bar bar;
        bar.player = player;
        bar.slot = between(rankOf(before.order, player), rankOf(after.order, player), t);
        bar.value = between(before.scores[i], after.scores[i], t);
        bar.shown = static_cast<int>(std::lround(bar.value));

        // The place of whichever step the bar is nearer.
        bar.place = t >= 0.5 ? after.places[i] : before.places[i];

        bar.delta = after.deltas[i];
        bar.deltaAlpha = t;
        bar.payout = after.payouts[i];

        // A swell that peaks half way and is gone at both ends, so a bar at rest never glows.
        bar.glow = bar.payout != 0 ? 4.0 * t * (1.0 - t) : 0.0;

        bar.star = finished && after.places[i] == 1;

        frame.bars.push_back(bar);
    }

    return frame;
}

scorerace::Timing scorerace::timingFor(motion::Pace pace)
{
    if(motion::animates(pace))
        return { leadInMs, moveMs, holdMs };

    return { leadInMs, 0, stillHoldMs };
}

scorerace::Moment scorerace::settledAt(int step)
{
    return step > 0 ? Moment{ step - 1, 1.0 } : Moment{};
}

int scorerace::stepOf(const Moment& moment)
{
    return moment.progress > 0.0 ? moment.from + 1 : moment.from;
}

scorerace::Moment scorerace::momentAt(int ms, int rounds, Timing timing)
{
    if(rounds <= 0)
        return {};

    const int slot = timing.moveMs + timing.holdMs;

    if(slot <= 0)
        return settledAt(rounds);

    if(ms < timing.leadInMs)
        return {};

    const int round = (ms - timing.leadInMs) / slot;

    if(round >= rounds)
        return settledAt(rounds);

    const int within = (ms - timing.leadInMs) % slot;

    // The move's own clock, which a move of no time never has: the round is settled throughout.
    if(within < timing.moveMs)
        return { round, static_cast<qreal>(within) / timing.moveMs };

    return { round, 1.0 };
}

int scorerace::msForStep(int step, Timing timing)
{
    if(step <= 0)
        return 0;

    return timing.leadInMs + (step - 1) * (timing.moveMs + timing.holdMs) + timing.moveMs;
}
