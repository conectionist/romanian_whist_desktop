#include "ScoreboardItem.h"

#include "paint/DevicePixels.h"
#include "paint/Fonts.h"
#include "paint/TextRuns.h"
#include "table/HudText.h"

#include <QCoreApplication>
#include <QFont>
#include <QFontMetricsF>
#include <QGraphicsSceneMouseEvent>
#include <QPainter>

#include <algorithm>
#include <numeric>
#include <utility>

namespace
{

// page.html's .score, in the panel's own units: a border of 1, padding of 12 above
// and below and 14 either side.
constexpr qreal borderWidth = 1.0;
constexpr qreal paddingX = 14.0;
constexpr qreal paddingY = 12.0;

// The widest the content grows: the mock-up's 236, less its border and padding.
constexpr qreal widestContent = scoreboard::mockupWidth - 2.0 * (borderWidth + paddingX);

// The table. th: 12, bold, spaced 0.1em, padded 4 above and below, a 1-unit rule
// under it. td: 17, padded 3.
constexpr qreal headSize = 12.0;
constexpr qreal headSpacing = 0.1;
constexpr qreal headPadding = 4.0;
constexpr qreal ruleWidth = 1.0;
constexpr qreal cellSize = 17.0;
constexpr qreal cellPadding = 3.0;

// The room before each number column. The mock-up has none to copy: its table is
// the panel's fixed width. Here the panel is as wide as its columns, so the room
// between them is set here.
constexpr qreal columnGap = 12.0;

// The turn's mark before a name, as .score tr.turn td:first-child::before writes it:
// content: "\25B8 ", whose space is not a space - CSS takes the one whitespace
// after a hex escape as the escape's end - so the mark sits against the name.
QString turnMarker()
{
    return QStringLiteral("▸");
}

// One style for every piece of the panel's text.
struct Styles
{
    textruns::Style head;
    textruns::Style cell;
};

// The two fonts spaced by `em` of their size and set in capitals, as .label and
// th are (fonts::capitals()).
void capitalsSpaced(textruns::Style& style, qreal em)
{
    for(QFont* font : { &style.plain, &style.strong })
        *font = fonts::capitals(*font, em);
}

Styles stylesFor(const Theme::TablePalette& palette)
{
    QFont bold = fonts::body();
    bold.setWeight(QFont::Bold);

    Styles styles;

    styles.head = hudtext::style(bold, headSize, palette.muted, palette);
    capitalsSpaced(styles.head, headSpacing);

    // Tabular figures, so a 1 and a 0 occupy the same box and a column of scores
    // lines up on its own.
    const QFont cell = fonts::tabular(fonts::body());

    styles.cell = hudtext::style(cell, cellSize, palette.cream, palette);

    return styles;
}

// The styles the panel is measured in. The colours do not change a width, so any
// palette's would do; the dark one is the table's.
const Styles& measuring()
{
    static const Styles styles = stylesFor(Theme::dark().table);
    return styles;
}

qreal widthOf(const QString& text, const textruns::Style& style)
{
    return textruns::width({ textruns::Run{ text } }, style);
}

// The heights the table stacks: its heading with the rule under it, and one row.
qreal headHeightOf(const Styles& styles)
{
    return 2.0 * headPadding + textruns::metrics(styles.head).lineSpacing + ruleWidth;
}

qreal rowHeightOf(const Styles& styles)
{
    return 2.0 * cellPadding + textruns::metrics(styles.cell).lineSpacing;
}

// A painter, or nothing: the panel is laid out by the same walk that paints it, so
// the size it asks for is the size it draws.
struct Canvas
{
    QPainter* painter = nullptr;
    const Theme::TablePalette* palette = nullptr;
};

// Where the table's columns are: the names from `left`, and each number column
// centred on the middle of what it holds.
struct Places
{
    qreal left;
    qreal bid;
    qreal taken;
    qreal points;
    qreal run;
};

Places placesFor(qreal left, const scoreboard::Columns& columns)
{
    // Each width holds the gap before the column, which is not the column's own.
    qreal x = left + columns.player;

    const auto centreOf = [&x](qreal width)
    {
        x += width;
        return x - (width - columnGap) / 2.0;
    };

    const qreal bid = centreOf(columns.bid);
    const qreal taken = centreOf(columns.taken);
    const qreal points = centreOf(columns.points);
    const qreal run = centreOf(columns.run);

    return { left, bid, taken, points, run };
}

void centred(QPainter& painter, const QString& text, const textruns::Style& style, qreal centre,
             qreal baseline)
{
    if(text.isEmpty())
        return;

    const textruns::Line line{ textruns::Run{ text } };
    textruns::paint(painter, QPointF(centre - textruns::width(line, style) / 2.0, baseline), line,
                    style);
}

// One row of the table on `baseline`. `nameWidth` is the names' column.
void paintRow(QPainter& painter, const Theme::TablePalette& palette, const textruns::Style& base,
              const scoreboard::Row& row, qreal nameWidth, const Places& places, qreal baseline,
              bool folded)
{
    // The row being asked to move, gold-bright, its name after a "▸".
    textruns::Style cell = base;
    cell.plainColour = cell.strongColour = row.turn ? palette.goldBright : palette.cream;

    qreal x = places.left;

    if(row.turn)
    {
        const textruns::Line mark{ textruns::Run{ turnMarker() } };
        textruns::paint(painter, QPointF(x, baseline), mark, cell);
        x += textruns::width(mark, cell);
    }

    // Elided, because a name is arbitrary text from the setup dialog and a
    // column is a fixed width. The width is the turn's too, so a long name
    // does not change length as the turn reaches it.
    const qreal room = nameWidth - widthOf(turnMarker(), cell);
    const QFontMetricsF names(cell.plain);
    const QString name = names.elidedText(row.name, Qt::ElideRight, room * cell.scale);

    textruns::paint(painter, QPointF(x, baseline), { textruns::Run{ name } }, cell);

    centred(painter, row.bid, cell, places.bid, baseline);
    centred(painter, row.taken, cell, places.taken, baseline);

    if(folded)
        return;

    centred(painter, row.points, cell, places.points, baseline);

    // The run in its own colour, on the turn's row as on any other: the
    // colour means something here, which the turn's gold would hide.
    textruns::Style run = base;
    run.plainColour = row.streak == scoreboard::Streak::Losing ? palette.bad : palette.good;

    centred(painter, row.run, run, places.run, baseline);
}

// Lays the panel out from its top-left, painting as it goes if there is a painter,
// and returns its height. `columns` are columnsFor()'s for the rows, worked out
// once and handed to both the walk that sizes the panel and the one that paints it.
qreal layOut(const scoreboard::Shown& shown, const scoreboard::Columns& columns,
             const Styles& styles, const Canvas& canvas, bool folded)
{
    QPainter* painter = canvas.painter;

    const qreal left = borderWidth + paddingX;
    const qreal width = columns.sum();

    qreal y = borderWidth + paddingY;

    // Where each column's text goes, worked out once for the headings and the rows
    // alike.
    const Places places = placesFor(left, columns);

    const qreal headLine = textruns::metrics(styles.head).lineSpacing;
    const qreal headHeight = headHeightOf(styles);

    if(painter)
    {
        const qreal baseline = textruns::baselineIn(styles.head, y + headPadding, headLine);

        textruns::paint(*painter, QPointF(left, baseline),
                        { textruns::Run{ scoreboard::headingPlayer() } }, styles.head);

        centred(*painter, scoreboard::headingBid(), styles.head, places.bid, baseline);
        centred(*painter, scoreboard::headingTaken(), styles.head, places.taken, baseline);

        if(!folded)
        {
            centred(*painter, scoreboard::headingPoints(), styles.head, places.points, baseline);
            centred(*painter, scoreboard::headingRun(), styles.head, places.run, baseline);
        }

        painter->fillRect(QRectF(left, y + headHeight - ruleWidth, width, ruleWidth),
                          canvas.palette->hudRule);
    }

    y += headHeight;

    const qreal cellLine = textruns::metrics(styles.cell).lineSpacing;
    const qreal rowHeight = rowHeightOf(styles);

    for(const scoreboard::Row& row : shown.rows)
    {
        if(painter)
        {
            const qreal baseline = textruns::baselineIn(styles.cell, y + cellPadding, cellLine);
            paintRow(*painter, *canvas.palette, styles.cell, row, columns.player, places, baseline,
                     folded);
        }

        y += rowHeight;
    }

    return y + paddingY + borderWidth;
}

}

// ---- the scoreboard ----

std::vector<scoreboard::Row> scoreboard::rowsFor(const GameSnapshot& snapshot)
{
    // Nobody has taken a trick while the round is being bid.
    const bool bidding = snapshot.phase == romanian_whist::GamePhase::Betting
                      || snapshot.phase == romanian_whist::GamePhase::NotStarted;

    std::vector<std::size_t> order(snapshot.seats.size());
    std::iota(order.begin(), order.end(), std::size_t{ 0 });

    // Bid order, as the mock-up's rows: an order of 0 is "not known yet", and
    // sorts after the known ones in seat order rather than claiming the top row.
    std::ranges::stable_sort(order, [&](std::size_t a, std::size_t b)
    {
        const unsigned int first = snapshot.seats[a].bidOrder;
        const unsigned int second = snapshot.seats[b].bidOrder;

        if(first == 0 || second == 0)
            return first != 0 && second == 0;

        return first < second;
    });

    std::vector<Row> rows;
    rows.reserve(order.size());

    for(const std::size_t index : order)
    {
        const SeatView& seat = snapshot.seats[index];

        Row row;

        row.name = QString::fromStdString(seat.name);
        row.bid = seat.hasBet ? QString::number(seat.bet) : hudtext::dash();
        row.taken = bidding ? hudtext::dash() : QString::number(seat.tricksWon);
        row.points = QString::number(seat.totalScore);

        // A win streak and a loss streak are never both running.
        if(seat.winStreak > 0)
        {
            row.run = QCoreApplication::translate("scoreboard", "W%1").arg(seat.winStreak);
            row.streak = Streak::Winning;
        }
        else if(seat.lossStreak > 0)
        {
            row.run = QCoreApplication::translate("scoreboard", "L%1").arg(seat.lossStreak);
            row.streak = Streak::Losing;
        }

        row.turn = snapshot.activeSeat >= 0 && std::cmp_equal(snapshot.activeSeat, index);

        rows.push_back(row);
    }

    return rows;
}

QString scoreboard::headingPlayer()
{
    return QCoreApplication::translate("scoreboard", "Player");
}

// One letter each, so the panel is no wider than its numbers need.
QString scoreboard::headingBid()
{
    return QCoreApplication::translate("scoreboard", "B");
}

QString scoreboard::headingTaken()
{
    return QCoreApplication::translate("scoreboard", "T");
}

QString scoreboard::headingPoints()
{
    return QCoreApplication::translate("scoreboard", "Pts");
}

QString scoreboard::headingRun()
{
    return QCoreApplication::translate("scoreboard", "Run");
}

scoreboard::Shown scoreboard::shownFor(const GameSnapshot& snapshot)
{
    return { rowsFor(snapshot) };
}

scoreboard::Columns scoreboard::columnsFor(const std::vector<Row>& rows, bool folded)
{
    const Styles& styles = measuring();

    const auto head = [&](const QString& text)
    {
        return widthOf(text, styles.head);
    };
    const auto cell = [&](const QString& text)
    {
        return widthOf(text, styles.cell);
    };

    // Each column's widest content, so the columns hold still as the numbers change:
    // one digit for a bid or a trick count, a minus and three digits for a score, two
    // digits for a run.
    Columns widest;

    widest.player = head(headingPlayer());
    widest.bid = std::max({ head(headingBid()), cell(QStringLiteral("8")), cell(hudtext::dash()) });
    widest.taken = std::max({ head(headingTaken()), cell(QStringLiteral("8")),
                              cell(hudtext::dash()) });
    widest.points = std::max(head(headingPoints()), cell(QStringLiteral("-000")));
    widest.run = std::max({ head(headingRun()),
                            cell(QCoreApplication::translate("scoreboard", "W%1").arg(88)),
                            cell(QCoreApplication::translate("scoreboard", "L%1").arg(88)) });

    for(const Row& row : rows)
    {
        widest.player = std::max(widest.player, cell(turnMarker() + row.name));
        widest.bid = std::max(widest.bid, cell(row.bid));
        widest.taken = std::max(widest.taken, cell(row.taken));
        widest.points = std::max(widest.points, cell(row.points));
        widest.run = std::max(widest.run, cell(row.run));
    }

    // The gap on each number column's left: the room between it and the column
    // before.
    for(qreal* number : { &widest.bid, &widest.taken, &widest.points, &widest.run })
        *number += columnGap;

    // Names too long for the mock-up's width: the numbers at their widest, and the
    // names what is left of it.
    const qreal numbers = widest.bid + widest.taken + widest.points + widest.run;
    Columns columns = widest;

    if(widest.player + numbers >= widestContent)
        columns.player = std::max(0.0, widestContent - numbers);

    // Folded, the names keep the column they have open, so that folding narrows the
    // panel whatever the names.
    if(folded)
        columns.points = columns.run = 0.0;

    return columns;
}

namespace
{

// sizeFor() for columns already worked out.
QSizeF sizeWith(const scoreboard::Shown& shown, const scoreboard::Columns& columns, bool folded)
{
    const qreal height = layOut(shown, columns, measuring(), Canvas{ nullptr, nullptr }, folded);

    return QSizeF(columns.sum() + 2.0 * (borderWidth + paddingX), height);
}

}

QSizeF scoreboard::sizeFor(const Shown& shown, bool folded)
{
    return sizeWith(shown, columnsFor(shown.rows, folded), folded);
}

// ---- the item ----

ScoreboardItem::ScoreboardItem(panel::Cache* _panels, QGraphicsItem* parent)
    : QGraphicsObject(parent), panels(_panels ? _panels : &ownPanels)
{
}

void ScoreboardItem::setSnapshot(const GameSnapshot& snapshot, const Theme& newTheme)
{
    scoreboard::Shown now = scoreboard::shownFor(snapshot);

    // Repainted only when it changes: this runs on every snapshot, and an update() of
    // a panel that shows the same as before repaints it, and what is beneath it, for
    // nothing.
    if(now == showing && theme.table == newTheme.table && !openSize.isEmpty())
        return;

    theme = newTheme;

    const scoreboard::Columns laid = scoreboard::columnsFor(now.rows);
    const scoreboard::Columns laidFolded = scoreboard::columnsFor(now.rows, true);
    const QSizeF open = sizeWith(now, laid, false);
    const QSizeF shut = sizeWith(now, laidFolded, true);

    if(open != openSize || shut != foldedSize)
    {
        prepareGeometryChange();
        openSize = open;
        foldedSize = shut;
    }

    showing = std::move(now);
    columns = laid;
    foldedColumns = laidFolded;
    memo.invalidate();
    update();
}

void ScoreboardItem::setFolded(bool fold)
{
    if(fold == folded)
        return;

    prepareGeometryChange();
    folded = fold;
    memo.invalidate();
    update();
}

QRectF ScoreboardItem::runRect() const
{
    if(folded || size().isEmpty() || showing.rows.empty())
        return QRectF();

    const Styles& styles = measuring();

    // The column's own width is after the gap that sets it off from the one before.
    const qreal left = borderWidth + paddingX + columns.player + columns.bid + columns.taken
                     + columns.points + columnGap;
    const qreal height = headHeightOf(styles)
                       + static_cast<qreal>(showing.rows.size()) * rowHeightOf(styles);

    return QRectF(left, borderWidth + paddingY, columns.run - columnGap, height);
}

QRectF ScoreboardItem::boundingRect() const
{
    if(size().isEmpty())
        return QRectF();

    return QRectF(QPointF(), size()).marginsAdded(panel::reach());
}

QPainterPath ScoreboardItem::shape() const
{
    if(size().isEmpty())
        return QPainterPath();

    return panel::shape(QRectF(QPointF(), size()));
}

void ScoreboardItem::mousePressEvent(QGraphicsSceneMouseEvent* event)
{
    event->accept();
}

void ScoreboardItem::paint(QPainter* painter, const QStyleOptionGraphicsItem*, QWidget*)
{
    if(size().isEmpty())
        return;

    const panel::Picture& made = picture(devicepixels::effectiveRatio(*painter),
                                         devicepixels::frozen(*painter));

    if(made.pixmap.isNull())
        return;

    painter->drawPixmap(devicepixels::snapped(*painter, made.offset), made.pixmap);
}

const panel::Picture& ScoreboardItem::picture(qreal ratio, bool frozen) const
{
    return memo.picture(ratio, frozen, [&]() -> panel::Picture
    {
        const panel::Picture frame = panels->picture(size(), theme.table, panel::State::Plain,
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
        painter.setRenderHint(QPainter::SmoothPixmapTransform);
        painter.drawPixmap(QPointF(0.0, 0.0), frame.pixmap);

        // The panel's own units from here, its top-left at the origin.
        painter.translate(-frame.offset);

        paintContent(painter);
        painter.end();

        return composed;
    });
}

void ScoreboardItem::paintContent(QPainter& painter) const
{
    layOut(showing, folded ? foldedColumns : columns, stylesFor(theme.table),
           Canvas{ &painter, &theme.table }, folded);
}
