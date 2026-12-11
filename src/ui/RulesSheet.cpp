#include "RulesSheet.h"

#include "paint/Fonts.h"
#include "ui/SheetSwitch.h"

#include <romanian_whist/Scoreboard.h>

#include <QBoxLayout>
#include <QCoreApplication>
#include <QFontMetricsF>
#include <QLabel>
#include <QScrollArea>
#include <QStackedWidget>
#include <QTextBrowser>

#include <algorithm>
#include <array>
#include <cmath>
#include <optional>

using namespace romanian_whist;

Rank rulessheet::lowestRank(unsigned int seats)
{
    // The Ace and the 2N - 1 ranks under it. The engine accepts two to six
    // players (GameEngine::start), which keeps this between the Three and the
    // Jack; clamped so a count outside that still names a rank.
    const int ace = static_cast<int>(Rank::Ace);
    const int lowest = ace - (2 * static_cast<int>(seats) - 1);

    return static_cast<Rank>(std::clamp(lowest, static_cast<int>(Rank::Two), ace));
}

QString rulessheet::rankName(Rank rank)
{
    switch(rank)
    {
    case Rank::Jack:  return QCoreApplication::translate("rulessheet", "Jack");
    case Rank::Queen: return QCoreApplication::translate("rulessheet", "Queen");
    case Rank::King:  return QCoreApplication::translate("rulessheet", "King");
    case Rank::Ace:   return QCoreApplication::translate("rulessheet", "Ace");

    // Two is 0 in the engine's enum, so a pip card's number is its value plus 2.
    default: return QString::number(static_cast<int>(rank) + 2);
    }
}

QStringList rulessheet::linesFor(const newgame::Config& config)
{
    const unsigned int seats = newgame::seatCount(config);
    const unsigned int rounds = newgame::roundCount(config);

    QStringList lines;

    lines << QCoreApplication::translate(
                 "rulessheet", "%1 players use Ace down to %2: eight cards each, %3 in all.")
                 .arg(QString::number(seats), rankName(lowestRank(seats)),
                      QString::number(8 * seats));

    // Four whole sentences, not a schedule with a clause added: Romanian may want
    // the appended rounds somewhere other than at the end. The count is never 1, so the
    // English needs no singular, and %n still gives Romanian its forms.
    const bool appended = config.endWithForeheadAndHidden;

    if(config.structure == GameStructure::S_818)
    {
        lines
            << (appended
                    ? QCoreApplication::translate("rulessheet",
                                                  "Rounds go 8 (×%1), 7 … 3, 2, 1 (×%1), 2, 3 … 7, "
                                                  "8 (×%1), then a Forehead and a Hidden round: "
                                                  "%n rounds.",
                                                  nullptr, static_cast<int>(rounds))
                    : QCoreApplication::translate("rulessheet",
                                                  "Rounds go 8 (×%1), 7 … 3, 2, 1 (×%1), 2, 3 … 7, "
                                                  "8 (×%1): %n rounds.",
                                                  nullptr, static_cast<int>(rounds)))
                   .arg(QString::number(seats));
    }
    else
    {
        lines
            << (appended
                    ? QCoreApplication::translate("rulessheet",
                                                  "Rounds go 1 (×%1), 2, 3 … 7, 8 (×%1), 7 … 3, 2, "
                                                  "1 (×%1), then a Forehead and a Hidden round: "
                                                  "%n rounds.",
                                                  nullptr, static_cast<int>(rounds))
                    : QCoreApplication::translate("rulessheet",
                                                  "Rounds go 1 (×%1), 2, 3 … 7, 8 (×%1), 7 … 3, 2, "
                                                  "1 (×%1): %n rounds.",
                                                  nullptr, static_cast<int>(rounds)))
                   .arg(QString::number(seats));
    }

    // RULES.md rule 9, said only for a game that deals them. With the appended
    // pair, not quite every one: the Hidden round at the end is a 1-card round and
    // keeps its own type (Scoreboard::initialize()).
    if(config.all1GamesAreForehead)
    {
        lines << (appended
                      ? QCoreApplication::translate(
                            "rulessheet", "Every 1-card round is a Forehead round, except "
                                          "the Hidden round at the end.")
                      : QCoreApplication::translate("rulessheet",
                                                    "Every 1-card round is a Forehead round."));
    }

    if(config.all1GamesAreForehead || appended)
    {
        lines << QCoreApplication::translate("rulessheet",
                                             "In a Forehead round you see everyone's card but your "
                                             "own while you bid.");
    }

    if(appended)
    {
        lines << QCoreApplication::translate("rulessheet",
                                             "In a Hidden round nobody sees their card until the "
                                             "bidding is done.");
    }

    // Rules 4 to 8, in the mock-up's words. The last adds rule 8's exception,
    // which the mock-up leaves out and which a player counting their run needs.
    lines << QCoreApplication::translate("rulessheet",
                                         "Below 8 cards, the next card is turned as trump. The "
                                         "8-card rounds have no trump.")
          << QCoreApplication::translate("rulessheet",
                                         "Everyone bids how many tricks they will take. The last "
                                         "bidder may not make the bids add up to the number of "
                                         "tricks.")
          << QCoreApplication::translate("rulessheet",
                                         "Follow suit if you can, otherwise trump if you can.")
          << QCoreApplication::translate("rulessheet",
                                         "An exact bid scores 5 + bid. A miss loses the "
                                         "difference. Five exact bids in a row earn +10, five "
                                         "misses cost 10, then the count starts over; "
                                         "1-card rounds neither add to a run nor break one.");

    return lines;
}

QString rulessheet::deckRanks(unsigned int seats)
{
    QStringList ranks;

    for(int rank = static_cast<int>(Rank::Ace); rank >= static_cast<int>(lowestRank(seats)); rank--)
    {
        switch(static_cast<Rank>(rank))
        {
        case Rank::Ace:   ranks << QStringLiteral("A"); break;
        case Rank::King:  ranks << QStringLiteral("K"); break;
        case Rank::Queen: ranks << QStringLiteral("Q"); break;
        case Rank::Jack:  ranks << QStringLiteral("J"); break;
        default:          ranks << QString::number(rank + 2); break;
        }
    }

    return ranks.join(QStringLiteral(", "));
}

namespace
{

enum class Block
{
    Heading,
    Subheading,
    Paragraph,

    // A paragraph in bold: the schedule's example and the order of the cards.
    Strong,

    // List items, which run together into one list.
    Bullet,
    Numbered,

    // The players-to-ranks table, made from the deck itself.
    DeckTable
};

// A block of the full rules. A term leads its text in bold, as "Exception:" does.
struct Part
{
    Block block;
    const char* text = nullptr;
    const char* term = nullptr;
};

// clang-format off
const auto fullRules = std::to_array<Part>({
    { Block::Heading, QT_TRANSLATE_NOOP("rulessheet", "1. Overview") },
    { Block::Paragraph, QT_TRANSLATE_NOOP("rulessheet", "Whist is a card game for 2 to 6 players, played with an ordinary pack of cards.") },
    { Block::Paragraph, QT_TRANSLATE_NOOP("rulessheet", "Which cards of each suit are used depends on the number of players:") },
    { Block::DeckTable },
    { Block::Paragraph, QT_TRANSLATE_NOOP("rulessheet", "So the pack holds eight cards for each player.") },

    { Block::Heading, QT_TRANSLATE_NOOP("rulessheet", "2. How the game goes") },
    { Block::Paragraph, QT_TRANSLATE_NOOP("rulessheet", "The game is played over several rounds. How many depends on the number of players.") },
    { Block::Paragraph, QT_TRANSLATE_NOOP("rulessheet", "The rounds come in this order:") },
    { Block::Numbered, QT_TRANSLATE_NOOP("rulessheet", "as many rounds as there are players."), QT_TRANSLATE_NOOP("rulessheet", "The 1-card rounds:") },
    { Block::Numbered, QT_TRANSLATE_NOOP("rulessheet", "one round each of 2, 3, 4, 5, 6 and 7 cards."), QT_TRANSLATE_NOOP("rulessheet", "The rising rounds:") },
    { Block::Numbered, QT_TRANSLATE_NOOP("rulessheet", "as many rounds as there are players."), QT_TRANSLATE_NOOP("rulessheet", "The 8-card rounds:") },
    { Block::Numbered, QT_TRANSLATE_NOOP("rulessheet", "one round each of 7, 6, 5, 4, 3 and 2 cards."), QT_TRANSLATE_NOOP("rulessheet", "The falling rounds:") },
    { Block::Numbered, QT_TRANSLATE_NOOP("rulessheet", "again as many rounds as there are players."), QT_TRANSLATE_NOOP("rulessheet", "The last 1-card rounds:") },
    { Block::Numbered, QT_TRANSLATE_NOOP("rulessheet", "two more rounds, in which each player gets one card."), QT_TRANSLATE_NOOP("rulessheet", "Forehead and Hidden (optional):") },
    { Block::Paragraph, QT_TRANSLATE_NOOP("rulessheet", "For example, with 4 players the rounds go:") },
    { Block::Strong, QT_TRANSLATE_NOOP("rulessheet", "1, 1, 1, 1 → 2, 3, 4, 5, 6, 7 → 8, 8, 8, 8 → 7, 6, 5, 4, 3, 2 → 1, 1, 1, 1 → Forehead → Hidden") },

    { Block::Subheading, QT_TRANSLATE_NOOP("rulessheet", "2.1. Seeing the cards") },
    { Block::Paragraph, QT_TRANSLATE_NOOP("rulessheet", "Normally each player sees only their own cards. Nobody can see anyone else's.") },
    { Block::Paragraph, QT_TRANSLATE_NOOP("rulessheet", "There are two exceptions:") },
    { Block::Bullet, QT_TRANSLATE_NOOP("rulessheet", "each player holds their card to their forehead, so that all the other players can see it, but not its owner. In other words, each player sees everyone else's card but not their own."), QT_TRANSLATE_NOOP("rulessheet", "Forehead:") },
    { Block::Bullet, QT_TRANSLATE_NOOP("rulessheet", "nobody looks at any card. Everyone plays without knowing which card they hold."), QT_TRANSLATE_NOOP("rulessheet", "Hidden:") },

    { Block::Heading, QT_TRANSLATE_NOOP("rulessheet", "3. Playing a round") },
    { Block::Subheading, QT_TRANSLATE_NOOP("rulessheet", "3.1. Dealing and trump") },
    { Block::Paragraph, QT_TRANSLATE_NOOP("rulessheet", "At the start of each round, every player is dealt cards at random. Each gets as many cards as the round's number: in the round of 3, for example, each player gets 3 cards.") },
    { Block::Paragraph, QT_TRANSLATE_NOOP("rulessheet", "After the deal, the top card of the pack is turned face up. Its suit is trump for that round.") },
    { Block::Paragraph, QT_TRANSLATE_NOOP("rulessheet", "the 8-card rounds have no trump, because the whole pack is dealt."), QT_TRANSLATE_NOOP("rulessheet", "Exception:") },

    { Block::Subheading, QT_TRANSLATE_NOOP("rulessheet", "3.2. Bidding") },
    { Block::Paragraph, QT_TRANSLATE_NOOP("rulessheet", "Before play begins, each player estimates how many tricks they will win with the cards they were dealt.") },
    { Block::Paragraph, QT_TRANSLATE_NOOP("rulessheet", "This estimate is called a bid. It is written on the score sheet, which keeps track of the bids and the scores.") },
    { Block::Paragraph, QT_TRANSLATE_NOOP("rulessheet", "The players announce their bids one at a time, in the order set for the round.") },
    { Block::Paragraph, QT_TRANSLATE_NOOP("rulessheet", "The last player to bid may not make the bids add up to the number of tricks in the round, so at least one player will miss their bid.") },

    { Block::Subheading, QT_TRANSLATE_NOOP("rulessheet", "3.3. What does it mean to win a trick?") },
    { Block::Paragraph, QT_TRANSLATE_NOOP("rulessheet", "Each round is split into tricks, as many as the cards each player was dealt:") },
    { Block::Bullet, QT_TRANSLATE_NOOP("rulessheet", "The round of 1 has a single trick.") },
    { Block::Bullet, QT_TRANSLATE_NOOP("rulessheet", "The round of 2 has two tricks.") },
    { Block::Bullet, QT_TRANSLATE_NOOP("rulessheet", "The round of 3 has three tricks.") },
    { Block::Bullet, QT_TRANSLATE_NOOP("rulessheet", "…") },
    { Block::Bullet, QT_TRANSLATE_NOOP("rulessheet", "The round of 8 has eight tricks.") },
    { Block::Paragraph, QT_TRANSLATE_NOOP("rulessheet", "In each trick, one player starts by playing a card of their choice.") },
    { Block::Paragraph, QT_TRANSLATE_NOOP("rulessheet", "The others then play one card each, in turn, by these rules:") },
    { Block::Numbered, QT_TRANSLATE_NOOP("rulessheet", "if you hold at least one card of the suit of the first card played, you must play a card of that suit."), QT_TRANSLATE_NOOP("rulessheet", "Follow suit:") },
    { Block::Numbered, QT_TRANSLATE_NOOP("rulessheet", "if you hold no card of the suit of the first card played but you hold a trump, you must play a trump."), QT_TRANSLATE_NOOP("rulessheet", "Play trump:") },
    { Block::Numbered, QT_TRANSLATE_NOOP("rulessheet", "if you hold neither a card of that suit nor a trump, you may play any card you like."), QT_TRANSLATE_NOOP("rulessheet", "Free choice:") },

    { Block::Subheading, QT_TRANSLATE_NOOP("rulessheet", "3.4. Who wins the trick?") },
    { Block::Paragraph, QT_TRANSLATE_NOOP("rulessheet", "When every player has played a card, the trick is won:") },
    { Block::Bullet, QT_TRANSLATE_NOOP("rulessheet", "if at least one player played a trump, by whoever played the highest trump;") },
    { Block::Bullet, QT_TRANSLATE_NOOP("rulessheet", "if nobody played a trump, by whoever played the highest card of the suit of the first card played.") },
    { Block::Paragraph, QT_TRANSLATE_NOOP("rulessheet", "if the first card played is the 10 of diamonds, the trick goes to whoever played the highest diamond, as long as nobody played a trump."), QT_TRANSLATE_NOOP("rulessheet", "Example:") },

    { Block::Subheading, QT_TRANSLATE_NOOP("rulessheet", "3.5. The order of the cards") },
    { Block::Paragraph, QT_TRANSLATE_NOOP("rulessheet", "The cards rank in the usual order, from highest to lowest:") },
    { Block::Strong, QT_TRANSLATE_NOOP("rulessheet", "A > K > Q > J > 10 > 9 > 8 > 7 > 6 > 5 > 4 > 3") },

    { Block::Subheading, QT_TRANSLATE_NOOP("rulessheet", "3.6. Playing on") },
    { Block::Paragraph, QT_TRANSLATE_NOOP("rulessheet", "The player who wins the trick takes all the cards played and puts them in a pile in front of them.") },
    { Block::Paragraph, QT_TRANSLATE_NOOP("rulessheet", "They then start the next trick, with a card of their choice.") },
    { Block::Paragraph, QT_TRANSLATE_NOOP("rulessheet", "The round goes on like this until no player has a card left.") },

    { Block::Heading, QT_TRANSLATE_NOOP("rulessheet", "4. Scoring") },
    { Block::Paragraph, QT_TRANSLATE_NOOP("rulessheet", "At the end of each round, each player says how many tricks they won, and that number is compared with their bid.") },
    { Block::Paragraph, QT_TRANSLATE_NOOP("rulessheet", "The points are worked out like this:") },
    { Block::Bullet, QT_TRANSLATE_NOOP("rulessheet", "the player scores 5 points, plus the number of tricks they bid."), QT_TRANSLATE_NOOP("rulessheet", "Exact bid:") },
    { Block::Bullet, QT_TRANSLATE_NOOP("rulessheet", "the player loses the difference between the tricks they bid and the tricks they won."), QT_TRANSLATE_NOOP("rulessheet", "Missed bid:") },
    { Block::Paragraph, QT_TRANSLATE_NOOP("rulessheet", "Examples:") },
    { Block::Bullet, QT_TRANSLATE_NOOP("rulessheet", "You bid 2 and won 2 tricks: you score 5 + 2 = 7 points.") },
    { Block::Bullet, QT_TRANSLATE_NOOP("rulessheet", "You bid 3 and won 1 trick: you lose 2 points.") },
    { Block::Bullet, QT_TRANSLATE_NOOP("rulessheet", "You bid 1 and won 4 tricks: you lose 3 points.") },
    { Block::Paragraph, QT_TRANSLATE_NOOP("rulessheet", "five exact bids in a row earn a bonus of 10 points, and five missed bids in a row cost 10 points. After a bonus or a penalty, the count starts again. The 1-card rounds neither add to a run nor break one."), QT_TRANSLATE_NOOP("rulessheet", "Runs:") },
    { Block::Paragraph, QT_TRANSLATE_NOOP("rulessheet", "The points are added to the player's total, or taken from it.") },

    { Block::Heading, QT_TRANSLATE_NOOP("rulessheet", "5. Who starts") },
    { Block::Paragraph, QT_TRANSLATE_NOOP("rulessheet", "One player starts the first round: they bid first and play the first card.") },
    { Block::Paragraph, QT_TRANSLATE_NOOP("rulessheet", "Each round after that is started by the next player round the table, so the start passes from player to player for the whole game.") },

    { Block::Heading, QT_TRANSLATE_NOOP("rulessheet", "6. The winner") },
    { Block::Paragraph, QT_TRANSLATE_NOOP("rulessheet", "When all the rounds have been played, the player with the most points wins.") },
});
// clang-format on

QString translated(const char* text)
{
    return QCoreApplication::translate("rulessheet", text).toHtmlEscaped();
}

// A colour as Qt's rich text reads one, its alpha included.
QString css(const QColor& colour)
{
    return QStringLiteral("rgba(%1, %2, %3, %4)")
        .arg(colour.red())
        .arg(colour.green())
        .arg(colour.blue())
        .arg(colour.alphaF());
}

QString deckTable(const Theme::TablePalette& palette)
{
    // Rules under the headings and each row, as the sheets' own tables have.
    const QString head =
        QStringLiteral("<th%1 style=\"border-bottom-width: 1px; border-bottom-style: "
                       "solid; border-bottom-color: %2;\">%3</th>");
    const QString cell =
        QStringLiteral("<td style=\"border-bottom-width: 1px; border-bottom-style: "
                       "solid; border-bottom-color: %1;\">%2</td>");

    QString html = QStringLiteral("<table width=\"100%\" cellspacing=\"0\" cellpadding=\"6\" "
                                  "style=\"border-collapse: collapse; margin-bottom: 12px;\"><tr>");

    // A narrow players' column, which leaves the ranks room.
    html += head.arg(QStringLiteral(" width=\"120\""), css(palette.sheetHeadRule),
                     translated(QT_TRANSLATE_NOOP("rulessheet", "Players")));
    html += head.arg(QString(), css(palette.sheetHeadRule),
                     translated(QT_TRANSLATE_NOOP("rulessheet", "Cards used from each suit")));
    html += QStringLiteral("</tr>");

    for(unsigned int seats = 2; seats <= 6; seats++)
    {
        html += QStringLiteral("<tr>");
        html += cell.arg(css(palette.sheetRowRule), QString::number(seats));
        html += cell.arg(css(palette.sheetRowRule), rulessheet::deckRanks(seats));
        html += QStringLiteral("</tr>");
    }

    return html + QStringLiteral("</table>");
}

}

QString rulessheet::fullRulesHtml(const Theme::TablePalette& palette)
{
    const QString heading = fonts::heading().family();

    QString html =
        QStringLiteral("<html><head><style>"
                       "h2 { font-family: '%1'; font-size: 22px; font-weight: normal; color: %2;"
                       " margin-top: 22px; margin-bottom: 8px; }"
                       "h3 { font-size: 17px; font-weight: bold; color: %3; margin-top: 14px;"
                       " margin-bottom: 6px; }"
                       "p { margin-top: 0px; margin-bottom: 8px; line-height: 135%; }"
                       "li { margin-bottom: 4px; line-height: 135%; }"
                       "ul, ol { margin-top: 0px; margin-bottom: 8px; }"
                       "th { font-size: 13px; font-weight: bold; color: %4; text-align: left;"
                       " text-transform: uppercase; letter-spacing: 1.5px; }"
                       "</style></head><body>")
            .arg(heading, css(palette.goldBright), css(palette.gold), css(palette.muted));

    std::optional<Block> list;

    for(const Part& part : fullRules)
    {
        const bool listed = part.block == Block::Bullet || part.block == Block::Numbered;

        if(list && (!listed || part.block != *list))
        {
            html += *list == Block::Bullet ? QStringLiteral("</ul>") : QStringLiteral("</ol>");
            list.reset();
        }

        if(listed && !list)
        {
            html += part.block == Block::Bullet ? QStringLiteral("<ul>") : QStringLiteral("<ol>");
            list = part.block;
        }

        QString words = part.text ? translated(part.text) : QString();

        if(part.term)
            words = QStringLiteral("<b>%1</b> %2").arg(translated(part.term), words);

        switch(part.block)
        {
        case Block::Heading:    html += QStringLiteral("<h2>%1</h2>").arg(words); break;
        case Block::Subheading: html += QStringLiteral("<h3>%1</h3>").arg(words); break;
        case Block::Paragraph:  html += QStringLiteral("<p>%1</p>").arg(words); break;
        case Block::Strong:     html += QStringLiteral("<p><b>%1</b></p>").arg(words); break;
        case Block::Bullet:
        case Block::Numbered:   html += QStringLiteral("<li>%1</li>").arg(words); break;
        case Block::DeckTable:  html += deckTable(palette); break;
        }
    }

    if(list)
        html += *list == Block::Bullet ? QStringLiteral("</ul>") : QStringLiteral("</ol>");

    return html + QStringLiteral("</body></html>");
}

namespace
{

// The tallest the two views grow on a tall page, about twenty lines of the full
// rules: taller, and a reader's eye has too far to travel.
constexpr int tallestViews = 460;

// And the shortest, on a page too short for anything more: a few lines of either.
constexpr int shortestViews = 120;

// The full rules: a page of rich text that scrolls on its own, under the sheet's
// title, switch and Close, which stay where they are.
class RulesText : public QTextBrowser
{
public:
    explicit RulesText(QWidget* parent) : QTextBrowser(parent)
    {
        setFrameShape(QFrame::NoFrame);
        setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        setOpenLinks(false);
        setTabChangesFocus(true);

        // A Tab stop, so the keyboard can scroll it.
        setFocusPolicy(Qt::StrongFocus);

        // The sheet's panel shows through, as it does behind every other line.
        setAutoFillBackground(false);
        viewport()->setAutoFillBackground(false);

        document()->setDocumentMargin(0);

        // Room between the words and the scroll bar.
        setViewportMargins(0, 0, 14, 0);
    }

    // As wide as a full sheet's content, so the sheet keeps its whole width.
    [[nodiscard]] QSize sizeHint() const override
    {
        return QSize(sheet::contentWidth, tallestViews);
    }
};

}

RulesSheet::RulesSheet(QWidget* parent) : Overlay(parent)
{
    QWidget* panel = this->panel();
    QVBoxLayout* inside = panelLayout();

    QLabel* title = new QLabel(QCoreApplication::translate("rulessheet", "Rules"), panel);
    title->setObjectName(QStringLiteral("rulesTitle"));
    dress(title, sheet::Role::Title);

    inside->addWidget(title);
    inside->addSpacing(14);

    views = new SheetSwitch({ QCoreApplication::translate("rulessheet", "At a glance"),
                              QCoreApplication::translate("rulessheet", "Full rules") },
                            panel);
    views->setObjectName(QStringLiteral("rulesViews"));
    views->option(0)->setObjectName(QStringLiteral("rulesGlance"));
    views->option(1)->setObjectName(QStringLiteral("rulesFull"));

    inside->addWidget(views, 0, Qt::AlignHCenter);
    inside->addSpacing(18);

    pages = new QStackedWidget(panel);
    pages->setObjectName(QStringLiteral("rulesPages"));

    // The list scrolls only on a page too short for it and the switch both, so the
    // sheet itself never scrolls. Transparent and frameless, as the sheet's body is.
    QScrollArea* glanceScroll = new QScrollArea(pages);
    glanceScroll->setFrameShape(QFrame::NoFrame);
    glanceScroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    glanceScroll->setWidgetResizable(true);
    glanceScroll->setFocusPolicy(Qt::NoFocus);
    glanceScroll->setAutoFillBackground(false);
    glanceScroll->viewport()->setAutoFillBackground(false);

    glancePage = new QWidget;
    QVBoxLayout* glance = new QVBoxLayout(glancePage);
    glance->setContentsMargins(0, 0, 0, 0);
    glance->setSpacing(0);

    // A bulleted list, as the mock-up's <ul>. Rich text for the bullets only:
    // every line is escaped on its way in, so nothing in it is read as markup.
    rules = new QLabel(glancePage);
    rules->setObjectName(QStringLiteral("rulesText"));
    rules->setTextFormat(Qt::RichText);
    dress(rules, sheet::Role::Body);

    // max-width: 62ch in the mock-up - 62 of the font's zeros - so a line is as
    // long as reads comfortably whatever the sheet's width. A maximum and not a
    // width, so a sheet narrowed by a small window narrows the list with it.
    rules->setMaximumWidth(static_cast<int>(
        std::ceil(62.0 * QFontMetricsF(rules->font()).horizontalAdvance(QLatin1Char('0')))));

    // In a row with a stretch after it, not straight in the column: a column asks a
    // label how tall it is at the column's whole width, past the label's maximum,
    // and under-counts the lines it wraps to.
    QHBoxLayout* row = new QHBoxLayout;
    row->setContentsMargins(0, 0, 0, 0);
    row->addWidget(rules, 1);
    row->addStretch(0);

    glance->addLayout(row);

    // The list keeps to the top when the full rules make the space taller.
    glance->addStretch(1);

    glanceScroll->setWidget(glancePage);
    glancePage->setAutoFillBackground(false);

    fullRules = new RulesText(pages);
    fullRules->setObjectName(QStringLiteral("rulesFullText"));
    fullRules->setFont(sheet::fontFor(sheet::Role::Body));

    pages->addWidget(glanceScroll);
    pages->addWidget(fullRules);

    // A fixed height, which fitViews() sets, so both views take the same space.
    pages->setFixedHeight(0);

    inside->addWidget(pages);

    closeButton = new SheetButton(QCoreApplication::translate("rulessheet", "Close"),
                                  SheetButton::Kind::Primary, panel);
    closeButton->setObjectName(QStringLiteral("rulesClose"));
    closeButton->setDefault(true);

    addActions({ closeButton });

    connect(closeButton, &QPushButton::clicked, this, &RulesSheet::closeRequested);
    connect(views, &SheetSwitch::currentChanged, pages, &QStackedWidget::setCurrentIndex);

    themeChanged();
}

RulesSheet::View RulesSheet::view() const
{
    return views->current() == 1 ? View::Full : View::Glance;
}

void RulesSheet::setView(View view)
{
    views->setCurrent(view == View::Full ? 1 : 0);
}

void RulesSheet::showRules(const newgame::Config& config)
{
    // .sheet ul: lines 1.5 tall. Qt's list indent is the document's, which leaves
    // the bullets where Qt puts them rather than the mock-up's 20 in.
    QString list =
        QStringLiteral("<ul style=\"margin-left: 0px; margin-top: 0px; -qt-list-indent: 1;\">");

    for(const QString& line : rulessheet::linesFor(config))
        list += QStringLiteral("<li style=\"line-height: 150%;\">") + line.toHtmlEscaped()
              + QStringLiteral("</li>");

    list += QStringLiteral("</ul>");

    rules->setText(list);

    fitViews();
    placeSheet();
}

void RulesSheet::focusDefault()
{
    closeButton->setFocus(Qt::OtherFocusReason);
}

void RulesSheet::resizeEvent(QResizeEvent* event)
{
    fitViews();
    Overlay::resizeEvent(event);
}

void RulesSheet::contentWidthChanged()
{
    // A narrower list wraps to more lines.
    fitViews();
}

void RulesSheet::themeChanged()
{
    // Built before the constructor has made it, when Overlay's own constructor sets
    // the first theme.
    if(fullRules == nullptr)
        return;

    fullRules->setHtml(rulessheet::fullRulesHtml(theme().table));
}

void RulesSheet::fitViews()
{
    const int across = contentWidth();
    const int glance = glancePage->hasHeightForWidth() ? glancePage->heightForWidth(across)
                                                       : glancePage->sizeHint().height();

    // What the sheet holds besides the views: their fixed height comes back out.
    const int padding = 2 * (sheet::border + sheet::paddingX);
    QWidget* plaque = panel();
    const int whole = plaque->hasHeightForWidth() ? plaque->heightForWidth(across + padding)
                                                  : plaque->sizeHint().height();
    const int around = whole - pages->minimumHeight();

    const int room = std::max(0, height() - 2 * sheet::pageMargin) - around;
    const int fitted = std::max(shortestViews, std::min(room, std::max(glance, tallestViews)));

    if(pages->minimumHeight() != fitted)
        pages->setFixedHeight(fitted);
}
