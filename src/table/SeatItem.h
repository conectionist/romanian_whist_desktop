#ifndef SEAT_ITEM_H
#define SEAT_ITEM_H

#include "core/GameSnapshot.h"
#include "paint/Panel.h"
#include "paint/PictureMemo.h"
#include "paint/Theme.h"

#include <QGraphicsObject>
#include <QRectF>
#include <QSizeF>
#include <QString>

#include <cstddef>
#include <string>

// One seat's name panel: a portrait, the name, the Taken/Bid pill and the turn
// ring. The ring follows snapshot.activeSeat and nothing else: never count it
// forward from the leader. The layout and the two lines' words are free functions.
namespace seatitem
{

// The two lines' type sizes in table units: .name is Marcellus 25 and .pill
// Alegreya Sans 19. Here rather than private because tablespace::minimumScale is
// chosen to keep the name readable, and a test holds the two together.
inline constexpr int nameSize = 25;
inline constexpr int pillSize = 19;

// page.html's .plaque, in table units, centred on the item's origin.
struct Layout
{
    // The panel's border box.
    QRectF panel;

    // The portrait's box, its 1-unit gold border included.
    QRectF portrait;

    // The column the name and the pill share: from 12 past the portrait to the
    // panel's right padding. The name is elided against this width.
    QRectF text;
};

// The panel's border box for a panel of `size`, centred on the item's origin.
QRectF panelRect(QSizeF size);

// No card on the panel: a Forehead round's card is face up in the seat's rack
// (RackItem), so the panel is the same in every round.
Layout layoutFor(QSizeF panel);

// The portrait's picture, inside its gold border: 86 x 98 table units. What
// Theme::avatar() is asked for at, so the Card art window can show it at the size
// the table does.
QSizeF portraitPicture();

// The pill: three states once the bidding is over and a neutral one before.
// `Neutral` covers "No bid yet", "Bidding…" and a bid made while others are still
// bidding: nobody has taken a trick yet, so there is no target to be on.
enum class Pill
{
    Neutral,
    OnTarget,
    Owing,
    Over
};

struct PillView
{
    QString text;
    Pill state = Pill::Neutral;

    bool operator==(const PillView&) const = default;
};

// table.js pillFor(). `active` is whether this seat is being asked to move, and
// `biddingOpen` whether any seat has still to bid. No bid is not a bid of zero:
// read hasBet before `bet`. The text always has the numbers.
PillView pillFor(const SeatView& seat, bool active, bool biddingOpen);

// The name line, in two parts painted in two colours: the active seat's "▸ " and
// the name, elided against what the marker leaves of `width`. No score, " (you)" or
// "AI" tag: the scoreboard has the scores, and the bottom panel is yours.
struct NameLine
{
    QString marker;
    QString name;

    bool operator==(const NameLine&) const = default;
};

NameLine nameLineFor(const SeatView& seat, bool active, qreal width);

// Everything the panel's picture shows of a seat, worked out once per snapshot. The
// picture is composed again only when this changes, so whatever is drawn on the
// panel has to be in here. SeatItem compares the palette, size and ratio itself.
struct Shown
{
    NameLine name;
    PillView pill;

    // The seat's own portrait (SeatView::avatar).
    std::string avatar;

    bool operator==(const Shown&) const = default;
};

} // namespace seatitem

class SeatItem : public QGraphicsObject
{
    Q_OBJECT

public:
    // `panels` is the chrome cache every seat shares, owned by TableScene. Null
    // gives the item one of its own.
    explicit SeatItem(panel::Cache* panels, QGraphicsItem* parent = nullptr);

    // Everything this draws, from one snapshot's SeatView plus the facts that are
    // not on it. Taken whole, not as a dozen setters, so that a half-updated panel
    // is a state nothing can reach.
    void setSeat(const SeatView& view, bool isActive, bool isBiddingOpen, const Theme& newTheme);

    // The panel's size in table units: tablespace::panelSize, which the bottom
    // panel is too.
    void setPanelSize(QSizeF size);

    // The panel plus everything it paints past its edge - the drop shadow, and the
    // ring and glow whether or not they are showing: a rect that changed as the
    // turn moved would re-index the whole scene twice a card.
    [[nodiscard]] QRectF boundingRect() const override;

    // The panel as drawn: the part of the item that takes the mouse, so a click on
    // it never reaches the hand beneath, while one on the shadow round it does.
    [[nodiscard]] QPainterPath shape() const override;

    void paint(QPainter* painter, const QStyleOptionGraphicsItem* option, QWidget* widget) override;

    // What this panel decided, exposed because it is a pure query.
    [[nodiscard]] seatitem::Layout layoutFor() const;

    // How many times this panel has been composed: read-only and for tests, which
    // show with it that a resize settling, or a snapshot that changes nothing
    // here, leaves the cached panel alone - TableTopItem::renders()'s twin.
    [[nodiscard]] std::size_t compositions() const { return memo.compositions(); }

protected:
    void mousePressEvent(QGraphicsSceneMouseEvent* event) override;

private:
    // What the picture would show now, from the seat, the turn and the size.
    [[nodiscard]] seatitem::Shown shownNow() const;

    void paintPortrait(QPainter& painter, const QRectF& box) const;
    void paintText(QPainter& painter, const QRectF& column) const;

    // The whole panel as one picture, composed again only when what it shows or the
    // ratio changes: a drag paints every panel every step, and a snapshot changes
    // one or two panels' text. `layout` is layoutFor()'s, which paint() already has.
    [[nodiscard]] const panel::Picture& picture(const seatitem::Layout& layout, qreal ratio) const;

    // The panel's chrome, shared with every other seat: its two shadows are blurs,
    // too dear to paint on every frame of a resize. `ownPanels` only when no
    // shared cache was given.
    mutable panel::Cache ownPanels;
    panel::Cache* panels;

    SeatView seat;
    bool active = false;
    bool biddingOpen = false;
    Theme theme = Theme::dark();
    QSizeF size;

    // What the composed picture shows, and is painted from.
    seatitem::Shown shown;

    // The composed panel, kept until what it shows or the ratio changes.
    mutable PictureMemo memo;
};

#endif
