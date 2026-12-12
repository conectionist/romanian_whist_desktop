#include "CoachLayer.h"

#include "paint/DevicePixels.h"
#include "paint/Fonts.h"
#include "ui/LitButton.h"
#include "ui/Overlay.h"

#include <QChildEvent>
#include <QFontMetricsF>
#include <QKeyEvent>
#include <QMetaObject>
#include <QPainter>
#include <QPolygonF>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <limits>
#include <ranges>
#include <utility>

namespace
{

// The least gap between the bubble and the window's edge.
constexpr qreal margin = 12.0;

// From the bubble's edge to the light it points at: the pointer is 13 of it.
constexpr qreal gap = 26.0;
constexpr qreal pointerSize = 13.0;

// The pointer keeps this far from the bubble's corners.
constexpr qreal pointerFromCorner = 28.0;

// How far the light spills past what a step lights, with and without a ring, and how near the
// bubble may come to it.
constexpr qreal softReach = 4.0;
constexpr qreal ringReach = 6.0;
constexpr qreal keepOff = 10.0;
constexpr qreal holeRadius = 10.0;

// How much of the dim stays while a sheet is open: the sheet's scrim is under it already.
constexpr float sheetDim = 0.65F;

// What a bubble that covers a panel costs, per whole bubble covered, and the table, and a bubble
// with no pointer, and the distance to what it speaks of.
constexpr qreal panelCost = 1000.0;
constexpr qreal tableCost = 120.0;
constexpr qreal apartCost = 150.0;
constexpr qreal distanceCost = 40.0;
constexpr qreal leftCost = 4.0;

// The pitch of the places a bubble with no pointer is tried at.
constexpr qreal pitch = 12.0;

// Whether two lit rects are one lit thing: a hand of cards in a row, a seat's open cards.
constexpr qreal joined = 12.0;

struct Look
{
    int width;
    qreal scale;
};

// The sizes a bubble may be, most comfortable first: the width comes down before the type does,
// and the type never goes under 15 pixels.
std::vector<Look> looks()
{
    std::vector<Look> all;

    for(const qreal scale : { 1.0, 0.92, 0.84, 0.79 })
    {
        for(const int width : { 500, 440, 380, 330, 290 })
            all.push_back({ width, scale });
    }

    return all;
}

std::vector<qreal> coordinates(qreal from, qreal to)
{
    std::vector<qreal> all;
    const int count = static_cast<int>(std::ceil((to - from) / pitch));

    for(int i = 0; i < count; i++)
        all.push_back(from + i * pitch);

    all.push_back(to);
    return all;
}

bool isRinged(const std::vector<QRect>& ringed, const QRect& rect)
{
    return std::ranges::any_of(ringed, [&](const QRect& ring) { return ring.contains(rect); });
}

// The paragraphs of a body one under another, half a line between: the box of each, from `top`.
std::vector<QRectF> paragraphBoxes(const QStringList& paragraphs, const QFontMetricsF& metrics,
                                   qreal left, qreal top, qreal across)
{
    const QRectF room(0.0, 0.0, across, 10000.0);
    const qreal between = std::round(metrics.lineSpacing() / 2.0);
    std::vector<QRectF> boxes;

    for(const QString& text : paragraphs)
    {
        const qreal height = metrics.boundingRect(room, Qt::TextWordWrap, text).height();

        boxes.emplace_back(left, top, across, height + 4.0);
        top += height + between;
    }

    return boxes;
}

// How much of `box` lies on `rects`, summed.
qreal areaOver(const QRectF& box, const std::vector<QRect>& rects)
{
    qreal area = 0.0;

    for(const QRect& rect : rects)
    {
        const QRectF both = box.intersected(QRectF(rect));
        area += both.width() * both.height();
    }

    return area;
}

// What a bubble keeps off: each lit rect, with the light and ring round it and a gap.
std::vector<QRectF> avoiding(const std::vector<QRect>& lit, const std::vector<QRect>& ringed)
{
    std::vector<QRectF> avoid;

    for(const QRect& rect : lit)
    {
        const qreal reach = (isRinged(ringed, rect) ? ringReach : softReach) + keepOff;
        avoid.push_back(QRectF(rect).adjusted(-reach, -reach, reach, reach));
    }

    return avoid;
}

// A ring round one thing, or round several of a kind that lie side by side: two open cards of one
// seat, say.
struct Ring
{
    tutorial::Part part;
    int seat;
    QRect rect;
};

void addToRings(std::vector<Ring>& rings, const tutorial::Spot& spot, const QRect& rect)
{
    const QRectF near = QRectF(rect).adjusted(-joined, -joined, joined, joined);

    for(Ring& ring : rings)
    {
        if(ring.part == spot.part && ring.seat == spot.seat && near.intersects(QRectF(ring.rect)))
        {
            ring.rect |= rect;
            return;
        }
    }

    rings.push_back({ spot.part, spot.seat, rect });
}

// What the bubble speaks of: the first thing lit, with whatever lies against it.
QRectF anchorOf(const std::vector<QRect>& lit, const std::vector<QRect>& ringed)
{
    if(lit.empty())
        return QRectF();

    QRectF anchor(lit.front());

    for(bool grew = true; grew;)
    {
        grew = false;

        for(const QRect& rect : lit)
        {
            const QRectF near = QRectF(rect).adjusted(-joined, -joined, joined, joined);

            if(near.intersects(anchor) && !anchor.contains(QRectF(rect)))
            {
                anchor |= QRectF(rect);
                grew = true;
            }
        }
    }

    const qreal reach = std::ranges::find(ringed, lit.front()) != ringed.end() ? ringReach
                                                                               : softReach;
    return anchor.adjusted(-reach, -reach, reach, reach);
}

// "Leave tutorial", a link and not a button: small, muted and underlined, gold when lit.
class LeaveLink : public LitButton
{
public:
    LeaveLink(const QString& text, QWidget* parent) : LitButton(text, parent) { setFlat(true); }

    void setColours(const Theme::TablePalette& colours)
    {
        palette = colours;
        update();
    }

    static QFont font()
    {
        QFont small = fonts::body();
        small.setPixelSize(15);
        return small;
    }

protected:
    void paintEvent(QPaintEvent*) override
    {
        QPainter painter(this);
        QFont underlined = font();
        underlined.setUnderline(true);

        painter.setFont(underlined);
        painter.setPen(isLit() ? palette.goldBright : palette.muted);
        painter.drawText(rect(), Qt::AlignLeft | Qt::AlignVCenter, text());
    }

private:
    Theme::TablePalette palette = Theme::dark().table;
};

}

CoachLayer::CoachLayer(QWidget* window) : QWidget(window)
{
    setObjectName("coachLayer");
    setFocusPolicy(Qt::StrongFocus);
    setGeometry(window->rect());

    window->installEventFilter(this);

    // Every sheet raises itself when it opens, which would put it over this.
    for(QObject* child : window->children())
    {
        if(child->isWidgetType() && child != this)
            child->installEventFilter(this);
    }

    for(Overlay* sheet : window->findChildren<Overlay*>())
        sheet->installEventFilter(this);

    next = new SheetButton(tutorial::Coach::nextLabel(), SheetButton::Kind::Primary, this);
    next->setObjectName("coachNext");
    next->setDefault(true);
    next->hide();

    auto* link = new LeaveLink(tutorial::Coach::leaveLabel(), this);
    link->setObjectName("coachLeave");
    link->hide();
    leave = link;

    next->installEventFilter(this);

    connect(next, &QPushButton::clicked, this, &CoachLayer::nextClicked);
    connect(leave, &QPushButton::clicked, this, &CoachLayer::leaveClicked);

    raise();
    show();
}

void CoachLayer::setTheme(const Theme::TablePalette& colours)
{
    palette = colours;
    next->setColours(colours);
    static_cast<LeaveLink*>(leave)->setColours(colours);
    update();
}

void CoachLayer::setLocator(Locator locator, Surround surroundings)
{
    locate = std::move(locator);
    surround = std::move(surroundings);
}

QColor CoachLayer::dimColour() const
{
    QColor colour = palette.scrim;

    if(sheetUp)
        colour.setAlphaF(colour.alphaF() * sheetDim);

    return colour;
}

QPushButton* CoachLayer::nextButton() const
{
    return next;
}

QPushButton* CoachLayer::leaveButton() const
{
    return leave;
}

QRect CoachLayer::bubbleRect() const
{
    return step ? placed.box.toAlignedRect() : QRect();
}

QRectF CoachLayer::countRect() const
{
    return step ? frame.counted.translated(placed.box.topLeft()) : QRectF();
}

QRectF CoachLayer::paragraphBox(int index) const
{
    return step ? frame.paragraphBoxes.at(static_cast<std::size_t>(index))
                      .translated(placed.box.topLeft())
                : QRectF();
}

void CoachLayer::showStep(const tutorial::Step& shown)
{
    step = shown;

    next->setText(tutorial::Coach::nextLabel());
    leave->setText(tutorial::Coach::leaveLabel());

    relocate();
    raise();

    // Enter and Space land on Next where there is one, and on the layer itself where there is
    // not, so they never press Leave.
    if(shown.ending == tutorial::Ending::Next)
        next->setFocus(Qt::OtherFocusReason);
    else
        setFocus(Qt::OtherFocusReason);
}

void CoachLayer::clear()
{
    step.reset();
    relocate();
    setFocus(Qt::OtherFocusReason);
}

void CoachLayer::relocate()
{
    relocating = false;

    lit.clear();
    ringed.clear();
    clickable = QRegion();
    dim = QPainterPath();

    if(!step)
    {
        next->hide();
        leave->hide();
        clearMask();
        update();
        return;
    }

    QPainterPath light;
    std::vector<Ring> rings;

    for(const tutorial::Spot& spot : step->lit)
    {
        const std::optional<Target> target = locate ? locate(spot) : std::nullopt;

        if(!target || target->rect.isEmpty())
            continue;

        const qreal reach = spot.ring ? ringReach : softReach;

        lit.push_back(target->rect);

        if(spot.ring)
            addToRings(rings, spot, target->rect);

        QPainterPath cut;
        cut.addRoundedRect(QRectF(target->rect).adjusted(-reach, -reach, reach, reach), holeRadius,
                           holeRadius);
        light = light.united(cut);
    }

    for(const Ring& ring : rings)
        ringed.push_back(ring.rect);

    for(const tutorial::Spot& spot : step->click)
    {
        const std::optional<Target> target = locate ? locate(spot) : std::nullopt;

        if(target)
            clickable += target->click.isEmpty() ? QRegion(target->rect) : target->click;
    }

    dim.addRect(QRectF(rect()));
    dim = dim.subtracted(light);

    // The one thing a click goes through to is left out of the layer, so the mouse reaches the
    // widget below it there and nowhere else.
    if(clickable.isEmpty())
        clearMask();
    else
        setMask(QRegion(rect()).subtracted(clickable));

    place();
    update();
}

std::optional<CoachLayer::Placement>
CoachLayer::fit(const QRectF& anchor, const std::vector<QRectF>& avoid, const Surroundings& around)
{
    std::optional<Placement> chosen;

    // The largest bubble that fits and keeps off the panels, or else the one that covers least of
    // them, the larger on a tie.
    for(const Look& size : looks())
    {
        const std::optional<Frame> measured = measure(size.width, size.scale);

        if(!measured)
            continue;

        const std::optional<Placement> found = choose(*measured, anchor, avoid, around);

        if(!found)
            continue;

        const bool clear = found->covered == 0.0;

        if(!chosen || clear || found->covered < chosen->covered)
        {
            chosen = found;
            frame = *measured;
        }

        if(clear)
            break;
    }

    return chosen;
}

// Nothing is free of what is lit, which no window this size can come to: the smallest bubble,
// where it covers least.
std::optional<CoachLayer::Placement> CoachLayer::fitAnywhere(const QRectF& anchor,
                                                             const Surroundings& around)
{
    const std::vector<Look> sizes = looks();

    for(const Look& size : sizes | std::views::reverse)
    {
        const std::optional<Frame> measured = measure(size.width, size.scale);

        if(!measured)
            continue;

        const std::optional<Placement> found = choose(*measured, anchor, {}, around);

        if(found)
        {
            frame = *measured;
            return found;
        }
    }

    return std::nullopt;
}

void CoachLayer::place()
{
    if(!step)
        return;

    const bool wantsNext = step->ending == tutorial::Ending::Next;
    const std::vector<QRectF> avoid = avoiding(lit, ringed);
    const QRectF anchor = anchorOf(lit, ringed);
    const Surroundings around = surround ? surround() : Surroundings();
    sheetUp = !around.sheets.empty();

    std::optional<Placement> chosen = fit(anchor, avoid, around);

    if(!chosen)
        chosen = fitAnywhere(anchor, around);

    if(!chosen)
    {
        next->hide();
        leave->hide();
        return;
    }

    placed = *chosen;

    const QPointF origin = placed.box.topLeft();

    next->setVisible(wantsNext);

    if(wantsNext)
    {
        next->setScale(frame.scale);
        next->setFixedSize(frame.nextSize);
        next->move((origin + QPointF(frame.foot.right() - frame.nextSize.width(), frame.foot.top()))
                       .toPoint());
    }

    const QFontMetricsF small(LeaveLink::font());
    leave->setFixedSize(static_cast<int>(std::ceil(small.horizontalAdvance(leave->text()))) + 4,
                        static_cast<int>(frame.foot.height()));
    leave->move((origin + frame.foot.topLeft()).toPoint());
    leave->show();
}

std::optional<CoachLayer::Frame> CoachLayer::measure(int width, qreal scale) const
{
    if(!step)
        return std::nullopt;

    const tutorial::Step& shown = *step;
    const bool wantsNext = shown.ending == tutorial::Ending::Next;

    Frame made;
    made.scale = scale;
    made.pad = std::round(24.0 * scale);

    made.titleFont = fonts::heading();
    made.titleFont.setPixelSize(static_cast<int>(std::lround(26.0 * scale)));
    made.bodyFont = fonts::body();
    made.bodyFont.setPixelSize(static_cast<int>(std::lround(19.0 * scale)));
    made.smallFont = LeaveLink::font();

    const qreal across = width - 2.0 * made.pad;
    const QFontMetricsF titleMetrics(made.titleFont);
    const QFontMetricsF bodyMetrics(made.bodyFont);
    const QFontMetricsF smallMetrics(made.smallFont);

    const qreal footHeight = std::round(38.0 * scale);

    if(wantsNext)
    {
        QFont label = fonts::heading();
        label.setPixelSize(static_cast<int>(std::lround(19.0 * scale)));

        made.nextSize =
            QSize(static_cast<int>(std::ceil(QFontMetricsF(label).horizontalAdvance(next->text())
                                             + 44.0 * scale)),
                  static_cast<int>(footHeight));
    }

    // Leave, the count and Next on one line, or this width will not do.
    constexpr qreal afterLeave = 22.0;
    constexpr qreal beforeNext = 16.0;

    const qreal leaveWidth = smallMetrics.horizontalAdvance(leave->text()) + 4.0;
    const qreal countWidth =
        smallMetrics.horizontalAdvance(tutorial::Coach::stepLabel(shown.number, shown.count));
    const qreal roomLeft = made.pad + leaveWidth + afterLeave;
    const qreal roomRight = made.pad + across
                          - (wantsNext ? beforeNext + made.nextSize.width() : 0.0);

    if(roomRight - roomLeft < countWidth)
        return std::nullopt;

    // The count is centred on the bubble. Where that would crowd Leave or Next, it is centred
    // in the room they leave, a gap away from each.
    qreal countLeft = (width - countWidth) / 2.0;

    if(countLeft < roomLeft || countLeft + countWidth > roomRight)
        countLeft = (roomLeft + roomRight - countWidth) / 2.0;

    const QRectF room(0.0, 0.0, across, 10000.0);
    const qreal titleHeight =
        titleMetrics.boundingRect(room, Qt::TextWordWrap, shown.title).height();

    qreal y = made.pad - 4.0;

    made.titleBox = QRectF(made.pad, y, across, titleHeight);
    y += titleHeight + 10.0;

    made.paragraphs = shown.body.split(QStringLiteral("\n\n"));
    made.paragraphBoxes = paragraphBoxes(made.paragraphs, bodyMetrics, made.pad, y, across);
    y = made.paragraphBoxes.back().bottom() - 4.0 + 18.0;

    made.ruleAt = y;
    y += 10.0;

    made.foot = QRectF(made.pad, y, across, footHeight);
    made.counted = QRectF(countLeft, y, countWidth, footHeight);
    y += footHeight + made.pad - 6.0;

    made.size = QSizeF(width, std::ceil(y));
    return made;
}

std::optional<CoachLayer::Placement> CoachLayer::choose(const Frame& sized, const QRectF& anchor,
                                                        const std::vector<QRectF>& avoid,
                                                        const Surroundings& around) const
{
    const QRectF area = QRectF(rect()).adjusted(margin, margin, -margin, -margin);
    const qreal width = sized.size.width();
    const qreal height = sized.size.height();

    if(width > area.width() || height > area.height())
        return std::nullopt;

    // With nothing lit there is nothing to stand beside: the middle of the window.
    if(anchor.isNull())
    {
        const QPointF corner(std::round(area.center().x() - width / 2.0),
                             std::round(area.center().y() - height / 2.0));
        return Placement{ QRectF(corner, sized.size), Side::None, 0.0 };
    }

    const qreal whole = width * height;
    const QPointF focus = anchor.center();
    const qreal diagonal = std::hypot(area.width(), area.height());

    std::optional<Placement> best;
    qreal least = std::numeric_limits<qreal>::max();

    const auto consider = [&](const QRectF& box, Side side, qreal along, qreal extra)
    {
        if(box.left() < area.left() - 0.01 || box.top() < area.top() - 0.01
           || box.right() > area.right() + 0.01 || box.bottom() > area.bottom() + 0.01)
        {
            return;
        }

        for(const QRectF& kept : avoid)
        {
            if(box.intersects(kept))
                return;
        }

        const qreal covered = areaOver(box, around.panels) + areaOver(box, around.sheets);

        const QRectF onTable = box.intersected(QRectF(around.table));
        const qreal away = std::hypot(box.center().x() - focus.x(), box.center().y() - focus.y());

        const qreal cost = covered / whole * panelCost
                         + onTable.width() * onTable.height() / whole * tableCost
                         + away / diagonal * distanceCost + extra;

        if(cost < least)
        {
            least = cost;
            best = Placement{ box, side, along, covered };
        }
    };

    // Beside it, with the pointer on the edge that faces it. Below first, then the right, above
    // and the left; and the pointer at the bubble's start, middle or end.
    const std::array<qreal, 3> across = { 77.0, width / 2.0, width - 77.0 };
    const std::array<qreal, 3> down = { 60.0, height / 2.0, height - 60.0 };

    for(std::size_t i = 0; i < 3; i++)
    {
        const qreal slant = static_cast<qreal>(i) * 2.0;
        const qreal left = std::clamp(anchor.center().x() - across[i], area.left(),
                                      area.right() - width);
        const qreal top = std::clamp(anchor.center().y() - down[i], area.top(),
                                     area.bottom() - height);
        const qreal along = anchor.center().x() - left;
        const qreal alongDown = anchor.center().y() - top;

        if(along >= pointerFromCorner && along <= width - pointerFromCorner)
        {
            consider(QRectF(left, anchor.bottom() + gap, width, height), Side::Top, along, slant);
            consider(QRectF(left, anchor.top() - gap - height, width, height), Side::Bottom, along,
                     8.0 + slant);
        }

        if(alongDown >= pointerFromCorner && alongDown <= height - pointerFromCorner)
        {
            consider(QRectF(anchor.right() + gap, top, width, height), Side::Left, alongDown,
                     4.0 + slant);
            consider(QRectF(anchor.left() - gap - width, top, width, height), Side::Right,
                     alongDown, 12.0 + slant);
        }
    }

    // Standing apart, with no pointer, in the free place nearest what it speaks of.
    for(const qreal top : coordinates(area.top(), area.bottom() - height))
    {
        for(const qreal left : coordinates(area.left(), area.right() - width))
        {
            // Places as near as each other go to the left, where reading starts.
            const qreal leftward = (left + width / 2.0 - area.left()) / area.width();
            consider(QRectF(left, top, width, height), Side::None, 0.0,
                     apartCost + leftward * leftCost);
        }
    }

    return best;
}

void CoachLayer::paintEvent(QPaintEvent*)
{
    if(!step)
        return;

    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing);

    painter.fillPath(dim, dimColour());

    // The ring: gold-bright, with a soft glow round it.
    painter.setBrush(Qt::NoBrush);

    for(const QRect& rect : ringed)
    {
        const QRectF hole = QRectF(rect).adjusted(-ringReach, -ringReach, ringReach, ringReach);
        QColor glow = palette.goldBright;
        glow.setAlpha(60);

        painter.setPen(QPen(glow, 6));
        painter.drawRoundedRect(hole, holeRadius, holeRadius);
        painter.setPen(QPen(palette.goldBright, 2));
        painter.drawRoundedRect(hole, holeRadius, holeRadius);
    }

    paintBubble(painter);
}

void CoachLayer::paintBubble(QPainter& painter) const
{
    if(!step)
        return;

    const tutorial::Step& shown = *step;
    const QRectF box = placed.box;

    const panel::Picture picture = chrome.picture(box.size(), palette, panel::State::Plain,
                                                  devicePixelRatioF());

    if(!picture.pixmap.isNull())
        painter.drawPixmap(devicepixels::snapped(painter, box.topLeft() + picture.offset),
                           picture.pixmap);

    // The pointer: a small gold-edged triangle on the bubble's edge, in the panel's colour
    // there.
    if(placed.side != Side::None)
    {
        QPolygonF tip;
        const qreal s = pointerSize;
        const qreal at = placed.along;

        switch(placed.side)
        {
        case Side::Left:
            tip << QPointF(box.left() + 1, box.top() + at - s)
                << QPointF(box.left() - s, box.top() + at)
                << QPointF(box.left() + 1, box.top() + at + s);
            break;
        case Side::Right:
            tip << QPointF(box.right() - 1, box.top() + at - s)
                << QPointF(box.right() + s, box.top() + at)
                << QPointF(box.right() - 1, box.top() + at + s);
            break;
        case Side::Top:
            tip << QPointF(box.left() + at - s, box.top() + 1)
                << QPointF(box.left() + at, box.top() - s)
                << QPointF(box.left() + at + s, box.top() + 1);
            break;
        case Side::Bottom:
            tip << QPointF(box.left() + at - s, box.bottom() - 1)
                << QPointF(box.left() + at, box.bottom() + s)
                << QPointF(box.left() + at + s, box.bottom() - 1);
            break;
        case Side::None: break;
        }

        painter.setPen(QPen(palette.gold, 1.5));
        painter.setBrush(placed.side == Side::Bottom ? palette.panelBottom : palette.panelTop);
        painter.drawPolygon(tip);
    }

    const QPointF origin = box.topLeft();
    QTextOption wrap;
    wrap.setWrapMode(QTextOption::WordWrap);

    painter.setFont(frame.titleFont);
    painter.setPen(palette.goldBright);
    painter.drawText(frame.titleBox.translated(origin), shown.title, wrap);

    painter.setFont(frame.bodyFont);
    painter.setPen(palette.cream);

    for(std::size_t i = 0; i < frame.paragraphBoxes.size(); i++)
    {
        painter.drawText(frame.paragraphBoxes[i].translated(origin),
                         frame.paragraphs[static_cast<qsizetype>(i)], wrap);
    }

    // The foot: a faint rule, then Leave on the left, the count in the middle, Next on the right.
    QColor rule = palette.gold;
    rule.setAlpha(70);
    painter.setPen(QPen(rule, 1));
    painter.drawLine(origin + QPointF(frame.pad, frame.ruleAt),
                     origin + QPointF(frame.size.width() - frame.pad, frame.ruleAt));

    painter.setFont(frame.smallFont);
    painter.setPen(palette.muted);

    painter.drawText(frame.counted.translated(origin), Qt::AlignHCenter | Qt::AlignVCenter,
                     tutorial::Coach::stepLabel(shown.number, shown.count));
}

bool CoachLayer::focusNextInside(bool forward)
{
    std::vector<QWidget*> ring;

    if(step && next->isVisible())
        ring.push_back(next);

    if(step && leave->isVisible())
        ring.push_back(leave);

    if(ring.empty())
    {
        setFocus(Qt::TabFocusReason);
        return true;
    }

    // window()->focusWidget(), which QApplication::focusWidget() is not when the window is not
    // the active one.
    const auto here = std::ranges::find(ring, window()->focusWidget());
    const std::ptrdiff_t count = static_cast<std::ptrdiff_t>(ring.size());
    std::ptrdiff_t to = forward ? 0 : count - 1;

    if(here != ring.end())
        to = (here - ring.begin() + (forward ? 1 : count - 1)) % count;

    ring[static_cast<std::size_t>(to)]->setFocus(forward ? Qt::TabFocusReason
                                                         : Qt::BacktabFocusReason);
    return true;
}

void CoachLayer::relocateSoon()
{
    if(relocating)
        return;

    relocating = true;
    QMetaObject::invokeMethod(this, &CoachLayer::relocate, Qt::QueuedConnection);
}

void CoachLayer::raiseSoon()
{
    QMetaObject::invokeMethod(this, [this]
    {
        const QObjectList& siblings = parentWidget()->children();

        if(!siblings.isEmpty() && siblings.last() != this)
            raise();
    }, Qt::QueuedConnection);
}

bool CoachLayer::eventFilter(QObject* watched, QEvent* event)
{
    // Next takes the keyboard on every step and a button clicks on every repeat of a held Enter,
    // which would run through the steps: only the first press counts.
    if(watched == next && event->type() == QEvent::KeyPress)
    {
        const auto* press = static_cast<QKeyEvent*>(event);

        if(press->isAutoRepeat()
           && (press->key() == Qt::Key_Return || press->key() == Qt::Key_Enter))
            return true;
    }

    if(watched == parentWidget())
    {
        if(event->type() == QEvent::Resize)
        {
            setGeometry(parentWidget()->rect());

            // The widgets below are laid out after this event has passed, so where they are is
            // asked once it has.
            relocateSoon();
        }
        else if(event->type() == QEvent::ChildAdded)
        {
            QObject* child = static_cast<QChildEvent*>(event)->child();

            if(child->isWidgetType() && child != this)
            {
                child->installEventFilter(this);
                raiseSoon();
            }
        }
    }
    else if(event->type() == QEvent::ZOrderChange)
    {
        raiseSoon();
    }

    // A sheet that closes as a step begins is still showing when the step is placed.
    if((event->type() == QEvent::Show || event->type() == QEvent::Hide)
       && qobject_cast<Overlay*>(watched))
        relocateSoon();

    return QWidget::eventFilter(watched, event);
}
