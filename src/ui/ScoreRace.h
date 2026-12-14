#ifndef SCORE_RACE_H
#define SCORE_RACE_H

#include "core/GameSnapshot.h"
#include "engine/RoundResult.h"
#include "table/Motion.h"

#include <QString>
#include <QStringList>
#include <QtGlobal>

#include <string>
#include <vector>

// The replay behind "Replay the scores": the game's scores from zero to the final totals, a step
// per round, and what a bar chart race of them shows at any moment of it. Numbers and words only,
// so a test needs no widget. Translated by QCoreApplication::translate() with an explicit context.
namespace scorerace
{

// Who races. The avatar is an id, which Theme::avatar() draws; empty draws the bare box.
struct Player
{
    QString name;
    std::string avatar;
    bool isHuman = false;
};

// Everyone as one round left them, a number per player in seat order, except `order`.
struct Step
{
    // Zero before the first round.
    unsigned int roundNumber = 0;
    unsigned int roundCount = 0;
    unsigned int trickCount = 0;

    // The score after the round: the engine's total before it plus what it was worth, which
    // is not the total before it.
    std::vector<int> scores;

    // What the round was worth, and the streak's +10 or -10 that is inside it, or 0.
    std::vector<int> deltas;
    std::vector<int> payouts;

    // The players, best first. A tie keeps the order the step before had, so a bar passes
    // another only when its player is strictly ahead.
    std::vector<int> order;

    // 1 plus the number of players strictly ahead: 50, 40, 40, 30 are 1, 2, 2, 4, as the engine
    // places them.
    std::vector<unsigned int> places;
};

// The scores' range, fixed for the whole game so that a bar never changes scale.
struct Axis
{
    int lo = 0;
    int hi = 1;

    bool operator==(const Axis&) const = default;
};

struct Series
{
    std::vector<Player> players;

    // Step 0 is before the first round, every score 0 and the players in seat order.
    std::vector<Step> steps;

    Axis axis;

    [[nodiscard]] int rounds() const
    {
        return steps.empty() ? 0 : static_cast<int>(steps.size()) - 1;
    }
};

// A round's streak payout for a seat: what its score holds beyond the bid's own worth, 5 + bid
// for an exact one and the difference lost for a miss. +10, -10, or 0, as most rounds are.
int payoutOf(const RoundSeatResult& seat);

// `previous` stable-sorted by `scores`, highest first.
std::vector<int> order(const std::vector<int>& previous, const std::vector<int>& scores);

// Each player's place, in player order.
std::vector<unsigned int> places(const std::vector<int>& scores);

// From 0 or the lowest score at any step, to the highest, or one above the lowest if every
// score is the same.
Axis axis(const std::vector<Step>& steps);

// The replay of `rounds`, as roundScored delivers them. The names and what says whether a player
// is you come from the rounds; the avatars from the table's `seats`, which a round does not carry.
// With no round yet, the players are the table's.
Series fromRounds(const std::vector<RoundResult>& rounds, const std::vector<SeatView>& seats);

// The line over the chart: the round shown, or that nothing has been played yet.
QString metaFor(const Series& series, int step);

// What the streak payouts of a round say, one line a player, in seat order. None for most rounds.
QStringList streakLines(const Series& series, int step);

// One player's bar at an instant.
struct Bar
{
    int player = 0;

    // The row, counting from the top: whole at rest and between two while the bar moves.
    qreal slot = 0.0;

    // The score the bar's length shows, and the whole number its label counts.
    qreal value = 0.0;
    int shown = 0;

    unsigned int place = 1;

    // The round's score being moved to and how far its label has faded in: 0 at the start of
    // the move, 1 once it ends.
    int delta = 0;
    qreal deltaAlpha = 0.0;

    // The streak's payout in that score, and how brightly the bar glows for it: not at all at
    // either end of the move.
    int payout = 0;
    qreal glow = 0.0;

    // Whether this is a winner, on the settled final frame: the star and the bold name.
    bool star = false;
};

struct Frame
{
    // In player order, so bars[i] is player i.
    std::vector<Bar> bars;
    Axis axis;
};

// InOutCubic.
qreal eased(qreal progress);

// The frame while the bars move from step `from` to the next, `progress` of the way along the
// move on a clock that runs evenly. Values and rows are interpolated between the two steps, and
// the place switches half way.
Frame frameAt(const Series& series, int from, qreal progress);

// The race's clock. A lead-in, then for each round a move and a hold. At Off the move is no time
// and the hold longer, so the bars jump from round to round; the other paces do not change the
// speed, which "Card animations" is not the setting of.
struct Timing
{
    int leadInMs = 0;
    int moveMs = 0;
    int holdMs = 0;
};

Timing timingFor(motion::Pace pace);

// Where the clock is: the move from step `from` to the next, `progress` of the way, a hold when
// that is 1. {0, 0} is the lead-in.
struct Moment
{
    int from = 0;
    qreal progress = 0.0;

    bool operator==(const Moment&) const = default;
};

// The moment `step` is settled, with its move done.
Moment settledAt(int step);

// The round the moment shows: the one being moved to, from the first instant of the move.
int stepOf(const Moment& moment);

// The moment at `ms` into a race of `rounds`, and how far into it a step is settled. The race
// ends when its last move does.
Moment momentAt(int ms, int rounds, Timing timing);
int msForStep(int step, Timing timing);

} // namespace scorerace

#endif
