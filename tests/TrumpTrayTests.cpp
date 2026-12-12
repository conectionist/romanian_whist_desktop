#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include "RomanianTranslation.h"
#include "TableFixtures.h"
#include "paint/CardRenderer.h"
#include "paint/Fonts.h"
#include "paint/Theme.h"
#include "table/CardItem.h"
#include "table/TableScene.h"
#include "table/TableSpace.h"
#include "table/TrumpTrayItem.h"

#include <romanian_whist/Card.h>

#include <QFont>
#include <QFontMetricsF>
#include <QImage>
#include <QPainter>
#include <QString>
#include <QStringList>

#include <cmath>
#include <memory>
#include <optional>

using romanian_whist::Card;
using romanian_whist::Rank;
using romanian_whist::Suit;

namespace
{

GameSnapshot withTrump(GameSnapshot snapshot, std::optional<Card> trump)
{
    snapshot.hasTrump = trump.has_value();

    if(trump)
        snapshot.trump = *trump;

    return snapshot;
}

}

TEST_CASE("The trump's tray waits for a game, then lies in the middle under the trick", "[tray]")
{
    TableScene scene;

    REQUIRE(scene.trumpTrayItem());
    REQUIRE_FALSE(scene.trumpTrayItem()->isVisible());

    scene.setSnapshot(std::make_shared<const GameSnapshot>(
        withTrump(fullTable(), Card(Rank::Seven, Suit::Clubs))));

    const TrumpTrayItem* tray = scene.trumpTrayItem();

    REQUIRE(tray->isVisible());
    REQUIRE(tray->pos() == tablespace::centre);
    REQUIRE(tray->zValue() == tablespace::z::trumpTray);
    REQUIRE(tray->zValue() > tablespace::z::table);
    REQUIRE(tray->zValue() < tablespace::z::playedCards);
}

TEST_CASE("The trump lies in the tray at a played card's size", "[tray]")
{
    TableScene scene;

    for(const unsigned int seats : { 4U, 6U })
    {
        INFO("seats " << seats);

        GameSnapshot snapshot = withTrump(fullTable(), Card(Rank::Queen, Suit::Hearts));
        snapshot.seats.resize(seats);
        snapshot.betsPlaced = seats;
        snapshot.table.clear();

        scene.setSnapshot(std::make_shared<const GameSnapshot>(snapshot));

        const CardItem* trump = scene.trumpTrayItem()->trumpCard();

        REQUIRE(trump->isVisible());
        REQUIRE(trump->pos() == QPointF());
        REQUIRE(trump->cardSize()
                == QSizeF(CardRenderer::sizeForHeight(tablespace::playedCardHeight(seats))));

        // The tray is the card with its air and frame on every side.
        const qreal margin = 2.0 * (tablespace::trumpTrayAir + tablespace::trumpTrayFrame);
        REQUIRE(trumptray::trayRect(seats).size() == trump->cardSize() + QSizeF(margin, margin));
    }
}

TEST_CASE("A round of 8 leaves the tray empty, its words showing", "[tray]")
{
    TableScene scene;

    scene.setSnapshot(std::make_shared<const GameSnapshot>(
        withTrump(fullTable(), Card(Rank::Seven, Suit::Clubs))));
    REQUIRE(scene.trumpTrayItem()->trumpCard()->isVisible());

    scene.setSnapshot(std::make_shared<const GameSnapshot>(withTrump(fullTable(), std::nullopt)));

    REQUIRE(scene.trumpTrayItem()->isVisible());
    REQUIRE_FALSE(scene.trumpTrayItem()->trumpCard()->isVisible());
}

TEST_CASE("The tray's words keep the 8 with the word before it", "[tray]")
{
    QFont font = fonts::heading();
    font.setPixelSize(100);

    const QFontMetricsF metrics(font);
    const QString text = QStringLiteral("No trump in rounds of 8");

    // Narrow enough that "of 8" would not fit after "rounds": the 8 goes down with "of", never alone.
    const qreal width = metrics.horizontalAdvance(QStringLiteral("rounds of"));
    const QStringList lines = trumptray::lines(text, font, width);

    REQUIRE(lines.join(QLatin1Char(' ')) == text);
    REQUIRE(lines.last() != QStringLiteral("8"));
    REQUIRE(lines.last().endsWith(QStringLiteral(" 8")));

    // Wide enough for the whole of it, one line.
    REQUIRE(trumptray::lines(text, font, metrics.horizontalAdvance(text) + 1.0)
            == QStringList{ text });
}

TEST_CASE("The tray's words are the game's language", "[tray]")
{
    REQUIRE(trumptray::label() == QStringLiteral("Trump"));
    REQUIRE(trumptray::floorText() == QStringLiteral("No trump in rounds of 8"));

    const RomanianTranslation romanian;

    REQUIRE(trumptray::label() == QStringLiteral("Atu"));
    REQUIRE(trumptray::floorText() == QString::fromUtf8("Nu există atu la jocurile de 8"));
}

TEST_CASE("The tray is drawn once per ratio, and the wood, floor and sash are on it", "[tray]")
{
    TableScene scene;
    scene.setTheme(Theme::dark());

    // Nothing on the felt over the tray.
    GameSnapshot snapshot = withTrump(fullTable(), std::nullopt);
    snapshot.table.clear();
    scene.setSnapshot(std::make_shared<const GameSnapshot>(snapshot));

    const TrumpTrayItem* tray = scene.trumpTrayItem();
    const QRectF rect = trumptray::trayRect(6);

    QImage image(QSize(400, 400), QImage::Format_ARGB32_Premultiplied);

    const auto draw = [&]
    {
        image.fill(Qt::black);
        QPainter painter(&image);
        scene.render(&painter, QRectF(0.0, 0.0, 400.0, 400.0),
                     QRectF(tablespace::centre - QPointF(200.0, 200.0), QSizeF(400.0, 400.0)));
    };

    draw();
    const std::size_t once = tray->renders();
    draw();

    REQUIRE(once >= 1);
    REQUIRE(tray->renders() == once);

    const auto pixel = [&](QPointF local)
    {
        return image.pixelColor((QPointF(200.0, 200.0) + local).toPoint());
    };

    // The frame is wood, brown: more red than green or blue.
    const QColor frame = pixel(QPointF(0.0, rect.top() + tablespace::trumpTrayFrame / 2.0));
    REQUIRE(frame.red() > frame.green());
    REQUIRE(frame.red() > frame.blue());

    // The floor, a dark green, to the left of the words.
    const QColor floor = pixel(QPointF(rect.left() + 14.0, 40.0));
    REQUIRE(floor.green() > floor.red());
    REQUIRE(floor.lightness() < 80);

    // The sash, burgundy, across the bottom right corner: its middle is 37 in from the corner at
    // four seats, and this is between its word and its gold edge.
    const qreal k = tablespace::playedCardHeight(6) / tablespace::playedCardHeight(4);
    const qreal in = (37.0 - 10.0 / std::sqrt(2.0)) * k;
    const Theme::TablePalette table = Theme::dark().table;
    const QColor sash = pixel(QPointF(rect.right() - in, rect.bottom() - in));
    REQUIRE(sash.red() > 2 * sash.green());
    REQUIRE(std::abs(sash.red() - table.sash.red()) < 60);
}

TEST_CASE("The tray says where its frame is, without the shadow", "[tray][tutorial]")
{
    TableScene scene;
    scene.setSnapshot(std::make_shared<const GameSnapshot>(
        withTrump(fullTable(), Card(Rank::Seven, Suit::Clubs))));

    const TrumpTrayItem* tray = scene.trumpTrayItem();

    CHECK(tray->frameRect() == trumptray::trayRect(6));
    CHECK(tray->boundingRect().contains(tray->frameRect()));
    CHECK(tray->boundingRect() != tray->frameRect());
}
