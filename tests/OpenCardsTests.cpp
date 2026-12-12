#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

#include "CardStringMaker.h"

#include "core/GameSnapshot.h"
#include "engine/Prompts.h"
#include "paint/CardRenderer.h"
#include "paint/CardShadow.h"
#include "paint/Theme.h"
#include "table/OpenCardsItem.h"
#include "table/RackItem.h"
#include "table/RoundPanelItem.h"
#include "table/ScoreboardItem.h"
#include "table/TableButtonItem.h"
#include "table/TableLayout.h"
#include "table/TableScene.h"
#include "table/TrickPanelItem.h"

#include <romanian_whist/Card.h>

#include <QGraphicsItem>
#include <QRectF>
#include <QSizeF>

#include <cstddef>
#include <memory>
#include <string>
#include <vector>

using romanian_whist::Card;
using romanian_whist::Rank;
using romanian_whist::Suit;

namespace
{

const std::vector<Card> deck = {
    Card(Rank::Ace, Suit::Clubs),      Card(Rank::Ace, Suit::Spades),
    Card(Rank::Seven, Suit::Diamonds), Card(Rank::King, Suit::Clubs),
    Card(Rank::Nine, Suit::Spades),    Card(Rank::Nine, Suit::Diamonds),
    Card(Rank::Nine, Suit::Clubs),     Card(Rank::Jack, Suit::Hearts)
};

// A table of `seatCount` where you sit at seat 0 and everyone else holds `cards` open cards.
GameSnapshot tableOf(unsigned int seatCount, std::size_t cards)
{
    GameSnapshot snapshot;
    snapshot.humanSeat = 0;
    snapshot.roundNumber = 1;
    snapshot.roundCount = 1;
    snapshot.trickCount = static_cast<unsigned int>(cards);
    snapshot.phase = romanian_whist::GamePhase::Betting;
    snapshot.openHands = true;
    snapshot.seats.resize(seatCount);

    for(unsigned int i = 0; i < seatCount; i++)
    {
        SeatView& seat = snapshot.seats[i];
        seat.seatIndex = i;
        seat.name = "Seat " + std::to_string(i);
        seat.cardsLeft = static_cast<unsigned int>(cards);
        seat.isHuman = i == 0;

        if(i == 0)
            continue;

        for(std::size_t c = 0; c < cards; c++)
            seat.openHand.push_back(HandEntry{ deck[(c + i) % deck.size()] });
    }

    return snapshot;
}

// Where an item's rect is in the viewport's pixels.
QRectF inPixels(const tablelayout::Layout& layout, const QGraphicsItem& item, const QRectF& rect)
{
    return layout.transform().mapRect(item.mapRectToScene(rect));
}

std::vector<RackItem*> racksOf(const TableScene& scene)
{
    std::vector<RackItem*> racks;

    for(QGraphicsItem* item : scene.items())
    {
        if(auto* rack = dynamic_cast<RackItem*>(item))
            racks.push_back(rack);
    }

    return racks;
}

// Everything the open cards must stay clear of, in pixels, by name for the failure message.
struct Named
{
    std::string name;
    QRectF rect;
};

std::vector<Named> neighboursOf(const TableScene& scene, const tablelayout::Layout& layout)
{
    const auto whole = [&](const QGraphicsItem& item, QSizeF size)
    {
        return inPixels(layout, item, QRectF(QPointF(), size));
    };

    std::vector<Named> named = {
        { "trick panel", whole(*scene.trickPanelItem(), scene.trickPanelItem()->size()) },
        { "trick panel's room", layout.trick },
        { "scoreboard", whole(*scene.scoreboardItem(), scene.scoreboardItem()->size()) },
        { "round panel", whole(*scene.roundPanelItem(), scene.roundPanelItem()->size()) },
        { "Round history", whole(*scene.historyButton(), scene.historyButton()->size()) },
        { "Last trick", whole(*scene.lastTrickButton(), scene.lastTrickButton()->size()) },
        { "score tab", layout.scoreTab },
        { "trick tab", layout.trickTab },
        { "your hand", layout.fan }
    };

    for(std::size_t seat = 0; seat < layout.seats.size(); seat++)
        named.push_back({ "name panel " + std::to_string(seat), layout.seats[seat] });

    return named;
}

// What the open cards of every seat but yours must not touch, at a window of `size`.
void requireClear(TableScene& scene, QSizeF size)
{
    const tablelayout::Layout layout = scene.fitTo(size, false);
    const QRectF window(QPointF(), size);

    for(std::size_t seat = 1; seat < scene.lastSnapshot()->seats.size(); seat++)
    {
        const OpenCardsItem* open = scene.openCardsItem(seat);
        REQUIRE(open != nullptr);
        REQUIRE(open->isVisible());

        const QRectF row = inPixels(layout, *open, open->rowRect());
        INFO("seat " << seat << " row " << row.left() << "," << row.top() << " " << row.width()
                     << "x" << row.height() << " in a window of " << size.width() << "x"
                     << size.height());

        CHECK(window.contains(row));

        for(const Named& other : neighboursOf(scene, layout))
        {
            // The row's own seat's panel is among them: the row stands clear of it by a gap.
            INFO("against " << other.name << " " << other.rect.left() << "," << other.rect.top()
                            << " " << other.rect.width() << "x" << other.rect.height());
            CHECK_FALSE(row.intersects(other.rect));
        }
    }
}

}

TEST_CASE("A row of open cards stands a card and a gap apart, from the left", "[table][tutorial]")
{
    const QSizeF card = CardRenderer::sizeForHeight(opencards::cardHeight);
    REQUIRE(opencards::cardSize() == card);

    const qreal natural = card.width() + opencards::gap;

    CHECK(opencards::pitchFor(3, 1.0e6) == natural);
    CHECK(opencards::slot(0, natural).topLeft() == QPointF(0.0, 0.0));
    CHECK(opencards::slot(2, natural).left() == 2.0 * natural);
    CHECK(opencards::rowRect(3, natural).width() == 2.0 * natural + card.width());
    CHECK(opencards::rowRect(0, natural).isEmpty());

    // With less room the cards close up, to a quarter of a card apart at the least.
    const qreal room = 4.0 * card.width();
    const qreal closed = opencards::pitchFor(8, room);

    CHECK(closed < natural);
    CHECK(opencards::rowRect(8, closed).width() <= room + 1e-9);
    CHECK(opencards::pitchFor(8, 1.0) == card.width() / 4.0);

    // One card, or none, has nothing to close up.
    CHECK(opencards::pitchFor(1, 1.0) == natural);
}

TEST_CASE("The cards are as tall as the table's scale allows, between a least and a most",
          "[table][tutorial]")
{
    const auto heightAt = [](QSizeF window)
    {
        TableScene scene;
        scene.setTheme(Theme::dark());
        scene.setSnapshot(std::make_shared<const GameSnapshot>(tableOf(4, 3)));

        return opencards::pixelHeight(scene.fitTo(window, false));
    };

    CHECK(heightAt(QSizeF(1920, 1034)) == Catch::Approx(100.0).margin(0.5));
    CHECK(heightAt(QSizeF(1366, 640)) == Catch::Approx(72.0).margin(0.5));
    CHECK(heightAt(QSizeF(4000, 2100)) == opencards::mostHeight);
    CHECK(heightAt(QSizeF(1000, 500)) == opencards::leastHeight);
}

TEST_CASE("An open cards item shows the cards it is given, face up and in order",
          "[table][tutorial]")
{
    CardRenderer renderer;
    cardshadow::Cache shadows;
    OpenCardsItem item(&renderer, &shadows);
    item.setTheme(Theme::dark());

    const Card a(Rank::Ace, Suit::Clubs);
    const Card b(Rank::Jack, Suit::Hearts);
    const Card c(Rank::Eight, Suit::Diamonds);

    item.setCards({ HandEntry{ a }, HandEntry{ b }, HandEntry{ c } });

    REQUIRE(item.cards() == std::vector<Card>{ a, b, c });

    const qreal natural = opencards::pitchFor(3, 1.0e6);

    CHECK(item.slotRect(0) == opencards::slot(0, natural));
    CHECK(item.rectOf(b) == opencards::slot(1, natural));
    CHECK(item.rectOf(c) == opencards::slot(2, natural));
    CHECK_FALSE(item.rectOf(Card(Rank::Seven, Suit::Spades)));

    std::size_t shown = 0;

    for(const QGraphicsItem* child : item.childItems())
        shown += child->isVisibleTo(&item) ? 1 : 0;

    CHECK(shown == 3);

    // The middle card is played: the card after it closes up, and the row keeps its left edge.
    item.setCards({ HandEntry{ a }, HandEntry{ c } });

    CHECK(item.rectOf(a) == opencards::slot(0, natural));
    CHECK(item.rectOf(c) == opencards::slot(1, natural));
    CHECK_FALSE(item.rectOf(b));
    CHECK(item.rowRect().left() == 0.0);

    shown = 0;

    for(const QGraphicsItem* child : item.childItems())
        shown += child->isVisibleTo(&item) ? 1 : 0;

    CHECK(shown == 2);

    // A hand is at most eight cards, and the row is no wider than room for them.
    std::vector<HandEntry> many;

    for(std::size_t i = 0; i < deck.size() + 2; i++)
        many.push_back(HandEntry{ deck[i % deck.size()] });

    item.setCards(many);

    CHECK(item.cards().size() == 8);
    CHECK(item.boundingRect().contains(item.rowRect()));

    item.setCards({});

    CHECK(item.cards().empty());
    CHECK(item.rowRect().isEmpty());
}

TEST_CASE("A narrow room closes the row up and a wide one opens it again", "[table][tutorial]")
{
    CardRenderer renderer;
    cardshadow::Cache shadows;
    OpenCardsItem item(&renderer, &shadows);

    std::vector<HandEntry> five;

    for(std::size_t i = 0; i < 5; i++)
        five.push_back(HandEntry{ deck[i] });

    item.setCards(five);

    const qreal wide = item.rowRect().width();
    const qreal room = 3.0 * opencards::cardSize().width();

    item.setRoom(room);

    CHECK(item.rowRect().width() <= room + 1e-9);
    CHECK(item.rowRect().left() == 0.0);

    // Every card is still on the row, in order, the last one over the others.
    CHECK(item.slotRect(4).left() > item.slotRect(0).left());

    item.setRoom(1.0e6);

    CHECK(item.rowRect().width() == wide);
}

TEST_CASE("Open cards stand beside the top seat's panel and below the others'", "[table][tutorial]")
{
    TableScene scene;
    scene.setTheme(Theme::dark());
    scene.setSnapshot(std::make_shared<const GameSnapshot>(tableOf(4, 3)));

    const QSizeF window(1920.0, 1034.0);
    const tablelayout::Layout layout = scene.fitTo(window, false);

    for(std::size_t seat = 1; seat < 4; seat++)
    {
        const OpenCardsItem* open = scene.openCardsItem(seat);
        REQUIRE(open->isVisible());
        REQUIRE(open->cards().size() == 3);

        const QRectF row = inPixels(layout, *open, open->rowRect());

        // Seat 2 stands opposite you, at the top; seats 1 and 3 are at your left and right.
        const QRectF panel = layout.seats[seat];
        INFO("seat " << seat);

        if(seat == 2)
        {
            CHECK(row.left() > panel.right());
            CHECK(row.top() >= panel.top());
            CHECK(row.bottom() <= panel.bottom());
        }
        else
        {
            CHECK(row.top() > panel.bottom());
            CHECK(row.left() >= panel.left());
            CHECK(row.left() <= panel.left() + 0.1 * panel.width());
        }
    }

    // Yours has none, whatever the table shows.
    CHECK_FALSE(scene.openCardsItem(0)->isVisible());
}

TEST_CASE("Open cards stay clear of every panel at the largest and the smallest window",
          "[table][tutorial]")
{
    const QSizeF window = GENERATE(QSizeF(1920.0, 1034.0), QSizeF(1366.0, 640.0));
    const std::size_t cards = GENERATE(std::size_t(1), std::size_t(3), std::size_t(8));

    INFO("a window of " << window.width() << "x" << window.height() << ", " << cards << " cards");

    TableScene scene;
    scene.setTheme(Theme::dark());

    // The trick panel in play, at its tallest: the cards played, and a prompt for a card.
    GameSnapshot snapshot = tableOf(4, cards);
    snapshot.phase = romanian_whist::GamePhase::Playing;
    snapshot.trickNumber = 1;
    snapshot.hasLeadSuit = true;
    snapshot.leadSuit = Suit::Hearts;
    snapshot.table = { PlayedCardView{ 1, Card(Rank::Ace, Suit::Hearts), true } };
    snapshot.hand = { HandEntry{ Card(Rank::Two, Suit::Hearts) },
                      HandEntry{ Card(Rank::Three, Suit::Clubs) } };
    snapshot.activeSeat = 0;

    scene.setSnapshot(std::make_shared<const GameSnapshot>(snapshot));

    PlayPrompt prompt;
    prompt.entries = { HandEntry{ Card(Rank::Two, Suit::Hearts), true },
                       HandEntry{ Card(Rank::Three, Suit::Clubs), false } };
    prompt.handIndex = { 0, 1 };
    scene.trickPanelItem()->setPrompt(prompt);

    requireClear(scene, window);
}

TEST_CASE("Open cards leave the racks as they were", "[table][tutorial]")
{
    TableScene scene;
    scene.setTheme(Theme::dark());
    scene.setSnapshot(std::make_shared<const GameSnapshot>(tableOf(4, 3)));
    scene.fitTo(QSizeF(1920.0, 1034.0), false);

    // Three backs in each rack on the rim, and no face: the open cards are another item.
    std::size_t withCards = 0;

    for(const RackItem* rack : racksOf(scene))
    {
        if(rack->shown().count == 0)
            continue;

        withCards++;
        CHECK(rack->shown().count == 3);
        CHECK(rack->shown().faces.empty());
    }

    CHECK(withCards == 3);
}

TEST_CASE("Open cards show while the snapshot has them and go when it has none",
          "[table][tutorial]")
{
    TableScene scene;
    scene.setTheme(Theme::dark());
    scene.fitTo(QSizeF(1920.0, 1034.0), false);

    scene.setSnapshot(std::make_shared<const GameSnapshot>(tableOf(4, 3)));
    CHECK(scene.openCardsItem(1)->isVisible());

    // A card played from seat 1: its row has two cards left, the others' three.
    GameSnapshot played = tableOf(4, 3);
    played.seats[1].openHand.erase(played.seats[1].openHand.begin() + 1);
    scene.setSnapshot(std::make_shared<const GameSnapshot>(played));

    CHECK(scene.openCardsItem(1)->cards().size() == 2);
    CHECK(scene.openCardsItem(2)->cards().size() == 3);

    // An ordinary game: no seat's open hand is filled.
    GameSnapshot ordinary = tableOf(4, 3);
    ordinary.openHands = false;

    for(SeatView& seat : ordinary.seats)
        seat.openHand.clear();

    scene.setSnapshot(std::make_shared<const GameSnapshot>(ordinary));

    for(std::size_t seat = 0; seat < 4; seat++)
        CHECK_FALSE(scene.openCardsItem(seat)->isVisible());
}

TEST_CASE("Open cards keep to the window and clear of the panels at every player count",
          "[table][tutorial]")
{
    const unsigned int players = GENERATE(2u, 3u, 5u, 6u);

    TableScene scene;
    scene.setTheme(Theme::dark());
    scene.setSnapshot(std::make_shared<const GameSnapshot>(tableOf(players, 3)));

    INFO(players << " players");
    requireClear(scene, QSizeF(1920.0, 1034.0));
}

TEST_CASE("Open cards beside a spectated table's bottom seat stand right of its panel",
          "[table][tutorial]")
{
    TableScene scene;
    scene.setTheme(Theme::dark());

    GameSnapshot snapshot = tableOf(4, 3);
    snapshot.humanSeat = -1;
    snapshot.seats[0].isHuman = false;

    for(std::size_t c = 0; c < 3; c++)
        snapshot.seats[0].openHand.push_back(HandEntry{ deck[c] });

    scene.setSnapshot(std::make_shared<const GameSnapshot>(snapshot));

    const tablelayout::Layout layout = scene.fitTo(QSizeF(1920.0, 1034.0), false);
    const OpenCardsItem* open = scene.openCardsItem(0);

    REQUIRE(open->isVisible());

    const QRectF row = inPixels(layout, *open, open->rowRect());

    CHECK(row.left() > layout.seats[0].right());
    CHECK(QRectF(QPointF(), QSizeF(1920.0, 1034.0)).contains(row));
}
