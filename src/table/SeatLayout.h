#ifndef SEAT_LAYOUT_H
#define SEAT_LAYOUT_H

#include <QPointF>
#include <QRectF>

#include <optional>
#include <vector>

// Where the seats go. A free function, so it is tested with no scene. Seat
// positions are computed, never read off the artwork, so the table's picture stays
// replaceable.
namespace seatlayout
{

// Whether somebody is sitting at the table: `humanSeat` is the snapshot's, an index
// or -1 for a spectator game, and an index past the table is read as -1. The bottom
// seat and the hand follow this one rule.
bool humanSeated(unsigned int seatCount, int humanSeat);

// How many seats clockwise `seat` is from the one at the bottom: yours, or seat 0's
// in a spectator game (`humanSeat` -1, or outside the table). The seats run
// clockwise in seat order, so the play order on screen matches the game's.
unsigned int stepsFromBottom(unsigned int seatCount, int humanSeat, unsigned int seat);

// A seat's name panel, in table space: placed by hand per player count, just
// outside the wooden rim and clear of the corner panels, clockwise from the bottom.
// Empty for a seat that is not at the table, or a player count outside 2 to 6.
QRectF panelRect(unsigned int seatCount, int humanSeat, unsigned int seat);

// Where a seat's rack stands on the rim (table.js buildSeats()): the angle from the
// table's centre in radians with y down, so pi/2 is the bottom seat's. In line with
// the panel's centre, or slid clockwise until clear of it. None for an empty panel.
std::optional<qreal> rackAngle(QRectF panel);

// The point `radius` from the table's centre at `angle` (radians, y down): a rack's
// origin, a played card's centre, the lead rhombus's.
QPointF onCircle(qreal angle, qreal radius);

// The point on the rim a rack stands at: tablespace::rackRadius from the centre,
// at `angle`.
QPointF rackOrigin(qreal angle);

// Where a seat is, worked out once: its panel, whether it is the human's - drawn at
// the bottom above their hand rather than on the rim - and otherwise its rack's
// angle, which its rack, its played card and the lead rhombus all line up with.
struct Place
{
    QRectF panel;
    std::optional<qreal> angle; // rackAngle(panel); none for the human's seat, which has no rack

    // The human's seat has no rack and so no angle. A caller that reads angle tests angle
    // itself, because bugprone-unchecked-optional-access cannot see through this call.
    [[nodiscard]] bool human() const { return !angle; }
};

// None for a seat with no panel, as panelRect() has none.
std::optional<Place> place(unsigned int seatCount, int humanSeat, unsigned int seat);

// Every seat's, in seat order: what TableScene works out once per relayout and
// hands to the racks, the trick and the rhombus, so rackAngle()'s slide runs once a
// seat rather than once for each of them.
using Places = std::vector<std::optional<Place>>;

Places places(unsigned int seatCount, int humanSeat);

} // namespace seatlayout

#endif
