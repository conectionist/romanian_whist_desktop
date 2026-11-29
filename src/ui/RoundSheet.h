#ifndef ROUND_SHEET_H
#define ROUND_SHEET_H

#include "engine/RoundResult.h"
#include "ui/Overlay.h"

#include <QCoreApplication>
#include <QString>
#include <QStringList>

QT_BEGIN_NAMESPACE
class QLabel;
QT_END_NAMESPACE

// The round sheet: what the round just scored was worth, per seat, over the table
// it was played on. Translated by QCoreApplication::translate() with an explicit
// context: a tr() wrapper would hide the strings from lupdate.
namespace roundsheet
{

// "Round 7 · 6 cards · Normal". The three facts that identify a round, and the
// same three the scoreboard carries at the top of the table all round, between
// the same dots.
QString titleFor(const RoundResult& result);

// THE LINE UNDER THE TITLE, the mock-up's: the trump the round was played to -
// "Trump K♥", or "No trump" in an eight-card round - and how a round is scored,
// for a player reading the column of scores below it.
QString metaFor(const RoundResult& result);

// "34 -> 41": inside onRoundScored() the total does not include this round yet, so
// the sheet shows the total before and after.
QString arrowFor(const RoundSeatResult& seat);

// The round score with its sign, which carries the meaning; the widget colours it
// as well. "+7", "−1" with the minus sign U+2212, as wide as the plus in tabular
// figures, and "0".
QString roundScoreFor(const RoundSeatResult& seat);

// The warning lines: the engine awards +/-10 on the fifth consecutive exact bid or
// miss. One line per seat on four, in table order; the counts already include this
// round. None when the next round deals one card, which counts for neither streak.
QStringList streakWarnings(const RoundResult& result);

} // namespace roundsheet

// The widget. An Overlay: a child of the window's stack and not a QDialog, so the
// window stays closable. Its button says "Continue" in every round: the last round
// has nothing left to deal.
class RoundSheet : public Overlay
{
    Q_OBJECT

public:
    explicit RoundSheet(QWidget* parent = nullptr);

    // Fills the sheet from one round. Rebuilt per round rather than updated in
    // place: the seat count is fixed for a game but the rows carry per-round
    // numbers throughout, and a panel built once and rewritten is a panel whose
    // stale half is invisible.
    void showResult(const RoundResult& result);

    // Continue, so Enter dismisses.
    void focusDefault() override;

signals:
    void continueRequested();

    // The quiet Round history beside Continue: the whole game so far, opened over
    // this sheet and closed back to it.
    void historyRequested();

private:
    QLabel* title = nullptr;
    QLabel* meta = nullptr;

    // A row per seat, in table order, refilled per round.
    SheetTable* rows = nullptr;

    // Hidden when nothing is on four, which is most rounds - and hidden rather
    // than emptied, because this sheet is rebuilt per round and is not the
    // fixed-height info strip whose B2b finding argues the other way.
    QLabel* warning = nullptr;

    SheetButton* historyButton = nullptr;
    SheetButton* continueButton = nullptr;
};

#endif
