#ifndef SCOREBOARD_ITEM_H
#define SCOREBOARD_ITEM_H

#include "core/GameSnapshot.h"
#include "paint/CardRenderer.h"
#include "paint/Panel.h"
#include "paint/PictureMemo.h"
#include "paint/TextRuns.h"
#include "paint/Theme.h"

#include <romanian_whist/Card.h>

#include <QCoreApplication>
#include <QGraphicsObject>
#include <QSizeF>
#include <QString>

#include <cstddef>
#include <vector>

// The scoreboard, pinned to the window's top-right corner: the round, the bids
// against the tricks, a row per seat in bid order, and the trump. Its words come
// from free functions that need no scene. Never animated.
namespace scoreboard
{

// page.html's .score is 236 wide in its own units, drawn at tablespace::hudScale
// times the table's. Here it is the widest the panel grows: it is as wide as its
// columns, and names that would take it past this are elided.
inline constexpr qreal mockupWidth = 236.0;

// The first two lines: "Round 11 of 30", then "6 cards dealt · Normal".
struct Header
{
    QString round;
    QString dealt;
    QString roundType;

    // Forehead and Hidden are named in gold-bright (infostrip::isCalledOut()).
    bool calledOut = false;

    bool operator==(const Header&) const = default;
};

Header headerFor(const GameSnapshot& snapshot);

// "6 cards dealt", or "1 card dealt". Its own pair of strings rather than
// infostrip::cardsText() and a word after it: a translation may need the word
// anywhere.
QString dealtText(unsigned int trickCount);

// How the bids stand against the tricks, with the number that matters in bold:
// "Bids so far: 3 of 6 tricks" while anyone has still to bid, then "Bids total 7
// for 6 tricks: over by 1", or "… under by 1".
textruns::Line tensionFor(const GameSnapshot& snapshot);

// A seat's run of exact bids, or of misses: RULES.md pays the fifth either way.
enum class Streak
{
    None,
    Winning,
    Losing
};

// One row, already spelled. The item places these and colours them; every
// decision about what a cell says is made here, where it can be tested without a
// window.
struct Row
{
    QString name;

    // A dash, not a zero, until this seat has bid: read without hasBet, every seat
    // would show a bid of nothing, exactly on target, for the whole of the bidding.
    QString bid;

    // A dash while the round is being bid: nobody has taken a trick, and a column
    // of zeros reads as a result.
    QString taken;

    // The engine's total, never the round added to it: inside onRoundScored() the
    // total does not include the round yet.
    QString points;

    // The run: "W2" for two exact bids running, "L3" for three misses, empty for
    // neither. The letter says which, and the colour reinforces it.
    QString run;
    Streak streak = Streak::None;

    // Whether this seat is the one being asked to move: drawn gold-bright, with a
    // "▸" before the name. snapshot.activeSeat and nothing else, as the turn ring
    // round its panel is.
    bool turn = false;

    bool operator==(const Row&) const = default;
};

// One row per seat, in bid order (SeatView::bidOrder): who bids first this round
// is the top row. A seat whose order is not known yet sorts by its seat number.
std::vector<Row> rowsFor(const GameSnapshot& snapshot);

// The column headings, in the order they are drawn. Drawn in capitals, which is
// the font's doing, so a translation is written as a word rather than shouted.
QString headingPlayer();
QString headingBid();
QString headingTaken();
QString headingPoints();
QString headingRun();

// The trump: its card alone, or in a round with no trump, no card and "None this
// round". Unlike the mock-up, the suit is not named under the card: the card is a
// hand card's size, and its face says its suit.
struct Trump
{
    bool hasCard = false;
    romanian_whist::Card card{};
    QString name;

    bool operator==(const Trump&) const = default;
};

Trump trumpFor(const GameSnapshot& snapshot);

// Everything the panel's picture shows, worked out once per snapshot. The picture
// is composed again only when this changes, so whatever is drawn has to be in here.
struct Shown
{
    Header header;
    textruns::Line tension;
    std::vector<Row> rows;
    Trump trump;

    bool operator==(const Shown&) const = default;
};

Shown shownFor(const GameSnapshot& snapshot);

// The table's columns: each as wide as its widest content, with a gap before each
// number column, measured so they do not shift as the turn and the scores move.
// Never narrower than the bid tension line. Past 236 wide, the names are elided.
struct Columns
{
    qreal player = 0.0;
    qreal bid = 0.0;
    qreal taken = 0.0;
    qreal points = 0.0;
    qreal run = 0.0;

    [[nodiscard]] qreal sum() const { return player + bid + taken + points + run; }

    bool operator==(const Columns&) const = default;
};

Columns columnsFor(const std::vector<Row>& rows);

// The panel's size in its own units, for what it shows: the content's width and
// the height its lines stack to, with its border and padding. `cards` is what
// knows how tall the trump card is.
QSizeF sizeFor(const Shown& shown, const CardRenderer& cards);

} // namespace scoreboard

class ScoreboardItem : public QGraphicsObject
{
    Q_OBJECT

public:
    // `cards` draws the trump and `panels` is the corner panels' chrome cache, both
    // TableScene's and gone before it deletes its items: a destructor here must not
    // use them. A null `panels` gives the item one of its own.
    ScoreboardItem(const CardRenderer* cards, panel::Cache* panels,
                   QGraphicsItem* parent = nullptr);

    // Everything this draws, from one snapshot. Composed again only when what it
    // shows changes: most of a game's snapshots change none of it.
    void setSnapshot(const GameSnapshot& snapshot, const Theme& newTheme);

    // What the panel shows: read-only and for tests.
    [[nodiscard]] const scoreboard::Shown& shown() const { return showing; }

    // The panel's size in its own units, its top-left at the item's origin. The
    // scene draws the item at tablespace::hudScale.
    [[nodiscard]] QSizeF size() const { return panelSize; }

    [[nodiscard]] QRectF boundingRect() const override;

    // The panel as drawn, which is what takes the mouse: a press on the scoreboard
    // never reaches what is under it.
    [[nodiscard]] QPainterPath shape() const override;

    void paint(QPainter* painter, const QStyleOptionGraphicsItem* option, QWidget* widget) override;

    // How many times the panel has been composed: read-only and for tests, as
    // SeatItem::compositions() is.
    [[nodiscard]] std::size_t compositions() const { return memo.compositions(); }

protected:
    void mousePressEvent(QGraphicsSceneMouseEvent* event) override;

private:
    [[nodiscard]] const panel::Picture& picture(qreal ratio) const;

    void paintContent(QPainter& painter, qreal ratio) const;

    const CardRenderer* cards;

    mutable panel::Cache ownPanels;
    panel::Cache* panels;

    Theme theme = Theme::dark();
    scoreboard::Shown showing;
    QSizeF panelSize;

    // columnsFor()'s for `showing`, worked out once when it changed and painted
    // from, rather than measured again on every composition.
    scoreboard::Columns columns;

    mutable PictureMemo memo;
};

#endif
