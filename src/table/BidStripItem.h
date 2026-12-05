#ifndef BID_STRIP_ITEM_H
#define BID_STRIP_ITEM_H

#include "core/GameSnapshot.h"
#include "engine/Prompts.h"
#include "paint/Panel.h"
#include "paint/PictureMemo.h"
#include "paint/Theme.h"

#include <QGraphicsObject>
#include <QPointF>
#include <QRectF>
#include <QSizeF>
#include <QString>

#include <cstddef>
#include <memory>
#include <optional>

// The bid strip: the question and a button per legal bid. An item on the felt,
// cached and scaled with the table. Never a modal QDialog: the
// window could not be closed while the game thread waits in makeBet().
namespace bidstrip
{

// Translated through QCoreApplication::translate() with an explicit context at
// every call site: Q_DECLARE_TR_FUNCTIONS is class-only, and a hand-rolled wrapper
// hides every string from lupdate.

// What the strip says, from the prompt and the frame it arrived on. No painter
// here, which is what makes it the part worth a test - the split SnapshotLog.h
// argues for and the scoreboard follows.
struct Fields
{
    QString question;

    // Bids are 0..highest inclusive, so an 8-card round has nine of them.
    // BetContext carries no trick count of its own; the hand's size is the number
    // of tricks and so the highest legal bid.
    unsigned int highest = 0;

    // Exactly one value or none. The engine fills it from getForbiddenBet() for the
    // final bidder only, and leaves it empty once the bids so far already exceed
    // the trick count. The client asks; it does not reimplement the arithmetic.
    std::optional<unsigned int> forbidden;

    bool operator==(const Fields&) const = default;
};

// From the prompt, which says what may be bid.
Fields fieldsFor(const BetPrompt& prompt);

// Whether `bet` is one the strip offers: on it, and not the forbidden one.
bool offers(const Fields& fields, unsigned int bet);

// What a key press means while the strip is up: the digit keys bid directly. Read
// on the window, as the hand's digits are, so the window asks here.
struct KeyAnswer
{
    enum class Kind
    {
        // Not the strip's key: the window passes it on, so a key it binds still
        // reaches it.
        Pass,

        // The forbidden bid's digit: taken, and nothing bid.
        Refuse,

        Bid
    };

    Kind kind = Kind::Pass;
    unsigned int bet = 0;

    bool operator==(const KeyAnswer&) const = default;
};

// Unmodified digits only: a bid cannot be taken back, so Ctrl+2 must not place one.
// The keypad's own modifier is let through: keypad 2 is the same 2. Zero-based,
// where the hand's digits count from 1: a bid of zero is a real bid.
KeyAnswer answerKey(int key, Qt::KeyboardModifiers modifiers, const Fields& fields);

// The strip's size in table units, its top-left at its origin: the mock-up's width,
// and the height its question and bids stack to.
QSizeF sizeFor(const Fields& fields);

// Where a strip of `size` goes at a table of `seatCount`: centred across the table,
// and half way down from the trump's tray to your hand.
QPointF origin(std::size_t seatCount, QSizeF size);

// Where the button for `bet` is, in the strip's own frame. Empty for a bid the
// strip has no button for.
QRectF buttonRect(const Fields& fields, unsigned int bet);

// The bid whose button is under `point`, in the strip's own frame - the forbidden
// one included; offers() says whether it can be chosen.
std::optional<unsigned int> bidAt(const Fields& fields, QPointF point);

} // namespace bidstrip

// The strip on the table. It knows nothing about providers or prompt ids: it emits
// the bid that was chosen and MainWindow does the rest. It has two sources, every
// snapshot and MainWindow's prompt, and shows only while it holds a prompt.
class BidStripItem : public QGraphicsObject
{
    Q_OBJECT

public:
    // `panels` is the chrome cache the strip shares with the seats, which are drawn
    // at the same scale, owned by TableScene. Null gives the strip one of its own.
    explicit BidStripItem(panel::Cache* panels, QGraphicsItem* parent = nullptr);

    void setSnapshot(std::shared_ptr<const GameSnapshot> next, const Theme& newTheme);

    // Rebuilt per prompt: handSize changes every round, so the strip has as many bids
    // as this round offers. A bid under a cursor that has not moved lights at once:
    // the scene sends no hover until the mouse moves (TableScene::cursorPosition()).
    void setPrompt(const BetPrompt& next);
    void clearPrompt();

    // Where the cursor went, in table space, or nothing once it has left the view.
    // Puts out a bid lit under a resting cursor once the cursor is off the strip: the
    // scene sends no hover leave to an item it never sent a hover to.
    void followCursor(std::optional<QPointF> scenePos);

    // Bids `bet` if the strip offers it, as a click on its button would: the
    // keyboard's road, and the tests'. False, and nothing bid, otherwise.
    bool activate(unsigned int bet);

    // What the strip says, which the window's digit keys answer from, and for tests the
    // bid lit under the cursor and where a bid's button is in the strip's frame.
    [[nodiscard]] const bidstrip::Fields& fields() const { return showing; }
    [[nodiscard]] std::optional<unsigned int> hoveredBid() const { return hovered; }
    [[nodiscard]] QRectF buttonRect(unsigned int bet) const
    {
        return bidstrip::buttonRect(showing, bet);
    }

    // The strip's own rect, its top-left at the item's origin.
    [[nodiscard]] QSizeF size() const { return stripSize; }

    // Where the layout puts the strip: its centre in table space, and its scale. Without
    // one, it is centred below the trump's tray at the table's own scale.
    void setPlacement(QPointF centre, qreal scale);

    // The panel plus its drop shadow.
    [[nodiscard]] QRectF boundingRect() const override;

    // The panel as drawn, which is what takes the mouse.
    [[nodiscard]] QPainterPath shape() const override;

    void paint(QPainter* painter, const QStyleOptionGraphicsItem* option, QWidget* widget) override;

    // How many times the strip has been composed: read-only and for tests, as
    // SeatItem::compositions() is.
    [[nodiscard]] std::size_t compositions() const { return memo.compositions(); }

signals:
    // The bid, not the button's position. They are equal while the buttons run
    // 0..highest with none missing, but an index is not a bid, as a display slot is
    // not a hand position.
    void bidChosen(unsigned int bet);

protected:
    void hoverEnterEvent(QGraphicsSceneHoverEvent* event) override;
    void hoverMoveEvent(QGraphicsSceneHoverEvent* event) override;
    void hoverLeaveEvent(QGraphicsSceneHoverEvent* event) override;
    void mousePressEvent(QGraphicsSceneMouseEvent* event) override;
    void mouseReleaseEvent(QGraphicsSceneMouseEvent* event) override;

private:
    // Works out what the strip says from its two sources, and redraws it only if
    // that changed.
    void refresh();

    // Moves it to setPlacement()'s place, or bidstrip::origin() for `seatCount`.
    void place(std::size_t seatCount);

    // Lights the bid offered under `point`, in the strip's frame, or none.
    void hoverAt(std::optional<QPointF> point);

    // The bid that would light under `point`, in the strip's frame: an offered one,
    // while a prompt is held.
    [[nodiscard]] std::optional<unsigned int> offeredAt(std::optional<QPointF> point) const;

    // Where the scene last saw the cursor (TableScene::cursorPosition()), in the
    // strip's frame, or nothing.
    [[nodiscard]] std::optional<QPointF> cursorHere() const;

    [[nodiscard]] const panel::Picture& picture(qreal ratio, bool frozen = false) const;

    mutable panel::Cache ownPanels;
    panel::Cache* panels;

    Theme theme = Theme::dark();
    std::shared_ptr<const GameSnapshot> snapshot;
    std::optional<BetPrompt> prompt;

    bidstrip::Fields showing;
    QSizeF stripSize;

    struct Placement
    {
        QPointF centre;
        qreal scale = 1.0;
    };

    std::optional<Placement> placement;

    // The first bid's button in the strip's frame, worked out with `showing`
    // (refresh()). The others follow it at a fixed step.
    QRectF firstBid;

    std::optional<unsigned int> hovered;

    // The bid a press landed on: a click is a press and a release on the same one.
    std::optional<unsigned int> pressed;

    mutable PictureMemo memo;
};

#endif
