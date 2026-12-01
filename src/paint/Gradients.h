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

// A brush painting CSS's `radial-gradient(<shape> at <at>, <stops>)` over `box`.
// `at` is the centre as fractions of the box: (0.5, 0.42) is `at 50% 42%`. Sized
// farthest-corner: the ending shape passes through the corner farthest from `at`.
QBrush cssRadial(const QRectF& box, QPointF at, Shape shape, const QGradientStops& stops);

} // namespace gradients

#endif
