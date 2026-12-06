#ifndef DEVICE_PIXELS_H
#define DEVICE_PIXELS_H

#include <QPixmap>
#include <QPointF>
#include <QRectF>
#include <QtGlobal>

class QPainter;
class QWidget;

// How many pixels a pixmap needs: it is rasterized at exactly the pixels it will
// cover, so it is blitted 1:1. That is the screen's ratio times the view's scale,
// since the view scales a fixed table space to the window.
namespace devicepixels
{

// Physical pixels per unit of what the painter draws in: its device's ratio times
// the scale of its world transform, whatever the rotation. The device's and not a
// widget's, so an image's own ratio counts.
qreal effectiveRatio(const QPainter& painter);

// Marks a widget as being resized (TableView): until it is unmarked, every item painted
// on it draws the picture it already has, scaled by Qt, unless what it shows has changed.
void setFrozen(QWidget& widget, bool frozen);

// Whether `painter` paints a widget setFrozen() marked. Never a painter on an image.
bool frozen(const QPainter& painter);

// `point`, moved by under half a pixel onto a whole device pixel. A picture laid at
// a fraction of a pixel is resampled or rounded by the blit, and slides off what it
// was made to line up with. Exact for a scale, a translation and a quarter turn.
QPointF snapped(const QPainter& painter, QPointF point);

// A transparent picture covering `area` at `ratio`, stamped with it. `offset` is where
// its top-left goes: a painter on it translates by -offset. The corner is whole pixels
// from `anchor`, so it meets a shape snapped there. Null for an empty area or ratio.
struct Canvas
{
    QPixmap pixmap;
    QPointF offset;
};

Canvas canvas(const QRectF& area, qreal ratio, QPointF anchor = QPointF());

// A ratio as a cache key, in ten-thousandths. The ratio is continuous, and a
// coarser key would serve two window sizes a few pixels apart one pixmap, the
// wrong size for one of them.
int ratioKey(qreal ratio);

} // namespace devicepixels

#endif
