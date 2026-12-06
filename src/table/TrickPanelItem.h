#ifndef TRICK_PANEL_ITEM_H
#define TRICK_PANEL_ITEM_H

#include "core/GameSnapshot.h"
#include "engine/Prompts.h"
#include "paint/Panel.h"
#include "paint/PictureMemo.h"
#include "paint/TextRuns.h"
#include "paint/Theme.h"

#include <QGraphicsObject>
#include <QSizeF>
#include <QString>

#include <cstddef>
#include <memory>
#include <optional>
#include <vector>

// The current-trick panel, at the window's left edge: which trick this
// is, who led it and with what, who is winning it, and under a rule, where the game
// talks to you ("Your turn. You must follow ♥.").
namespace trickpanel
{

// page.html's .trickinfo is 264 wide in its own units.
inline constexpr qreal width = 264.0;

// The line for your own turn to play: why the dimmed cards are out. The prompt
// holds legality and the snapshot the lead suit. A restricted hand is one with an
// illegal card: a player void in the lead suit must play a trump if they hold one.
QString yourTurn(const PlayPrompt& prompt, const GameSnapshot& snapshot);

// Everything the panel says.
struct Fields
{
    // "Trick 3 of 6", "Bidding", "Round over".
    QString title;

    // "Leader: Bogdan · Led ♥", "Winning: Costel, K♥" - the names and the card
    // stand out, in cream.
    std::vector<textruns::Line> rows;

    // Under the rule, in gold-bright. Empty while nobody is being asked anything,
    // and the panel keeps its line for it all the same.
    textruns::Line prompt;

    bool operator==(const Fields&) const = default;
};

// From the snapshot, and - only while the engine is waiting for your card - the
// prompt it is waiting on. "You" stands for your own seat in every sentence.
Fields fieldsFor(const GameSnapshot& snapshot, const PlayPrompt* yourPrompt);

// The panel's size in its own units for what it says: the mock-up's width, and the
// height its lines stack to.
QSizeF sizeFor(const Fields& fields);

// Its size with two rows and a one-line prompt, the most it says in play: what the
// window's layout keeps room for, so the panel does not move it as the phase changes.
QSizeF largestSize();

} // namespace trickpanel

class TrickPanelItem : public QGraphicsObject
{
    Q_OBJECT

public:
    // `panels` is the corner panels' chrome cache, owned by TableScene. Null gives
    // the item one of its own.
    explicit TrickPanelItem(panel::Cache* panels, QGraphicsItem* parent = nullptr);

    // The panel's first source: every snapshot, from TableScene. Held, not copied:
    // it runs on every frame of a game, and is read again only when the second
    // source changes.
    void setSnapshot(std::shared_ptr<const GameSnapshot> next, const Theme& newTheme);

    // Its second source, as the hand has: MainWindow hands over the prompt the engine
    // is waiting on for your card, and takes it back once you have played. A snapshot
    // does not clear it: a theme change redraws the table while the engine still waits.
    void setPrompt(const PlayPrompt& next);
    void clearPrompt();

    // What the panel says: read-only and for tests.
    [[nodiscard]] const trickpanel::Fields& fields() const { return showing; }

    // The panel's size in its own units, its top-left at the item's origin.
    [[nodiscard]] QSizeF size() const { return panelSize; }

    [[nodiscard]] QRectF boundingRect() const override;

    // The panel as drawn, which is what takes the mouse.
    [[nodiscard]] QPainterPath shape() const override;

    void paint(QPainter* painter, const QStyleOptionGraphicsItem* option, QWidget* widget) override;

    // How many times the panel has been composed: read-only and for tests.
    [[nodiscard]] std::size_t compositions() const { return memo.compositions(); }

signals:
    // Its size changed. A prompt changes it between snapshots, and the scene places
    // the panel by its middle, so it is placed again.
    void resized();

protected:
    void mousePressEvent(QGraphicsSceneMouseEvent* event) override;

private:
    // Works out what the panel says from its two sources, and redraws it only if
    // that changed.
    void refresh();

    [[nodiscard]] const panel::Picture& picture(qreal ratio, bool frozen = false) const;

    mutable panel::Cache ownPanels;
    panel::Cache* panels;

    Theme theme = Theme::dark();
    std::shared_ptr<const GameSnapshot> snapshot;
    std::optional<PlayPrompt> prompt;

    trickpanel::Fields showing;
    QSizeF panelSize;

    mutable PictureMemo memo;
};

#endif
