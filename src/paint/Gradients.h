#ifndef GRADIENTS_H
#define GRADIENTS_H

#include <QBrush>
#include <QGradientStops>
#include <QPointF>
#include <QRectF>

// CSS's radial-gradient(), ported once. With no size given CSS uses
// farthest-corner, so the last stop is at the box's corners and not at its
// half-width.
namespace gradients
{

// `ellipse` or `circle`, the radial-gradient() shape keyword.
enum class Shape
{
    Ellipse,
    Circle
};

// A brush painting CSS's `radial-gradient(<shape> at <at>, <stops>)` over `box`,
// sized farthest-corner. `at` is the centre as fractions of the box, as CSS
// writes it: (0.5, 0.42) is `at 50% 42%`. The stops are CSS's, 0 at the centre
// and 1 at the ending shape.
//
// FARTHEST-CORNER: a circle reaches the box's corner farthest from the centre. An
// ellipse takes the aspect it would have at farthest-side - the distance to the
// farthest side across, and to the farthest side down - and grows until it passes
// through that same corner, which makes both radii farthest-side's times the
// square root of two.
QBrush cssRadial(const QRectF& box, QPointF at, Shape shape, const QGradientStops& stops);

} // namespace gradients

#endif
