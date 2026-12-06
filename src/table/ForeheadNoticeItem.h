#ifndef FOREHEAD_NOTICE_ITEM_H
#define FOREHEAD_NOTICE_ITEM_H

#include "paint/Theme.h"

#include <QFont>
#include <QGraphicsObject>
#include <QPainterPath>
#include <QRectF>
#include <QSizeF>
#include <QString>

// What a Forehead round is, on the felt at its start, with an "OK" the game waits for.
// An item rather than a dialog, so the cards it talks about can be pointed at while it
// is up. Drawn in its own units, which TableScene makes viewport pixels.
namespace foreheadnotice
{

QString title();
QString body();
QString ok();

} // namespace foreheadnotice

class ForeheadNoticeItem : public QGraphicsObject
{
    Q_OBJECT

public:
    explicit ForeheadNoticeItem(QGraphicsItem* parent = nullptr);

    void setTheme(const Theme& newTheme);

    // The title's and the body's text sizes in pixels, and the widest it may be. It is
    // narrowed, down to a least width, until its corners are within `reach` of its centre,
    // so that it stays on the felt.
    void setMetrics(qreal titlePixels, qreal bodyPixels, qreal widest, qreal reach);

    [[nodiscard]] QSizeF size() const { return noticeSize; }

    // The "OK" button, in the item's units.
    [[nodiscard]] QRectF okRect() const;

    [[nodiscard]] QRectF boundingRect() const override;
    [[nodiscard]] QPainterPath shape() const override;

    void paint(QPainter* painter, const QStyleOptionGraphicsItem* option, QWidget* widget) override;

signals:
    // "OK" was pressed.
    void accepted();

protected:
    void hoverMoveEvent(QGraphicsSceneHoverEvent* event) override;
    void hoverLeaveEvent(QGraphicsSceneHoverEvent* event) override;
    void mousePressEvent(QGraphicsSceneMouseEvent* event) override;
    void mouseReleaseEvent(QGraphicsSceneMouseEvent* event) override;

private:
    [[nodiscard]] QFont titleFont() const;
    [[nodiscard]] QFont bodyFont() const;
    [[nodiscard]] qreal padding() const;
    [[nodiscard]] QSizeF buttonSize() const;

    // The body's height at the item's width.
    [[nodiscard]] qreal bodyHeight(qreal width) const;

    // Its height at `width`.
    [[nodiscard]] qreal heightFor(qreal width) const;

    void setOkLit(bool lit);

    // What setMetrics() was last given, the body's words included, which a new
    // language changes.
    struct Metrics
    {
        qreal title = 0.0;
        qreal body = 0.0;
        qreal widest = 0.0;
        qreal reach = 0.0;
        QString words;

        bool operator==(const Metrics&) const = default;
    };

    Metrics metrics;
    qreal titlePx = 22.0;
    qreal bodyPx = 15.0;
    QSizeF noticeSize;
    bool okLit = false;
    Theme theme = Theme::dark();
};

#endif
