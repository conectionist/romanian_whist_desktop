#ifndef SCORE_RACE_H
#define SCORE_RACE_H

#include "core/GameSnapshot.h"
#include "engine/RoundResult.h"
#include "table/Motion.h"

#include <romanian_whist/GameEngine.h>

#include <QString>
#include <QStringList>
#include <QtGlobal>

#include <string>
#include <vector>

// The replay behind "Score race": the game's scores from zero to the final totals, a step per
// round, and what a bar chart race of them shows at any moment of it. Numbers and words only, so a
// test needs no widget. Translated by QCoreApplication::translate() with an explicit context.
namespace scorerace
{

// Who races. The avatar is an id, which Theme::avatar() draws; empty draws the bare box.
struct Player
{
    QString name;
    std::string avatar;
    bool isHuman = false;

    // The table's seat, which is how the engine's standings name a player.
    unsigned int seatIndex = 0;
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

// Where the clock is: the move from step `from` to the next, `progress` of the way and 1 once it
// has ended, then `pause` of the way through the pause after a round that paid, then `finale` of
// the way through the finale, and 1 for good after it. {0, 0} is the lead-in.
struct Moment
{
    int from = 0;
    qreal progress = 0.0;
    qreal pause = 0.0;
    qreal finale = 0.0;

    bool operator==(const Moment&) const = default;
};

// The round the moment shows: the one being moved to, from the first instant of the move.
int stepOf(const Moment& moment);

// The game's winners after its last round, as the engine's standings name them: every player in
// first place. None for a game with no round.
std::vector<romanian_whist::Standing> winners(const Series& series);

// The line over the chart: the round shown, or that nothing has been played yet, and once the
// finale has begun the sentence the game-over panel announces its winners in.
QString metaFor(const Series& series, const Moment& moment);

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

    // What the round on show was worth, at full strength from the start of its move to the start
    // of the next one. Nothing is shown before the first round.
    int delta = 0;
    bool showsDelta = false;

    // The streak's payout in the round on show, and how brightly the bar glows: through the pause
    // after a round that paid, and for a winner across the finale, not at all between.
    int payout = 0;
    qreal glow = 0.0;

    // 1 for a bar at full strength, and less for a player behind the winners once the finale has
    // dimmed them.
    qreal opacity = 1.0;

    // Whether this is a winner, from the start of the finale: the star and the bold name.
    bool star = false;
};

struct Frame
{
    // In player order, so bars[i] is player i.
    std::vector<Bar> bars;
    Axis axis;

    // Whether the finale has begun.
    bool finished = false;
};

// The frame at `moment`. Values and rows go between two steps in a straight line, and the place
// switches half way.
Frame frameAt(const Series& series, const Moment& moment);

// The race's clock: a lead-in, a move of even speed for each round, a pause after one that paid a
// streak, and a finale. It is made from the series, as rounds differ in length. At Off nothing
// slides: a round is on show settled for the time its move would take, and the finale takes none.
struct Schedule
{
    bool slides = true;
    int leadInMs = 0;
    int moveMs = 0;
    int pauseMs = 0;
    int finaleMs = 0;

    // When each round's move starts, counted from the race's start. One entry more than there are
    // rounds: the last is where the finale starts, which is where the last round's time ends.
    std::vector<int> starts;

    [[nodiscard]] int rounds() const
    {
        return starts.empty() ? 0 : static_cast<int>(starts.size()) - 1;
    }

    // The race's end, which the finale ends.
    [[nodiscard]] int endMs() const { return starts.empty() ? 0 : starts.back() + finaleMs; }
};

// Only Off changes it: the other paces are not what sets the bars' speed.
Schedule scheduleFor(const Series& series, motion::Pace pace);

// The moment at `ms` into the race, and the time a step is first shown settled: the end of its
// move, or its start at Off. The last step is the finished race, at its end, and 0 is before the
// first round.
Moment momentAt(int ms, const Schedule& schedule);
int msForStep(int step, const Schedule& schedule);

} // namespace scorerace

#endif
