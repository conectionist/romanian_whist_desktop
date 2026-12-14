#include "RoundSheet.h"

#include "table/HudText.h"
#include "table/RoundText.h"

#include <QBoxLayout>
#include <QCoreApplication>
#include <QLabel>

namespace
{
// The most the names' column takes, its padding included.
constexpr int nameRoom = 150;

// The streak the engine pays out on, and the round before it is the one worth
// warning about. docs/RULES.md: +10 on the fifth consecutive exact bid, -10 on
// the fifth consecutive miss.
constexpr unsigned int payoutStreak = 5;
constexpr unsigned int warnAt = payoutStreak - 1;
}

QString roundsheet::titleFor(const RoundResult& result)
{
    // The card count and the round type through infostrip's own functions, so the
    // sheet and the scoreboard spell them the same. One arg() taking three, not
    // three chained: arg() also fills a placeholder inside what it just put in.
    return QCoreApplication::translate("roundsheet", "Round %1 · %2 · %3")
        .arg(QString::number(result.roundNumber), infostrip::cardsText(result.trickCount),
             infostrip::roundTypeText(result.roundType));
}

roundsheet::Result roundsheet::resultFor(const RoundSeatResult& seat)
{
    return { sheet::number(seat.totalScore), roundScoreFor(seat),
             sheet::number(seat.totalScore + seat.roundScore) };
}

QString roundsheet::signedScore(int score)
{
    // The sign is the cue and the colour only makes it quick. A negative number
    // carries its own minus; a positive one has to be given its plus, or the two
    // columns read as unrelated kinds of number.
    if(score > 0)
        return QStringLiteral("+%1").arg(score);

    // The minus sign the Total column writes too (sheet::number()).
    if(score < 0)
        return sheet::number(score);

    return QStringLiteral("0");
}

QString roundsheet::roundScoreFor(const RoundSeatResult& seat)
{
    return signedScore(seat.roundScore);
}

QStringList roundsheet::streakWarnings(const RoundResult& result)
{
    // Silent when the next round cannot count, checked first: a one-card round
    // neither advances a streak nor breaks it, so there is no fifth to reach. The flag
    // is also false on the final round.
    if(!result.nextRoundCountsForStreaks)
        return {};

    QStringList lines;

    // Every seat on four: the loop runs to the end, so a second seat on four is not
    // left out. Table order, which is the order the rows above are drawn in.
    for(const RoundSeatResult& seat : result.seats)
    {
        // Exactly four, in either direction: five pays and starts the run over, and
        // three is too early to be worth a line. A round that advances one counter
        // resets the other, so the order of these two within a seat decides nothing.
        if(seat.lossStreak == warnAt)
            lines.append(QCoreApplication::translate(
                             "roundsheet", "%1 has missed four in a row - a fifth costs %2.")
                             .arg(QString::fromStdString(seat.name), QString::number(10)));

        if(seat.winStreak == warnAt)
            lines.append(QCoreApplication::translate(
                             "roundsheet", "%1 has hit four in a row - a fifth is worth %2.")
                             .arg(QString::fromStdString(seat.name), QString::number(10)));
    }

    return lines;
}

// ---- the widget ----

RoundSheet::RoundSheet(QWidget* parent) : Overlay(parent)
{
    QWidget* panel = this->panel();
    QVBoxLayout* inside = panelLayout();

    title = new QLabel(panel);
    title->setObjectName("roundTitle");
    dress(title, sheet::Role::Title);

    inside->addWidget(title);
    inside->addSpacing(16);

    // Player, Bid, Taken and Result, under the sheet's own context. A literal at
    // every call site: a wrapper of our own would hide these from lupdate. The
    // names' column is as wide as the longest name, up to about fifteen letters.
    rows = new SheetTable(panel);
    rows->setObjectName("roundRows");
    rows->setColumns({ { QCoreApplication::translate("roundsheet", "Player"), Qt::AlignLeft, false,
                         nameRoom },
                       { QCoreApplication::translate("roundsheet", "Bid"), Qt::AlignHCenter },
                       { QCoreApplication::translate("roundsheet", "Taken"), Qt::AlignHCenter },
                       { QCoreApplication::translate("roundsheet", "Result"), Qt::AlignHCenter } });

    inside->addWidget(rows);

    warning = new QLabel(panel);
    warning->setObjectName("streakWarning");
    dress(warning, sheet::Role::Note);
    warning->hide();

    inside->addSpacing(12);
    inside->addWidget(warning);

    // The mock-up's quiet [Round history] before its deal button: the whole game so
    // far, opened over this sheet. Never the default - Enter is Continue's.
    historyButton = new SheetButton(QCoreApplication::translate("roundsheet", "Round history"),
                                    SheetButton::Kind::Quiet, panel);
    historyButton->setObjectName("roundHistory");
    historyButton->setAutoDefault(false);

    continueButton = new SheetButton(QCoreApplication::translate("roundsheet", "Continue"),
                                     SheetButton::Kind::Primary, panel);
    continueButton->setObjectName("continueRound");
    continueButton->setDefault(true);

    addActions({ historyButton, continueButton });

    connect(historyButton, &QPushButton::clicked, this, &RoundSheet::historyRequested);
    connect(continueButton, &QPushButton::clicked, this, &RoundSheet::continueRequested);
}

void RoundSheet::showResult(const RoundResult& result)
{
    title->setText(roundsheet::titleFor(result));

    // Refilled, not appended: the table outlives every round of every game, and a
    // game with fewer seats can follow one with more.
    rows->clearRows();

    for(const RoundSeatResult& seat : result.seats)
    {
        // The colour reinforces the sign and does not replace it. Zero takes
        // neither, because zero went neither way.
        SheetTable::Tone tone = SheetTable::Tone::Plain;

        if(seat.roundScore > 0)
            tone = SheetTable::Tone::Good;
        else if(seat.roundScore < 0)
            tone = SheetTable::Tone::Bad;

        // Your own name bold: a table of four names is read by finding your own
        // first. A dash, not a zero, for a seat that never bid.
        // Only the round's score is toned: the totals either side of it are plain.
        const roundsheet::Result parts = roundsheet::resultFor(seat);

        SheetTable::Cell outcome{ parts.score, tone };
        outcome.lead = parts.before + QLatin1Char(' ');
        outcome.tail = QStringLiteral(" \u2192 ") + parts.after;

        rows->addRow({ { QString::fromStdString(seat.name), SheetTable::Tone::Plain, seat.isHuman },
                       { seat.hasBet ? QString::number(seat.bet) : hudtext::dash() },
                       { QString::number(seat.tricksWon) },
                       outcome });
    }

    // One label, not one per line. The label already wraps and the sheet is sized
    // to what it holds, so joining costs no layout - and at most six seats can be
    // on four at once, which in practice is one and occasionally two.
    const QStringList lines = roundsheet::streakWarnings(result);

    warning->setText(lines.join(QLatin1Char('\n')));
    warning->setVisible(!lines.isEmpty());

    // The seat count can differ between games, so the sheet is sized to what it
    // now holds rather than to what it held.
    placeSheet();
}

void RoundSheet::focusDefault()
{
    continueButton->setFocus(Qt::OtherFocusReason);
}
