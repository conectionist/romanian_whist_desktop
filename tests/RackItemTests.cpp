#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

#include "CardStringMaker.h"

#include "paint/CardRenderer.h"
#include "paint/Theme.h"
#include "table/RackItem.h"
#include "table/SeatLayout.h"
#include "table/TableSpace.h"

#include <QGraphicsScene>
#include <QImage>
#include <QLineF>
#include <QPainter>
#include <QPixmap>
#include <QPointF>
#include <QPolygonF>
#include <QRectF>
#include <QTransform>

#include <cmath>
#include <numbers>
#include <optional>

using Catch::Approx;
using romanian_whist::Card;
using romanian_whist::Rank;
using romanian_whist::Suit;

// The racks: each opponent's hand standing on the rim, one back per card left, and the Forehead
// card face up in it. The geometry is free functions checked against the mock-up's numbers; the
// item is checked for what it shows, which is where a hidden card would leak.
namespace
{

constexpr qreal degrees = std::numbers::pi / 180.0;

SeatView holding(unsigned int cardsLeft)
{
    SeatView seat;
    seat.seatIndex = 1;
    seat.cardsLeft = cardsLeft;

    return seat;
}

SeatView showing(Card card)
{
    SeatView seat = holding(1);
    seat.hand.push_back(HandEntry{ card, true });

    return seat;
}

// The rect a seat's rack keeps clear of: its panel, grown by 10 (table.js covered()).
QRectF clearOf(const QRectF& panel)
{
    return panel.adjusted(-10.0, -10.0, 10.0, 10.0);
}

}

// ---- where a rack stands ----

TEST_CASE("Every rack stands on the rim clear of its own panel", "[rack]")
{
    for(unsigned int count = 2; count <= 6; count++)
    {
        for(int humanSeat : { 0, -1 })
        {
            for(unsigned int seat = 0; seat < count; seat++)
            {
                INFO(count << " seats, human " << humanSeat << ", seat " << seat);

                // Your seat has no rack: your hand is the fan at the bottom.
                const std::optional<seatlayout::Place> place = seatlayout::place(count, humanSeat,
                                                                                 seat);
                REQUIRE(place);

                if(place->human())
                    continue;

                const QRectF panel = place->panel;
                const QPointF origin = seatlayout::rackOrigin(place->angle.value());

                REQUIRE(QLineF(tablespace::centre, origin).length()
                        == Approx(tablespace::rackRadius));
                REQUIRE_FALSE(clearOf(panel).contains(origin));
            }
        }
    }
}

TEST_CASE("Four players' racks face their panels squarely", "[rack]")
{
    // Left, top and right: each panel's centre is straight out from the table's, and with these
    // panels no rack has to slide.
    REQUIRE(seatlayout::place(4, 0, 1)->angle.value() == Approx(std::numbers::pi));
    REQUIRE(seatlayout::place(4, 0, 2)->angle.value() == Approx(-std::numbers::pi / 2.0));
    REQUIRE(seatlayout::place(4, 0, 3)->angle.value() == Approx(0.0).margin(1e-12));
}

TEST_CASE("The bottom seat's rack is at the bottom", "[rack]")
{
    // A spectated game's seat 0 sits where you would, and stands its rack on the rim
    // straight below the centre.
    REQUIRE(seatlayout::place(4, -1, 0)->angle.value() == Approx(std::numbers::pi / 2.0));
    REQUIRE(seatlayout::rackOrigin(std::numbers::pi / 2.0).x() == Approx(tablespace::centre.x()));
}

TEST_CASE("A rack under its own panel slides clockwise until it is clear", "[rack]")
{
    // No panel of the layout needs the slide, so this one is made up: the top seat's, brought down
    // over the rim. The rack slides a degree at a time, clockwise (an increasing angle, since y is
    // down) until it is clear, then 9 degrees more for the width of its row.
    const QRectF panel(628.0, 0.0, 280.0, 118.0);
    const qreal straight = -std::numbers::pi / 2.0;

    REQUIRE(clearOf(panel).contains(seatlayout::rackOrigin(straight)));

    const qreal angle = seatlayout::rackAngle(panel).value();

    REQUIRE(angle > straight);
    REQUIRE_FALSE(clearOf(panel).contains(seatlayout::rackOrigin(angle)));

    // The last degree before the 9 was still covered, or it would have stopped there.
    REQUIRE(clearOf(panel).contains(seatlayout::rackOrigin(angle - 10.0 * degrees)));
    REQUIRE_FALSE(clearOf(panel).contains(seatlayout::rackOrigin(angle - 9.0 * degrees)));
}

TEST_CASE("A rack's frame points out toward its owner", "[rack]")
{
    // The rack's local +y is the direction from the table's centre through the rack,
    // so its cards lean back toward the seat they belong to.
    for(int step = 0; step < 24; step++)
    {
        const qreal angle = step * 15.0 * degrees;

        QTransform frame;
        frame.rotate(rackitem::frameRotation(angle));

        const QPointF out = frame.map(QPointF(0.0, 1.0));

        INFO("angle " << step * 15);
        REQUIRE(out.x() == Approx(std::cos(angle)).margin(1e-9));
        REQUIRE(out.y() == Approx(std::sin(angle)).margin(1e-9));
    }
}

TEST_CASE("Quarter-turn racks are turned exactly", "[rack]")
{
    // Exactly, so QTransform::rotate() takes its exact path and the racks of four
    // lie square on the pixel grid.
    REQUIRE(rackitem::frameRotation(0.0) == -90.0);
    REQUIRE(rackitem::frameRotation(std::numbers::pi / 2.0) == 0.0);
    REQUIRE(rackitem::frameRotation(std::numbers::pi) == 90.0);
    REQUIRE(rackitem::frameRotation(-std::numbers::pi / 2.0) == 180.0);

    // And as seatlayout::place() hands them over.
    REQUIRE(rackitem::frameRotation(seatlayout::place(4, 0, 1)->angle.value()) == 90.0);
    REQUIRE(rackitem::frameRotation(seatlayout::place(4, 0, 2)->angle.value()) == 180.0);
    REQUIRE(rackitem::frameRotation(seatlayout::place(4, 0, 3)->angle.value()) == -90.0);
    REQUIRE(rackitem::frameRotation(seatlayout::place(4, -1, 0)->angle.value()) == 0.0);
}

// A turn a hair above -180 snaps to -180, so the range is applied after the snap: otherwise the
// turn would leave the range and take QTransform's inexact path for -180.
TEST_CASE("A turn stays in range however it is snapped", "[rack]")
{
    // Either side of the top seat's angle, by a hair: both are the half turn.
    REQUIRE(rackitem::frameRotation(-std::numbers::pi / 2.0 + 1e-15) == 180.0);
    REQUIRE(rackitem::frameRotation(-std::numbers::pi / 2.0 - 1e-15) == 180.0);
    REQUIRE(rackitem::frameRotation(3.0 * std::numbers::pi / 2.0) == 180.0);

    // And all the way round, every turn is in range.
    for(int step = -720; step <= 720; step++)
    {
        const qreal angle = step * std::numbers::pi / 360.0;
        const qreal turn = rackitem::frameRotation(angle);

        INFO("angle " << angle << ", turn " << turn);
        REQUIRE(turn > -180.0);
        REQUIRE(turn <= 180.0);
    }
}

// ---- the cards in it ----

TEST_CASE("A rack's card is the mock-up's size and the art's shape", "[rack]")
{
    const CardRenderer renderer;

    REQUIRE(rackitem::cardSize() == QSizeF(62.0, 90.0));
    REQUIRE(renderer.sizeForHeight(tablespace::rackCardHeight) == rackitem::cardSize().toSize());
}

TEST_CASE("A tilted card is wider at its far end than at the rail", "[rack]")
{
    for(std::size_t count = 1; count <= rackitem::mostCards; count++)
    {
        for(std::size_t i = 0; i < count; i++)
        {
            INFO(count << " cards, card " << i);

            const QPolygonF quad = rackitem::cardQuad(count, i);
            REQUIRE(quad.size() == 4);

            const qreal near = QLineF(quad[0], quad[1]).length();
            const qreal far = QLineF(quad[2], quad[3]).length();

            REQUIRE(far > near);

            // And the far end is further out, toward the owner.
            REQUIRE((quad[2].y() + quad[3].y()) / 2.0 > (quad[0].y() + quad[1].y()) / 2.0);
        }
    }
}

TEST_CASE("The middle card projects to the mock-up's trapezoid", "[rack]")
{
    // A lone card has no turn and no shift, so the perspective alone: its near edge
    // at y 4 is 62 wide, and its far edge, raised 90 sin 50 toward a camera 300 away,
    // is magnified 300 / 231.06.
    const QPolygonF quad = rackitem::cardQuad(1, 0);
    const qreal k = 300.0 / (300.0 - 90.0 * std::sin(50.0 * degrees));

    REQUIRE(quad[0].y() == Approx(4.0));
    REQUIRE(QLineF(quad[0], quad[1]).length() == Approx(62.0));
    REQUIRE(QLineF(quad[3], quad[2]).length() == Approx(62.0 * k));
    REQUIRE(quad[2].y() == Approx(40.0 + (4.0 + 90.0 * std::cos(50.0 * degrees) - 40.0) * k));
    REQUIRE(rackitem::farMagnification() == Approx(k));
}

TEST_CASE("A rack's row is symmetric about its middle", "[rack]")
{
    for(std::size_t count = 1; count <= rackitem::mostCards; count++)
    {
        for(std::size_t i = 0; i < count; i++)
        {
            INFO(count << " cards, card " << i);

            const QPolygonF quad = rackitem::cardQuad(count, i);
            const QPolygonF mirror = rackitem::cardQuad(count, count - 1 - i);

            // Mirrored in x, left and right corners swapped.
            for(int corner : { 0, 1, 2, 3 })
            {
                const int opposite = corner ^ 1;
                REQUIRE(quad[corner].x() == Approx(-mirror[opposite].x()).margin(1e-9));
                REQUIRE(quad[corner].y() == Approx(mirror[opposite].y()).margin(1e-9));
            }
        }
    }
}

TEST_CASE("The rail covers every card's edge at the rack", "[rack]")
{
    // The middle of each near edge. The outer cards' corners are turned up to 7
    // degrees and poke out past the rail's ends, as they do in the mock-up.
    for(std::size_t count = 1; count <= rackitem::mostCards; count++)
    {
        const QRectF rail = rackitem::railRect(count);

        for(std::size_t i = 0; i < count; i++)
        {
            INFO(count << " cards, card " << i);

            const QPolygonF quad = rackitem::cardQuad(count, i);
            REQUIRE(rail.contains((quad[0] + quad[1]) / 2.0));
        }
    }

    REQUIRE(rackitem::railRect(0).isEmpty());
}

TEST_CASE("The card transform maps the flat card onto its quad", "[rack]")
{
    const QRectF flat(QPointF(), rackitem::cardSize());
    const QTransform transform = rackitem::cardTransform(5, 1);
    const QPolygonF quad = rackitem::cardQuad(5, 1);

    const QPointF corners[] = { flat.topLeft(), flat.topRight(), flat.bottomRight(),
                                flat.bottomLeft() };

    for(int i = 0; i < 4; i++)
    {
        INFO("corner " << i);
        REQUIRE(transform.map(corners[i]).x() == Approx(quad[i].x()).margin(1e-6));
        REQUIRE(transform.map(corners[i]).y() == Approx(quad[i].y()).margin(1e-6));
    }

    // Projective, not affine: that is the tilt.
    REQUIRE_FALSE(transform.isAffine());
}

// ---- what a rack shows ----

TEST_CASE("A rack holds one back per card left", "[rack]")
{
    for(unsigned int left = 0; left <= 8; left++)
    {
        const rackitem::Shown shown = rackitem::shownFor(holding(left));

        INFO(left << " cards left");
        REQUIRE(shown.count == left);
        REQUIRE(shown.faces.empty());
    }
}

TEST_CASE("A rack shows faces only when the seat's hand can be seen", "[rack]")
{
    // Both directions, so a rack that always drew faces fails too. A non-empty hand is the
    // permission: the snapshot fills it only where canSeeHand() allows.
    const Card card(Rank::King, Suit::Spades);

    const rackitem::Shown seen = rackitem::shownFor(showing(card));
    REQUIRE(seen.count == 1);
    REQUIRE(seen.faces == std::vector<Card>{ card });

    const rackitem::Shown unseen = rackitem::shownFor(holding(1));
    REQUIRE(unseen.count == 1);
    REQUIRE(unseen.faces.empty());
}

TEST_CASE("A rack stays face down however many open cards its seat carries", "[rack]")
{
    // The tutorial's open cards are drawn beside the name, not by the rack: only `hand` is the
    // rack's permission to show faces.
    SeatView seat = holding(3);

    for(const Card& card : { Card(Rank::Ace, Suit::Clubs), Card(Rank::King, Suit::Clubs),
                             Card(Rank::Seven, Suit::Diamonds) })
        seat.openHand.push_back(HandEntry{ card, true });

    const rackitem::Shown shown = rackitem::shownFor(seat);

    REQUIRE(shown.count == 3);
    REQUIRE(shown.faces.empty());
    REQUIRE(shown == rackitem::shownFor(holding(3)));
}

// ---- which way up a Forehead face stands ----

// A card worn on the forehead faces the table with its top up, and in the rack up is the far end,
// which rises toward the owner. The flat card hangs from the rail by its top edge, so a face is
// laid on it half round, or the top opponent's card would be upside down to you.

TEST_CASE("A face is laid on the rack's card half round, and a back is not", "[rack]")
{
    const QSizeF art(124.0, 180.0);
    const QRectF flat(QPointF(), rackitem::cardSize());

    const QTransform face = rackitem::artTransform(art, true);
    const QTransform back = rackitem::artTransform(art, false);

    // Both fill the flat card exactly.
    REQUIRE(face.mapRect(QRectF(QPointF(), art)) == flat);
    REQUIRE(back.mapRect(QRectF(QPointF(), art)) == flat);

    // The art's top-left is the flat card's top-left for a back, and its
    // bottom-right - the far end's corner - for a face.
    REQUIRE(back.map(QPointF(0.0, 0.0)) == QPointF(0.0, 0.0));
    REQUIRE(face.map(QPointF(0.0, 0.0)) == flat.bottomRight());

    // And through the rack, for every card of a full row: the face's top edge lands
    // on the far end, out toward the owner (+y in the rack's frame).
    for(std::size_t i = 0; i < rackitem::mostCards; i++)
    {
        INFO("card " << i);

        const QTransform through = face * rackitem::cardTransform(rackitem::mostCards, i);
        const QPointF top = through.map(QPointF(art.width() / 2.0, 0.0));
        const QPointF bottom = through.map(QPointF(art.width() / 2.0, art.height()));

        REQUIRE(top.y() > bottom.y());
    }
}

TEST_CASE("A Forehead face is drawn with its top at the raised end", "[rack]")
{
    // Measured in the picture render() draws. The seven of hearts is top-heavy - its seventh pip
    // sits above the middle - so whichever half of the rack's card holds more of its red is where
    // the face's top went, and it has to be the raised end.
    const CardRenderer renderer;
    const Card seven(Rank::Seven, Suit::Hearts);
    const qreal ratio = 4.0;

    const auto red = [](QRgb pixel)
    {
        return qRed(pixel) > 110 && qGreen(pixel) * 2 < qRed(pixel)
            && qBlue(pixel) * 2 < qRed(pixel);
    };

    // The premise: the art itself has more red in its top half than its bottom.
    const QImage art = renderer.face(seven, rackitem::cardSize().toSize(), ratio).toImage();
    REQUIRE_FALSE(art.isNull());

    int artTop = 0;
    int artBottom = 0;

    for(int y = 0; y < art.height(); y++)
    {
        for(int x = 0; x < art.width(); x++)
        {
            if(red(art.pixel(x, y)))
                (y < art.height() / 2 ? artTop : artBottom)++;
        }
    }

    REQUIRE(artTop > artBottom);

    // The rack's picture, sampled over the flat card's own grid through its
    // transform, so the perspective's magnification of the far end counts for
    // nothing: each half of the flat card is sampled as often as the other.
    rackitem::Shown shown;
    shown.count = 1;
    shown.faces = { seven };

    const rackitem::Picture picture = rackitem::render(shown, Theme::dark().table, ratio, renderer);
    REQUIRE_FALSE(picture.pixmap.isNull());

    const QImage drawn = picture.pixmap.toImage();
    const QTransform card = rackitem::cardTransform(1, 0);
    const QSizeF size = rackitem::cardSize();

    int nearHalf = 0;
    int farHalf = 0;

    for(qreal v = 0.25; v < size.height(); v += 0.5)
    {
        for(qreal u = 0.25; u < size.width(); u += 0.5)
        {
            const QPoint pixel = ((card.map(QPointF(u, v)) - picture.offset) * ratio).toPoint();

            if(drawn.valid(pixel) && red(drawn.pixel(pixel)))
                (v < size.height() / 2.0 ? nearHalf : farHalf)++;
        }
    }

    // The top-heavy half is the far one: the face stands the right way up.
    REQUIRE(farHalf > nearHalf);
}

TEST_CASE("An empty rack draws nothing at all", "[rack]")
{
    // No cards and no rail, as table.js draws neither for an empty hand.
    const CardRenderer renderer;
    RackItem rack(&renderer, nullptr);

    rack.setRack(holding(0), Theme::dark());

    REQUIRE(rack.picture(1.0).isNull());

    rack.setRack(holding(3), Theme::dark());

    REQUIRE_FALSE(rack.picture(1.0).isNull());
}

TEST_CASE("A rack's rect does not change as its cards go", "[rack]")
{
    // Sized for a full rack, so a card leaving re-indexes nothing.
    const CardRenderer renderer;
    RackItem rack(&renderer, nullptr);

    rack.setRack(holding(8), Theme::dark());
    const QRectF full = rack.boundingRect();

    rack.setRack(holding(1), Theme::dark());
    REQUIRE(rack.boundingRect() == full);

    // And it holds everything a full rack draws.
    REQUIRE(full.contains(rackitem::extent(8)));
}

TEST_CASE("A rack is composed at the ratio it is drawn at", "[rack]")
{
    // Every pixmap on the table is made at the pixels it lands on: here at half scale and into a
    // ratio-2 image alike.
    const CardRenderer renderer;

    QGraphicsScene scene;
    auto* rack = new RackItem(&renderer, nullptr);
    rack->setRack(holding(5), Theme::dark());
    scene.addItem(rack);

    for(const auto& [scale, deviceRatio] : { std::pair{ 0.5, 1.0 }, std::pair{ 1.0, 2.0 } })
    {
        INFO("scale " << scale << ", device ratio " << deviceRatio);

        QImage image(QSize(400, 300) * deviceRatio, QImage::Format_ARGB32_Premultiplied);
        image.setDevicePixelRatio(deviceRatio);
        image.fill(Qt::transparent);

        const QRectF bounds = rack->boundingRect();
        const std::size_t before = rack->compositions();

        QPainter painter(&image);
        scene.render(&painter, QRectF(0.0, 0.0, bounds.width() * scale, bounds.height() * scale),
                     bounds);
        painter.end();

        // Each pass is a ratio the rack has not been drawn at, so it composed once.
        REQUIRE(rack->compositions() == before + 1);

        // At that ratio and no other: the picture at it is the one already held. Had paint() asked
        // for another ratio, this would compose afresh.
        const std::size_t drawn = rack->compositions();

        REQUIRE(rack->picture(scale * deviceRatio).devicePixelRatio()
                == Approx(scale * deviceRatio));
        REQUIRE(rack->compositions() == drawn);
    }
}

TEST_CASE("A turned rack is drawn on whole pixels", "[rack]")
{
    // The left rack of four, turned a quarter turn, at a rim point off the pixel grid is drawn
    // exactly as at the nearest whole pixel, not filtered between pixels. A whole pixel is 2/3 or
    // 1/2 of a unit at the HiDPI ratios, so the nearest one is worked out per ratio.
    const qreal ratio = GENERATE(1.0, 1.5, 2.0);

    INFO("ratio " << ratio);

    const CardRenderer renderer;

    const auto drawnAt = [&](QPointF at)
    {
        QGraphicsScene scene;
        auto* rack = new RackItem(&renderer, nullptr);
        rack->setRack(holding(5), Theme::dark());
        rack->setRotation(rackitem::frameRotation(std::numbers::pi));
        rack->setPos(at);
        scene.addItem(rack);

        const QRectF all(0.0, 0.0, 400.0, 300.0);

        QImage image((all.size() * ratio).toSize(), QImage::Format_ARGB32_Premultiplied);
        image.setDevicePixelRatio(ratio);
        image.fill(Qt::transparent);

        QPainter painter(&image);
        scene.render(&painter, all, all);
        painter.end();

        return image;
    };

    const auto nearest = [ratio](QPointF at)
    {
        return QPointF(std::round(at.x() * ratio) / ratio, std::round(at.y() * ratio) / ratio);
    };

    const QPointF off(200.3, 150.6);

    REQUIRE(drawnAt(off) == drawnAt(nearest(off)));
}

TEST_CASE("A snapshot that changes nothing in a rack composes nothing", "[rack]")
{
    const CardRenderer renderer;
    RackItem rack(&renderer, nullptr);

    rack.setRack(holding(4), Theme::dark());
    const QPixmap first = rack.picture(1.0);

    const std::size_t composed = rack.compositions();

    // Another snapshot of the same seat: its score and bid change, its cards do not.
    SeatView later = holding(4);
    later.totalScore = 12;
    later.hasBet = true;
    later.bet = 2;

    rack.setRack(later, Theme::dark());

    REQUIRE(rack.picture(1.0).cacheKey() == first.cacheKey());
    REQUIRE(rack.compositions() == composed);

    // A card played is a new picture.
    rack.setRack(holding(3), Theme::dark());

    REQUIRE(rack.picture(1.0).cacheKey() != first.cacheKey());
    REQUIRE(rack.compositions() == composed + 1);
}

TEST_CASE("A rack takes no click", "[rack]")
{
    const CardRenderer renderer;
    RackItem rack(&renderer, nullptr);

    REQUIRE(rack.acceptedMouseButtons() == Qt::NoButton);
}

TEST_CASE("Racks showing the same cards share one picture", "[rack]")
{
    // A rack is drawn in its own frame and turned by its item, so racks holding the
    // same cards are one picture: five opponents on a settle compose it once.
    const CardRenderer renderer;
    rackitem::Cache racks;

    RackItem left(&renderer, &racks);
    RackItem right(&renderer, &racks);

    left.setRack(holding(5), Theme::dark());
    right.setRack(holding(5), Theme::dark());

    const QPixmap leftPicture = left.picture(1.0);
    const QPixmap rightPicture = right.picture(1.0);

    REQUIRE(racks.renders() == 1);
    REQUIRE(leftPicture.cacheKey() == rightPicture.cacheKey());

    // A rack one card down is another picture.
    right.setRack(holding(4), Theme::dark());

    REQUIRE(right.picture(1.0).cacheKey() != leftPicture.cacheKey());
    REQUIRE(racks.renders() == 2);
}

// Eight backs and five faces make 13 pictures at once. A cache too small for them would let the
// faces throw away the backs, and the next round would draw each again.
TEST_CASE("A Forehead round's faces leave the round's backs in the cache", "[rack]")
{
    const CardRenderer renderer;
    const Theme::TablePalette palette = Theme::dark().table;
    rackitem::Cache racks;

    const auto ask = [&](const rackitem::Shown& shown)
    {
        racks.picture(shown, palette, 1.0, renderer);
    };

    for(std::size_t count = 8; count >= 1; count--)
        ask(rackitem::shownFor(holding(static_cast<unsigned int>(count))));

    const Card faces[] = { Card(Rank::Two, Suit::Hearts), Card(Rank::Nine, Suit::Clubs),
                           Card(Rank::Jack, Suit::Spades), Card(Rank::Ace, Suit::Diamonds),
                           Card(Rank::Five, Suit::Hearts) };

    for(const Card& face : faces)
        ask(rackitem::shownFor(showing(face)));

    REQUIRE(racks.renders() == 13);

    // The next round deals again from eight: every back is still held.
    for(std::size_t count = 8; count >= 1; count--)
        ask(rackitem::shownFor(holding(static_cast<unsigned int>(count))));

    REQUIRE(racks.renders() == 13);
}
