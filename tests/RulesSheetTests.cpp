#include <catch2/catch_test_macros.hpp>

#include "ui/NewGameDialog.h"
#include "ui/RulesSheet.h"

#include <romanian_whist/Card.h>
#include <romanian_whist/Scoreboard.h>

#include "paint/Theme.h"
#include "ui/SheetSwitch.h"

#include <QKeyEvent>
#include <QLabel>
#include <QPushButton>
#include <QScrollArea>
#include <QScrollBar>
#include <QStackedWidget>
#include <QStringList>
#include <QTest>
#include <QTextBrowser>
#include <QTextDocumentFragment>

// The menu bar's Rules: the mock-up's showRules(), and the engine's docs/RULES.md behind it, for
// the game the client actually deals.
namespace
{
using romanian_whist::GameStructure;
using romanian_whist::Rank;

// A seated game at `seats`, otherwise the dialog's defaults.
newgame::Config tableOf(unsigned int seats)
{
    newgame::Config config = newgame::defaults();

    config.spectator = false;
    config.bots.clear();
    config.botLevels.clear();

    for(unsigned int i = 1; i < seats; i++)
    {
        config.bots.push_back(PlayerProfile{ "Bot " + std::to_string(i), Gender::Male });
        config.botLevels.push_back(newgame::BotLevel::Random);
    }

    return config;
}

bool anyLineHas(const QStringList& lines, const QString& text)
{
    for(const QString& line : lines)
        if(line.contains(text))
            return true;

    return false;
}

}

TEST_CASE("The deck is two ranks per player down from the Ace", "[rules]")
{
    // RULES.md rule 2's table.
    REQUIRE(rulessheet::lowestRank(2) == Rank::Jack);
    REQUIRE(rulessheet::lowestRank(3) == Rank::Nine);
    REQUIRE(rulessheet::lowestRank(4) == Rank::Seven);
    REQUIRE(rulessheet::lowestRank(5) == Rank::Five);
    REQUIRE(rulessheet::lowestRank(6) == Rank::Three);

    REQUIRE(rulessheet::rankName(Rank::Jack) == QStringLiteral("Jack"));
    REQUIRE(rulessheet::rankName(Rank::Nine) == QStringLiteral("9"));
    REQUIRE(rulessheet::rankName(Rank::Three) == QStringLiteral("3"));
}

TEST_CASE("The rules name the deck for every table size", "[rules]")
{
    const struct
    {
        unsigned int seats;
        const char* expected;
    } tables[] = {
        { 2, "2 players use Ace down to Jack: eight cards each, 16 in all." },
        { 3, "3 players use Ace down to 9: eight cards each, 24 in all." },
        { 4, "4 players use Ace down to 7: eight cards each, 32 in all." },
        { 5, "5 players use Ace down to 5: eight cards each, 40 in all." },
        { 6, "6 players use Ace down to 3: eight cards each, 48 in all." },
    };

    for(const auto& table : tables)
    {
        CAPTURE(table.seats);
        REQUIRE(rulessheet::linesFor(tableOf(table.seats)).front()
                == QString::fromUtf8(table.expected));
    }

    // A watched game counts the bots alone: nobody sits in for you.
    newgame::Config watched = tableOf(4);
    watched.spectator = true;
    REQUIRE(rulessheet::linesFor(watched).front().startsWith(QStringLiteral("3 players")));
}

TEST_CASE("The rules give the schedule in the game's own order", "[rules]")
{
    newgame::Config config = tableOf(4);
    config.endWithForeheadAndHidden = false;

    config.structure = GameStructure::S_181;
    REQUIRE(
        rulessheet::linesFor(config).at(1)
        == QString::fromUtf8("Rounds go 1 (×4), 2, 3 … 7, 8 (×4), 7 … 3, 2, 1 (×4): 24 rounds."));

    config.structure = GameStructure::S_818;
    REQUIRE(
        rulessheet::linesFor(config).at(1)
        == QString::fromUtf8("Rounds go 8 (×4), 7 … 3, 2, 1 (×4), 2, 3 … 7, 8 (×4): 24 rounds."));

    // The appended pair, and the count newgame::roundCount() gives, which is the
    // dialog's own.
    config.endWithForeheadAndHidden = true;
    REQUIRE(newgame::roundCount(config) == 26u);
    REQUIRE(rulessheet::linesFor(config).at(1)
            == QString::fromUtf8("Rounds go 8 (×4), 7 … 3, 2, 1 (×4), 2, 3 … 7, 8 (×4), then a "
                                 "Forehead and a Hidden round: 26 rounds."));
}

TEST_CASE("The rules name the special rounds only when the game deals them", "[rules]")
{
    newgame::Config config = tableOf(4);

    // Neither: not a word about either.
    config.endWithForeheadAndHidden = false;
    config.all1GamesAreForehead = false;

    QStringList lines = rulessheet::linesFor(config);
    REQUIRE_FALSE(anyLineHas(lines, QStringLiteral("Forehead")));
    REQUIRE_FALSE(anyLineHas(lines, QStringLiteral("Hidden")));

    // The appended pair: both explained.
    config.endWithForeheadAndHidden = true;

    lines = rulessheet::linesFor(config);
    REQUIRE(lines.contains(
        QStringLiteral("In a Forehead round you see everyone's card but your own.")));
    REQUIRE(lines.contains(QStringLiteral("In a Hidden round nobody sees any card.")));
    REQUIRE_FALSE(lines.contains(QStringLiteral("Every 1-card round is a Forehead round.")));

    // Every one-card round Forehead, and no Hidden round at all.
    config.endWithForeheadAndHidden = false;
    config.all1GamesAreForehead = true;

    lines = rulessheet::linesFor(config);
    REQUIRE(lines.contains(QStringLiteral("Every 1-card round is a Forehead round.")));
    REQUIRE(lines.contains(
        QStringLiteral("In a Forehead round you see everyone's card but your own.")));
    REQUIRE_FALSE(anyLineHas(lines, QStringLiteral("Hidden")));

    // With both options the appended Hidden round is a 1-card round that is not Forehead, because
    // the engine keeps its type (Scoreboard::initialize()), so the sheet must not say every 1-card
    // round is Forehead.
    config.endWithForeheadAndHidden = true;
    config.all1GamesAreForehead = true;

    lines = rulessheet::linesFor(config);
    REQUIRE(lines.contains(QStringLiteral(
        "Every 1-card round is a Forehead round, except the Hidden round at the end.")));
    REQUIRE_FALSE(lines.contains(QStringLiteral("Every 1-card round is a Forehead round.")));
    REQUIRE(lines.contains(QStringLiteral("In a Hidden round nobody sees any card.")));
}

TEST_CASE("The rules end on trump bidding play and scoring", "[rules]")
{
    const QStringList lines = rulessheet::linesFor(tableOf(4));

    REQUIRE(lines.size() >= 4);

    const QStringList last = lines.mid(lines.size() - 4);

    REQUIRE(
        last.at(0).startsWith(QStringLiteral("Below 8 cards, the next card is turned as trump.")));
    REQUIRE(last.at(1).contains(QStringLiteral("The last bidder may not make the bids add up")));
    REQUIRE(last.at(2) == QStringLiteral("Follow suit if you can, otherwise trump if you can."));

    // RULES.md rule 8's exception, which the mock-up's sheet leaves out.
    REQUIRE(
        last.at(3).contains(QStringLiteral("1-card rounds neither add to a run nor break one")));
}

TEST_CASE("The rules sheet shows every rule and its Close asks to close", "[rules]")
{
    RulesSheet sheet;
    sheet.resize(1000, 700);

    const newgame::Config config = tableOf(5);
    sheet.showRules(config);

    QLabel* text = sheet.findChild<QLabel*>(QStringLiteral("rulesText"));
    REQUIRE(text != nullptr);

    // Escaped on the way in, so the label's plain reading holds each line whole.
    const QString shown = QTextDocumentFragment::fromHtml(text->text()).toPlainText();

    for(const QString& line : rulessheet::linesFor(config))
    {
        CAPTURE(line);
        REQUIRE(shown.contains(line));
    }

    QPushButton* closeButton = sheet.findChild<QPushButton*>(QStringLiteral("rulesClose"));
    REQUIRE(closeButton != nullptr);

    int closed = 0;
    QObject::connect(&sheet, &RulesSheet::closeRequested, [&closed] { closed++; });

    closeButton->click();
    REQUIRE(closed == 1);
}

TEST_CASE("The full rules list each suit's cards for every table size", "[rules]")
{
    REQUIRE(rulessheet::deckRanks(2) == QStringLiteral("A, K, Q, J"));
    REQUIRE(rulessheet::deckRanks(3) == QStringLiteral("A, K, Q, J, 10, 9"));
    REQUIRE(rulessheet::deckRanks(4) == QStringLiteral("A, K, Q, J, 10, 9, 8, 7"));
    REQUIRE(rulessheet::deckRanks(5) == QStringLiteral("A, K, Q, J, 10, 9, 8, 7, 6, 5"));
    REQUIRE(rulessheet::deckRanks(6) == QStringLiteral("A, K, Q, J, 10, 9, 8, 7, 6, 5, 4, 3"));
}

TEST_CASE("The full rules hold every section and the game's own rules", "[rules]")
{
    const QString text =
        QTextDocumentFragment::fromHtml(rulessheet::fullRulesHtml(Theme::dark().table))
            .toPlainText();

    for(const char* heading :
        { "1. Overview", "2. How the game goes", "2.1. Seeing the cards", "3. Playing a round",
          "3.2. Bidding", "4. Scoring", "5. Who starts", "6. The winner" })
    {
        CAPTURE(heading);
        REQUIRE(text.contains(QString::fromUtf8(heading)));
    }

    // One pack, eight cards a player: not two copies of each card.
    REQUIRE(text.contains(QStringLiteral("So the pack holds eight cards for each player.")));
    REQUIRE(text.contains(QStringLiteral("A, K, Q, J, 10, 9, 8, 7, 6, 5, 4, 3")));

    // RULES.md rules 5 and 8, which the game plays by.
    REQUIRE(text.contains(QStringLiteral("The last player to bid may not make the bids add up")));
    REQUIRE(text.contains(QStringLiteral("five exact bids in a row earn a bonus of 10 points")));
    REQUIRE(text.contains(QStringLiteral("The 1-card rounds neither add to a run nor break one.")));

    // Variants are the New Game dialog's, not the rules'.
    REQUIRE_FALSE(text.contains(QStringLiteral("8-1-8")));

    // That nobody has to overtrump goes without saying.
    REQUIRE_FALSE(text.contains(QStringLiteral("overtrump")));
}

TEST_CASE("The rules sheet switches between its two views in the same space", "[rules]")
{
    QWidget page;
    page.resize(1920, 1034);

    RulesSheet sheet(&page);
    sheet.showRules(tableOf(4));
    page.show();
    QCoreApplication::processEvents();

    SheetSwitch* views = sheet.findChild<SheetSwitch*>(QStringLiteral("rulesViews"));
    QStackedWidget* pages = sheet.findChild<QStackedWidget*>(QStringLiteral("rulesPages"));
    QPushButton* glance = sheet.findChild<QPushButton*>(QStringLiteral("rulesGlance"));
    QPushButton* full = sheet.findChild<QPushButton*>(QStringLiteral("rulesFull"));
    QTextBrowser* text = sheet.findChild<QTextBrowser*>(QStringLiteral("rulesFullText"));

    REQUIRE(views != nullptr);
    REQUIRE(pages != nullptr);
    REQUIRE(glance != nullptr);
    REQUIRE(full != nullptr);
    REQUIRE(text != nullptr);

    REQUIRE(sheet.view() == RulesSheet::View::Glance);
    REQUIRE(glance->isChecked());
    REQUIRE_FALSE(text->isVisible());

    const QRect before = sheet.sheetRect();

    full->click();
    QCoreApplication::processEvents();

    REQUIRE(sheet.view() == RulesSheet::View::Full);
    REQUIRE(full->isChecked());
    REQUIRE_FALSE(glance->isChecked());
    REQUIRE(pages->currentWidget() == text);
    REQUIRE(text->isVisible());

    // The sheet does not move or change size as the view changes.
    REQUIRE(sheet.sheetRect() == before);

    // The full rules are longer than their space, so they scroll.
    REQUIRE(text->verticalScrollBar()->maximum() > 0);

    // A second click on the chosen view leaves it chosen.
    full->click();
    REQUIRE(full->isChecked());
    REQUIRE(sheet.view() == RulesSheet::View::Full);

    // Left and Right move between the views, as along a row of tabs.
    QTest::keyClick(full, Qt::Key_Left);
    REQUIRE(sheet.view() == RulesSheet::View::Glance);
    REQUIRE(glance->isChecked());

    QTest::keyClick(glance, Qt::Key_Right);
    REQUIRE(sheet.view() == RulesSheet::View::Full);

    // Opened again, it keeps the view it was left on.
    sheet.showRules(tableOf(4));
    REQUIRE(sheet.view() == RulesSheet::View::Full);
}

TEST_CASE("The rules sheet's views shrink to fit a short page", "[rules]")
{
    QWidget page;
    page.resize(1920, 1034);

    RulesSheet sheet(&page);
    sheet.showRules(tableOf(6));
    page.show();
    QCoreApplication::processEvents();

    QStackedWidget* pages = sheet.findChild<QStackedWidget*>(QStringLiteral("rulesPages"));
    REQUIRE(pages != nullptr);

    const int tall = pages->height();

    // The smallest window the client allows, less its menu bar.
    page.resize(1366, 640);
    QCoreApplication::processEvents();

    REQUIRE(pages->height() < tall);

    // The whole sheet still fits, so only the full rules scroll, never the sheet.
    QScrollArea* body = sheet.findChild<QScrollArea*>(QString(), Qt::FindDirectChildrenOnly);
    REQUIRE(body != nullptr);
    REQUIRE(body->verticalScrollBarPolicy() == Qt::ScrollBarAlwaysOff);
}

TEST_CASE("The keyboard scrolls the rules at a glance when they do not fit", "[rules]")
{
    QWidget page;
    page.resize(709, 495);

    newgame::Config config = tableOf(6);
    config.all1GamesAreForehead = true;
    config.endWithForeheadAndHidden = true;

    RulesSheet sheet(&page);
    sheet.showRules(config);
    page.show();
    QCoreApplication::processEvents();

    QScrollArea* glance = sheet.findChild<QScrollArea*>(QStringLiteral("rulesGlanceScroll"));
    REQUIRE(glance != nullptr);

    QScrollBar* bar = glance->verticalScrollBar();
    REQUIRE(bar->maximum() > 0);

    // A Tab stop on the way round the sheet, as the full rules are.
    bool reached = false;

    for(int i = 0; i < 6 && !reached; i++)
    {
        REQUIRE(sheet.focusNextInside(true));
        reached = page.focusWidget() == glance;
    }

    REQUIRE(reached);

    // Qt's scroll area takes the page keys and the arrows, which reach every line.
    QTest::keyClick(glance, Qt::Key_PageDown);
    REQUIRE(bar->value() > bar->minimum());

    QTest::keyClick(glance, Qt::Key_PageUp);
    REQUIRE(bar->value() == bar->minimum());

    QTest::keyClick(glance, Qt::Key_Down);
    REQUIRE(bar->value() > bar->minimum());
}
