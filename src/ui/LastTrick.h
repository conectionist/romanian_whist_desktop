#ifndef LAST_TRICK_H
#define LAST_TRICK_H

#include "core/GameSnapshot.h"

#include <romanian_whist/Card.h>

#include <QString>

#include <optional>
#include <vector>

// What the Last trick sheet shows, and what is kept of the table for it.
// Apart from LastTrickSheet.h, so that OverlayStack.h, which keeps a Tracker, takes
// in no widget's header.
namespace lasttrick
{

// One card of a trick as the sheet shows it.
struct Played
{
    romanian_whist::Card card{};
    unsigned int seatIndex = 0;
    QString name;

    // The engine's ranking, never recomputed (PlayedCardView::isWinning): on a
    // finished trick, the card that took it.
    bool isWinning = false;
};

struct Trick
{
    // The round it was won in, 1-based as the snapshot counts.
    unsigned int roundNumber = 0;

    // Your seat, or -1 when you are watching: whose win is "You won it".
    int humanSeat = -1;

    // In play order, the leader's first.
    std::vector<Played> cards;
};

// What the window keeps of the table: the last trick finished, read off the frames
// as they pass. A finished trick is a frame with a card from every seat, and its
// isWinning is the engine's winner. Kept across rounds; clear() forgets it.
class Tracker
{
public:
    void observe(const GameSnapshot& snapshot);
    void clear() { kept.reset(); }

    [[nodiscard]] const std::optional<Trick>& last() const { return kept; }

private:
    std::optional<Trick> kept;
};

} // namespace lasttrick

#endif
