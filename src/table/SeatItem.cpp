#include "SeatItem.h"

#include "paint/CardRenderer.h"
#include "paint/DevicePixels.h"
#include "paint/Fonts.h"
#include "paint/Paths.h"

#include <QBrush>
#include <QColor>
#include <QCoreApplication>
#include <QFont>
#include <QFontMetricsF>
#include <QGraphicsSceneMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPen>
#include <QTransform>

#include <algorithm>

namespace
{

// page.html's .plaque, in table units: a border of 1, padding of 8 at the top,
// bottom and left and 16 at the right, and a gap of 12 between the portrait and the
// text. The portrait's height plus those is the panel's 118.
constexpr qreal borderWidth = 1.0;
constexpr qreal paddingLeft = 8.0;
constexpr qreal paddingRight = 16.0;
constexpr qreal paddingY = 8.0;
constexpr qreal gap = 12.0;

// .portrait: 88 x 100, border-box, rounded 7, with a 1-unit gold border - so the
// picture inside it is 86 x 98, rounded 6. A slim panel's is as tall as its content and
// keeps this shape.
constexpr QSizeF portraitSize(88.0, 100.0);
constexpr qreal portraitRadius = 7.0;
constexpr qreal portraitBorder = 1.0;

// A Forehead card's height over the portrait, and the shadow under it.
constexpr qreal foreheadOver = 1.08;
constexpr QPointF foreheadShadow(2.0, 4.0);
constexpr int foreheadShadowAlpha = 120;

// The active seat's "▸" sits 6 before the name.
constexpr qreal markerGap = 6.0;

// .stats: 5 under the name. .pill: padding 2 and 12, a 1-unit border, fully
// rounded.
constexpr qreal statsGap = 5.0;
constexpr qreal pillPadX = 12.0;
constexpr qreal pillPadY = 2.0;
constexpr qreal pillBorder = 1.0;

QFont nameFont()
{
    QFont font = fonts::heading();
    font.setPixelSize(seatitem::nameSize);
    return font;
}

QFont pillFont()
{
    QFont font = fonts::body();
    font.setPixelSize(seatitem::pillSize);
    return font;
}

// CSS's line-height: normal, which is the font's own line spacing.
qreal lineHeight(const QFontMetricsF& metrics)
{
    return metrics.lineSpacing();
}

}

QRectF seatitem::panelRect(QSizeF size)
{
    if(size.isEmpty())
        return QRectF();

    return QRectF(-size.width() / 2.0, -size.height() / 2.0, size.width(), size.height());
}

QSizeF seatitem::portraitPicture()
{
    return portraitSize - QSizeF(2.0 * portraitBorder, 2.0 * portraitBorder);
}

seatitem::Layout seatitem::layoutFor(QSizeF panel)
{
    Layout layout;

    if(panel.isEmpty())
        return layout;

    layout.panel = panelRect(panel);

    const QRectF content = layout.panel.adjusted(borderWidth + paddingLeft, borderWidth + paddingY,
                                                 -borderWidth - paddingRight,
                                                 -borderWidth - paddingY);

    // align-items: center, though the portrait fills the content box's height and
    // so lands at its top.
    const qreal tall = content.height();
    const QSizeF portrait(tall * portraitSize.width() / portraitSize.height(), tall);

    layout.portrait = QRectF(QPointF(content.left(), content.center().y() - tall / 2.0), portrait);

    layout.text = QRectF(layout.portrait.right() + gap, content.top(),
                         std::max(0.0, content.right() - layout.portrait.right() - gap),
                         content.height());

    return layout;
}

QRectF seatitem::foreheadRect(const Layout& layout)
{
    const qreal height = layout.portrait.height() * foreheadOver;
    const QSize unit = CardRenderer::sizeForHeight(1000.0);
    const QSizeF size(height * unit.width() / 1000.0, height);

    return QRectF(layout.portrait.center() - QPointF(size.width(), size.height()) / 2.0, size);
}

seatitem::PillView seatitem::pillFor(const SeatView& seat, bool active, bool biddingOpen)
{
    // An explicit context and a literal at every call site, for BidStripItem.h's
    // reason: a wrapper of our own would hide these from lupdate.
    if(!seat.hasBet)
        return { active && biddingOpen ? QCoreApplication::translate("SeatItem", "Bidding…")
                                       : QCoreApplication::translate("SeatItem", "No bid yet"),
                 Pill::Neutral };

    // Tricks taken first, then the bid, as the label says.
    PillView view{
        QCoreApplication::translate("SeatItem", "T/B: %1/%2").arg(seat.tricksWon).arg(seat.bet),
        Pill::Neutral
    };

    if(biddingOpen)
        return view;

    if(seat.tricksWon == seat.bet)
        view.state = Pill::OnTarget;
    else
        view.state = seat.tricksWon < seat.bet ? Pill::Owing : Pill::Over;

    return view;
}

seatitem::NameLine seatitem::nameLineFor(const SeatView& seat, bool active, qreal width)
{
    const QFontMetricsF metrics(nameFont());

    NameLine line;
    line.marker = active ? QStringLiteral("▸") : QString();

    const qreal markerWidth = line.marker.isEmpty()
                                ? 0.0
                                : metrics.horizontalAdvance(line.marker) + markerGap;

    const qreal room = std::max(0.0, width - markerWidth);

    // A name is arbitrary text from a setup dialog, so it is elided rather than
    // allowed to run past the panel.
    line.name = metrics.elidedText(QString::fromStdString(seat.name), Qt::ElideRight, room);

    return line;
}

SeatItem::SeatItem(panel::Cache* _panels, const CardRenderer* cards, QGraphicsItem* parent)
    : QGraphicsObject(parent), panels(_panels ? _panels : &ownPanels), renderer(cards)
{
    // Your panel covers the bottom of your hand, and Qt sends hover only to the
    // topmost item that asks for it. Without this the hand is that item, and lifts
    // a card the panel is hiding. mousePressEvent() is the other half.
    setAcceptHoverEvents(true);
}

seatitem::Shown SeatItem::shownNow() const
{
    const qreal width = seatitem::layoutFor(size).text.width();

    return { seatitem::nameLineFor(seat, active, width),
             seatitem::pillFor(seat, active, biddingOpen), seat.avatar };
}

// Compared by what it draws, not by the snapshot's fields: the cards left, the
// scores and the streaks change on most snapshots and are not on the panel,
// so a snapshot that changes none of what is costs no composing.
void SeatItem::setSeat(const SeatView& view, bool isActive, bool isBiddingOpen,
                       const Theme& newTheme)
{
    // The card over the portrait is drawn on top of the picture, not in it.
    if(view.hand.size() != seat.hand.size()
       || (!view.hand.empty() && view.hand.front().card != seat.hand.front().card))
    {
        foreheadFace = QPixmap();
        update();
    }

    seat = view;
    active = isActive;
    biddingOpen = isBiddingOpen;

    const seatitem::Shown now = shownNow();

    // The active seat's chrome differs too, and `active` is in the marker.
    // Repainted only when it changes: this runs for every panel on every snapshot,
    // and an update() of an unchanged panel repaints it and everything beneath it.
    const bool changed = now != shown || theme.table != newTheme.table;

    theme = newTheme;

    if(!changed)
        return;

    shown = now;
    memo.invalidate();
    update();
}

void SeatItem::setPanelSize(QSizeF panelSize)
{
    if(size == panelSize)
        return;

    prepareGeometryChange();
    size = panelSize;
    shown = shownNow();
    memo.invalidate();
    update();
}

// From the size alone, not layoutFor(): the scene asks for both on every paint and
// every hit test, and neither depends on the portrait or the text.
QRectF SeatItem::boundingRect() const
{
    if(size.isEmpty())
        return QRectF();

    return seatitem::panelRect(size).marginsAdded(panel::reach());
}

QPainterPath SeatItem::shape() const
{
    if(size.isEmpty())
        return QPainterPath();

    return panel::shape(seatitem::panelRect(size));
}

// Taken, and nothing done with it. QGraphicsItem's own handler ignores a press on
// an item that is neither movable nor selectable, and an ignored press goes on to
// the item beneath: a click on your name would play the card under it.
void SeatItem::mousePressEvent(QGraphicsSceneMouseEvent* event)
{
    event->accept();
}

void SeatItem::hoverEnterEvent(QGraphicsSceneHoverEvent*)
{
    pointed = true;
    update();
}

void SeatItem::hoverLeaveEvent(QGraphicsSceneHoverEvent*)
{
    pointed = false;
    update();
}

void SeatItem::setRackPointed(bool now)
{
    if(rackPointed == now)
        return;

    rackPointed = now;
    update();
}

std::optional<romanian_whist::Card> SeatItem::foreheadCard() const
{
    // A Forehead round deals one card, and the snapshot shows a seat's hand only where
    // you may see it.
    if(seat.hand.size() != 1)
        return std::nullopt;

    return seat.hand.front().card;
}

bool SeatItem::showsForeheadCard() const
{
    return renderer && (pointed || rackPointed) && foreheadCard().has_value();
}

seatitem::Layout SeatItem::layoutFor() const
{
    return seatitem::layoutFor(size);
}

void SeatItem::paint(QPainter* painter, const QStyleOptionGraphicsItem*, QWidget*)
{
    if(size.isEmpty())
        return;

    painter->setRenderHint(QPainter::Antialiasing);

    const seatitem::Layout layout = layoutFor();

    // At the pixels it lands on - or, while a resize settles, the panel it has, drawn
    // scaled rather than composed again.
    const panel::Picture& panel = picture(layout, devicepixels::effectiveRatio(*painter),
                                          devicepixels::frozen(*painter));

    if(panel.pixmap.isNull())
        return;

    // On a whole device pixel, as the picture's own pixels were laid out to be.
    painter->drawPixmap(devicepixels::snapped(*painter, layout.panel.topLeft() + panel.offset),
                        panel.pixmap);

    if(showsForeheadCard())
        paintForehead(*painter, layout);
}

void SeatItem::paintForehead(QPainter& painter, const seatitem::Layout& layout) const
{
    const std::optional<romanian_whist::Card> card = foreheadCard();

    if(!card || !renderer)
        return;

    const QRectF rect = seatitem::foreheadRect(layout);
    const qreal corner = rect.width() * 0.07;

    painter.setPen(Qt::NoPen);
    painter.setBrush(QColor(0, 0, 0, foreheadShadowAlpha));
    painter.drawRoundedRect(rect.translated(foreheadShadow), corner, corner);

    if(foreheadFace.isNull() || !devicepixels::frozen(painter))
    {
        foreheadFace = renderer->face(*card, QSize(qRound(rect.width()), qRound(rect.height())),
                                      devicepixels::effectiveRatio(painter));
    }

    painter.drawPixmap(devicepixels::snapped(painter, rect.topLeft()), foreheadFace);
}

const panel::Picture& SeatItem::picture(const seatitem::Layout& layout, qreal ratio,
                                        bool frozen) const
{
    return memo.picture(ratio, frozen, [&]() -> panel::Picture
    {
        const panel::Picture frame =
            panels->picture(size, theme.table, active ? panel::State::Active : panel::State::Plain,
                            ratio);

        // No chrome, nothing to compose: a ratio of zero, from a degenerate
        // transform. Null, which the memo neither keeps as current nor lets replace
        // the panel it holds, so the next real paint has that one or composes.
        if(frame.pixmap.isNull())
            return {};

        panel::Picture composed;
        composed.pixmap = QPixmap(frame.pixmap.size());
        composed.pixmap.setDevicePixelRatio(ratio);
        composed.pixmap.fill(Qt::transparent);
        composed.offset = frame.offset;

        QPainter painter(&composed.pixmap);
        painter.setRenderHint(QPainter::Antialiasing);
        painter.drawPixmap(QPointF(0.0, 0.0), frame.pixmap);

        // The item's own units from here: the panel's top-left is where the chrome's
        // offset says it is in the picture.
        painter.translate(-frame.offset - layout.panel.topLeft());

        paintPortrait(painter, layout.portrait);
        paintText(painter, layout.text);
        painter.end();

        return composed;
    });
}

void SeatItem::paintPortrait(QPainter& painter, const QRectF& box) const
{
    const QRectF laidOut(box.topLeft() + QPointF(portraitBorder, portraitBorder),
                         box.size() - QSizeF(2.0 * portraitBorder, 2.0 * portraitBorder));
    const qreal innerRadius = portraitRadius - portraitBorder;

    const qreal ratio = devicepixels::effectiveRatio(painter);
    QPixmap picture = theme.avatar(shown.avatar, laidOut.size().toSize(), ratio);

    if(picture.isNull())
        return;

    // A brush over a rounded rect, not a clipped blit: Qt's raster engine draws a
    // clip path aliased. The brush is mapped so one of its pixels is one device
    // pixel, its corner on a whole one, so the picture is not resampled.
    picture.setDevicePixelRatio(1.0);

    const QPointF corner = devicepixels::snapped(painter, laidOut.topLeft());

    QTransform placed = QTransform::fromTranslate(corner.x(), corner.y());
    placed.scale(1.0 / ratio, 1.0 / ratio);

    QBrush brush(picture);
    brush.setTransform(placed);

    // The rect is the picture's, not the layout's, which is a fraction of a pixel off
    // the grid the picture was snapped to: a brush tiles, and would draw a hairline
    // from the picture's other edge. The frame goes round the same rect.
    const QRectF inner(corner, QSizeF(picture.size()) / ratio);
    const QRectF outer = inner.adjusted(-portraitBorder, -portraitBorder, portraitBorder,
                                        portraitBorder);

    painter.fillPath(paths::roundedBand(outer, portraitRadius, inner, innerRadius),
                     theme.table.portraitBorder);

    painter.fillPath(paths::rounded(inner, innerRadius), brush);
}

void SeatItem::paintText(QPainter& painter, const QRectF& column) const
{
    const Theme::TablePalette& palette = theme.table;

    const QFont name = nameFont();
    const QFont pill = pillFont();
    const QFontMetricsF nameMetrics(name);
    const QFontMetricsF pillMetrics(pill);

    const qreal nameHeight = lineHeight(nameMetrics);
    const qreal pillHeight = lineHeight(pillMetrics) + 2.0 * (pillPadY + pillBorder);

    // The two lines as one block, centred in the column as the plaque's flex row
    // centres it.
    const qreal top = column.center().y() - (nameHeight + statsGap + pillHeight) / 2.0;

    // The name line: "▸ " in gold-bright when this seat is to move, a shape cue
    // beside the ring so that colour is never the only one, and the name in cream.
    const seatitem::NameLine& line = shown.name;
    const qreal nameBaseline = fonts::baselineIn(nameMetrics, top, nameHeight);

    qreal x = column.left();

    painter.setFont(name);

    if(!line.marker.isEmpty())
    {
        painter.setPen(palette.goldBright);
        painter.drawText(QPointF(x, nameBaseline), line.marker);
        x += nameMetrics.horizontalAdvance(line.marker) + markerGap;
    }

    painter.setPen(palette.cream);
    painter.drawText(QPointF(x, nameBaseline), line.name);

    // The pill, as wide as its text and no wider than the column.
    const seatitem::PillView& view = shown.pill;

    QColor colour = palette.cream;
    QColor border = palette.pillBorder;

    switch(view.state)
    {
    case seatitem::Pill::Neutral:  break;
    case seatitem::Pill::OnTarget: colour = border = palette.good; break;
    case seatitem::Pill::Owing:    colour = border = palette.warn; break;
    case seatitem::Pill::Over:     colour = border = palette.bad; break;
    }

    const qreal frame = 2.0 * (pillPadX + pillBorder);
    const QString text = pillMetrics.elidedText(view.text, Qt::ElideRight,
                                                std::max(0.0, column.width() - frame));

    const QRectF box(column.left(), top + nameHeight + statsGap,
                     std::min(column.width(), pillMetrics.horizontalAdvance(text) + frame),
                     pillHeight);

    const qreal half = pillBorder / 2.0;

    painter.setBrush(Qt::NoBrush);
    painter.setPen(QPen(border, pillBorder));
    painter.drawRoundedRect(box.adjusted(half, half, -half, -half), box.height() / 2.0 - half,
                            box.height() / 2.0 - half);

    painter.setFont(pill);
    painter.setPen(colour);
    painter.drawText(QPointF(box.left() + pillBorder + pillPadX,
                             fonts::baselineIn(pillMetrics, box.top() + pillBorder + pillPadY,
                                               lineHeight(pillMetrics))),
                     text);
}
