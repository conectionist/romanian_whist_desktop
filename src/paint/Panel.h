#ifndef PANEL_H
#define PANEL_H

#include "paint/PictureCache.h"
#include "paint/Theme.h"

#include <QMarginsF>
#include <QPixmap>
#include <QPointF>
#include <QRectF>
#include <QSizeF>

#include <cstddef>
#include <vector>

class QPainter;

// The mock-up's panel (page.html's .panel): a vertical gradient, a gold hairline
// border, a dark inset line with a faint gold one inside it, and a drop shadow.
// Also the active seat's ring and glow, and a hovered button's. In table units.
namespace panel
{

// The border box's corner radius.
inline constexpr qreal radius = 9.0;

// How the panel is dressed. One of three, not two flags: a seat is never a button,
// and a button is never on turn.
enum class State
{
    Plain,

    // The seat whose turn it is: the ring and the glow.
    Active,

    // A button under the cursor: the inset gold line at gold-bright and a faint
    // glow, with no ring.
    Hovered
};

// How far past its rect a panel paints: the drop shadow and an active panel's glow.
// The same in every state, so an item's bounding rect does not change as the turn
// moves round the table or the cursor crosses a button.
QMarginsF reach();

// The panel's shape, which is also what should take the mouse.
QPainterPath shape(const QRectF& rect);

// Paints the panel filling `rect`, in CSS's paint order: the outer shadows (the
// drop shadow lowest, then the glow, then the ring), the background, the inset
// lines, and the border on top.
void paint(QPainter& painter, const QRectF& rect, const Theme::TablePalette& palette, State state);

// A panel as a picture: the two blurred shadows cost about a millisecond a panel,
// so an item renders one per size, state and ratio and blits it. `offset` is where
// its top-left goes relative to the panel's, a whole number of pixels at `ratio`.
using Picture = devicepixels::Canvas;

Picture render(QSizeF size, const Theme::TablePalette& palette, State state, qreal ratio);

// render()'s pictures, shared by every panel of the same size, state, ratio and palette.
// One ratio and one palette at a time, so items at different scales need a cache each.
// Its owner keeps it alive while anything paints from it, and no destructor may use it.
class Cache
{
public:
    // By value: a reference into the cache would dangle when another panel's
    // request cleared it.
    Picture picture(QSizeF size, const Theme::TablePalette& palette, State state, qreal ratio);

    // How many pictures this has rendered. For tests.
    [[nodiscard]] std::size_t renders() const { return pictures.renders(); }

private:
    struct Key
    {
        QSizeF size;
        State state = State::Plain;

        bool operator==(const Key&) const = default;
    };

    // Room to spare. One cache holds the seats' panels, the two buttons' in each state
    // and the bid strip's; the other the two corner panels', whose heights follow what
    // they say, so an old height or two lingers.
    PictureCache<Key, Theme::TablePalette, 16> pictures;
};

} // namespace panel

#endif
