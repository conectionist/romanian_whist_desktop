#ifndef BID_BUBBLE_ITEM_H
#define BID_BUBBLE_ITEM_H

#include "paint/PictureMemo.h"
#include "paint/Theme.h"
#include "table/Motion.h"

#include <QGraphicsObject>
#include <QRectF>
#include <QSizeF>
#include <QString>

#include <cstddef>
#include <limits>

class QVariantAnimation;

// A bid, said out loud: a small gold pill that floats over a seat's panel for a
// moment as the bid is made, "Bids 2" for a bot and "You bid 2" for you, as
// page.html's .bubble does. The scoreboard and the seat's pill keep the bid.
namespace bidbubble
{

// The words: yours, or anyone else's.
QString textFor(bool yours, unsigned int bet);

// The pill's size for `text`: the heading face at 19 inside 4 above and below, 14 either side.
QSizeF sizeFor(const QString& text);

// Where it goes over `panel`, in table space, at the panel's own `scale`: centred, its top 18
// above the panel's padding box (`top: -18px` inside a 1-unit border), but never above
// `leastTop`, since a panel at the window's top has no room over it.
QRectF rectOver(const QRectF& panel, const QString& text, qreal scale = 1.0,
                qreal leastTop = -std::numeric_limits<qreal>::infinity());

// How it looks `progress` of the way through its 1.6 s (page.html's @keyframes
// bubble): rising 6 and fading in over the first 12%, held to 80%, then fading out.
// Each stretch eases out, as CSS applies `ease-out` to each.
struct Frame
{
    qreal opacity = 1.0;
    qreal rise = 0.0; // how far below its place it still is, in table units
};

Frame frameAt(qreal progress);

} // namespace bidbubble

class BidBubbleItem : public QGraphicsObject
{
    Q_OBJECT

public:
    explicit BidBubbleItem(QGraphicsItem* parent = nullptr);

    // Shows `text` over `panel`, its top no higher than `leastTop`, and lets it go by itself:
    // 1.6 s, or at Off held still for 1.5 s and then gone (the mock-up's reduced-motion rule).
    // A new bid replaces the one showing, from the start.
    void say(const QString& text, const QRectF& panel, qreal scale, qreal leastTop,
             motion::Pace pace, const Theme::TablePalette& colours);

    // Over the panel where it is now, at its scale now, and still at the same moment of its
    // time: the window was resized while it showed. Nothing while it is hidden.
    void follow(const QRectF& panel, qreal scale, qreal leastTop);

    // Gone now: a new game, or a table with fewer seats.
    void dismiss();

    // What it says, and the animation that will take it away: read-only and for tests,
    // which drive the clock by hand.
    [[nodiscard]] QString text() const { return words; }
    [[nodiscard]] QVariantAnimation* clock() const { return timeline; }

    [[nodiscard]] QRectF boundingRect() const override;

    void paint(QPainter* painter, const QStyleOptionGraphicsItem* option, QWidget* widget) override;

private:
    void step(qreal progress);

    QString words;
    QSizeF pill;
    bool still = false;

    Theme::TablePalette palette;

    QVariantAnimation* timeline = nullptr;

    // One cached picture: the pill, its words and its shadow's blur.
    mutable PictureMemo memo;
};

#endif
