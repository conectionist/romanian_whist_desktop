#ifndef SHADOWS_H
#define SHADOWS_H

#include <QColor>
#include <QPainterPath>
#include <QPointF>
#include <QtGlobal>

class QPainter;

// CSS's box-shadow, ported once. A blur radius is CSS's: a Gaussian of standard
// deviation b / 2, so a value from page.html is copied as written. In the painter's
// units; devicepixels::effectiveRatio() gives the pixels it is rasterized at.
namespace shadows
{

// The Gaussian's standard deviation for CSS's blur radius.
constexpr qreal sigma(qreal blur)
{
    return blur / 2.0;
}

// HOW FAR A SHADOW REACHES past the edge it blurs, in the same units: three
// sigmas, where a Gaussian is under 0.2% of its peak - below a step of eight-bit
// alpha for any colour on the table. Every shadow here stops there, so anything
// sized to hold one is sized by this.
constexpr qreal reach(qreal blur)
{
    return 3.0 * sigma(blur);
}

// CSS's two kinds of box-shadow: outside the shape, or inside it - and the outer
// kind again, for a shape drawn opaque straight over it.
enum class Side
{
    Outer,
    Beneath,
    Inset
};

// A circle's box-shadow with no offset and no spread: the table's shadow on the
// room, the rim's into the wood, the felt's into the felt.
//
// ANALYTIC, NOT BLURRED. Across a straight edge a Gaussian blur of a step is the
// error function, alpha = a * erfc(d / (sigma * sqrt 2)) / 2 at a distance d from
// the edge - half the colour on the edge itself. A circle of radius r is that
// straight edge to within a curvature error of order sigma / r, and every circle
// on the table is at least seven sigmas across, so the profile drawn as a radial
// gradient is the blur to well under a step of eight-bit alpha - and costs a
// gradient fill rather than a blur of a picture the size of the table.
//
// Outer is drawn outside the circle only and Inset inside it only, as CSS clips
// them.
//
// BENEATH IS OUTER FOR A CIRCLE THAT IS OPAQUE AND PAINTED OVER IT, the table's
// rim on the room: the shadow fills the whole disc, its inside at the edge's own
// value, so the circle laid over it meets one anti-aliased edge. Cut to a ring,
// the shadow's inner edge and the circle's would each half-cover the rim's
// pixels, and the room would show through the two of them more than through
// either.
void drawCircleShadow(QPainter& painter, QPointF centre, qreal radius, qreal blur,
                      const QColor& colour, Side side);

// Any other shape's shadow: the shape, moved by `offset`, blurred by `blur` and
// filled with `colour`. Outer, the default, is drawn outside the shape only, as CSS
// clips a box-shadow. Beneath is not cut away, so it leaves no seam.
void drawShapeShadow(QPainter& painter, const QPainterPath& shape, QPointF offset, qreal blur,
                     const QColor& colour, Side side = Side::Outer);

} // namespace shadows

#endif
