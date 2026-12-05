#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include "CardStringMaker.h"

#include "paint/CardRenderer.h"

#include <QByteArray>
#include <QCryptographicHash>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QImage>
#include <QPixmap>
#include <QSet>
#include <QSvgRenderer>
#include <QtMath>

#include <cstdlib>
#include <ios>
#include <vector>

using romanian_whist::Card;
using romanian_whist::Rank;
using romanian_whist::Suit;

// What CardRenderer must get right is invisible on a table: all 52 filenames resolve, no two
// resolve to the same art, and all four parts of the cache key are in it. A transposed switch arm
// and a cache blind to the pixel ratio are both silent, and look like a wrong or soft card.
namespace
{

std::vector<Card> allCards()
{
    std::vector<Card> cards;

    for(int rank = static_cast<int>(Rank::Two); rank <= static_cast<int>(Rank::Ace); rank++)
        for(int suit = static_cast<int>(Suit::Hearts); suit <= static_cast<int>(Suit::Clubs);
            suit++)
            cards.push_back(Card(static_cast<Rank>(rank), static_cast<Suit>(suit)));

    return cards;
}

// The pixels in one canonical format, as a short hex digest and not raw: Catch2 prints a failed
// comparison's operands, and tens of kilobytes of binary pixel data would abort the run instead of
// reporting the mismatch. ARGB32 has no scanline padding, so the buffer is the image.
QByteArray fingerprint(const QPixmap& pixmap)
{
    const QImage image = pixmap.toImage().convertToFormat(QImage::Format_ARGB32);

    const QByteArray pixels(reinterpret_cast<const char*>(image.constBits()), image.sizeInBytes());

    return QCryptographicHash::hash(pixels, QCryptographicHash::Md5).toHex();
}

}

// Without the card art embedded in this binary (tests/CMakeLists.txt), every assertion in this file
// fails at once, for a reason that has nothing to do with CardRenderer.
TEST_CASE("The card art is embedded, and its resource paths are flat", "[card-renderer]")
{
    // Through QSvgRenderer, as CardRenderer does: QPixmap(path) also loads here, where the qsvg
    // plugin is installed, and is null only in an installed build, whose deploy step drops it. No
    // test can see that, so CardRenderer being the one loader is the defence.
    QSvgRenderer renderer(QStringLiteral(":/cards/ace_of_spades.svg"));
    REQUIRE(renderer.isValid());

    REQUIRE(QFile::exists(QStringLiteral(":/cards/ace_of_spades.svg")));

    // cards.qrc aliases every file to a flat name, so a path through the svg/ directory the sources
    // live in names nothing. Asked of the resource system, not of QSvgRenderer: it is invalid for
    // a missing path and a malformed file alike, and warns on stderr.
    REQUIRE_FALSE(QFile::exists(QStringLiteral(":/cards/svg/ace_of_spades.svg")));
}

TEST_CASE("Only the 52 SVG faces are embedded", "[card-renderer]")
{
    // CardRenderer draws the SVGs alone, so any other file under /cards is dead weight in the app
    // and in this binary. The search goes into subdirectories, because a file listed without an
    // alias lands in one.
    QStringList files;
    QDirIterator it(QStringLiteral(":/cards"), QDir::Files, QDirIterator::Subdirectories);
    while(it.hasNext())
        files.append(it.next());

    REQUIRE(files.size() == 52);

    for(const QString& file : files)
    {
        INFO("file " << file.toStdString());
        REQUIRE(file.endsWith(QStringLiteral(".svg")));
    }
}

TEST_CASE("Every one of the 52 cards renders", "[card-renderer]")
{
    const CardRenderer renderer;

    for(const Card& card : allCards())
    {
        INFO("card " << card.toString());
        REQUIRE_FALSE(renderer.face(card, QSize(41, 60), 1.0).isNull());
    }
}

// Rendering non-null only proves the filename named a file that exists, and every one of the 52
// names does. Swap Rank::Jack and Rank::Queen, or Suit::Spades and Suit::Clubs, and every card
// still loads, two of them with the same art.
TEST_CASE("No two cards render the same art, and the back matches none of them", "[card-renderer]")
{
    const CardRenderer renderer;
    const QSize size(41, 60);

    QSet<QByteArray> seen;

    for(const Card& card : allCards())
    {
        INFO("card " << card.toString());

        const QByteArray pixels = fingerprint(renderer.face(card, size, 1.0));

        REQUIRE_FALSE(seen.contains(pixels));
        seen.insert(pixels);
    }

    REQUIRE(seen.size() == 52);
    REQUIRE_FALSE(seen.contains(fingerprint(renderer.back(size, 1.0))));
}

// The whole of the HiDPI story, in two assertions. Rasterizing at the logical
// size and letting Qt scale it up is what "cards soften on a HiDPI display"
// actually looks like from here.
TEST_CASE("A card is rasterized at the device pixel ratio and carries it", "[card-renderer]")
{
    const CardRenderer renderer;
    const QSize size(80, 116);

    const QPixmap pixmap = renderer.face(Card(Rank::Ace, Suit::Spades), size, 2.0);

    REQUIRE(pixmap.size() == QSize(160, 232));
    REQUIRE(pixmap.devicePixelRatio() == Catch::Approx(2.0));

    // And it still lays out as the size that was asked for, which is the point
    // of the ratio being stamped on rather than the caller being handed a bigger
    // card.
    REQUIRE(pixmap.deviceIndependentSize().toSize() == size);
}

// Dropping dpr from cacheKey() would serve the second call here the ratio-1 pixmap, and the cards
// would soften on a HiDPI display.
TEST_CASE("The cache is keyed on the device pixel ratio", "[card-renderer]")
{
    const CardRenderer renderer;
    const Card card(Rank::Ace, Suit::Spades);
    const QSize size(41, 60);

    const QPixmap standard = renderer.face(card, size, 1.0);
    const QPixmap retina = renderer.face(card, size, 2.0);

    REQUIRE(standard.cacheKey() != retina.cacheKey());
    REQUIRE(retina.size() == QSize(82, 120));
}

// A card's ratio is the screen's times the view's scale, so it is continuous. A key quantized to
// hundredths would serve each of these the other's pixmap, 127 pixels tall where 125 were asked
// for. They are what a resize between two window sizes produces, for the hand's 225-unit card.
TEST_CASE("Ratios a hundredth apart are cached apart", "[card-renderer]")
{
    const CardRenderer renderer;
    const Card card(Rank::Ace, Suit::Spades);
    const QSize size(155, 225);

    REQUIRE(renderer.face(card, size, 0.5649).height() == 127);

    const QPixmap next = renderer.face(card, size, 0.5551);

    REQUIRE(next.height() == 125);
    REQUIRE(next.devicePixelRatio() == Catch::Approx(0.5551));

    REQUIRE(renderer.back(size, 0.5649).height() == 127);
    REQUIRE(renderer.back(size, 0.5551).height() == 125);
}

// The size half of the key: a test that varies only the ratio passes with the size dropped from it.
// The window sets the size, so the cards would stop resizing with it, stuck at the size the first
// frame asked for, which looks like a layout bug and is not one.
TEST_CASE("A card is rendered at every size it is asked for", "[card-renderer]")
{
    const CardRenderer renderer;
    const Card card(Rank::King, Suit::Clubs);

    // One dimension at a time: two sizes differing in both would be told apart by either half of
    // the key alone, so dropping one half would still pass. Same width, different height: only the
    // height can tell these apart.
    REQUIRE(renderer.face(card, QSize(41, 60), 1.0).size() == QSize(41, 60));
    REQUIRE(renderer.face(card, QSize(41, 90), 1.0).size() == QSize(41, 90));

    // Same height, different width: only the width can.
    REQUIRE(renderer.face(card, QSize(60, 60), 1.0).size() == QSize(60, 60));

    // And the first size again, to prove what was stored under it survived.
    REQUIRE(renderer.face(card, QSize(41, 60), 1.0).size() == QSize(41, 60));

    REQUIRE(renderer.back(QSize(41, 60), 1.0).size() == QSize(41, 60));
    REQUIRE(renderer.back(QSize(41, 90), 1.0).size() == QSize(41, 90));
    REQUIRE(renderer.back(QSize(60, 60), 1.0).size() == QSize(60, 60));
}

// cacheKey() is identity, not equality: it says the two pixmaps share their
// pixels, which distinguishes "the cache returned what it stored" from "a second
// rasterization happened to produce the same image".
TEST_CASE("A repeated request is served from the cache", "[card-renderer]")
{
    const CardRenderer renderer;
    const Card card(Rank::Ten, Suit::Diamonds);
    const QSize size(41, 60);

    REQUIRE(renderer.face(card, size, 1.0).cacheKey() == renderer.face(card, size, 1.0).cacheKey());
    REQUIRE(renderer.back(size, 1.0).cacheKey() == renderer.back(size, 1.0).cacheKey());
}

// Without `state` in the key the first rendering of a card wins and the other
// one is never seen again - so a dimmed card would come back fully lit, or,
// worse, a legal card would come back dimmed for the rest of the game.
TEST_CASE("A dimmed card is not the same image as a lit one", "[card-renderer]")
{
    const CardRenderer renderer;
    const Card card(Rank::Queen, Suit::Hearts);
    const QSize size(41, 60);

    const QPixmap lit = renderer.face(card, size, 1.0, CardRenderer::State::Normal);
    const QPixmap dim = renderer.face(card, size, 1.0, CardRenderer::State::Dimmed);

    REQUIRE(fingerprint(lit) != fingerprint(dim));
}

// The mock-up's treatment (page.html's .hcard.illegal .face): brightness(0.55) then saturate(0.55),
// still opaque, as a see-through card would show the one beneath it in a hand overlapping by half.
// Checked where the art is flat: the card's white and a heart's red.
TEST_CASE("A dimmed card is darker and duller but still opaque", "[card-renderer]")
{
    const CardRenderer renderer;
    const QSize size(167, 243);

    // The Two of Hearts: white round its two pips, and a pip big enough to land on.
    const Card card(Rank::Two, Suit::Hearts);

    const QImage lit =
        renderer.face(card, size, 1.0).toImage().convertToFormat(QImage::Format_ARGB32);
    const QImage dim = renderer.face(card, size, 1.0, CardRenderer::State::Dimmed)
                           .toImage()
                           .convertToFormat(QImage::Format_ARGB32);

    // A point on the card's white, a quarter of the way in from its left edge and
    // half way down, between the pips.
    const QPoint white(size.width() / 4, size.height() / 2);

    REQUIRE(lit.pixelColor(white) == QColor(Qt::white));

    // White is grey already, so saturate() leaves it: 255 x 0.55 is 140.25.
    const QColor whiteDimmed = dim.pixelColor(white);

    REQUIRE(whiteDimmed.alpha() == 255);
    REQUIRE(whiteDimmed.red() == 140);
    REQUIRE(whiteDimmed.green() == 140);
    REQUIRE(whiteDimmed.blue() == 140);

    // The top pip's middle. A red's channels draw together: the gap between its
    // strongest and weakest is 0.55 x 0.55 of what it was, to a level either way.
    const QPoint pip(size.width() / 2, size.height() / 5);
    const QColor red = lit.pixelColor(pip);
    const QColor redDimmed = dim.pixelColor(pip);

    REQUIRE(red.red() > 150);
    REQUIRE(red.green() < 100);
    REQUIRE(redDimmed.alpha() == 255);

    const qreal spread = red.red() - red.green();
    const qreal spreadDimmed = redDimmed.red() - redDimmed.green();

    REQUIRE(spreadDimmed == Catch::Approx(spread * 0.55 * 0.55).margin(1.5));
}

TEST_CASE("A card's size comes from the art's aspect ratio", "[card-renderer]")
{
    const CardRenderer renderer;

    // The SVG viewBox is 167.0869141 x 242.6669922, so a 242.667-tall card is
    // 167.087 wide. A hardcoded 2:3 would give 161 here.
    REQUIRE(renderer.sizeForHeight(242.6669922) == QSize(167, 243));

    const QSize small = renderer.sizeForHeight(60.0);
    REQUIRE(small.height() == 60);
    REQUIRE(small.width() == 41);

    // A degenerate request is a null size rather than a crash or a 1x1 card.
    REQUIRE(renderer.sizeForHeight(0.0).isEmpty());
}

// The mock-up's back (table.js backSvg()), checked where its colours are flat: the cream border,
// the burgundy field, the gold diamond and the burgundy oval round it. The size is twice the
// mock-up's 100 x 145 viewBox, so each point below is backSvg()'s coordinate doubled.
TEST_CASE("The back is the mock-up's burgundy and gold", "[card-renderer]")
{
    const CardRenderer renderer;
    const QImage back =
        renderer.back(QSize(200, 290), 1.0).toImage().convertToFormat(QImage::Format_ARGB32);

    const auto near = [&](QPoint at, QRgb wanted)
    {
        const QRgb got = back.pixel(at);

        INFO("at " << at.x() << ", " << at.y() << ": got " << std::hex << got << " wanted "
                   << wanted);

        return qAlpha(got) == 255 && std::abs(qRed(got) - qRed(wanted)) <= 3
            && std::abs(qGreen(got) - qGreen(wanted)) <= 3
            && std::abs(qBlue(got) - qBlue(wanted)) <= 3;
    };

    CHECK(near(QPoint(2, 145), qRgb(0xF2, 0xE8, 0xD2)));   // the border, x 1
    CHECK(near(QPoint(12, 145), qRgb(0x7A, 0x1C, 0x1C)));  // the field, x 6
    CHECK(near(QPoint(100, 145), qRgb(0xD8, 0xB5, 0x6A))); // the diamond, at the centre
    CHECK(near(QPoint(100, 175), qRgb(0x7A, 0x1C, 0x1C))); // the oval, below the diamond

    // And the lattice is there at all: its region holds more than one colour.
    QSet<QRgb> colours;
    for(int x = 20; x < 60; x++)
        colours.insert(back.pixel(x, 40));

    CHECK(colours.size() > 3);

    // And a dark hairline round it, as the faces draw round themselves.
    const QRgb edge = back.pixel(0, 145);

    CHECK(qAlpha(edge) == 255);
    CHECK(qRed(edge) < 0xF2 - 20);
}

// The body's corner is 7 of its units on each axis, scaled separately across and down, so it is an
// ellipse at any shape but 100:145. A hairline using the horizontal scale for both radii would be
// squarer than the body's corner on a tall card, drawn out past it over the transparent corner.
TEST_CASE("The back's hairline stays inside the body's corner at any shape", "[card-renderer]")
{
    const CardRenderer renderer;

    for(const QSize size : { QSize(60, 300), QSize(300, 60), QSize(41, 90), QSize(200, 290) })
    {
        INFO("size " << size.width() << " x " << size.height());

        const QImage back =
            renderer.back(size, 1.0).toImage().convertToFormat(QImage::Format_ARGB32);

        // The body's top-left corner: an ellipse of these radii, in pixels.
        const qreal across = 7.0 * size.width() / 100.0;
        const qreal down = 7.0 * size.height() / 145.0;

        for(int y = 0; y < qCeil(down); y++)
        {
            for(int x = 0; x < qCeil(across); x++)
            {
                // Outside the corner's ellipse grown by a pixel, for the edge's
                // anti-aliasing: nothing of the card may be drawn there.
                const qreal dx = (across - (x + 0.5)) / (across + 1.0);
                const qreal dy = (down - (y + 0.5)) / (down + 1.0);

                if(dx * dx + dy * dy <= 1.0)
                    continue;

                INFO("pixel " << x << ", " << y);
                REQUIRE(qAlpha(back.pixel(x, y)) < 10);
            }
        }
    }
}
