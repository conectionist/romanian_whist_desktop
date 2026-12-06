#include <catch2/catch_test_macros.hpp>

#include "paint/PictureCache.h"
#include "paint/PictureMemo.h"

#include <QPixmap>

// The one cache policy behind the panels', the racks' and the played cards' pictures: one style at a
// time, a picture per key and ratio, and only the one least recently asked for dropped when it is
// full, so what was just asked for is not drawn again.
namespace
{

using Cache = PictureCache<int, int, 3>;

// A picture to hold, told apart by its size; the key is what tells the cache.
devicepixels::Canvas pictureOf(int key)
{
    return { QPixmap(key, key), QPointF() };
}

// Asks `cache` for `key`, drawing it only if it has to.
void ask(Cache& cache, int key, qreal ratio = 1.0, int style = 0)
{
    cache.picture(key, style, ratio, [key] { return pictureOf(key); });
}

}

TEST_CASE("A picture asked for again is not drawn again", "[picture-cache]")
{
    Cache cache;

    ask(cache, 1);
    ask(cache, 1);

    REQUIRE(cache.renders() == 1);
}

TEST_CASE("A full cache drops only one picture", "[picture-cache]")
{
    Cache cache;

    ask(cache, 1);
    ask(cache, 2);
    ask(cache, 3);
    REQUIRE(cache.renders() == 3);

    // Full: the fourth drops the first, and nothing else.
    ask(cache, 4);
    REQUIRE(cache.renders() == 4);

    ask(cache, 2);
    ask(cache, 3);
    ask(cache, 4);
    REQUIRE(cache.renders() == 4);

    // The first was the one that went.
    ask(cache, 1);
    REQUIRE(cache.renders() == 5);
}

// If the oldest drawn went first, even when it had just been asked for, a rack's backs, asked for
// every frame, would be dropped before faces never seen again.
TEST_CASE("A full cache drops the picture least recently asked for", "[picture-cache]")
{
    Cache cache;

    ask(cache, 1);
    ask(cache, 2);
    ask(cache, 3);

    // The first is asked for again, so the second is now the one least wanted...
    ask(cache, 1);
    ask(cache, 4);
    REQUIRE(cache.renders() == 4);

    // ...and it is the one that went.
    ask(cache, 1);
    REQUIRE(cache.renders() == 4);

    ask(cache, 2);
    REQUIRE(cache.renders() == 5);
}

// A null picture held like any other would be handed to the item on every later paint, so it would
// draw nothing.
TEST_CASE("A null picture is never held", "[picture-cache]")
{
    Cache cache;
    int calls = 0;

    const auto nullFirst = [&calls]
    {
        calls++;
        return calls == 1 ? devicepixels::Canvas{} : pictureOf(1);
    };

    REQUIRE(cache.picture(1, 0, 1.0, nullFirst).pixmap.isNull());

    // Asked again, it renders again rather than finding the null.
    REQUIRE_FALSE(cache.picture(1, 0, 1.0, nullFirst).pixmap.isNull());
    REQUIRE(calls == 2);

    // Only the picture it holds is counted, and it is held.
    REQUIRE(cache.renders() == 1);
    cache.picture(1, 0, 1.0, nullFirst);
    REQUIRE(calls == 2);
}

// The seats, the buttons and the bid strip are each drawn at a scale of their own and share one
// cache: one ratio at a time, every turn would draw their shadows again.
TEST_CASE("A picture at another ratio is kept beside the first", "[picture-cache]")
{
    Cache cache;

    ask(cache, 1);
    ask(cache, 1, 2.0);
    REQUIRE(cache.renders() == 2);

    ask(cache, 1);
    ask(cache, 1, 2.0);
    REQUIRE(cache.renders() == 2);
}

TEST_CASE("A new style starts the cache again", "[picture-cache]")
{
    Cache cache;

    ask(cache, 1, 2.0);
    ask(cache, 1, 2.0, 7);
    REQUIRE(cache.renders() == 2);

    // And the pictures of the old style are gone with it.
    ask(cache, 1, 2.0);
    REQUIRE(cache.renders() == 3);
}

// ---- one item's picture, kept between paints ----

namespace
{

// Composes into `memo` at `ratio`, from `picture`, and counts the calls.
struct Composer
{
    PictureMemo memo;
    int calls = 0;

    const devicepixels::Canvas& at(qreal ratio, const QPixmap& picture = QPixmap(4, 4),
                                   bool frozen = false)
    {
        return memo.picture(ratio, frozen, [&]
        {
            calls++;
            return devicepixels::Canvas{ picture, QPointF() };
        });
    }
};

}

TEST_CASE("A kept picture is not composed again until it changes", "[picture-memo]")
{
    Composer item;

    item.at(1.0);
    item.at(1.0);
    REQUIRE(item.calls == 1);
    REQUIRE(item.memo.compositions() == 1);

    // What it shows changed.
    item.memo.invalidate();
    item.at(1.0);
    REQUIRE(item.calls == 2);

    // Painted at another ratio, which no setter announces.
    item.at(2.0);
    REQUIRE(item.calls == 3);
    REQUIRE(item.memo.compositions() == 3);
}

// A drag moves every item's ratio at every step, and its own way when its size does not follow
// the table's: frozen, an item keeps what it has for Qt to scale, until what it shows changes.
TEST_CASE("A frozen picture is kept at any ratio but not once it changes", "[picture-memo]")
{
    Composer item;

    item.at(1.0);
    item.at(1.3, QPixmap(4, 4), true);
    item.at(0.7, QPixmap(4, 4), true);
    REQUIRE(item.calls == 1);

    item.memo.invalidate();
    item.at(0.7, QPixmap(4, 4), true);
    REQUIRE(item.calls == 2);

    // Thawed, at a ratio other than the one it was made at.
    item.at(1.0);
    REQUIRE(item.calls == 3);
}

TEST_CASE("A null picture is never kept as current", "[picture-memo]")
{
    Composer item;

    // Nothing to show this time - an allocation that failed, or no chrome yet.
    REQUIRE(item.at(1.0, QPixmap()).pixmap.isNull());

    // The next paint composes again, rather than drawing nothing for good...
    REQUIRE_FALSE(item.at(1.0).pixmap.isNull());
    REQUIRE(item.calls == 2);

    // ...and only what was made is counted.
    REQUIRE(item.memo.compositions() == 1);

    // Then it is kept as usual.
    item.at(1.0);
    REQUIRE(item.calls == 2);
}

// A null composed at a degenerate ratio must not replace the picture kept, or the next paint at the
// real ratio composes it all again.
TEST_CASE("A null picture leaves the one kept alone", "[picture-memo]")
{
    Composer item;

    item.at(1.0);
    REQUIRE(item.at(0.0, QPixmap()).pixmap.isNull());

    // Back at the ratio it was made at, the kept picture is still current.
    REQUIRE_FALSE(item.at(1.0).pixmap.isNull());
    REQUIRE(item.calls == 2);

    // But an out-of-date picture is never handed back: after a change and a
    // null, the next paint composes.
    item.memo.invalidate();
    REQUIRE(item.at(1.0, QPixmap()).pixmap.isNull());
    item.at(1.0);
    REQUIRE(item.calls == 4);
    REQUIRE(item.memo.compositions() == 2);
}
