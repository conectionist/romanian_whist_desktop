#ifndef TABLE_LAYOUT_H
#define TABLE_LAYOUT_H

#include <QPointF>
#include <QRectF>
#include <QSize>
#include <QSizeF>
#include <QString>
#include <QTransform>

#include <optional>
#include <vector>

// Where everything goes in a viewport, in its pixels: the table as large as fits, and each
// kind of text between a least and a most size of its own, so that on a small screen the
// panels stay readable while the table gives way. Pure; TableScene places the items by it.
namespace tablelayout
{

// Pixel sizes: the panels' body text, the bid strip's question, your hand's card height,
// and the name on a player's card.
inline constexpr qreal bodyLeast = 15.0;
inline constexpr qreal bodyMost = 24.0;
inline constexpr qreal questionLeast = 22.0;
inline constexpr qreal questionMost = 36.0;
inline constexpr qreal handLeast = 115.0;
inline constexpr qreal handMost = 300.0;
inline constexpr qreal nameLeast = 22.0;
inline constexpr qreal nameMost = 34.0;

// How much larger than the table's own scale the text is asked to be, before the least
// and most sizes: the body text, and the players' names, which are read across the table.
inline constexpr qreal bodyGrow = 1.25;
inline constexpr qreal nameGrow = 1.4;

// The smallest scale the table is drawn at, in pixels per table unit.
inline constexpr qreal boardLeast = 0.40;

// Once a smaller form is in use, the table is drawn no larger than this share of the
// scale that fits the whole fit box: it gives way before the panels do.
inline constexpr qreal keepFull = 0.92;

// How much of your hand's card height your card covers from the top of the fan.
inline constexpr qreal cover = 0.75;

// In pixels: the room kept at the viewport's edges, and between any two panels.
inline constexpr qreal inset = 8.0;
inline constexpr qreal gap = 6.0;

// The bid strip needs this much more than its height between the trump's tray and your
// hand.
inline constexpr qreal stripAir = 12.0;

// A player's card in its slim form, in table units: the portrait shrunk to the text.
inline constexpr QSizeF slimPanel(227.0, 86.0);

// The corner buttons as icons only, in table units.
inline constexpr QSizeF iconButton(62.0, 62.0);

// The smallest viewport the layout keeps every rule in, for two to six players: the
// window, less its menu bar, refuses to shrink past it.
inline constexpr QSize leastViewport(1366, 640);

// The smaller forms, taken in this order as the window shrinks: the top player's card
// slim, then yours, then the corner buttons as icons.
struct Forms
{
    bool slimTop = false;
    bool slimYou = false;
    bool icons = false;

    bool operator==(const Forms&) const = default;
};

// Each item's scale in pixels per unit of its own. `squeeze` is how far toward its most
// size each size was let grow (1) or held at its least (0); `tab` is an edge tab's size
// in pixels.
struct Scales
{
    qreal top = 0.0;
    qreal seat = 0.0;
    qreal you = 0.0;
    qreal trick = 0.0;
    qreal round = 0.0;
    qreal button = 0.0;
    qreal strip = 0.0;
    qreal hand = 0.0;
    qreal squeeze = 1.0;
    QSizeF tab;
};

Scales scalesFor(QSizeF viewport, qreal squeeze = 1.0);

// What the layout is given of the game: the panels' sizes in their own units, each at the
// largest it gets in this game, so a snapshot does not move the layout.
struct Sizes
{
    QSizeF scores;
    QSizeF scoresFolded;
    QSizeF trick;
    QSizeF round;
    QSizeF history;
    QSizeF lastTrick;
    QSizeF strip;

    // Whether nobody plays: the bottom player's cards then stand in a rack on the rim, as
    // everyone's do, and not in a hand under their panel.
    bool watched = false;

    bool operator==(const Sizes&) const = default;
};

// What each edge panel may do. `open`/`shown` set are the player's own choice, kept
// whether or not it fits. Otherwise each opens where it fits, unless `mayOpen`/`mayShow`
// is false: a drag may close a panel but not open it.
struct Wanted
{
    std::optional<bool> scoresOpen;
    std::optional<bool> trickShown;
    bool mayOpen = true;
    bool mayShow = true;
};

// Every rect in viewport pixels.
struct Layout
{
    // Pixels per table unit, and where the table's centre is.
    qreal board = 0.0;
    QPointF centre;

    Forms forms;
    Scales scales;

    // Each player's card by its position clockwise from the bottom: 0 is yours.
    std::vector<QRectF> seats;

    // Your hand at its widest, the corner panels, and the bid strip, centred between the
    // trump's tray and your hand.
    QRectF fan;
    QRectF history;
    QRectF lastTrick;
    QRectF round;
    QRectF strip;

    // The edge panels as they are, open or not, and their tabs.
    QRectF scores;
    QRectF scoreTab;
    QRectF trick;
    QRectF trickTab;
    bool scoresOpen = false;
    bool trickShown = false;

    // Whether every rule holds: false only below leastViewport, where the layout is the
    // smallest forms at the least sizes, and may overlap.
    bool fits = true;

    // From table space to the viewport.
    [[nodiscard]] QTransform transform() const;

    // A viewport point in table space.
    [[nodiscard]] QPointF toTable(QPointF pixel) const;
};

// Whether the top player's card is the one above the table: true for a position whose
// card sits wholly above the table's top edge.
bool isTop(unsigned int seatCount, unsigned int position);

// The layout for `seatCount` players in `viewport`, and why there is none when nothing
// fits: the first rule broken at the smallest forms and sizes, for a test to report.
struct Solved
{
    std::optional<Layout> layout;
    QString why;
};

Solved solve(unsigned int seatCount, QSizeF viewport, const Sizes& sizes,
             const Wanted& wanted = {});

// solve()'s layout, or below leastViewport, one that may overlap: never none, for a
// viewport of any size.
Layout layOut(unsigned int seatCount, QSizeF viewport, const Sizes& sizes,
              const Wanted& wanted = {});

} // namespace tablelayout

#endif
