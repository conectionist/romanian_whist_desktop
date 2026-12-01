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

// How far a shadow reaches past the edge it blurs: three sigmas, where a Gaussian
// is under 0.2% of its peak, less than a step of eight-bit alpha. Anything sized to
// hold a shadow is sized by this.
constexpr qreal reach(qreal blur)
{
    return 3.0 * sigma(blur);
}

// CSS's two kinds of box-shadow, outside the shape or inside it, and Beneath: an
// outer one not cut away, for an opaque shape painted over it. Cut to a ring, its
// inner edge and the shape's would each half-cover the same pixels and show a seam.
enum class Side
{
    Outer,
    Beneath,
    Inset
};

// A circle's box-shadow with no offset and no spread, drawn as a radial gradient of the
// error function, a straight edge's blur: cheap where a blur of the table is not, and,
// with every caller's circle many sigmas across, within 3/255 alpha of the true blur.
void drawCircleShadow(QPainter& painter, QPointF centre, qreal radius, qreal blur,
                      const QColor& colour, Side side);

// Any other shape's shadow: the shape, moved by `offset`, blurred by `blur` and
// filled with `colour`. Outer, the default, is drawn outside the shape only, as CSS
// clips a box-shadow. Beneath is not cut away, so it leaves no seam.
void drawShapeShadow(QPainter& painter, const QPainterPath& shape, QPointF offset, qreal blur,
                     const QColor& colour, Side side = Side::Outer);

} // namespace shadows

#endif
