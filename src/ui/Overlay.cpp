#include "Overlay.h"

#include "paint/DevicePixels.h"
#include "paint/Fonts.h"
#include "paint/Paths.h"
#include "ui/SheetSwitch.h"

#include <QBoxLayout>
#include <QCoreApplication>
#include <QEvent>
#include <QFontMetricsF>
#include <QGridLayout>
#include <QLabel>
#include <QLinearGradient>
#include <QList>
#include <QMouseEvent>
#include <QPainter>
#include <QPalette>
#include <QScrollArea>
#include <QScrollBar>
#include <QStringList>
#include <QTextDocument>
#include <QVariant>

#include <algorithm>
#include <cmath>
#include <utility>

namespace
{

// page.html's .sheet h2, .meta, ul, .note and .label.
constexpr int titlePixels = 32;
constexpr int metaPixels = 17;
constexpr int bodyPixels = 17;
constexpr int notePixels = 15;
constexpr int labelPixels = 13;
constexpr qreal labelSpacing = 0.12;

// .sheet .actions: 12 between the buttons and 20 above them. A button is Marcellus
// 19 with padding 10 20 inside a border of 1, rounded 8.
constexpr int actionGap = 12;
constexpr int actionsAbove = 20;
constexpr int buttonPixels = 19;
constexpr int buttonPaddingY = 10;
constexpr int buttonPaddingX = 20;
constexpr qreal buttonBorder = 1.0;
constexpr qreal buttonRadius = 8.0;

// .sheet table: 18 with tabular figures, headings 13 in bold capitals spaced 0.1em;
// a cell padded 7 8 and a heading 6 8, each over a rule 1 deep.
constexpr int cellPixels = 18;
constexpr int headingPixels = 13;
constexpr qreal headingSpacing = 0.1;
constexpr int cellPaddingY = 7;
constexpr int headingPaddingY = 6;
constexpr int cellPaddingX = 8;
constexpr int ruleDepth = 1;

// What a table sized to its content adds to each column, so its columns do not
// crowd together on a narrow sheet.
constexpr int columnAir = 16;

// Where a label keeps its role, so a new theme can colour it again.
constexpr const char* roleProperty = "sheet.role";

QFont buttonFont()
{
    QFont font = fonts::heading();
    font.setPixelSize(buttonPixels);
    return font;
}

QFont headingFont()
{
    QFont font = fonts::body();
    font.setPixelSize(headingPixels);
    font.setWeight(QFont::Bold);
    return fonts::capitals(font, headingSpacing);
}

QFont cellFont(bool strong)
{
    QFont font = fonts::tabular(fonts::body());
    font.setPixelSize(cellPixels);

    if(strong)
        font.setWeight(QFont::Bold);

    return font;
}

void setTextColour(QWidget* widget, const QColor& colour)
{
    QPalette scheme = widget->palette();
    scheme.setColor(QPalette::WindowText, colour);
    scheme.setColor(QPalette::Text, colour);
    widget->setPalette(scheme);
}

QFont noteFont()
{
    QFont font = fonts::tabular(fonts::body());
    font.setPixelSize(notePixels);
    return font;
}

QColor toneColour(SheetTable::Tone tone, const Theme::TablePalette& palette)
{
    switch(tone)
    {
    case SheetTable::Tone::Good:  return palette.good;
    case SheetTable::Tone::Bad:   return palette.bad;
    case SheetTable::Tone::Muted: return palette.muted;
    case SheetTable::Tone::Plain: break;
    }

    return palette.cream;
}

// A table's cell: its text, any words before and after it, and marks before all of
// it, as in the history's "2 1  40". One QLabel painting every part, so text() is
// the text alone. Not rich text.
class CellLabel : public QLabel
{
public:
    CellLabel(const QString& text, QWidget* parent) : QLabel(text, parent) {}

    [[nodiscard]] const QString& lead() const { return leadText; }
    [[nodiscard]] const QString& tail() const { return tailText; }
    [[nodiscard]] const std::vector<SheetTable::Mark>& marks() const { return markList; }

    void setAround(const QString& before, const QString& after)
    {
        leadText = before;
        tailText = after;
        updateGeometry();
        update();
    }

    void setMarks(const std::vector<SheetTable::Mark>& given)
    {
        markList = given;
        updateGeometry();
        update();
    }

    void setColours(const Theme::TablePalette& palette)
    {
        colours = palette;
        update();
    }

    // The room the text has after the marks: its column's widest, so every row's
    // marks line up.
    void setSlot(qreal width)
    {
        slot = width;
        updateGeometry();
        update();
    }

    // What the text and the words round it take across, side by side.
    [[nodiscard]] qreal across() const
    {
        return QFontMetricsF(font()).horizontalAdvance(leadText + text() + tailText);
    }

    [[nodiscard]] QSize sizeHint() const override { return widened(QLabel::sizeHint()); }
    [[nodiscard]] QSize minimumSizeHint() const override
    {
        return widened(QLabel::minimumSizeHint());
    }

protected:
    void paintEvent(QPaintEvent* event) override
    {
        if(plain())
        {
            QLabel::paintEvent(event);
            return;
        }

        QPainter painter(this);
        painter.setFont(font());

        const QRectF box = contentsRect();
        const QFontMetricsF main(font());

        // Centred down the cell as the label centres its text.
        const qreal baseline = fonts::baselineIn(main, box.top(), box.height());

        // The whole group placed as the label places its text.
        qreal x = box.left();

        if(alignment() & Qt::AlignRight)
            x = box.right() - groupWidth();
        else if(alignment() & Qt::AlignHCenter)
            x = box.left() + (box.width() - groupWidth()) / 2.0;

        if(!markList.empty())
        {
            paintMarks(painter, x, baseline);

            // The text right-aligned in its slot, so every row's marks line up.
            x += marksWidth() + marksGap() + slotWidth() - across();
        }

        const auto draw = [&](const QString& part, const QColor& colour)
        {
            painter.setPen(colour);
            painter.drawText(QPointF(x, baseline), part);
            x += main.horizontalAdvance(part);
        };

        draw(leadText, colours.cream);
        draw(text(), palette().color(QPalette::WindowText));
        draw(tailText, colours.cream);
    }

private:
    [[nodiscard]] bool plain() const
    {
        return leadText.isEmpty() && tailText.isEmpty() && markList.empty();
    }

    [[nodiscard]] qreal figure() const
    {
        return QFontMetricsF(font()).horizontalAdvance(QLatin1Char('0'));
    }

    // Between two marks: more than the font's narrow space, so "1 1" never reads
    // as eleven.
    [[nodiscard]] qreal markSpace() const { return 0.6 * figure(); }

    // Between the marks and the text, a figure's width.
    [[nodiscard]] qreal marksGap() const { return figure(); }

    [[nodiscard]] qreal slotWidth() const { return std::max(slot, across()); }

    // The marks one space apart; a struck one has a line across it in the loss's
    // red, from its foot on the left to its top on the right, so the white figure
    // under it still reads.
    void paintMarks(QPainter& painter, qreal x, qreal baseline) const
    {
        const QFontMetricsF main(font());

        for(const SheetTable::Mark& mark : markList)
        {
            const qreal width = main.horizontalAdvance(mark.text);

            painter.setPen(toneColour(mark.tone, colours));
            painter.drawText(QPointF(x, baseline), mark.text);

            if(mark.struck)
            {
                const qreal pad = 0.15 * figure();
                painter.setRenderHint(QPainter::Antialiasing, true);
                painter.setPen(QPen(colours.bad, std::max(1.5, main.lineWidth() * 1.5)));
                painter.drawLine(QPointF(x - pad, baseline + pad),
                                 QPointF(x + width + pad, baseline - main.capHeight() - pad));
            }

            x += width + markSpace();
        }
    }

    [[nodiscard]] qreal marksWidth() const
    {
        if(markList.empty())
            return 0.0;

        const QFontMetricsF main(font());
        qreal width = -markSpace();

        for(const SheetTable::Mark& mark : markList)
            width += main.horizontalAdvance(mark.text) + markSpace();

        return width;
    }

    // Everything the cell paints, side by side.
    [[nodiscard]] qreal groupWidth() const
    {
        return markList.empty() ? across() : marksWidth() + marksGap() + slotWidth();
    }

    [[nodiscard]] QSize widened(QSize size) const
    {
        if(plain())
            return size;

        const qreal extra = groupWidth() - QFontMetricsF(font()).horizontalAdvance(text());
        size.rwidth() += static_cast<int>(std::ceil(extra));
        return size;
    }

    QString leadText;
    QString tailText;
    std::vector<SheetTable::Mark> markList;
    qreal slot = 0.0;
    Theme::TablePalette colours = Theme::dark().table;
};

}

namespace
{

int naturalWidth(const QLayout* layout);

// How wide a widget would be with all the room it wants: a wrapping label on one
// line, up to its own maximum, so a sheet can be as narrow as its widest line.
int naturalWidth(const QWidget* widget)
{
    if(widget->isHidden())
        return 0;

    if(const SheetTable* table = qobject_cast<const SheetTable*>(widget))
        return table->naturalWidth();

    const QLabel* label = qobject_cast<const QLabel*>(widget);

    if(label == nullptr || !label->wordWrap())
        return std::max(widget->sizeHint().width(), widget->minimumWidth());

    QTextDocument document;
    document.setDefaultFont(label->font());
    document.setDocumentMargin(0);

    if(label->textFormat() == Qt::RichText)
        document.setHtml(label->text());
    else
        document.setPlainText(label->text());

    const QMargins margins = label->contentsMargins();
    const int across = static_cast<int>(std::ceil(document.idealWidth())) + margins.left()
                     + margins.right() + 2 * label->margin();

    return std::min(label->maximumWidth(), across);
}

int naturalWidth(QLayoutItem* item)
{
    if(const QWidget* widget = item->widget())
        return naturalWidth(widget);

    if(const QLayout* layout = item->layout())
        return naturalWidth(layout);

    return item->sizeHint().width();
}

int naturalWidth(const QLayout* layout)
{
    const QBoxLayout* box = qobject_cast<const QBoxLayout*>(layout);
    const bool across = box != nullptr
                     && (box->direction() == QBoxLayout::LeftToRight
                         || box->direction() == QBoxLayout::RightToLeft);

    int widest = 0;
    int total = 0;
    int shown = 0;

    for(int i = 0; i < layout->count(); i++)
    {
        QLayoutItem* item = layout->itemAt(i);
        const int width = naturalWidth(item);

        widest = std::max(widest, width);
        total += width;

        if(width > 0 && item->spacerItem() == nullptr)
            shown++;
    }

    const QMargins margins = layout->contentsMargins();
    const int gaps = across ? std::max(0, layout->spacing()) * std::max(0, shown - 1) : 0;

    return (across ? total + gaps : widest) + margins.left() + margins.right();
}

}

namespace
{

// Every layout under `layout`, and every item in them, told to measure again.
void invalidateLayouts(QLayout* layout)
{
    layout->invalidate();

    for(int i = 0; i < layout->count(); i++)
    {
        QLayoutItem* item = layout->itemAt(i);
        item->invalidate();

        if(QLayout* inner = item->layout())
            invalidateLayouts(inner);
    }
}

}

// ---- sheet:: ----

QFont sheet::fontFor(Role role)
{
    switch(role)
    {
    case Role::Title:
    {
        QFont font = fonts::heading();
        font.setPixelSize(titlePixels);
        return font;
    }

    case Role::Meta:
    {
        QFont font = fonts::body();
        font.setPixelSize(metaPixels);
        return font;
    }

    case Role::Body:
    {
        QFont font = fonts::body();
        font.setPixelSize(bodyPixels);
        return font;
    }

    case Role::Note:
    {
        QFont font = fonts::body();
        font.setPixelSize(notePixels);
        return font;
    }

    case Role::Label:
    {
        QFont font = fonts::body();
        font.setPixelSize(labelPixels);
        font.setWeight(QFont::Bold);
        return fonts::capitals(font, labelSpacing);
    }
    }

    return fonts::body();
}

QColor sheet::colourFor(Role role, const Theme::TablePalette& palette)
{
    switch(role)
    {
    case Role::Title:
    case Role::Body:  return palette.cream;

    case Role::Meta:
    case Role::Note:
    case Role::Label: return palette.muted;
    }

    return palette.cream;
}

QPalette sheet::paletteFor(QPalette scheme, const Theme::TablePalette& table)
{
    // QPalette::Window is the panel's border, not its fill: nothing here fills with it
    // (the plaque is transparent), and Fusion draws a control's outline in it, darkened.
    // From the panel's own near-black, the checkbox's box would vanish into the panel.
    for(const QPalette::ColorGroup group :
        { QPalette::Active, QPalette::Inactive, QPalette::Disabled })
    {
        scheme.setColor(group, QPalette::Window, table.panelBorder);
        scheme.setColor(group, QPalette::WindowText, table.cream);
        scheme.setColor(group, QPalette::Base, table.panelBottom);
        scheme.setColor(group, QPalette::AlternateBase, table.panelTop);
        scheme.setColor(group, QPalette::Text, table.cream);
        scheme.setColor(group, QPalette::Button, table.panelTop);
        scheme.setColor(group, QPalette::ButtonText, table.cream);
        scheme.setColor(group, QPalette::Highlight, table.gold);
        scheme.setColor(group, QPalette::HighlightedText, table.panelBottom);
        scheme.setColor(group, QPalette::Light, table.panelBorder);
        scheme.setColor(group, QPalette::Midlight, table.panelBorder);
        scheme.setColor(group, QPalette::Mid, table.panelBorder);
        scheme.setColor(group, QPalette::Dark, table.panelInnerShadow);
        scheme.setColor(group, QPalette::Shadow, table.panelInnerShadow);
        scheme.setColor(group, QPalette::PlaceholderText, table.muted);
    }

    // A disabled control keeps the panel's colours, and only its words are muted: left to
    // the scheme, it would be filled in the system's colours, light ones in a light scheme.
    scheme.setColor(QPalette::Disabled, QPalette::WindowText, table.muted);
    scheme.setColor(QPalette::Disabled, QPalette::Text, table.muted);
    scheme.setColor(QPalette::Disabled, QPalette::ButtonText, table.muted);

    return scheme;
}

QString sheet::number(int value)
{
    // Through a long long, so the most negative int has a magnitude to print.
    if(value < 0)
        return QStringLiteral("\u2212%1").arg(-static_cast<long long>(value));

    return QString::number(value);
}

// ---- SheetButton ----

SheetButton::SheetButton(const QString& text, Kind kind, QWidget* parent)
    : LitButton(text, parent), buttonKind(kind), colours(Theme::dark().table)
{
    setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
}

void SheetButton::setKind(Kind kind)
{
    if(buttonKind == kind)
        return;

    buttonKind = kind;
    update();
}

void SheetButton::setColours(const Theme::TablePalette& palette)
{
    colours = palette;
    update();
}

void SheetButton::setScale(qreal _scale, qreal words)
{
    scale = _scale;
    wordScale = _scale * words;
    updateGeometry();
    update();
}

QFont SheetButton::labelFont() const
{
    QFont font = buttonFont();
    font.setPixelSize(static_cast<int>(std::lround(font.pixelSize() * wordScale)));
    return font;
}

QSize SheetButton::sizeHint() const
{
    const QFontMetricsF metrics(labelFont());

    const qreal across = metrics.horizontalAdvance(text())
                       + 2.0 * (buttonPaddingX * scale + buttonBorder);
    const qreal down = metrics.lineSpacing() + 2.0 * (buttonPaddingY * scale + buttonBorder);

    return QSize(static_cast<int>(std::ceil(across)), static_cast<int>(std::ceil(down)));
}

QSize SheetButton::minimumSizeHint() const
{
    return sizeHint();
}

void SheetButton::paintEvent(QPaintEvent*)
{
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing);

    const QRectF box(rect());
    const QRectF padding = box.adjusted(buttonBorder, buttonBorder, -buttonBorder, -buttonBorder);
    const bool lit = isLit();

    // The background over the padding box, under the border, as CSS paints one: the
    // buttons' green from top to bottom, or - quiet - nothing at all. A disabled green
    // one is flat and dark, as a bid that may not be made is, so it does not look live.
    if(buttonKind == Kind::Primary && !isEnabled())
    {
        painter.fillPath(paths::rounded(box, buttonRadius), colours.bidDisabledFill);
    }
    else if(buttonKind == Kind::Primary)
    {
        QLinearGradient green(padding.topLeft(), padding.bottomLeft());
        green.setColorAt(0.0, colours.buttonTop);
        green.setColorAt(1.0, colours.buttonBottom);
        painter.fillPath(paths::rounded(box, buttonRadius), green);
    }

    QColor border = colours.buttonBorder;
    QColor label = colours.cream;

    if(!isEnabled() && buttonKind == Kind::Primary)
    {
        border = colours.bidDisabledBorder;
        label = colours.bidDisabledText;
    }
    else if(!isEnabled())
    {
        border = label = colours.muted;
    }
    else if(lit)
    {
        border = label = colours.goldBright;
    }

    painter.fillPath(paths::roundedBand(box, buttonRadius, padding, buttonRadius - buttonBorder),
                     border);

    const QFont font = labelFont();
    const QFontMetricsF metrics(font);
    const qreal line = metrics.lineSpacing();

    painter.setFont(font);
    painter.setPen(label);
    painter.drawText(QPointF((box.width() - metrics.horizontalAdvance(text())) / 2.0,
                             fonts::baselineIn(metrics, (box.height() - line) / 2.0, line)),
                     text());
}

// ---- SheetTable ----

SheetTable::SheetTable(QWidget* parent) : QWidget(parent), colours(Theme::dark().table)
{
    grid = new QGridLayout(this);
    grid->setContentsMargins(0, 0, 0, 0);
    grid->setSpacing(0);
}

void SheetTable::setColumns(std::vector<Column> given)
{
    columns = std::move(given);

    // Every column shares what the sheet has to spare, as a table 100% wide shares
    // it out in CSS.
    for(int c = 0; c < grid->columnCount(); c++)
        grid->setColumnStretch(c, 0);

    for(std::size_t c = 0; c < columns.size(); c++)
        grid->setColumnStretch(static_cast<int>(c), columns[c].widest > 0 ? 0 : 1);

    clearRows();
}

void SheetTable::clearRows()
{
    // Headings and all, then the headings again. delete, not deleteLater(): a label
    // out of the grid still paints at its last geometry until the event loop runs.
    // Safe only while nothing that runs this is a slot of one of these labels.
    while(QLayoutItem* item = grid->takeAt(0))
    {
        delete item->widget();
        delete item;
    }

    headings.clear();
    rows.clear();
    tones.clear();
    slotWidths.assign(columns.size(), 0.0);

    for(std::size_t c = 0; c < columns.size(); c++)
        headings.push_back(addLabel(columns[c].heading, 0, static_cast<int>(c), true));

    update();
}

void SheetTable::addRow(const std::vector<Cell>& cells)
{
    // Counted here rather than asked of the grid. QGridLayout::rowCount() reports
    // the rows it has ever allocated and never shrinks, so a table filled a second
    // time would start writing below an empty one.
    const int row = static_cast<int>(rows.size()) + 1;

    std::vector<QLabel*> labels;
    std::vector<Tone> shades;

    for(std::size_t c = 0; c < columns.size(); c++)
    {
        const Cell given = c < cells.size() ? cells[c] : Cell{};

        QLabel* label = addLabel(given.text, row, static_cast<int>(c), false);
        label->setFont(cellFont(given.strong));
        colour(label, given.tone);

        CellLabel* parts = static_cast<CellLabel*>(label);
        parts->setColours(colours);

        if(!given.lead.isEmpty() || !given.tail.isEmpty())
            parts->setAround(given.lead, given.tail);

        if(!given.marks.empty())
        {
            parts->setMarks(given.marks);
            widenSlot(c, parts->across());
            parts->setSlot(slotWidths[c]);
        }

        if(const int widest = columns[c].widest; widest > 0)
        {
            const QString shown = QFontMetrics(label->font())
                                      .elidedText(given.text, Qt::ElideRight,
                                                  widest - 2 * cellPaddingX);

            if(shown != given.text)
            {
                label->setText(shown);
                label->setToolTip(given.text);
            }
        }

        labels.push_back(label);
        shades.push_back(given.tone);
    }

    rows.push_back(std::move(labels));
    tones.push_back(std::move(shades));

    update();
}

void SheetTable::widenSlot(std::size_t column, qreal width)
{
    if(width <= slotWidths[column])
        return;

    slotWidths[column] = width;

    for(const std::vector<QLabel*>& row : rows)
    {
        if(CellLabel* parts = column < row.size() ? dynamic_cast<CellLabel*>(row[column]) : nullptr)
            parts->setSlot(width);
    }
}

void SheetTable::addNote(const QString& text)
{
    if(columns.empty())
        return;

    const int row = static_cast<int>(rows.size()) + 1;

    // Laid in column 0 and then stretched across them all, so the grid sizes no
    // column by it: a sentence would otherwise widen the first column to its own
    // length.
    QLabel* label = addLabel(text, row, 0, false);
    grid->removeWidget(label);
    grid->addWidget(label, row, 0, 1, std::max<int>(1, static_cast<int>(columns.size())));

    label->setAlignment(Qt::AlignLeft | Qt::AlignVCenter);
    label->setFont(noteFont());
    colour(label, Tone::Muted);

    rows.push_back({ label });
    tones.push_back({ Tone::Muted });

    update();
}

std::vector<int> SheetTable::cellWidths() const
{
    // What each column's cells need, which do not shorten. A note row spans every
    // column and asks for nothing of any one.
    std::vector<int> cells(columns.size(), 0);

    for(std::size_t c = 0; c < columns.size(); c++)
    {
        for(const std::vector<QLabel*>& row : rows)
        {
            if(row.size() == columns.size())
                cells[c] = std::max(cells[c], row[c]->sizeHint().width());
        }
    }

    return cells;
}

int SheetTable::naturalWidth() const
{
    // Each column as wide as its widest cell or its whole heading, with room to
    // breathe between them, as the headings are never shortened while it fits.
    const std::vector<int> cells = cellWidths();
    const QFontMetrics metrics(headingFont());

    int total = 0;

    for(std::size_t c = 0; c < columns.size(); c++)
    {
        const int heading = metrics.horizontalAdvance(columns[c].heading) + 2 * cellPaddingX;
        total += std::max(cells[c], heading) + columnAir;
    }

    return total;
}

std::vector<int> SheetTable::sharedWidths(const std::vector<int>& cells, int width) const
{
    // The columns that may not give way take what they need first, heading and
    // cells alike; the ones that may share the rest.
    int available = width;
    int sharing = 0;

    for(std::size_t c = 0; c < columns.size(); c++)
    {
        if(columns[c].elide)
            sharing++;
        else
            available -= std::max(cells[c], headings[c]->sizeHint().width());
    }

    // Each sharing column's width: an even share - or, where its cells are wider
    // than that, its cells' width, and the others share what that leaves.
    std::vector<int> target(columns.size(), -1);
    bool settled = false;

    while(!settled)
    {
        settled = true;
        const int share = sharing > 0 ? available / sharing : 0;

        for(std::size_t c = 0; c < columns.size(); c++)
        {
            if(columns[c].elide && target[c] < 0 && cells[c] > share)
            {
                target[c] = cells[c];
                available -= cells[c];
                sharing--;
                settled = false;
            }
        }

        if(settled)
        {
            for(std::size_t c = 0; c < columns.size(); c++)
            {
                if(columns[c].elide && target[c] < 0)
                    target[c] = share;
            }
        }
    }

    return target;
}

void SheetTable::elideHeading(std::size_t column, int target, const QFontMetrics& metrics)
{
    QLabel* label = headings[column];
    const QString whole = columns[column].heading;

    // Measured as the layout measures it, by the label's own size and not by
    // the font's advance, which it can exceed on Windows. So the name is
    // shortened, a pixel at a time, until the label fits.
    QString shown = whole;
    label->setText(shown);

    for(int room = target - 2 * cellPaddingX; label->sizeHint().width() > target && room >= 0;
        room--)
    {
        shown = metrics.elidedText(whole, Qt::ElideRight, room);
        label->setText(shown);
    }

    label->setToolTip(shown == whole ? QString() : whole);
}

void SheetTable::fitHeadingsTo(int width)
{
    if(std::ranges::none_of(columns, &Column::elide))
        return;

    const std::vector<int> target = sharedWidths(cellWidths(), width);
    const QFontMetrics metrics(headingFont());

    for(std::size_t c = 0; c < columns.size(); c++)
    {
        if(columns[c].elide)
            elideHeading(c, target[c], metrics);
    }

    // The sheet hears of the new width now, not when this table's own layout next
    // runs: until then the layout it sits in answers with the width it had.
    updateGeometry();
}

QLabel* SheetTable::cell(int row, int column) const
{
    if(row < 0 || row >= rowCount() || column < 0)
        return nullptr;

    const std::vector<QLabel*>& cells = rows[static_cast<std::size_t>(row)];

    if(std::cmp_greater_equal(column, cells.size()))
        return nullptr;

    return cells[static_cast<std::size_t>(column)];
}

std::vector<SheetTable::Mark> SheetTable::marks(int row, int column) const
{
    const CellLabel* label = dynamic_cast<const CellLabel*>(cell(row, column));
    return label ? label->marks() : std::vector<Mark>{};
}

QString SheetTable::words(int row, int column) const
{
    const QLabel* label = cell(row, column);

    if(label == nullptr)
        return QString();

    const CellLabel* parts = dynamic_cast<const CellLabel*>(label);

    if(parts == nullptr)
        return label->text();

    QStringList marks;

    for(const Mark& mark : parts->marks())
        marks << mark.text;

    const QString rest = parts->lead() + label->text() + parts->tail();
    return marks.isEmpty() ? rest : marks.join(QLatin1Char(' ')) + QLatin1Char(' ') + rest;
}

QLabel* SheetTable::heading(int column) const
{
    if(column < 0 || std::cmp_greater_equal(column, headings.size()))
        return nullptr;

    return headings[static_cast<std::size_t>(column)];
}

void SheetTable::setColours(const Theme::TablePalette& palette)
{
    colours = palette;

    for(QLabel* heading : headings)
        setTextColour(heading, colours.muted);

    for(std::size_t r = 0; r < rows.size(); r++)
    {
        for(std::size_t c = 0; c < rows[r].size(); c++)
        {
            colour(rows[r][c], tones[r][c]);

            if(CellLabel* parts = dynamic_cast<CellLabel*>(rows[r][c]))
                parts->setColours(colours);
        }
    }

    update();
}

QLabel* SheetTable::addLabel(const QString& text, int row, int column, bool heading)
{
    // A heading is a plain label; a cell may carry words and marks round its text.
    QLabel* label = heading ? new QLabel(text, this) : new CellLabel(text, this);

    // Plain, because a cell holds a player's name as they typed it, and Qt's
    // AutoText would read "<b>Dan</b>" as markup. A sheet that wants rich text asks
    // for it on its own label.
    label->setTextFormat(Qt::PlainText);

    const Qt::Alignment across = columns[static_cast<std::size_t>(column)].alignment
                               & Qt::AlignHorizontal_Mask;

    label->setAlignment(across | Qt::AlignVCenter);

    // The cell's padding, and the rule under it, which is part of its box.
    const int paddingY = heading ? headingPaddingY : cellPaddingY;
    label->setContentsMargins(cellPaddingX, paddingY, cellPaddingX, paddingY + ruleDepth);

    if(heading)
    {
        label->setFont(headingFont());
        setTextColour(label, colours.muted);
    }

    grid->addWidget(label, row, column);

    // Shown now, not on the event loop's next turn, which is when Qt shows a child
    // added to a shown parent: until then the layout counts it as nothing, and a
    // sheet filled while open would lose its scroll position.
    label->show();
    return label;
}

void SheetTable::colour(QLabel* label, Tone tone) const
{
    setTextColour(label, toneColour(tone, colours));
}

void SheetTable::paintEvent(QPaintEvent*)
{
    if(columns.empty())
        return;

    QPainter painter(this);

    // A rule along the foot of every row, across the whole table: brighter under the
    // headings than under the rows.
    const int last = static_cast<int>(rows.size());

    for(int row = 0; row <= last; row++)
    {
        const QRect cell = grid->cellRect(row, 0);

        if(!cell.isValid())
            continue;

        painter.fillRect(QRect(0, cell.bottom() + 1 - ruleDepth, width(), ruleDepth),
                         row == 0 ? colours.sheetHeadRule : colours.sheetRowRule);
    }
}

// ---- Overlay ----

Overlay::Overlay(QWidget* parent) : QWidget(parent)
{
    // The sheet's body scrolls when the page is too short for it, as the mock-up's
    // .sheet does past its max-height. Transparent and frameless: the panel round it
    // is this widget's to paint. Never a Tab stop: Tab moves between its controls.
    scroll = new QScrollArea(this);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    scroll->setWidgetResizable(true);
    scroll->setFocusPolicy(Qt::NoFocus);
    scroll->setAutoFillBackground(false);
    scroll->viewport()->setAutoFillBackground(false);

    plaque = new QWidget;

    column = new QVBoxLayout(plaque);
    column->setContentsMargins(sheet::border + sheet::paddingX, sheet::border + sheet::paddingTop,
                               sheet::border + sheet::paddingX,
                               sheet::border + sheet::paddingBottom);
    column->setSpacing(0);

    scroll->setWidget(plaque);

    // QScrollArea::setWidget() turns the widget's background on. The panel behind
    // it is painted here, so it goes off again.
    plaque->setAutoFillBackground(false);

    // Its content growing or shrinking resizes the sheet.
    plaque->installEventFilter(this);

    // Hidden or shown, so that it always opens at the page's size.
    if(parent)
    {
        setGeometry(parent->rect());
        parent->installEventFilter(this);
    }

    setTheme(palette);
}

void Overlay::setTheme(const Theme& theme)
{
    palette = theme;

    const Theme::TablePalette& table = palette.table;

    setPalette(sheet::paletteFor(QWidget::palette(), table));

    // And everything this draws itself, again in the new colours.
    for(QLabel* label : findChildren<QLabel*>())
    {
        const QVariant role = label->property(roleProperty);

        if(role.isValid())
            setTextColour(label, sheet::colourFor(static_cast<sheet::Role>(role.toInt()), table));
    }

    for(SheetButton* button : findChildren<SheetButton*>())
        button->setColours(table);

    for(SheetTable* sheetTable : findChildren<SheetTable*>())
        sheetTable->setColours(palette.table);

    for(SheetSwitch* choice : findChildren<SheetSwitch*>())
        choice->setColours(palette.table);

    themeChanged();
    update();
}

void Overlay::dress(QLabel* label, sheet::Role role)
{
    label->setProperty(roleProperty, static_cast<int>(role));
    label->setFont(sheet::fontFor(role));
    label->setWordWrap(true);

    // A sheet's heading and its notes are centred, as its buttons are. The rules'
    // list and the settings' row names keep to the left, as a list and a form do.
    if(role == sheet::Role::Title || role == sheet::Role::Meta || role == sheet::Role::Note)
        label->setAlignment(Qt::AlignCenter);

    // Plain text, unless the line has asked for rich text itself and escapes what
    // it puts in. A QLabel's default AutoText reads anything with a tag on its
    // first line as markup, and the sheets' lines carry player names.
    if(label->textFormat() == Qt::AutoText)
        label->setTextFormat(Qt::PlainText);

    setTextColour(label, sheet::colourFor(role, palette.table));
}

QHBoxLayout* Overlay::addActions(std::initializer_list<SheetButton*> buttons)
{
    column->addSpacing(actionsAbove);

    QHBoxLayout* actions = new QHBoxLayout;
    actions->setSpacing(actionGap);
    actions->addStretch(1);

    for(SheetButton* button : buttons)
    {
        button->setColours(palette.table);
        actions->addWidget(button);
    }

    actions->addStretch(1);

    column->addLayout(actions);

    return actions;
}

QRect Overlay::sheetRect() const
{
    return scroll->geometry();
}

int Overlay::preferredWidth() const
{
    // Room for the scroll bar on top of the content, or a sheet exactly as wide as
    // its content loses a strip on the right when its body scrolls.
    const int bar = bodyScrolls ? scroll->verticalScrollBar()->sizeHint().width() : 0;

    return std::min(sheet::width, naturalWidth(column) + bar);
}

int Overlay::sheetWidth() const
{
    return std::min(preferredWidth(), std::max(0, width() - 2 * sheet::pageMargin));
}

int Overlay::contentWidth() const
{
    constexpr int padding = 2 * (sheet::border + sheet::paddingX);

    // As Qt has laid the body out, once it shows: how wide the scroll bar is, is the
    // style's to say, and on macOS it floats over the body and takes nothing.
    if(scroll->isVisible())
        return std::max(0, scroll->viewport()->width() - padding);

    // Hidden, by the bar's own width. showEvent() places the sheet again, and
    // measures it then.
    const int bar = bodyScrolls ? scroll->verticalScrollBar()->sizeHint().width() : 0;

    return std::max(0, sheetWidth() - padding - bar);
}

void Overlay::placeSheet()
{
    // Every layout in the sheet forgets what it measured, the nested ones included:
    // a box layout keeps the height it last worked out for a width, and a row
    // measured while empty would go on answering with that height.
    invalidateLayouts(column);

    const auto heightAt = [this](int across)
    {
        const int wanted = plaque->hasHeightForWidth() ? plaque->heightForWidth(across) : -1;
        return wanted > 0 ? wanted : plaque->sizeHint().height();
    };

    const int room = std::max(0, height() - 2 * sheet::pageMargin);

    // Whether the body scrolls is decided here, not left to the scroll area, so the
    // bar Qt shows and contentWidth() always agree. Measured without the bar: a
    // sheet widened by the bar gives its content the same room, so it still scrolls.
    bodyScrolls = false;
    int across = sheetWidth();
    const int wanted = heightAt(across);

    if(wanted > room)
    {
        bodyScrolls = true;
        across = sheetWidth();
    }

    const int down = std::min(wanted, room);

    const Qt::ScrollBarPolicy bar = bodyScrolls ? Qt::ScrollBarAlwaysOn : Qt::ScrollBarAlwaysOff;

    if(scroll->verticalScrollBarPolicy() != bar)
        scroll->setVerticalScrollBarPolicy(bar);

    scroll->setGeometry((width() - across) / 2, (height() - down) / 2, across, down);

    // Refitting changes the content, which places the sheet again - at the same
    // width, so this does not come round twice.
    if(const int now = contentWidth(); now != reportedWidth)
    {
        reportedWidth = now;
        contentWidthChanged();
    }

    update();
}

void Overlay::reveal(QWidget* widget)
{
    // Laid out first. A sheet just shown has posted its layout, not run it, so its
    // widgets are still where they were last placed - nowhere, the first time -
    // and there would be nothing to scroll to.
    column->activate();

    scroll->ensureWidgetVisible(widget);
}

void Overlay::keepFootInView()
{
    QScrollBar* bar = scroll->verticalScrollBar();

    connect(bar, &QScrollBar::valueChanged, this,
            [this, bar](int value) { atFoot = value >= bar->maximum(); });

    // Qt keeps the value as the range grows, so a reader at the foot would
    // stay where they were while the new rows went out of view below.
    connect(bar, &QScrollBar::rangeChanged, this, [this, bar](int, int maximum)
    {
        if(atFoot)
            bar->setValue(maximum);
    });
}

bool Overlay::focusNextInside(bool next)
{
    // The controls a Tab can stop on, in the window's own Tab order: the chain
    // is a loop through the whole window, so it comes back round to this.
    QList<QWidget*> stops;

    for(QWidget* widget = nextInFocusChain(); widget != this; widget = widget->nextInFocusChain())
    {
        if(isAncestorOf(widget) && widget->isVisible() && widget->isEnabled()
           && (widget->focusPolicy() & Qt::TabFocus) == Qt::TabFocus)
        {
            stops.append(widget);
        }
    }

    if(stops.isEmpty())
        return false;

    // window()->focusWidget() rather than QApplication::focusWidget(), which is
    // null whenever the window is not the active one.
    const qsizetype at = stops.indexOf(window()->focusWidget());
    const qsizetype count = stops.size();

    qsizetype to = next ? 0 : count - 1;

    if(at >= 0)
        to = (at + (next ? 1 : count - 1)) % count;

    // A Tab that lands where the keyboard already is, on a sheet with one button,
    // still shows it: Qt sends no focus event to the widget that has it, so focus is
    // let go and taken again.
    if(stops[to]->hasFocus())
        stops[to]->clearFocus();

    stops[to]->setFocus(next ? Qt::TabFocusReason : Qt::BacktabFocusReason);

    // Into view, when the sheet's body scrolls.
    scroll->ensureWidgetVisible(stops[to]);

    return true;
}

void Overlay::paintEvent(QPaintEvent* event)
{
    QPainter painter(this);
    painter.fillRect(rect(), palette.table.scrim);

    // The panel round the sheet, with its drop shadow, at the pixels it lands on.
    const QRect frame = scroll->geometry();
    const panel::Picture made = chrome.picture(QSizeF(frame.size()), palette.table,
                                               panel::State::Plain, devicePixelRatioF());

    if(!made.pixmap.isNull())
        painter.drawPixmap(devicepixels::snapped(painter, QPointF(frame.topLeft()) + made.offset),
                           made.pixmap);

    QWidget::paintEvent(event);
}

void Overlay::resizeEvent(QResizeEvent* event)
{
    QWidget::resizeEvent(event);
    placeSheet();
}

void Overlay::showEvent(QShowEvent* event)
{
    QWidget::showEvent(event);

    // Measured again now that it shows: a layout counts a widget that has never been
    // shown as nothing, so a sheet filled while hidden measures too short, and one
    // opened at its foot would scroll by the wrong size.
    placeSheet();
}

void Overlay::mousePressEvent(QMouseEvent* event)
{
    event->accept();
}

bool Overlay::eventFilter(QObject* watched, QEvent* event)
{
    if(watched == parentWidget() && event->type() == QEvent::Resize)
        setGeometry(parentWidget()->rect());

    // The sheet's words or rows changed, so its height may have. Once is enough:
    // placeSheet() posts the body another layout request, and left in the queue it
    // would come round to here again, on every turn of the event loop.
    if(watched == plaque && event->type() == QEvent::LayoutRequest)
    {
        placeSheet();
        QCoreApplication::removePostedEvents(plaque, QEvent::LayoutRequest);
    }

    return QWidget::eventFilter(watched, event);
}
