#ifndef RULES_SHEET_H
#define RULES_SHEET_H

#include "paint/Theme.h"
#include "ui/NewGameDialog.h"
#include "ui/Overlay.h"

#include <romanian_whist/Card.h>

#include <QString>
#include <QStringList>

QT_BEGIN_NAMESPACE
class QLabel;
class QStackedWidget;
class QTextBrowser;
QT_END_NAMESPACE

class SheetSwitch;

// The menu bar's Rules, in two views on one sheet: the rules at a glance, for the
// game on the table, and the full rules of the game as it is usually played.
namespace rulessheet
{

// The lowest rank in an N-player deck: two ranks per player down from the Ace
// (RULES.md rule 2), so Jack, 9, 7, 5 and 3 for two to six players.
romanian_whist::Rank lowestRank(unsigned int seats);

// "Jack", "9": a rank as the deck line reads it.
QString rankName(romanian_whist::Rank rank);

// One sentence per rule, in the mock-up's order: the deck, the schedule, the
// special rounds (only when this game deals them), trump, bidding, play and
// scoring.
QStringList linesFor(const newgame::Config& config);

// "A, K, Q, J": the ranks of each suit an N-player game uses, as the full rules'
// table lists them.
QString deckRanks(unsigned int seats);

// The full rules, as rich text in `palette`'s colours. The same whatever the game's
// settings: they describe the usual game, 1-8-1 with a Forehead and a Hidden round
// at the end.
QString fullRulesHtml(const Theme::TablePalette& palette);

} // namespace rulessheet

// The widget, an Overlay like every other sheet.
class RulesSheet : public Overlay
{
    Q_OBJECT

public:
    enum class View
    {
        Glance,
        Full
    };

    explicit RulesSheet(QWidget* parent = nullptr);

    // Fills the sheet for the game `config` deals. It opens on the view it was
    // last left on.
    void showRules(const newgame::Config& config);

    [[nodiscard]] View view() const;
    void setView(View view);

    // Close, so Enter closes.
    void focusDefault() override;

signals:
    void closeRequested();

protected:
    void resizeEvent(QResizeEvent* event) override;
    void contentWidthChanged() override;
    void themeChanged() override;

private:
    // Sizes the two views' shared space: as tall as the page allows, up to a
    // comfortable reading height or the glance's whole list if that is taller.
    void fitViews();

    SheetSwitch* views = nullptr;
    QStackedWidget* pages = nullptr;
    QWidget* glancePage = nullptr;
    QLabel* rules = nullptr;
    QTextBrowser* fullRules = nullptr;
    SheetButton* closeButton = nullptr;
};

#endif
