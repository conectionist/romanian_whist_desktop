#ifndef TABLE_SPACE_H
#define TABLE_SPACE_H

#include "paint/Shadows.h"

#include <QPointF>
#include <QRectF>
#include <QSize>
#include <QSizeF>

#include <cstddef>

// The table's own coordinates, and the only place their numbers are written.
// Everything is laid out in a fixed logical space, as the mock-up is, and TableView
// scales that space to the window: no layout is recomputed on a resize.
namespace tablespace
{

// The stage the mock-up draws on. Its centre is the table's.
inline constexpr QSizeF stage(1536.0, 1024.0);
inline constexpr QPointF centre(768.0, 512.0);

// What is fitted to the window: the stage plus room round it for the name panels,
// which sit outside the table (the top seat's reaches y = -140, the human's 1164).
// Symmetric about the centre, so fitting the box centres the table.
inline constexpr QRectF fitBox(-172.0, -150.0, 1880.0, 1324.0);

// The gap left round the fit box, in device-independent pixels: the mock-up's
// #viewport padding. 16 at each side, 10 under the menu bar and 8 at the bottom.
// It also keeps the scaled box smaller than the viewport, so nothing scrolls.
inline constexpr qreal marginX = 16.0;
inline constexpr qreal marginTop = 10.0;
inline constexpr qreal marginBottom = 8.0;

// The smallest scale the table is drawn at. Below it the panels' names fall under
// nine pixels (the heading face at 25, seatitem::nameSize) and the Taken/Bid pill
// under seven, which is past reading. TableSpaceTests pins the nine pixels.
inline constexpr qreal minimumScale = 0.36;

// The table, every circle centred on `centre`. The square a circle of `radius`
// about the centre sits in: what a texture is laid over, a gradient sized to, the
// table's picture bounded by.
constexpr QRectF squareAround(qreal radius)
{
    return QRectF(centre.x() - radius, centre.y() - radius, 2.0 * radius, 2.0 * radius);
}

// The wooden rim, a true circle seen from straight above. Its shadow falls evenly
// round it: the light is directly overhead, so there is no offset.
inline constexpr qreal woodRadius = 510.0;

// The felt. Every played card stays inside it; where they lie is measured from the
// trump's tray, trickGap below.
inline constexpr qreal feltRadius = 440.0;

// The bead between the two: three rings just outside the felt, each given by its
// outer radius - so the first runs from the felt's edge at 440 to 449. The mock-up
// draws them as the felt's box-shadow spreads of 9, 11 and 13.
inline constexpr qreal beadInnerRadius = 449.0;
inline constexpr qreal beadMiddleRadius = 451.0;
inline constexpr qreal beadOuterRadius = 453.0;

// The gold circle on the felt, by its outer edge. The mock-up draws it as a CSS
// border on a box inset 24 into the felt, and a border lies inside its box, so the
// line runs from 414.5 to 416. The lead rhombus sits on it.
inline constexpr qreal goldLineRadius = 416.0;
inline constexpr qreal goldLineWidth = 1.5;

// The logo plaque: the mock-up's 270 x 142 box, drawn at 0.9 of that. The main-menu
// page and the language dialog use it.
inline constexpr QSizeF logoBox(270.0, 142.0);
inline constexpr qreal logoScale = 0.9;

// The table's shadow: CSS's blur of 70 round the rim, which is a Gaussian of
// sigma 35 - and shadows::reach() is where it has faded to nothing, so the
// picture of the table reaches that far and no further.
inline constexpr qreal tableShadowBlur = 70.0;
inline constexpr qreal tableReach = woodRadius + shadows::reach(tableShadowBlur);

// The hand's card height. Only the height: the width follows from the art through
// CardRenderer::sizeForHeight() (225 tall comes back 155 wide). Played cards are
// playedCardHeight() below, and the racks' cards rackCardHeight.
inline constexpr qreal handCardHeight = 225.0;

// Where the top of the human's hand is.
inline constexpr qreal handTop = 850.0;

// Your lead rhombus beside your played card: its middle this far left of the card's
// left edge. Below the card there is no room for it before your hand.
inline constexpr qreal leadMarkBeside = 22.0;

// The trump's tray in the middle of the felt: the trump at a played card's size,
// this much air round it, and a wooden frame this wide. trumpTraySize() adds them up.
inline constexpr qreal trumpTrayAir = 3.0;
inline constexpr qreal trumpTrayFrame = 6.0;

// The trick round the tray: each played card lies along the line to its seat, as
// close to the centre as it can come and still keep this far from the tray
// (trickitem::cardPlacement()). Yours then ends above your hand at every table size.
inline constexpr qreal trickGap = 12.0;

// The name panels. Where each one goes is seatlayout::panelRect(), from a table
// hand-tuned per player count for the mock-up's panel of this size: every panel is
// centred where that one was.
inline constexpr QSizeF panelSpot(280.0, 118.0);

// Every panel's size, yours included: the portrait, and a text column as wide as
// the widest Taken/Bid pill and no wider. SeatItemTests holds the column to the
// pill.
inline constexpr QSizeF panelSize(259.0, 118.0);

// The racks: each opponent's hand, standing in a wooden rack on the rim. A rack's
// origin is on this circle, table.js's RIM_R, on the bead, at the angle
// seatlayout::rackAngle() gives. Its cards are 90 tall before they are tilted.
inline constexpr qreal rackRadius = 452.0;
inline constexpr qreal rackCardHeight = 90.0;

// The bottom seat's panel: yours, or seat 0's in a spectated game. Centred on the
// table at (768, 1105), and it covers the bottom of your hand, as the mock-up's
// does.
inline constexpr QRectF bottomPanel(768.0 - panelSize.width() / 2.0, 1046.0, panelSize.width(),
                                    panelSize.height());

// The corner panels: the two buttons top-left and the round panel top-right. Pinned
// to the window, not to table space: this many pixels in from the corner, at the
// table's scale.
inline constexpr qreal hudInset = 8.0;

// The trick panel and the scoreboard stand this far either side of the widest fan,
// past the cards' shadows, their bottoms level with your panel's. In table space,
// so they keep their place in every window and every round.
inline constexpr qreal besideHand = 36.0;

// The round panel, the scoreboard and the trick panel are drawn this much larger
// than the table (page.html's transform: scale(1.2)); the buttons at the table's
// own scale.
inline constexpr qreal hudScale = 1.2;

// Between the two buttons: the mock-up puts Last trick 228 right of Round history,
// which is 214 wide.
inline constexpr qreal buttonGap = 14.0;

// The bid strip: a panel on the felt while you bid, 560 wide with its border and
// padding, narrow enough that its corners stay on the felt below the trump's tray.
// bidstrip::sizeFor() gives its height and bidstrip::origin() its place.
inline constexpr qreal bidStripWidth = 560.0;

// The scale that fits the box, margins and all, into a viewport of this size -
// table.js fit()'s `scale`. Zero when the viewport has no room left inside its
// margins, which a caller reads as "leave the transform alone".
qreal fitScale(QSizeF viewport);

// The smallest viewport that fits the box at minimumScale, margins and all, in
// whole pixels: 596 x 416. TableView's minimum size, which the layouts carry up
// to the window.
QSize minimumViewport();

// A played card's height: the larger size up to four seats, the smaller from five,
// where six cards have to share the felt.
qreal playedCardHeight(std::size_t seatCount);

// The trump's tray, its frame included: a played card's size, with the tray's air
// and frame on every side.
QSizeF trumpTraySize(std::size_t seatCount);

// A card's or a mark's place in table space: its centre, and its turn in degrees as
// QGraphicsItem::setRotation() takes it. The played cards, the lead rhombus and the
// cards in your hand are each placed by one.
struct Placement
{
    QPointF centre;
    qreal rotation = 0.0;
};

// The stacking order, bottom to top: every item in the scene takes its z from here.
// Gaps of ten, so a new rung needs no renumbering. The modal sheets are widgets
// over the whole page, above all of these; the room is the view's background.
namespace z
{

// The table: the wood, the bead and the felt, in one picture.
inline constexpr qreal table = 0.0;

// Under the played cards and under every panel: table.js builds the racks first,
// "so each plaque sits over the base of its own fan".
inline constexpr qreal racks = 10.0;

// Under the played cards, which fly over it on their way in and out.
inline constexpr qreal trumpTray = 15.0;

inline constexpr qreal playedCards = 20.0;
inline constexpr qreal leadMark = 30.0;
inline constexpr qreal hand = 40.0;

// A card leaving your hand: it has to pass over the cards beside it, but under your
// plaque, which covers the start of its flight. The trick takes this rung only
// while such a card is in the air, and `playedCards` otherwise.
inline constexpr qreal flyingCard = 45.0;

// Your plaque over your hand. It overlaps the bottom of your fan, on purpose, and
// the plaque has to win: it carries your name and your pill.
inline constexpr qreal humanPanel = 50.0;

inline constexpr qreal panels = 60.0;

// A bot's bid floating over its panel for a moment: over every panel, since a
// bubble can overlap the panel above it in a crowded table, and under the corner
// panels, which are the ones being read.
inline constexpr qreal bubbles = 65.0;

// The corner panels, over everything on the table: in a window too narrow for
// them they overlap a seat's panel, and they are the ones being read.
inline constexpr qreal hud = 70.0;

// The bid strip, the top rung. It is the one thing on the table you are being asked
// to answer, so nothing on the table may cover it, a corner panel in a narrow
// window included.
inline constexpr qreal bidStrip = 80.0;

} // namespace z

} // namespace tablespace

#endif
