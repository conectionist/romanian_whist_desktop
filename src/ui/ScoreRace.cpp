#include "ScoreRace.h"

#include "table/RoundText.h"
#include "ui/GameOverPanel.h"
#include "ui/RoundSheet.h"

#include <QCoreApplication>

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <limits>
#include <numeric>

namespace
{
// The lead-in before the first move, a move for each round, and after one that paid a streak a
// pause on it.
constexpr int leadInMs = 500;
constexpr int moveMs = 700;
constexpr int pauseMs = 800;

// The finale after the last round, and how much of it the others are dimmed over.
constexpr int finaleMs = 1200;
constexpr int dimInMs = 400;
constexpr qreal dimmedOpacity = 0.4;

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
        {
            players.push_back({ QString::fromStdString(seat.name), seat.avatar, seat.isHuman,
                                seat.seatIndex });
        }

        return players;
    }

    for(const RoundSeatResult& seat : rounds.front().seats)
    {
        const auto view = std::ranges::find(seats, seat.seatIndex, &SeatView::seatIndex);

        players.push_back({ QString::fromStdString(seat.name),
                            view == seats.end() ? std::string() : view->avatar, seat.isHuman,
                            seat.seatIndex });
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

// Up from nothing and back to it across 0 to 1, so a bar that glows is not glowing at either end.
qreal swell(qreal t)
{
    const qreal along = std::clamp(t, 0.0, 1.0);

    return 4.0 * along * (1.0 - along);
}

// Whether any player was paid or fined a streak's ten in the round.
bool paysOut(const scorerace::Step& step)
{
    return std::ranges::any_of(step.payouts, [](int payout) { return payout != 0; });
}

// Whether the last move is over and the finale has begun, which is when a winner is starred and
// told.
bool finaleBegun(const scorerace::Series& series, const scorerace::Moment& moment)
{
    const int rounds = series.rounds();

    return rounds > 0 && std::clamp(moment.from, 0, rounds - 1) + 1 == rounds
        && moment.progress >= 1.0 && moment.finale > 0.0;
}

QString roundLine(const scorerace::Series& series, int step)
{
    const int shown = std::clamp(step, 0, series.rounds());

    if(shown == 0)
        return QCoreApplication::translate("scorerace", "Before the first round");

    const scorerace::Step& round = series.steps[static_cast<std::size_t>(shown)];

    // One arg() taking all three: a name or a word with a %2 in it is not filled in.
    return QCoreApplication::translate("scorerace", "Round %1 of %2 · %3")
        .arg(QString::number(round.roundNumber), QString::number(round.roundCount),
             infostrip::cardsText(round.trickCount));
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

int scorerace::stepOf(const Moment& moment)
{
    return moment.progress > 0.0 ? moment.from + 1 : moment.from;
}

std::vector<romanian_whist::Standing> scorerace::winners(const Series& series)
{
    std::vector<romanian_whist::Standing> first;

    if(series.rounds() == 0)
        return first;

    const Step& last = series.steps.back();

    for(std::size_t i = 0; i < series.players.size(); i++)
    {
        if(last.places[i] != 1)
            continue;

        const Player& player = series.players[i];

        first.push_back({ romanian_whist::Seat{ player.seatIndex }, player.name.toStdString(),
                          last.scores[i], last.places[i] });
    }

    return first;
}

QString scorerace::metaFor(const Series& series, const Moment& moment)
{
    if(finaleBegun(series, moment))
        return gameover::winnerAnnouncement(winners(series));

    return roundLine(series, stepOf(moment));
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

scorerace::Frame scorerace::frameAt(const Series& series, const Moment& moment)
{
    Frame frame;
    frame.axis = series.axis;

    if(series.steps.empty())
        return frame;

    // A game with no round is its one step, standing still.
    const int rounds = series.rounds();
    const int first = std::clamp(moment.from, 0, std::max(0, rounds - 1));
    const Step& before = series.steps[static_cast<std::size_t>(first)];
    const Step& after = series.steps[static_cast<std::size_t>(rounds > 0 ? first + 1 : 0)];

    const qreal along = rounds > 0 ? std::clamp(moment.progress, 0.0, 1.0) : 0.0;
    const bool settled = along >= 1.0;

    // The round on show: the one being moved to, from the first instant of its move.
    const int onShow = along > 0.0 ? first + 1 : first;
    const Step& round = series.steps[static_cast<std::size_t>(onShow)];

    frame.finished = finaleBegun(series, moment);

    // How far the others have dimmed, over the start of the finale.
    const qreal dimmed = frame.finished ? std::clamp(moment.finale * finaleMs / dimInMs, 0.0, 1.0)
                                        : 0.0;

    for(std::size_t i = 0; i < series.players.size(); i++)
    {
        const int player = static_cast<int>(i);

        Bar bar;
        bar.player = player;
        bar.slot = between(rankOf(before.order, player), rankOf(after.order, player), along);
        bar.value = between(before.scores[i], after.scores[i], along);
        bar.shown = static_cast<int>(std::lround(bar.value));

        // The place of whichever step the bar is nearer.
        bar.place = along >= 0.5 ? after.places[i] : before.places[i];

        bar.showsDelta = onShow > 0;
        bar.delta = round.deltas[i];
        bar.payout = round.payouts[i];

        const bool winner = frame.finished && after.places[i] == 1;
        bar.star = winner;

        if(bar.payout != 0 && settled)
            bar.glow = swell(moment.pause);

        if(winner)
            bar.glow = std::max(bar.glow, swell(moment.finale));

        if(frame.finished && !winner)
            bar.opacity = 1.0 - (1.0 - dimmedOpacity) * dimmed;

        frame.bars.push_back(bar);
    }

    return frame;
}

scorerace::Schedule scorerace::scheduleFor(const Series& series, motion::Pace pace)
{
    Schedule schedule;
    schedule.slides = motion::animates(pace);
    schedule.leadInMs = leadInMs;
    schedule.moveMs = moveMs;
    schedule.pauseMs = pauseMs;
    schedule.finaleMs = schedule.slides ? finaleMs : 0;

    if(series.rounds() == 0)
        return schedule;

    int at = leadInMs;

    for(int round = 1; round <= series.rounds(); round++)
    {
        schedule.starts.push_back(at);
        at += moveMs + (paysOut(series.steps[static_cast<std::size_t>(round)]) ? pauseMs : 0);
    }

    schedule.starts.push_back(at);

    return schedule;
}

scorerace::Moment scorerace::momentAt(int ms, const Schedule& schedule)
{
    const int rounds = schedule.rounds();

    if(rounds <= 0)
        return {};

    // Over, and for good.
    if(ms >= schedule.endMs())
        return { rounds - 1, 1.0, 0.0, 1.0 };

    if(ms < schedule.starts.front())
        return {};

    // After the last round's time and before the end, so the finale has a length.
    if(ms >= schedule.starts.back())
    {
        return { rounds - 1, 1.0, 0.0,
                 static_cast<qreal>(ms - schedule.starts.back()) / schedule.finaleMs };
    }

    const auto next = std::ranges::upper_bound(schedule.starts, ms);
    const int round = static_cast<int>(next - schedule.starts.begin()) - 1;
    const int within = ms - schedule.starts[static_cast<std::size_t>(round)];

    if(!schedule.slides)
        return { round, 1.0 };

    if(within < schedule.moveMs)
        return { round, static_cast<qreal>(within) / schedule.moveMs };

    // Only a round that paid has time beyond its move.
    const int length = schedule.starts[static_cast<std::size_t>(round) + 1]
                     - schedule.starts[static_cast<std::size_t>(round)];

    return { round, 1.0,
             static_cast<qreal>(within - schedule.moveMs) / (length - schedule.moveMs) };
}

int scorerace::msForStep(int step, const Schedule& schedule)
{
    if(step <= 0)
        return 0;

    if(step >= schedule.rounds())
        return schedule.endMs();

    const int start = schedule.starts[static_cast<std::size_t>(step) - 1];

    return schedule.slides ? start + schedule.moveMs : start;
}
