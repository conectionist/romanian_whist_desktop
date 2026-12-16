#include "TableLayout.h"

#include "table/HandItem.h"
#include "table/SeatLayout.h"
#include "table/TableSpace.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <utility>

namespace
{

using tablelayout::Forms;
using tablelayout::Layout;
using tablelayout::Scales;
using tablelayout::Sizes;

constexpr qreal wood = tablespace::woodRadius;

// The players' cards sit this far outside the wooden rim, in table units.
constexpr qreal rimAir = 22.0;

// How finely the table's scale is searched.
constexpr qreal step = 0.002;

// The text sizes, from their own size toward the least as the window runs out of room.
constexpr std::array<qreal, 6> squeezes{ 1.0, 0.8, 0.6, 0.4, 0.2, 0.0 };

// The top card is sized as panel text, as if its pill's were this and not seatitem::pillSize:
// the card comes out larger, so that its name is not much smaller than the other players'.
constexpr qreal topText = 19.0;

// The panels' own sizes of the text the layout sizes them by: the other players' names, the
// trick panel's body, the round panel's, a button's label and the bid strip's question.
constexpr qreal nameText = 25.0;
constexpr qreal trickText = 17.0;
constexpr qreal roundText = 14.5;
constexpr qreal buttonText = 21.0;
constexpr qreal questionText = 34.0;

std::vector<Forms> formsFor(unsigned int seatCount)
{
    if(seatCount <= 4)
        return { {}, { true, false, false }, { true, true, false }, { true, true, true } };

    return { {}, { true, false, false }, { true, false, true } };
}

bool apart(const QRectF& a, const QRectF& b)
{
    using tablelayout::gap;

    return a.right() + gap <= b.left() || b.right() + gap <= a.left() || a.bottom() + gap <= b.top()
        || b.bottom() + gap <= a.top();
}

// Whether `rect` reaches over the wooden rim, a circle of `radius` about `centre`.
bool onWood(const QRectF& rect, QPointF centre, qreal radius)
{
    const QPointF near(std::clamp(centre.x(), rect.left(), rect.right()),
                       std::clamp(centre.y(), rect.top(), rect.bottom()));

    return std::hypot(near.x() - centre.x(), near.y() - centre.y()) < radius;
}

struct Named
{
    QString name;
    QRectF rect;
};

using Rects = std::vector<Named>;

// Whether each of `extra` keeps clear of all of `placed`, of your hand and of the wood.
bool fits(const Rects& extra, const Rects& placed, const Layout& layout, QString* why = nullptr)
{
    for(const Named& one : extra)
    {
        for(const Named& other : placed)
        {
            if(!apart(one.rect, other.rect))
            {
                if(why)
                    *why = one.name + QStringLiteral(" / ") + other.name;

                return false;
            }
        }

        if(!apart(one.rect, layout.fan) || onWood(one.rect, layout.centre, wood * layout.board))
        {
            if(why)
                *why = one.name + QStringLiteral(" / hand or wood");

            return false;
        }
    }

    return true;
}

// Everything at table scale `board` with these forms and scales, whatever overlaps:
// check() says whether it fits.
struct Placed
{
    Layout layout;

    // Where each edge panel would go open and folded, and whether it fits open.
    QRectF scoresOpen;
    QRectF scoreTabOpen;
    QRectF scoresFolded;
    QRectF scoreTabFolded;
    QRectF trickOpen;
    QRectF trickTabOpen;
    QRectF trickTabHidden;
    bool scoresFit = false;
    bool trickFits = false;

    // Whether the table and the cards round it are taller or wider than the viewport,
    // and the room the bid strip leaves between the trump's tray and your hand.
    bool tall = false;
    bool wide = false;
    qreal stripRoom = 0.0;
};

// The other players' cards round the rim and yours on your hand, about the table's centre.
void placeSeats(unsigned int seatCount, bool watched, Layout& p)
{
    using namespace tablelayout;

    const QPointF centre = tablespace::centre;
    const qreal rim = (wood + rimAir) * p.board;

    for(unsigned int position = 1; position < seatCount; position++)
    {
        const QRectF spot = seatlayout::panelRect(seatCount, 0, position);

        // Above the rim, as far across as its spot.
        if(isTop(seatCount, position))
        {
            const QSizeF size = (p.forms.slimTop ? slimPanel : tablespace::panelSize)
                              * p.scales.top;
            const qreal x = (spot.center().x() - centre.x()) * p.board;

            p.seats[position] = QRectF(QPointF(x - size.width() / 2.0, -rim - size.height()), size);
            continue;
        }

        // Beside the rim at its spot's height, its inner edge just outside it.
        const QSizeF size = tablespace::panelSize * p.scales.seat;
        const bool left = spot.center().x() < centre.x();
        const auto beside = [&](qreal upper)
        {
            const qreal near = std::clamp(0.0, upper, upper + size.height());
            const qreal inner = std::abs(near) < rim ? std::sqrt(rim * rim - near * near) : 0.0;

            return QRectF(QPointF(left ? -inner - size.width() : inner, upper), size);
        };

        QRectF rect = beside((spot.center().y() - centre.y()) * p.board - size.height() / 2.0);

        // A card that would reach over your hand sits above it instead.
        if(!apart(rect, p.fan))
            rect = beside(std::min(rect.top(), p.fan.top() - gap - size.height()));

        p.seats[position] = rect;
    }

    const QSizeF yours = (p.forms.slimYou ? slimPanel : tablespace::panelSize) * p.scales.you;

    qreal upper = p.fan.top() + cover * tablespace::handCardHeight * p.scales.hand;

    // A rack's cards reach past the wood, so this card keeps outside the rim as the others do.
    if(watched)
        upper = std::max(upper, rim);

    p.seats[0] = QRectF(QPointF(-yours.width() / 2.0, upper), yours);
}

// Moves the table, your hand and the cards from about the table's centre into the
// viewport, centred in its height, and notes whether they fit it.
void centreIn(QSizeF viewport, Placed& placed)
{
    using tablelayout::inset;

    Layout& p = placed.layout;

    qreal top = std::min(-wood * p.board, p.fan.top());
    qreal low = std::max(wood * p.board, p.fan.bottom());

    for(const QRectF& rect : p.seats)
    {
        top = std::min(top, rect.top());
        low = std::max(low, rect.bottom());
    }

    placed.tall = low - top > viewport.height() - 2.0 * inset;
    placed.wide = wood * p.board > viewport.width() / 2.0 - inset;

    p.centre = QPointF(viewport.width() / 2.0, (viewport.height() - (top + low)) / 2.0);

    for(QRectF& rect : p.seats)
        rect.translate(p.centre);

    p.fan.translate(p.centre);
}

// The buttons top-left and the round panel top-right.
void placeCorners(QSizeF viewport, const Sizes& sizes, Layout& p)
{
    using namespace tablelayout;

    const QSizeF history = (p.forms.icons ? iconButton : sizes.history) * p.scales.button;
    const QSizeF lastTrick = (p.forms.icons ? iconButton : sizes.lastTrick) * p.scales.button;

    p.history = QRectF(QPointF(inset, inset), history);
    p.lastTrick = QRectF(QPointF(p.history.right() + tablespace::buttonGap * p.scales.button,
                                 inset),
                         lastTrick);

    const QSizeF round = sizes.round * p.scales.round;
    p.round = QRectF(QPointF(viewport.width() - inset - round.width(), inset), round);
}

// The middle of each edge panel's height, left then right: half way down, or with four
// or five players, half way from that side's player to the bottom.
std::pair<qreal, qreal> edgeMiddles(unsigned int seatCount, QSizeF viewport, const Layout& p)
{
    using namespace tablelayout;

    const qreal half = viewport.height() / 2.0;

    if(seatCount != 4 && seatCount != 5)
        return { half, half };

    const auto under = [&](bool onLeft)
    {
        std::optional<QRectF> side;
        qreal nearest = 0.0;

        for(unsigned int position = 1; position < seatCount; position++)
        {
            const QRectF spot = seatlayout::panelRect(seatCount, 0, position);
            const qreal away = std::abs(spot.center().y() - tablespace::centre.y());
            const bool mine = (spot.center().x() < tablespace::centre.x()) == onLeft;

            if(mine && !isTop(seatCount, position) && (!side || away < nearest))
            {
                nearest = away;
                side = p.seats[position];
            }
        }

        return side ? (side->bottom() + gap + viewport.height() - inset) / 2.0 : half;
    };

    return { under(true), under(false) };
}

// Each edge panel open and folded or hidden, and its tab, at the window's edges.
void placeEdges(unsigned int seatCount, QSizeF viewport, const Sizes& sizes, Placed& placed)
{
    using tablelayout::inset;

    const Layout& p = placed.layout;
    const auto [left, right] = edgeMiddles(seatCount, viewport, p);
    const QSizeF tab = p.scales.tab;

    // A tab overlaps its panel's edge by this much, so the two read as one.
    constexpr qreal tabOverlap = 2.0;

    const auto atRight = [&](QSizeF size)
    {
        return QRectF(QPointF(viewport.width() - inset - size.width(), right - size.height() / 2.0),
                      size);
    };

    const auto tabLeftOf = [&](const QRectF& panel)
    {
        return QRectF(QPointF(panel.left() - tab.width() + tabOverlap, right - tab.height() / 2.0),
                      tab);
    };

    placed.scoresFolded = atRight(sizes.scoresFolded * p.scales.trick);
    placed.scoreTabFolded = tabLeftOf(placed.scoresFolded);
    placed.scoresOpen = atRight(sizes.scores * p.scales.trick);
    placed.scoreTabOpen = tabLeftOf(placed.scoresOpen);

    const QSizeF trick = sizes.trick * p.scales.trick;
    placed.trickOpen = QRectF(QPointF(inset, left - trick.height() / 2.0), trick);
    placed.trickTabOpen =
        QRectF(QPointF(placed.trickOpen.right() - tabOverlap, left - tab.height() / 2.0), tab);
    placed.trickTabHidden = QRectF(QPointF(0.0, left - tab.height() / 2.0), tab);
}

// The bid strip, centred between the trump's tray and your hand.
void placeStrip(unsigned int seatCount, const Sizes& sizes, Placed& placed)
{
    Layout& p = placed.layout;

    const QSizeF strip = sizes.strip * p.scales.strip;
    const qreal trayBottom = p.centre.y()
                           + tablespace::trumpTraySize(seatCount).height() / 2.0 * p.board;
    const qreal between = p.fan.top() - trayBottom;

    p.strip = QRectF(QPointF(p.centre.x() - strip.width() / 2.0,
                             trayBottom + (between - strip.height()) / 2.0),
                     strip);
    placed.stripRoom = between - strip.height();
}

Placed arrange(unsigned int seatCount, QSizeF viewport, qreal board, const Forms& forms,
               const Scales& scales, const Sizes& sizes)
{
    Placed placed;
    Layout& p = placed.layout;

    p.board = board;
    p.forms = forms;
    p.scales = scales;
    p.seats.resize(seatCount);

    // Your hand at its widest, its top where the table puts it.
    static const QRectF widest = handitem::fanBounds(handitem::mostCards);
    const QPointF centre = tablespace::centre;

    p.fan = QRectF(QPointF((widest.left() - centre.x()) * scales.hand,
                           (widest.top() - centre.y()) * board),
                   widest.size() * scales.hand);

    placeSeats(seatCount, sizes.watched, p);
    centreIn(viewport, placed);
    placeCorners(viewport, sizes, p);
    placeEdges(seatCount, viewport, sizes, placed);
    placeStrip(seatCount, sizes, placed);

    return placed;
}

// Every player's card, the buttons and the round panel, by name for check() to report.
Rects named(const Layout& p)
{
    Rects all;

    for(std::size_t position = 0; position < p.seats.size(); position++)
    {
        const QString name = position == 0 ? QStringLiteral("you")
                                           : QStringLiteral("seat %1").arg(position);
        all.push_back({ name, p.seats[position] });
    }

    all.push_back({ QStringLiteral("buttons"), p.history.united(p.lastTrick) });
    all.push_back({ QStringLiteral("round"), p.round });

    return all;
}

// Two of `all` that overlap, or one on your hand or the wood: your card is on your hand
// on purpose.
std::optional<QString> overlapping(const Rects& all, const Layout& p)
{
    for(std::size_t i = 0; i < all.size(); i++)
    {
        for(std::size_t j = i + 1; j < all.size(); j++)
        {
            if(!apart(all[i].rect, all[j].rect))
                return all[i].name + QStringLiteral(" / ") + all[j].name;
        }
    }

    for(const Named& one : all)
    {
        if(one.name == QStringLiteral("you"))
            continue;

        if(!apart(one.rect, p.fan))
            return one.name + QStringLiteral(" / hand");

        if(onWood(one.rect, p.centre, wood * p.board))
            return QStringLiteral("wood / ") + one.name;
    }

    return std::nullopt;
}

// Why `placed` does not fit the viewport, or nothing; where it fits, whether each edge
// panel has room to open.
std::optional<QString> check(QSizeF viewport, Placed& placed)
{
    using namespace tablelayout;

    const Layout& p = placed.layout;

    if(placed.tall)
        return QStringLiteral("height");

    if(placed.wide)
        return QStringLiteral("width");

    const QRectF room = QRectF(inset, inset, viewport.width() - 2.0 * inset,
                               viewport.height() - 2.0 * inset)
                            .adjusted(-0.01, -0.01, 0.01, 0.01);
    const Rects all = named(p);

    for(const Named& one : all)
    {
        if(!room.contains(one.rect))
            return QStringLiteral("outside: ") + one.name;
    }

    if(p.round.left() < p.lastTrick.right() + gap)
        return QStringLiteral("corners");

    if(std::optional<QString> overlap = overlapping(all, p))
        return overlap;

    // The edge panels at their smallest: the scores folded, the trick panel only its tab.
    QString clash;
    const Rects edges{ { QStringLiteral("scores folded"), placed.scoresFolded },
                       { QStringLiteral("score tab"), placed.scoreTabFolded },
                       { QStringLiteral("trick tab"), placed.trickTabHidden } };

    if(!fits(edges, all, p, &clash))
        return clash;

    if(placed.stripRoom < stripAir)
        return QStringLiteral("strip");

    // Each edge panel opens only where it touches nothing.
    placed.scoresFit = fits({ { QStringLiteral("scores"), placed.scoresOpen },
                              { QStringLiteral("score tab"), placed.scoreTabOpen } },
                            all, p);

    Rects withScores = all;
    withScores.push_back({ QStringLiteral("scores"),
                           placed.scoresFit ? placed.scoresOpen : placed.scoresFolded });

    placed.trickFits = fits({ { QStringLiteral("trick"), placed.trickOpen },
                              { QStringLiteral("trick tab"), placed.trickTabOpen } },
                            withScores, p);

    return std::nullopt;
}

// A layout at table scale `board` with these forms and scales, or why there is none.
std::optional<Placed> place(unsigned int seatCount, QSizeF viewport, qreal board,
                            const Forms& forms, const Scales& scales, const Sizes& sizes,
                            QString* why)
{
    Placed placed = arrange(seatCount, viewport, board, forms, scales, sizes);

    if(const std::optional<QString> clash = check(viewport, placed))
    {
        if(why)
            *why = *clash;

        return std::nullopt;
    }

    return placed;
}

// The first layout `attempt` gives at each scale from `from` toward `to`, a step apart.
// Counted in whole steps rather than by adding them up.
template<typename Attempt>
std::optional<Placed> firstOf(qreal from, qreal to, const Attempt& attempt)
{
    const int count = static_cast<int>(std::floor(std::abs(to - from) / step + 1e-9));
    const qreal direction = to < from ? -1.0 : 1.0;

    for(int n = 0; n <= count; n++)
    {
        if(std::optional<Placed> found = attempt(from + direction * n * step))
            return found;
    }

    return std::nullopt;
}

// The table at the largest scale that fits with the first form that keeps it no smaller
// than keepFull of its whole size; failing that, the largest any form gives.
std::optional<Placed> solveAt(unsigned int seatCount, QSizeF viewport, const Sizes& sizes,
                              qreal squeeze, QString* why)
{
    using namespace tablelayout;

    const Scales scales = scalesFor(viewport, squeeze);
    const qreal cap = keepFull * tablespace::fitScale(viewport);
    const qreal most = std::min((viewport.width() / 2.0 - inset) / wood,
                                (viewport.height() - 2.0 * inset) / (2.0 * wood));
    const std::vector<Forms> order = formsFor(seatCount);

    std::optional<Placed> best;

    for(std::size_t i = 0; i < order.size(); i++)
    {
        const auto at = [&](qreal board)
        {
            return place(seatCount, viewport, board, order[i], scales, sizes, why);
        };

        const std::optional<Placed> found = most >= boardLeast ? firstOf(most, boardLeast, at)
                                                               : std::nullopt;

        if(!found)
            continue;

        if(!best || found->layout.board > best->layout.board + 1e-9)
            best = found;

        // The whole forms whenever they fit at all above the cap; a smaller form at the
        // cap, so that the table is no larger than it needs to be once one is in use.
        if(found->layout.board < cap)
            continue;

        if(i == 0)
            return found;

        const auto quietly = [&](qreal board)
        {
            return place(seatCount, viewport, board, order[i], scales, sizes, nullptr);
        };

        if(std::optional<Placed> atCap = firstOf(cap, found->layout.board, quietly))
            return atCap;

        return found;
    }

    return best;
}

Layout withPanels(const Placed& placed, bool scoresOpen, bool trickShown)
{
    Layout layout = placed.layout;

    layout.scoresOpen = scoresOpen;
    layout.trickShown = trickShown;
    layout.scores = scoresOpen ? placed.scoresOpen : placed.scoresFolded;
    layout.scoreTab = scoresOpen ? placed.scoreTabOpen : placed.scoreTabFolded;
    layout.trick = placed.trickOpen;
    layout.trickTab = trickShown ? placed.trickTabOpen : placed.trickTabHidden;

    return layout;
}

// Whether a panel may be `open`: as the player chose, or if they have not, open only
// where a drag allows it.
bool allowed(const std::optional<bool>& choice, bool may, bool open)
{
    return choice ? *choice == open : !open || may;
}

// The edge panels opened where they fit, the table giving up to keepFull of its size for
// them: both, then the scores alone, then the trick panel alone, then neither.
Layout opened(unsigned int seatCount, QSizeF viewport, const Sizes& sizes, const Placed& placed,
              const tablelayout::Wanted& wanted)
{
    using namespace tablelayout;

    const qreal cap = keepFull * tablespace::fitScale(viewport);
    const qreal floor = std::max(std::min(placed.layout.board, cap), boardLeast);

    constexpr std::array<std::pair<bool, bool>, 4> states{
        { { true, true }, { true, false }, { false, true }, { false, false } }
    };

    std::optional<std::pair<bool, bool>> first;

    for(const auto& [open, shown] : states)
    {
        if(!allowed(wanted.scoresOpen, wanted.mayOpen, open)
           || !allowed(wanted.trickShown, wanted.mayShow, shown))
            continue;

        if(!first)
            first = { open, shown };

        // A state the player chose is theirs whether or not it fits.
        if((!open || wanted.scoresOpen) && (!shown || wanted.trickShown))
            return withPanels(placed, open, shown);

        const auto roomy = [&](qreal board) -> std::optional<Placed>
        {
            std::optional<Placed> smaller = place(seatCount, viewport, board, placed.layout.forms,
                                                  placed.layout.scales, sizes, nullptr);

            // A panel the player chose to open needs no room.
            const bool openRoom = !open || wanted.scoresOpen || (smaller && smaller->scoresFit);
            const bool shownRoom = !shown || wanted.trickShown || (smaller && smaller->trickFits);

            if(!smaller || !openRoom || !shownRoom)
                return std::nullopt;

            return smaller;
        };

        if(const std::optional<Placed> smaller = firstOf(placed.layout.board, floor, roomy))
            return withPanels(*smaller, open, shown);
    }

    return withPanels(placed, first ? first->first : false, first ? first->second : false);
}

} // namespace

Scales tablelayout::scalesFor(QSizeF viewport, qreal squeeze)
{
    const qreal fit = tablespace::fitScale(viewport);

    // From the least size toward `value`, held within the least and the most.
    const auto toward = [&](qreal value, qreal least, qreal most)
    {
        return least + (std::clamp(value, least, most) - least) * squeeze;
    };

    const auto body = [&](qreal own)
    {
        return toward(bodyGrow * own * fit, bodyLeast, bodyMost) / own;
    };

    Scales scales;
    scales.squeeze = squeeze;
    scales.top = body(topText);
    scales.seat = toward(nameGrow * nameText * fit, nameLeast, nameMost) / nameText;
    scales.you = scales.seat;
    scales.trick = toward(bodyGrow * trickText * tablespace::hudScale * fit, bodyLeast, bodyMost)
                 / trickText;
    scales.round = toward(bodyGrow * roundText * tablespace::hudScale * fit, bodyLeast, bodyMost)
                 / roundText;
    scales.button = body(buttonText);
    scales.strip = toward(questionText * fit, questionLeast, questionMost) / questionText;
    scales.hand = toward(tablespace::handCardHeight * fit, handLeast, handMost)
                / tablespace::handCardHeight;

    // The tab is sized by the edge panels' text.
    const qreal text = scales.trick * trickText;
    scales.tab = QSizeF(std::round(1.4 * text), std::round(3.6 * text));

    return scales;
}

bool tablelayout::isTop(unsigned int seatCount, unsigned int position)
{
    return seatlayout::panelRect(seatCount, 0, position).bottom() < 0.0;
}

QTransform tablelayout::Layout::transform() const
{
    QTransform transform = QTransform::fromTranslate(centre.x(), centre.y());
    transform.scale(board, board);
    transform.translate(-tablespace::centre.x(), -tablespace::centre.y());

    return transform;
}

QPointF tablelayout::Layout::toTable(QPointF pixel) const
{
    return tablespace::centre + (pixel - centre) / board;
}

tablelayout::Solved tablelayout::solve(unsigned int seatCount, QSizeF viewport, const Sizes& sizes,
                                       const Wanted& wanted)
{
    Solved solved;

    if(seatCount < 2 || viewport.isEmpty())
    {
        solved.why = QStringLiteral("no table");
        return solved;
    }

    for(const qreal squeeze : squeezes)
    {
        const std::optional<Placed> placed = solveAt(seatCount, viewport, sizes, squeeze,
                                                     &solved.why);

        if(placed)
        {
            solved.layout = opened(seatCount, viewport, sizes, *placed, wanted);
            solved.why.clear();
            return solved;
        }
    }

    return solved;
}

tablelayout::Layout tablelayout::layOut(unsigned int seatCount, QSizeF viewport, const Sizes& sizes,
                                        const Wanted& wanted)
{
    if(const Solved solved = solve(seatCount, viewport, sizes, wanted); solved.layout)
        return *solved.layout;

    // Below the least viewport: the smallest forms at the least sizes, the table as large
    // as the height and width allow, whatever then overlaps.
    const unsigned int seats = std::clamp(seatCount, 2u, 6u);
    const Scales scales = scalesFor(viewport, 0.0);
    const Forms forms = formsFor(seats).back();

    // The largest scale whose only trouble is overlap rather than size.
    constexpr qreal largest = 2.0;
    constexpr qreal smallest = 0.05;
    const int count = static_cast<int>((largest - smallest) / step);
    qreal board = smallest;

    for(int n = 0; n < count; n++)
    {
        const qreal tried = largest - n * step;
        QString why;

        if(place(seats, viewport, tried, forms, scales, sizes, &why)
           || (why != QStringLiteral("height") && why != QStringLiteral("width")))
        {
            board = tried;
            break;
        }
    }

    Layout layout = withPanels(arrange(seats, viewport, board, forms, scales, sizes),
                               wanted.scoresOpen.value_or(false),
                               wanted.trickShown.value_or(false));
    layout.fits = false;

    return layout;
}
