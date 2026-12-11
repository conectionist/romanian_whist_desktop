#ifndef OVERLAY_H
#define OVERLAY_H

#include "paint/Panel.h"
#include "paint/Theme.h"
#include "ui/LitButton.h"

#include <QColor>
#include <QFont>
#include <QPalette>
#include <QSize>
#include <QString>
#include <QWidget>

#include <initializer_list>
#include <vector>

QT_BEGIN_NAMESPACE
class QFontMetrics;
class QGridLayout;
class QHBoxLayout;
class QLabel;
class QScrollArea;
class QVBoxLayout;
QT_END_NAMESPACE

// The sheets' look: page.html's .scrim and .sheet, a dim over the page and on it a
// panel at most 720 wide. In device-independent pixels, not table units: a sheet is read,
// so it keeps its size, and in a small window its body scrolls.
namespace sheet
{

// .sheet: at most 720 wide, its border included; never closer than 16 to the page's edges.
inline constexpr int width = 720;
inline constexpr int pageMargin = 16;

// .sheet's padding, inside a border of 1.
inline constexpr int border = 1;
inline constexpr int paddingTop = 26;
inline constexpr int paddingX = 30;
inline constexpr int paddingBottom = 24;

// What a full-width sheet has across inside its border and padding: 658.
inline constexpr int contentWidth = width - 2 * (border + paddingX);

// What a line of a sheet is, which says how it is set (page.html):
enum class Role
{
    // h2: Marcellus 32, cream.
    Title,

    // .meta: the muted line under a title, 17.
    Meta,

    // The sheet's own words - the rules - 17, cream.
    Body,

    // .note: 15, muted.
    Note,

    // .label: 13, bold, in spaced capitals, muted.
    Label
};

QFont fontFor(Role role);
QColor colourFor(Role role, const Theme::TablePalette& palette);

// `scheme` in the panel's colours, for what Qt's style draws on a sheet or the New Game
// dialog: sliders, boxes, fields and scroll bars. Through the palette and not a
// stylesheet, so that the colours still come from Theme.
QPalette paletteFor(QPalette scheme, const Theme::TablePalette& table);

// A whole number as a sheet's table writes it: a negative one with the minus sign
// U+2212, as wide as a digit in tabular figures, not QString::number()'s narrower
// hyphen. No plus: a sign that carries meaning is the caller's to add.
QString number(int value);

} // namespace sheet

// .sheet .actions button: Marcellus 19 on the buttons' green, rounded 8, or, quiet,
// with no fill. Lit, its border and label are gold-bright. A painted QPushButton,
// so it keeps the click, Enter and Space, the default, and its name for the tests.
class SheetButton : public LitButton
{
    Q_OBJECT

public:
    enum class Kind
    {
        // The green one: what the sheet is for. Rightmost, as the mock-up's last.
        Primary,

        Quiet
    };

    SheetButton(const QString& text, Kind kind, QWidget* parent = nullptr);

    [[nodiscard]] Kind kind() const { return buttonKind; }
    void setKind(Kind kind);

    void setColours(const Theme::TablePalette& palette);

    // Its padding `scale` times larger, and its words `words` times that, for the New
    // Game dialog.
    void setScale(qreal scale, qreal words = 1.0);

    [[nodiscard]] QSize sizeHint() const override;
    [[nodiscard]] QSize minimumSizeHint() const override;

protected:
    void paintEvent(QPaintEvent* event) override;

private:
    [[nodiscard]] QFont labelFont() const;

    Kind buttonKind;
    Theme::TablePalette colours;
    qreal scale = 1.0;
    qreal wordScale = 1.0;
};

// .sheet table: headings in small spaced capitals over a faint gold rule, rows of
// 18-pixel figures, each over a fainter rule. Labels in a grid, so a test reads a
// cell's text as a player does; the rules are painted under them.
class SheetTable : public QWidget
{
    Q_OBJECT

public:
    struct Column
    {
        QString heading;
        Qt::Alignment alignment = Qt::AlignRight;

        // A heading that may be shortened, with an ellipsis, to fit the table into
        // a width: a player's name over a column of numbers (fitHeadingsTo()).
        bool elide = false;

        // At most this wide: a longer cell is shortened with an ellipsis and keeps
        // its whole text as a tooltip, and the column takes none of the table's
        // spare room. At 0, no limit, and it shares that room with the others.
        int widest = 0;
    };

    // A cell's colour: the text's own, or a score's, green for a gain and red for a
    // loss, which reinforces the sign and does not replace it, or the muted of a
    // line that says there is nothing to show.
    enum class Tone
    {
        Plain,
        Good,
        Bad,
        Muted
    };

    // A figure at a cell's left edge, in its tone; a struck one has a red line
    // through it, as the history crosses out a missed bid.
    struct Mark
    {
        QString text;
        Tone tone = Tone::Plain;
        bool struck = false;
    };

    // Given its first few parts, { text, tone, strong }, a cell takes the defaults
    // for the rest. Every part after the text has an initializer, which keeps
    // -Wmissing-field-initializers quiet.
    struct Cell
    {
        QString text;
        Tone tone = Tone::Plain;

        // Bold: your own row, or a winner's.
        bool strong = false;

        // Words before and after the text, in its font but always in the plain
        // colour: the round sheet's "34 +6 → 40", where only the score is toned.
        QString lead{};
        QString tail{};

        // Figures against the cell's left edge, the text keeping to its own
        // alignment: the history's bid and taken, with the score at the right.
        std::vector<Mark> marks{};
    };

    explicit SheetTable(QWidget* parent = nullptr);

    // The columns and their headings. Empties the table.
    void setColumns(std::vector<Column> given);

    void addRow(const std::vector<Cell>& cells);

    // One line across every column, muted, in .note's 15: the mock-up's
    // `colspan` row that says a table has nothing in it yet. Counted as a row,
    // whose one cell is in column 0.
    void addNote(const QString& text);

    // Every row but the headings.
    void clearRows();

    // Shortens the headings that may be, so the table fits `width` if its cells do:
    // an elided column takes an even share of what the others leave, or its cells'
    // width if wider. The whole text stays as a tooltip. Run after the rows are in.
    void fitHeadingsTo(int width);

    // How wide the table would be with all the room it wants: every heading whole.
    [[nodiscard]] int naturalWidth() const;

    // The rows added since the last clear, not counting the headings; and one
    // row's cell, 0 being the first row under them. Read by the sheets' tests.
    [[nodiscard]] int rowCount() const { return static_cast<int>(rows.size()); }
    [[nodiscard]] QLabel* cell(int row, int column) const;

    // A cell's marks, none for a cell without; and a column's heading. Read by tests.
    [[nodiscard]] std::vector<Mark> marks(int row, int column) const;

    // A cell's words as they read, its lead and tail included. Read by tests.
    [[nodiscard]] QString words(int row, int column) const;
    [[nodiscard]] QLabel* heading(int column) const;

    void setColours(const Theme::TablePalette& palette);

protected:
    void paintEvent(QPaintEvent* event) override;

private:
    QLabel* addLabel(const QString& text, int row, int column, bool heading);

    // Makes every marked cell in `column` room for a text `width` wide, if that is
    // wider than it has.
    void widenSlot(std::size_t column, qreal width);
    void colour(QLabel* label, Tone tone) const;

    // Each column's widest cell, a note row left out.
    [[nodiscard]] std::vector<int> cellWidths() const;

    // The width each eliding column's heading may take within `width`, given the
    // columns' `cells`; -1 for a column that may not elide.
    [[nodiscard]] std::vector<int> sharedWidths(const std::vector<int>& cells, int width) const;

    // Shortens a column's heading until it fits `target`, and keeps the whole text as
    // its tooltip if it had to.
    void elideHeading(std::size_t column, int target, const QFontMetrics& metrics);

    QGridLayout* grid = nullptr;
    std::vector<Column> columns;
    std::vector<QLabel*> headings;
    std::vector<std::vector<QLabel*>> rows;
    std::vector<std::vector<Tone>> tones;

    // Each column's widest text after marks, which every marked cell in it makes
    // room for.
    std::vector<qreal> slotWidths;
    Theme::TablePalette colours;
};

// What every sheet over the page is. A child widget and not a modal QDialog, which
// would disable the window's close button. It follows its parent's resizes, so it
// always covers the page, and Tab stays inside it (focusNextInside()).
class Overlay : public QWidget
{
    Q_OBJECT

public:
    // `parent` is the page stack, which this covers from now on.
    explicit Overlay(QWidget* parent);

    // The table's palette, which the sheets are drawn in: their words, their
    // buttons, and through a dark QPalette the controls Qt's style draws on them.
    void setTheme(const Theme& theme);

    // Puts the keyboard on the button this sheet leads with, so Enter takes it.
    // Called by the window after it shows the sheet, not from showEvent(): focus
    // taken during a show is easy to lose to whatever is shown next.
    virtual void focusDefault() = 0;

    // Moves the keyboard to the next (or previous) control inside this sheet, wrapping
    // round at either end, and scrolls it into view. From outside the sheet it lands
    // on the first (or last). False when the sheet has nothing to stop on.
    bool focusNextInside(bool next);

    // The sheet's own rect - its panel, border included - in this widget.
    [[nodiscard]] QRect sheetRect() const;

protected:
    // The sheet's content, top to bottom, inside its padding; and the widget it
    // is laid on.
    [[nodiscard]] QWidget* panel() const { return plaque; }
    [[nodiscard]] QVBoxLayout* panelLayout() const { return column; }

    [[nodiscard]] const Theme& theme() const { return palette; }

    // Sets `label` as a line of `role`: its font, colour and wrapping. Kept, so a new
    // theme sets it again. Plain text, unless the label is already rich text: player
    // names must read as typed.
    void dress(QLabel* label, sheet::Role role);

    // The sheet's buttons, centred at the bottom, 12 apart and 20 below what is
    // above them, in the order given: the primary one last. Returns their row, for
    // a sheet whose primary button changes (GameOverPanel's failure face).
    QHBoxLayout* addActions(std::initializer_list<SheetButton*> buttons);

    // Sizes the sheet to what it now holds, and centres it: called when its
    // content changes. No wider than preferredWidth() or the page less its
    // margins, and no taller than the page - past that, its body scrolls.
    void placeSheet();

    // How wide the sheet is, its border included, on a page with room for it: as
    // wide as its widest line, table or row of buttons, and the scroll bar when the
    // body scrolls, and no wider than 720. placeSheet() still keeps it on the page.
    [[nodiscard]] int preferredWidth() const;

    // What the sheet's content has across, inside its border and padding: 658 at
    // full width, less on a narrow page, and less the scroll bar when the body
    // scrolls.
    [[nodiscard]] int contentWidth() const;

    // Called by placeSheet() when contentWidth() has changed: the page narrowed or
    // widened, or the body began or stopped scrolling. A sheet that fits its
    // content to the width - the history's headings - fits it again here.
    virtual void contentWidthChanged() {}

    // Called by setTheme() once the sheet's own words and buttons are recoloured,
    // for what a sheet colours itself.
    virtual void themeChanged() {}

    // Scrolls the sheet's body until `widget`, inside it, is in view: nothing,
    // when the whole sheet fits the page.
    void reveal(QWidget* widget);

    // Keeps the reader's place as the body grows, for a sheet whose rows arrive
    // while it is open: at the foot it stays there, and scrolled up it stays put.
    // Call it once: every call adds connections.
    void keepFootInView();

    // The dim, then the panel round the sheet.
    void paintEvent(QPaintEvent* event) override;

    void resizeEvent(QResizeEvent* event) override;
    void showEvent(QShowEvent* event) override;

    // Accepted, so a press on the dim does not reach the window. It would not reach
    // the table either way: an ignored press goes to the parent, not to the widgets
    // underneath.
    void mousePressEvent(QMouseEvent* event) override;

    // The parent's resizes, which this follows, and the sheet's content changing
    // size.
    bool eventFilter(QObject* watched, QEvent* event) override;

private:
    // The sheet's width, its border included: preferredWidth(), or the page less
    // its margins.
    [[nodiscard]] int sheetWidth() const;

    Theme palette = Theme::dark();

    QScrollArea* scroll = nullptr;
    QWidget* plaque = nullptr;
    QVBoxLayout* column = nullptr;

    // Whether the body scrolls, as placeSheet() last decided; and the content width
    // it last reported to contentWidthChanged().
    bool bodyScrolls = false;
    int reportedWidth = -1;

    // Whether the body was last left at its foot - or does not scroll at all
    // (keepFootInView()).
    bool atFoot = true;

    // The panel's picture, with its drop shadow: the overlay repaints with every
    // frame of the table under a sheet that does not hold the game, and the two
    // blurred shadows are too dear to paint each time.
    mutable panel::Cache chrome;
};

#endif
