#include "SnapshotLog.h"

#include <QStringList>

#include <algorithm>
#include <cstddef>
#include <vector>

using romanian_whist::Card;
using romanian_whist::RoundType;

namespace
{

// The seat's name, or "-" for nobody. Both callers below need the same answer
// for the same reason: -1 is the snapshot's way of saying no seat, because Seat
// has no default constructor and no sentinel of its own.
QString seatName(const GameSnapshot& snapshot, int seat)
{
    if(seat < 0 || static_cast<std::size_t>(seat) >= snapshot.seats.size())
        return QStringLiteral("-");

    return QString::fromStdString(snapshot.seats[static_cast<std::size_t>(seat)].name);
}

// How wide the active= field has to be for this game's names. Every seat is
// measured, since any of them takes a turn later in the same log, and "-" for
// nobody is the floor. A constant would be too narrow for a long typed name.
int activeWidth(const GameSnapshot& snapshot)
{
    int widest = 1;

    for(const SeatView& seat : snapshot.seats)
    {
        // Measured as a QString, not as the std::string it came from: a name
        // with a diacritic - and this is a Romanian card game - is more bytes
        // than it is columns.
        widest = std::max(widest, static_cast<int>(QString::fromStdString(seat.name).size()));
    }

    return widest;
}

// A round score with its sign always shown. The plus is the point: what is
// being read off this column is a delta against the total beside it, and "+0"
// says a seat scored nothing this round where a bare "0" reads as no data.
QString signedScore(int score)
{
    return score < 0 ? QString::number(score)
                     : QStringLiteral("+%1").arg(score);
}

// The card as this log spells it - rank then suit, no separator, matching
// Card::toString().
QString describe(const Card& card)
{
    return QString::fromStdString(card.toString());
}

// Fixed ASCII, not translated: the log tests assert on these three words and saved
// logs are read for them. The names a player reads are infostrip::roundTypeText()'s.
QString describe(RoundType type)
{
    switch(type)
    {
        case RoundType::Normal:   return QStringLiteral("Normal");
        case RoundType::Forehead: return QStringLiteral("Forehead");
        case RoundType::Hidden:   return QStringLiteral("Hidden");
    }

    return QStringLiteral("?");
}

// The hand as a prompt carries it: display order, with an illegal slot in
// parentheses, which a snapshot's hand can never show. Empty in a blind round,
// where the prompt carries no cards: the caller prints the count of backs.
QString describeEntries(const std::vector<HandEntry>& entries)
{
    QStringList cards;

    for(const HandEntry& entry : entries)
    {
        cards << (entry.legal ? describe(entry.card)
                              : QStringLiteral("(%1)").arg(describe(entry.card)));
    }

    return cards.join(QStringLiteral(" "));
}

// Display slot to the engine's hand position: the mapping a click goes through.
// Logged because it is otherwise invisible, and carried even in a blind round.
QString describeIndex(const std::vector<std::size_t>& handIndex)
{
    QStringList positions;

    for(std::size_t position : handIndex)
        positions << QString::number(position);

    return positions.join(QStringLiteral(" "));
}

// Where a time would be, and as wide, so the fields right of it line up with the
// snapshot lines. A prompt is raised between snapshots and has no elapsed time.
QString askPrefix()
{
    return QStringLiteral("[   ask  ]");
}

}

namespace snapshotlog
{

QString format(const GameSnapshot& snapshot, std::chrono::milliseconds elapsed)
{
    QStringList parts;

    // Seconds to three places rather than raw milliseconds: the numbers being
    // compared are 0.25 and 1.2, and reading those off 250 and 1200 is work the
    // formatter can do once.
    parts << QStringLiteral("[%1]").arg(elapsed.count() / 1000.0, 8, 'f', 3);

    // Both 1-based, as the snapshot holds them; trickNumber is 0 between the deal and
    // the first trick. Padded, like every field that can change width: the log is
    // read by comparing a column down the page.
    parts << QStringLiteral("R%1/%2").arg(snapshot.roundNumber)
                                     .arg(snapshot.roundCount).leftJustified(6);
    parts << QStringLiteral("T%1/%2").arg(snapshot.trickNumber)
                                     .arg(snapshot.trickCount).leftJustified(5);

    parts << describe(snapshot.roundType).leftJustified(8);

    // No trump in an 8-card round, and none at all before the deal - hasTrump
    // is what says so, and printing snapshot.trump regardless would show the
    // two of clubs, which is Card's default and a real card.
    parts << QStringLiteral("trump=%1").arg(snapshot.hasTrump ? describe(snapshot.trump)
                                                              : QStringLiteral("-")).leftJustified(11);

    // The name is padded, not the whole field: "active=" is fixed width already,
    // and padding inside makes the width above the only number in play.
    parts << QStringLiteral("active=%1").arg(seatName(snapshot, snapshot.activeSeat)
                                                 .leftJustified(activeWidth(snapshot)));

    // Padded as one field rather than per number: the sum runs from 0 to past
    // ten within a game, and it is the group's total width that decides where
    // lead=, table=, won[] and scores[] sit on the line.
    parts << QStringLiteral("bets %1/%2 sum %3").arg(snapshot.betsPlaced)
                                                .arg(snapshot.seats.size())
                                                .arg(snapshot.betSum).leftJustified(15);

    if(!snapshot.table.empty())
    {
        QStringList played;

        // In play order, which is the order the engine holds the trick in. The
        // winning card is starred from isWinning, the engine's own ranking. One
        // arg() taking three, not three chained: a player may be named "50%2".
        for(const PlayedCardView& entry : snapshot.table)
        {
            played << QStringLiteral("%1 %2%3")
                          .arg(seatName(snapshot, static_cast<int>(entry.seatIndex)),
                               describe(entry.card),
                               entry.isWinning ? QStringLiteral("*") : QString());
        }

        parts << QStringLiteral("lead=%1").arg(seatName(snapshot, static_cast<int>(snapshot.leadSeat)));
        parts << QStringLiteral("table=[%1]").arg(played.join(QStringLiteral(", ")));
    }

    // Tricks won, once anyone has taken one. Kept off the line until then so a
    // bidding frame is not padded with four zeroes.
    bool anyWins = false;

    for(const SeatView& seat : snapshot.seats)
        anyWins = anyWins || seat.tricksWon > 0;

    if(anyWins)
    {
        QStringList wins;

        // Every seat, including one that has won nothing yet: listing only the
        // winners would move the column under the reader, and a seat on zero would
        // look like one the log forgot.
        for(const SeatView& seat : snapshot.seats)
        {
            wins << QStringLiteral("%1:%2").arg(QString::fromStdString(seat.name),
                                                QString::number(seat.tricksWon));
        }

        parts << QStringLiteral("won[%1]").arg(wins.join(QStringLiteral(" ")));
    }

    // The round-boundary frames, told apart: without this the frame from
    // onRoundScored is identical to the onTrickWon frame before it. roundScore is
    // non-zero on exactly the scored frame, unless the engine ever scores a seat 0.
    bool anyRoundScore = false;
    bool anyScore = false;

    for(const SeatView& seat : snapshot.seats)
    {
        anyRoundScore = anyRoundScore || seat.roundScore != 0;
        anyScore = anyScore || seat.roundScore != 0 || seat.totalScore != 0;
    }

    // Kept off the line until there is a score to show, same as won[] above: a
    // first-round bidding frame is not padded with four zeroes.
    if(anyScore)
    {
        QStringList scores;

        for(const SeatView& seat : snapshot.seats)
        {
            const QString name = QString::fromStdString(seat.name);

            // Every seat as name:round=total once any of them has a round score, a +0
            // included, so the columns compare down the log.
            if(anyRoundScore)
            {
                scores << QStringLiteral("%1:%2=%3").arg(name,
                                                         signedScore(seat.roundScore),
                                                         QString::number(seat.totalScore));
            }
            else
            {
                scores << QStringLiteral("%1:%2").arg(name, QString::number(seat.totalScore));
            }
        }

        parts << QStringLiteral("scores[%1]").arg(scores.join(QStringLiteral(" ")));
    }

    return parts.join(QStringLiteral("  "));
}

QString format(const BetPrompt& prompt)
{
    QStringList parts;

    parts << askPrefix();
    parts << QStringLiteral("bet?").leftJustified(6);

    // The generation a submission has to name. Printed because a prompt raised twice
    // for one decision, as after a rejected answer, is then two lines with different
    // numbers and not a repeat that reads like a redraw.
    parts << QStringLiteral("#%1").arg(prompt.promptId).leftJustified(5);

    // The legal range, which is 0 through the hand size: BetContext carries no
    // trick count of its own, and the hand's size is that number.
    parts << QStringLiteral("0..%1").arg(prompt.handSize).leftJustified(6);

    // One value or none, never a range. The engine fills it from
    // getForbiddenBet() for the final bidder only, and leaves it empty once the
    // bids already exceed the trick count.
    parts << QStringLiteral("forbidden=%1")
                 .arg(prompt.forbiddenBet ? QString::number(*prompt.forbiddenBet)
                                          : QStringLiteral("-")).leftJustified(13);

    parts << describe(prompt.roundType).leftJustified(8);
    parts << (prompt.isFirstPlayer ? QStringLiteral("first") : QStringLiteral("-")).leftJustified(5);

    // Empty in a Forehead or Hidden round: the bidder may not see their own hand, so
    // the prompt never carried it. Cards on this line in a blind round would be a
    // leak.
    parts << QStringLiteral("hand=[%1]").arg(describeEntries(prompt.hand));

    return parts.join(QStringLiteral("  "));
}

QString format(const PlayPrompt& prompt)
{
    QStringList parts;

    parts << askPrefix();
    parts << QStringLiteral("card?").leftJustified(6);
    parts << QStringLiteral("#%1").arg(prompt.promptId).leftJustified(5);

    parts << (prompt.blind ? QStringLiteral("blind") : QStringLiteral("-")).leftJustified(5);

    // The two halves of a blind prompt: `entries` is empty and `handIndex` is not,
    // so the hand is described by how many backs to draw, handIndex.size().
    if(prompt.blind)
        parts << QStringLiteral("backs=%1").arg(prompt.handIndex.size());
    else
        parts << QStringLiteral("hand=[%1]").arg(describeEntries(prompt.entries));

    parts << QStringLiteral("->[%1]").arg(describeIndex(prompt.handIndex));

    return parts.join(QStringLiteral("  "));
}

} // namespace snapshotlog
