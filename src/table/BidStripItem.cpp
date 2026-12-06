#include "BidStripItem.h"

#include "paint/DevicePixels.h"
#include "paint/Fonts.h"
#include "paint/Paths.h"
#include "paint/Shadows.h"
#include "paint/TextRuns.h"
#include "table/HudText.h"
#include "table/ItemCursor.h"
#include "table/TableScene.h"
#include "table/TableSpace.h"
#include "table/Turn.h"

#include <QCoreApplication>
#include <QFont>
#include <QGraphicsSceneHoverEvent>
#include <QGraphicsSceneMouseEvent>
#include <QLinearGradient>
#include <QPainter>

#include <vector>

namespace
{

// page.html's .bidstrip, in table units, border-box: a border of 1, padding of 16
// above, 22 either side and 18 below, and everything centred.
constexpr qreal borderWidth = 1.0;
constexpr qreal paddingTop = 16.0;
constexpr qreal paddingX = 22.0;
constexpr qreal paddingBottom = 18.0;

constexpr qreal contentWidth = tablespace::bidStripWidth - 2.0 * (borderWidth + paddingX);

// The question: Marcellus 34, 12 above the bids. Near the numbers' size, so neither
// dwarfs the other, and the English still fits on one line.
constexpr qreal titleSize = 34.0;
constexpr qreal titleGap = 12.0;

// Each bid's button: 44 x 48, 8 apart, a border of 1 rounded 7, and a shadow of
// 0 4px 10px. Its number is Marcellus 38.
constexpr qreal optWidth = 44.0;
constexpr qreal optHeight = 48.0;
constexpr qreal optGap = 8.0;
constexpr qreal optRadius = 7.0;
constexpr qreal optBorder = 1.0;
constexpr qreal numeralSize = 38.0;
constexpr QPointF optShadowOffset(0.0, 4.0);
constexpr qreal optShadowBlur = 10.0;

// .opt:hover: 0 0 0 2px gold-bright and 0 0 16px, in place of the shadow.
constexpr qreal ringWidth = 2.0;
constexpr qreal glowBlur = 16.0;

struct Styles
{
    textruns::Style title;
    textruns::Style numeral;
    textruns::Style struck;
};

Styles stylesFor(const Theme::TablePalette& palette)
{
    Styles styles;

    styles.title = hudtext::style(fonts::heading(), titleSize, palette.cream, palette);
    styles.numeral = hudtext::style(fonts::heading(), numeralSize, palette.cream, palette);

    // .opt:disabled: text-decoration: line-through, in its own dull colour.
    QFont struck = fonts::heading();
    struck.setStrikeOut(true);

    styles.struck = hudtext::style(struck, numeralSize, palette.bidDisabledText, palette);

    return styles;
}

// The styles the strip is measured in. The colours change no width, so any
// palette's will do.
const Styles& measuring()
{
    static const Styles styles = stylesFor(Theme::dark().table);
    return styles;
}

// The question, broken into lines no wider than the strip's content. A translation
// may need two lines where English needs one.
std::vector<textruns::Line> linesOf(const QString& text, const textruns::Style& style)
{
    return textruns::wrap({ textruns::Run{ text } }, style, contentWidth);
}

// Where everything goes, from the top of the strip down.
struct Layout
{
    std::vector<textruns::Line> question;
    qreal questionTop = 0.0;
    qreal questionLine = 0.0;

    qreal bidsTop = 0.0;

    qreal height = 0.0;
};

Layout layOut(const bidstrip::Fields& fields, const Styles& styles)
{
    Layout layout;

    layout.question = linesOf(fields.question, styles.title);
    layout.questionTop = borderWidth + paddingTop;
    layout.questionLine = textruns::metrics(styles.title).lineSpacing;

    layout.bidsTop = layout.questionTop
                   + static_cast<qreal>(layout.question.size()) * layout.questionLine + titleGap;

    layout.height = layout.bidsTop + optHeight + paddingBottom + borderWidth;

    return layout;
}

// Each line centred across the strip, one under the other from `top`.
void paintCentred(QPainter& painter, const std::vector<textruns::Line>& lines,
                  const textruns::Style& style, qreal top, qreal line)
{
    for(const textruns::Line& text : lines)
    {
        const qreal left = (tablespace::bidStripWidth - textruns::width(text, style)) / 2.0;

        textruns::paint(painter, QPointF(left, textruns::baselineIn(style, top, line)), text,
                        style);
        top += line;
    }
}

enum class Look
{
    Plain,
    Lit,
    Refused
};

// One bid's button, in CSS's paint order: its outer shadows, its background, its
// border, and its number on top.
void paintBid(QPainter& painter, const QRectF& rect, unsigned int bet, Look look,
              const Styles& styles, const Theme::TablePalette& palette)
{
    const QPainterPath outline = paths::rounded(rect, optRadius);

    // The outer shadows, the last listed lowest: .opt:hover's ring over its glow,
    // both in place of the plain shadow. A refused bid has none at all.
    if(look == Look::Plain)
        shadows::drawShapeShadow(painter, outline, optShadowOffset, optShadowBlur,
                                 palette.bidShadow);

    if(look == Look::Lit)
    {
        shadows::drawShapeShadow(painter, outline, QPointF(), glowBlur, palette.bidGlow);

        painter.fillPath(paths::roundedBand(rect.adjusted(-ringWidth, -ringWidth, ringWidth,
                                                          ringWidth),
                                            optRadius + ringWidth, rect, optRadius),
                         palette.goldBright);
    }

    // The background over the padding box, painted under the border as CSS paints
    // one: the buttons' green from top to bottom, or the refused bid's flat brown.
    const QRectF padding = rect.adjusted(optBorder, optBorder, -optBorder, -optBorder);

    if(look == Look::Refused)
    {
        painter.fillPath(outline, palette.bidDisabledFill);
    }
    else
    {
        QLinearGradient green(padding.topLeft(), padding.bottomLeft());
        green.setColorAt(0.0, palette.buttonTop);
        green.setColorAt(1.0, palette.buttonBottom);
        painter.fillPath(outline, green);
    }

    QColor border = palette.buttonBorder;

    if(look == Look::Lit)
        border = palette.goldBright;
    else if(look == Look::Refused)
        border = palette.bidDisabledBorder;

    painter.fillPath(paths::roundedBand(rect, optRadius, padding, optRadius - optBorder), border);

    // The number, centred both ways on its line box, as a button centres its
    // content.
    const textruns::Style& style = look == Look::Refused ? styles.struck : styles.numeral;
    const textruns::Line numeral{ textruns::Run{ QString::number(bet) } };
    const qreal line = textruns::metrics(style).lineSpacing;

    textruns::paint(painter,
                    QPointF(rect.center().x() - textruns::width(numeral, style) / 2.0,
                            textruns::baselineIn(style, rect.center().y() - line / 2.0, line)),
                    numeral, style);
}

}

bidstrip::Fields bidstrip::fieldsFor(const BetPrompt& prompt)
{
    Fields fields;

    fields.question = QCoreApplication::translate("bidstrip", "How many tricks will you take?");

    // The hand's size is the trick count and so the highest legal bid. Narrowed
    // here: it becomes a number of buttons and a bid, both unsigned int.
    fields.highest = static_cast<unsigned int>(prompt.handSize);

    fields.forbidden = prompt.forbiddenBet;

    return fields;
}

bool bidstrip::offers(const Fields& fields, unsigned int bet)
{
    // A forbidden bid of zero is still forbidden, which is why this tests the
    // engagement and not the value: zero is a legal bid, so an optional holding 0
    // must not read as "nothing forbidden".
    return bet <= fields.highest && (!fields.forbidden || *fields.forbidden != bet);
}

bidstrip::KeyAnswer bidstrip::answerKey(int key, Qt::KeyboardModifiers modifiers,
                                        const Fields& fields)
{
    if((modifiers & ~Qt::KeypadModifier) != Qt::NoModifier)
        return {};

    if(key < Qt::Key_0 || key > Qt::Key_9)
        return {};

    const unsigned int bet = static_cast<unsigned int>(key - Qt::Key_0);

    // Not a digit this strip offers: passed on rather than swallowed, so a key the
    // window binds still reaches it.
    if(bet > fields.highest)
        return {};

    // A refused digit is ignored, through offers(): the one rule about what is
    // clickable.
    if(!offers(fields, bet))
        return { KeyAnswer::Kind::Refuse, bet };

    return { KeyAnswer::Kind::Bid, bet };
}

QSizeF bidstrip::sizeFor(const Fields& fields)
{
    return QSizeF(tablespace::bidStripWidth, layOut(fields, measuring()).height);
}

QPointF bidstrip::origin(std::size_t seatCount, QSizeF size)
{
    const qreal trayBottom = tablespace::centre.y()
                           + tablespace::trumpTraySize(seatCount).height() / 2.0;
    const qreal middle = (trayBottom + tablespace::handTop) / 2.0;

    return QPointF(tablespace::centre.x() - size.width() / 2.0, middle - size.height() / 2.0);
}

namespace
{

// The first bid's button, its row's top at `bidsTop`. 0..highest inclusive, side by
// side and centred: an 8-card round offers nine bids, and bidding zero is a real
// choice rather than the absence of one.
QRectF firstButton(const bidstrip::Fields& fields, qreal bidsTop)
{
    const qreal count = static_cast<qreal>(fields.highest) + 1.0;
    const qreal row = count * optWidth + (count - 1.0) * optGap;

    return QRectF((tablespace::bidStripWidth - row) / 2.0, bidsTop, optWidth, optHeight);
}

// The same, measured: a whole layout, the question's wrapping included. The item
// does this once per change of what it says (BidStripItem::refresh()) and keeps
// the answer, because its hit test runs on every move of the cursor.
QRectF measuredFirstButton(const bidstrip::Fields& fields)
{
    return firstButton(fields, layOut(fields, measuring()).bidsTop);
}

QRectF nthButton(const QRectF& first, unsigned int bet)
{
    return first.translated(static_cast<qreal>(bet) * (optWidth + optGap), 0.0);
}

// The bid whose button is under `point`, in a row of 0..highest from `first`.
std::optional<unsigned int> bidUnder(const QRectF& first, unsigned int highest, QPointF point)
{
    for(unsigned int bet = 0; bet <= highest; bet++)
    {
        if(nthButton(first, bet).contains(point))
            return bet;
    }

    return std::nullopt;
}

}

QRectF bidstrip::buttonRect(const Fields& fields, unsigned int bet)
{
    if(bet > fields.highest)
        return QRectF();

    return nthButton(measuredFirstButton(fields), bet);
}

std::optional<unsigned int> bidstrip::bidAt(const Fields& fields, QPointF point)
{
    return bidUnder(measuredFirstButton(fields), fields.highest, point);
}

// ---- the item ----

BidStripItem::BidStripItem(panel::Cache* _panels, QGraphicsItem* parent)
    : QGraphicsObject(parent), panels(_panels ? _panels : &ownPanels)
{
    setAcceptHoverEvents(true);
    setAcceptedMouseButtons(Qt::LeftButton);

    setZValue(tablespace::z::bidStrip);

    // Shown only while the engine is waiting for your bid.
    hide();
}

void BidStripItem::setSnapshot(std::shared_ptr<const GameSnapshot> next, const Theme& newTheme)
{
    snapshot = std::move(next);

    if(theme.table != newTheme.table)
    {
        theme = newTheme;
        memo.invalidate();
        update();
    }

    refresh();
}

void BidStripItem::setPrompt(const BetPrompt& next)
{
    prompt = next;
    pressed.reset();

    refresh();
    show();

    // The bid under a still cursor: the scene lights nothing until the mouse moves,
    // and the strip often appears right under it. The scene puts it out
    // (followCursor()): lit this way the strip is not in the scene's hover list.
    hoverAt(cursorHere());
}

void BidStripItem::followCursor(std::optional<QPointF> scenePos)
{
    // Nothing lit, nothing to put out - which is every move of the mouse but the
    // few after a strip lights under a resting cursor.
    if(!hovered)
        return;

    // Still on the strip, and then the move is a hover the scene sends it, which
    // puts it in the scene's hover list from here on.
    if(scenePos && QRectF(QPointF(), stripSize).contains(mapFromScene(*scenePos)))
        return;

    hoverAt(std::nullopt);
}

std::optional<QPointF> BidStripItem::cursorHere() const
{
    if(const TableScene* table = qobject_cast<const TableScene*>(scene()))
    {
        if(const std::optional<QPointF> at = table->cursorPosition())
            return mapFromScene(*at);
    }

    return std::nullopt;
}

void BidStripItem::clearPrompt()
{
    prompt.reset();
    pressed.reset();

    // The lit bid goes with the prompt, and the picture with it: the next prompt can
    // show the same bids under no cursor at all.
    if(hovered)
    {
        hovered.reset();
        memo.invalidate();
    }

    // The arrow, before the strip goes: hiding an item never changes the view's
    // cursor.
    itemcursor::show(*this, std::nullopt);

    hide();
}

bool BidStripItem::activate(unsigned int bet)
{
    if(!prompt || !bidstrip::offers(showing, bet))
        return false;

    emit bidChosen(bet);
    return true;
}

void BidStripItem::setPlacement(QPointF centre, qreal scale)
{
    placement = Placement{ centre, scale };

    const std::size_t seatCount = snapshot && !snapshot->seats.empty() ? snapshot->seats.size()
                                                                       : std::size_t{ 4 };
    place(seatCount);
}

void BidStripItem::place(std::size_t seatCount)
{
    if(!placement)
    {
        setPos(bidstrip::origin(seatCount, stripSize));
        return;
    }

    scaleTo(*this, placement->scale);
    setPos(placement->centre
           - QPointF(stripSize.width(), stripSize.height()) * placement->scale / 2.0);
}

void BidStripItem::refresh()
{
    if(!prompt)
        return;

    bidstrip::Fields now = bidstrip::fieldsFor(*prompt);

    // Placed for this table every time, as the tray it sits below is sized by the
    // seat count; a move to where it already is does nothing. A prompt can arrive
    // before the first snapshot, and the strip then takes a table of four.
    const std::size_t seatCount = snapshot && !snapshot->seats.empty() ? snapshot->seats.size()
                                                                       : std::size_t{ 4 };

    // Redrawn only when what it says changes: this runs on every snapshot, and an
    // update() repaints the strip and the table beneath it.
    if(now == showing && !stripSize.isEmpty())
    {
        place(seatCount);
        return;
    }

    // Laid out once, here, for the size and the bids' row both: the hit test and
    // the picture read the row from firstBid.
    const Layout measured = layOut(now, measuring());
    const QSizeF size(tablespace::bidStripWidth, measured.height);

    if(size != stripSize)
    {
        prepareGeometryChange();
        stripSize = size;
    }

    place(seatCount);

    firstBid = firstButton(now, measured.bidsTop);
    showing = std::move(now);

    // New bids are new buttons in new places, so what is lit is read again from
    // where the cursor rests, as the hand does (HandItem::layOut()).
    hovered = offeredAt(cursorHere());

    memo.invalidate();
    update();
}

std::optional<unsigned int> BidStripItem::offeredAt(std::optional<QPointF> point) const
{
    if(!prompt || !point)
        return std::nullopt;

    // Only an offered bid lights. The refused one under the cursor stays as it is:
    // a button that brightens says it can be pressed.
    const std::optional<unsigned int> bet = bidUnder(firstBid, showing.highest, *point);

    if(bet && bidstrip::offers(showing, *bet))
        return bet;

    return std::nullopt;
}

void BidStripItem::hoverAt(std::optional<QPointF> point)
{
    // page.html's .opt `cursor: pointer`, and .opt:disabled's `not-allowed` over the
    // struck-out bid; the plain arrow anywhere else on the strip.
    const std::optional<unsigned int> under = prompt && point
                                                ? bidUnder(firstBid, showing.highest, *point)
                                                : std::nullopt;

    if(!under)
        itemcursor::show(*this, std::nullopt);
    else if(bidstrip::offers(showing, *under))
        itemcursor::show(*this, Qt::PointingHandCursor);
    else
        itemcursor::show(*this, Qt::ForbiddenCursor);

    const std::optional<unsigned int> now = offeredAt(point);

    if(now == hovered)
        return;

    hovered = now;
    memo.invalidate();
    update();
}

void BidStripItem::hoverEnterEvent(QGraphicsSceneHoverEvent* event)
{
    hoverAt(event->pos());
}

void BidStripItem::hoverMoveEvent(QGraphicsSceneHoverEvent* event)
{
    hoverAt(event->pos());
}

void BidStripItem::hoverLeaveEvent(QGraphicsSceneHoverEvent*)
{
    hoverAt(std::nullopt);
}

// Taken anywhere on the panel, as SeatItem's are, so a press on the strip - between
// two bids, on its question - never reaches the table beneath it.
void BidStripItem::mousePressEvent(QGraphicsSceneMouseEvent* event)
{
    event->accept();

    pressed.reset();

    if(const std::optional<unsigned int> bet = bidUnder(firstBid, showing.highest, event->pos());
       prompt && bet && bidstrip::offers(showing, *bet))
    {
        pressed = bet;
    }
}

// A click is a press and a release on the same bid: let go elsewhere, and it is not.
void BidStripItem::mouseReleaseEvent(QGraphicsSceneMouseEvent* event)
{
    const std::optional<unsigned int> was = pressed;
    pressed.reset();

    if(!was || event->button() != Qt::LeftButton)
        return;

    if(bidUnder(firstBid, showing.highest, event->pos()) != was)
        return;

    activate(*was);
}

QRectF BidStripItem::boundingRect() const
{
    if(stripSize.isEmpty())
        return QRectF();

    return QRectF(QPointF(), stripSize).marginsAdded(panel::reach());
}

QPainterPath BidStripItem::shape() const
{
    if(stripSize.isEmpty())
        return QPainterPath();

    return panel::shape(QRectF(QPointF(), stripSize));
}

void BidStripItem::paint(QPainter* painter, const QStyleOptionGraphicsItem*, QWidget*)
{
    if(stripSize.isEmpty())
        return;

    const panel::Picture& made = picture(devicepixels::effectiveRatio(*painter),
                                         devicepixels::frozen(*painter));

    if(made.pixmap.isNull())
        return;

    // On a whole device pixel, as the picture's own pixels were laid out to be.
    painter->drawPixmap(devicepixels::snapped(*painter, made.offset), made.pixmap);
}

const panel::Picture& BidStripItem::picture(qreal ratio, bool frozen) const
{
    return memo.picture(ratio, frozen, [&]() -> panel::Picture
    {
        const panel::Picture frame = panels->picture(stripSize, theme.table, panel::State::Plain,
                                                     ratio);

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

        // The strip's own units from here, its top-left at the origin.
        painter.translate(-frame.offset);

        const Theme::TablePalette& palette = theme.table;
        const Styles styles = stylesFor(palette);
        const Layout layout = layOut(showing, styles);

        paintCentred(painter, layout.question, styles.title, layout.questionTop,
                     layout.questionLine);

        // The row the hit test reads, so what is drawn and what takes the cursor
        // are one rectangle.
        const QRectF first = firstBid;

        for(unsigned int bet = 0; bet <= showing.highest; bet++)
        {
            Look look = Look::Plain;

            if(!bidstrip::offers(showing, bet))
                look = Look::Refused;
            else if(hovered == bet)
                look = Look::Lit;

            paintBid(painter, nthButton(first, bet), bet, look, styles, palette);
        }

        painter.end();

        return composed;
    });
}
