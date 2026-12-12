#ifndef ROUND_PANEL_ITEM_H
#define ROUND_PANEL_ITEM_H

#include "core/GameSnapshot.h"
#include "paint/Panel.h"
#include "paint/PictureMemo.h"
#include "paint/TextRuns.h"
#include "paint/Theme.h"

#include <QGraphicsObject>
#include <QRectF>
#include <QSizeF>
#include <QString>

#include <cstddef>

// The round panel, pinned to the window's top-right corner: the round, the cards
// dealt and the round type, and the bids against the tricks. Its words come from
// free functions that need no scene. Never animated.
namespace roundpanel
{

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

// Everything the panel's picture shows, worked out once per snapshot. The picture
// is composed again only when this changes, so whatever is drawn has to be in here.
struct Shown
{
    Header header;
    textruns::Line tension;

    bool operator==(const Shown&) const = default;
};

Shown shownFor(const GameSnapshot& snapshot);

// The panel's size in its own units, its border and padding included. As wide as
// the bid line at its widest, so it keeps its size as the bids come in, or as the
// first two lines where they are wider.
QSizeF sizeFor(const Shown& shown);

} // namespace roundpanel

class RoundPanelItem : public QGraphicsObject
{
    Q_OBJECT

public:
    // `panels` is the corner panels' chrome cache, TableScene's and gone before it
    // deletes its items: a destructor here must not use it. A null `panels` gives
    // the item one of its own.
    explicit RoundPanelItem(panel::Cache* panels, QGraphicsItem* parent = nullptr);

    // Everything this draws, from one snapshot. Composed again only when what it
    // shows changes: most of a game's snapshots change none of it.
    void setSnapshot(const GameSnapshot& snapshot, const Theme& newTheme);

    // What the panel shows: read-only and for tests.
    [[nodiscard]] const roundpanel::Shown& shown() const { return showing; }

    // The panel's size in its own units, its top-left at the item's origin.
    [[nodiscard]] QSizeF size() const { return panelSize; }

    // Where "6 cards dealt" stands on the second line, in the same units: those words alone,
    // not the round type after them. Empty while the panel shows nothing.
    [[nodiscard]] QRectF dealtRect() const;

    [[nodiscard]] QRectF boundingRect() const override;

    // The panel as drawn, which is what takes the mouse: a press on it never
    // reaches what is under it.
    [[nodiscard]] QPainterPath shape() const override;

    void paint(QPainter* painter, const QStyleOptionGraphicsItem* option, QWidget* widget) override;

    // How many times the panel has been composed: read-only and for tests, as
    // SeatItem::compositions() is.
    [[nodiscard]] std::size_t compositions() const { return memo.compositions(); }

protected:
    void mousePressEvent(QGraphicsSceneMouseEvent* event) override;

private:
    [[nodiscard]] const panel::Picture& picture(qreal ratio, bool frozen = false) const;

    mutable panel::Cache ownPanels;
    panel::Cache* panels;

    Theme theme = Theme::dark();
    roundpanel::Shown showing;
    QSizeF panelSize;

    mutable PictureMemo memo;
};

#endif
