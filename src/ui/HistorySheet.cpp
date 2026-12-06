#include "HistorySheet.h"

#include "table/HudText.h"

#include <QBoxLayout>
#include <QCoreApplication>
#include <QLabel>

std::vector<SheetTable::Mark> historysheet::marksFor(const RoundSeatResult& seat)
{
    if(!seat.hasBet)
        return { { hudtext::dash() }, { QString::number(seat.tricksWon) } };

    const bool exact = seat.bet == seat.tricksWon;
    const SheetTable::Tone tone = exact ? SheetTable::Tone::Good : SheetTable::Tone::Plain;

    return { { QString::number(seat.bet), tone, !exact },
             { QString::number(seat.tricksWon), tone } };
}

QString historysheet::scoreAfter(const RoundSeatResult& seat)
{
    return sheet::number(seat.totalScore + seat.roundScore);
}

// ---- the widget ----

HistorySheet::HistorySheet(QWidget* parent) : Overlay(parent)
{
    QWidget* panel = this->panel();
    QVBoxLayout* inside = panelLayout();

    title = new QLabel(QCoreApplication::translate("historysheet", "Round history"), panel);
    title->setObjectName("historyTitle");
    dress(title, sheet::Role::Title);

    inside->addWidget(title);

    meta = new QLabel(QCoreApplication::translate("historysheet",
                                                  "Bid, taken, and the score after each round"),
                      panel);
    meta->setObjectName("historyMeta");
    dress(meta, sheet::Role::Meta);

    inside->addSpacing(2);
    inside->addWidget(meta);
    inside->addSpacing(16);

    rows = new SheetTable(panel);
    rows->setObjectName("historyRows");

    inside->addWidget(rows);

    closeButton = new SheetButton(QCoreApplication::translate("historysheet", "Close"),
                                  SheetButton::Kind::Primary, panel);
    closeButton->setObjectName("closeHistory");
    closeButton->setDefault(true);

    addActions({ closeButton });

    // A round scored while it is open is added in place.
    keepFootInView();

    connect(closeButton, &QPushButton::clicked, this, &HistorySheet::closeRequested);
}

void HistorySheet::showHistory(const std::vector<RoundResult>& rounds,
                               const std::vector<QString>& names)
{
    std::vector<QString> heads = names;

    if(heads.empty() && !rounds.empty())
    {
        for(const RoundSeatResult& seat : rounds.back().seats)
            heads.push_back(QString::fromStdString(seat.name));
    }

    // The round, the cards dealt in it, and a player each, whose names give way to
    // fit six of them; every column centred, so a name sits over its figures.
    // Rebuilt every time, since a game with fewer seats can follow one with more.
    std::vector<SheetTable::Column> columns = {
        { QCoreApplication::translate("historysheet", "Round"), Qt::AlignHCenter },
        { QCoreApplication::translate("historysheet", "Cards"), Qt::AlignHCenter }
    };

    for(const QString& name : heads)
        columns.push_back({ name, Qt::AlignHCenter, true });

    rows->setColumns(std::move(columns));

    for(const RoundResult& round : rounds)
    {
        std::vector<SheetTable::Cell> cells = { { QString::number(round.roundNumber) },
                                                { QString::number(round.trickCount) } };

        for(std::size_t i = 0; i < heads.size(); i++)
        {
            if(i >= round.seats.size())
            {
                cells.push_back({ hudtext::dash() });
                continue;
            }

            const RoundSeatResult& seat = round.seats[i];

            SheetTable::Cell cell{ historysheet::scoreAfter(seat) };
            cell.marks = historysheet::marksFor(seat);
            cells.push_back(cell);
        }

        rows->addRow(cells);
    }

    // The mock-up's empty table: its headings and a line across them.
    if(rounds.empty())
        rows->addNote(QCoreApplication::translate("historysheet", "No rounds finished yet."));

    fitColumns();
    placeSheet();
}

void HistorySheet::fitColumns()
{
    if(!rows)
        return;

    // Never wider than the sheet: its body scrolls down, never across, so a
    // six-seat table of long names shortens the names - to the room beside the
    // scroll bar, when a long game's history scrolls.
    rows->fitHeadingsTo(contentWidth());
}

void HistorySheet::contentWidthChanged()
{
    fitColumns();
}

void HistorySheet::focusDefault()
{
    closeButton->setFocus(Qt::OtherFocusReason);
    reveal(closeButton);
}
