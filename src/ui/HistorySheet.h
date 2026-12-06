#ifndef HISTORY_SHEET_H
#define HISTORY_SHEET_H

#include "engine/RoundResult.h"
#include "ui/Overlay.h"

#include <QString>

#include <cstddef>
#include <vector>

QT_BEGIN_NAMESPACE
class QLabel;
QT_END_NAMESPACE

// The round history: every round of the game so far, one row each. Round, Cards,
// then a column per player of their bid, what they took and their score after the
// round. From the RoundResults the window keeps.
namespace historysheet
{

// A seat's bid and taken, as the left of its cell: both green for an exact bid; for
// a miss, both plain and the bid crossed out. A dash for a seat that never bid.
std::vector<SheetTable::Mark> marksFor(const RoundSeatResult& seat);

// The seat's score after the round: the engine's committed total plus what the round
// was worth, not a sum of the rows here.
QString scoreAfter(const RoundSeatResult& seat);

} // namespace historysheet

// The widget, an Overlay like every sheet the menu bar opens: over everything, and
// holding a game in play while it is up. Opened from the table's Round history
// button, the round sheet's and the standings'.
class HistorySheet : public Overlay
{
    Q_OBJECT

public:
    explicit HistorySheet(QWidget* parent = nullptr);

    // Fills the sheet from the game's rounds so far. `names` heads the columns, in
    // seat order: from the table, so a game with no round scored yet still shows
    // who is playing. Empty, the last round's names are taken.
    void showHistory(const std::vector<RoundResult>& rounds, const std::vector<QString>& names);

    // Close, so Enter closes - and the foot of the sheet in view, when it is taller
    // than the page: the latest round and Close.
    void focusDefault() override;

signals:
    void closeRequested();

protected:
    // A narrower page narrows the sheet, and a scroll bar narrows its body: the
    // names give way again to fit.
    void contentWidthChanged() override;

private:
    // Shortens the names in the headings until the table fits the sheet's content
    // width (Overlay::contentWidth()).
    void fitColumns();

    QLabel* title = nullptr;
    QLabel* meta = nullptr;
    SheetTable* rows = nullptr;
    SheetButton* closeButton = nullptr;
};

#endif
