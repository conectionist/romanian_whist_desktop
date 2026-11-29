#ifndef CARD_RENDERER_H
#define CARD_RENDERER_H

#include <romanian_whist/Card.h>

#include <QCache>
#include <QImage>
#include <QPixmap>
#include <QSize>

#include <cstddef>
#include <memory>
#include <unordered_map>

class QSvgRenderer;

// The only place that loads card art. It must use QSvgRenderer: the deploy drops
// the imageformats plugins, so QPixmap(":/cards/x.svg") works while developing
// and is null in an installed build. GUI thread only, as QPixmap is.
class CardRenderer
{
public:
    // Whether the card is one the player may act on. An illegal card is darkened
    // and dulled but stays opaque, so the card beneath does not show through in
    // an overlapping hand. Baked into the cached pixmap, so drawing stays a blit.
    enum class State
    {
        Normal,
        Dimmed
    };

    CardRenderer();
    ~CardRenderer();

    // `size` is in LOGICAL pixels and `dpr` is the target device pixel ratio.
    // The returned pixmap is rasterized at size * dpr physical pixels and
    // carries the ratio, so it is crisp on a HiDPI display and is still laid out
    // as `size`.
    QPixmap face(romanian_whist::Card card, QSize size, qreal dpr,
                 State state = State::Normal) const;

    // A back is not a special case in three widgets. It is drawn in a Forehead
    // round, in a Hidden round and in every opponent's rack, and a back that is
    // drawn in three places is a back that gets changed in two.
    QPixmap back(QSize size, qreal dpr) const;

    // The art's aspect ratio, and the only place it is known. Static, since the
    // aspect is the art's: a sheet with no renderer yet can still lay out cards.
    static QSize sizeForHeight(qreal height);

    // How many pictures this has painted rather than found in its cache: faces
    // and backs both. READ-ONLY and for tests, which are how a window being resized
    // is shown to leave the cards alone until it settles (TableViewTests).
    std::size_t rasterizations() const { return misses; }

private:
    // Both produce a QImage rather than a QPixmap, and both take PHYSICAL
    // pixels. The device pixel ratio is stamped on in one place, at the end of
    // the one path that leaves this class, so it cannot be forgotten on a
    // branch - and a QImage is what the dimming pass needs to work on anyway.
    //
    // paintBack() is painted rather than loaded because there is no back in
    // resources/ - the committed art is 52 faces and nothing else. Swapping in a
    // back.svg later is this body and a line in cards.qrc, with back() itself
    // untouched.
    QImage paintBack(QSize physical) const;

    QImage rasterizeFace(romanian_whist::Card card, QSize physical) const;

    // Stamps the ratio, stores under the key, and hands back a copy.
    QPixmap finish(const QImage& image, quint64 key, qreal dpr) const;

    // Each card's art, parsed once: a resize misses the pixmap cache on every
    // frame, and parsing the file was most of a miss's cost. Bounded by the deck.
    // A file that fails to parse leaves its entry empty, so it is tried again.
    mutable std::unordered_map<unsigned int, std::unique_ptr<QSvgRenderer>> art;

    // MUTABLE AND BOUNDED. Mutable because caching is not observable through
    // this class's const interface, and bounded because the size in the key is
    // the window's: a window being dragged to resize asks for a different size
    // every frame, and an unbounded map would grow without limit for as long as
    // the drag lasted. QCache evicts the least recently used instead.
    mutable QCache<quint64, QPixmap> cache;

    // See rasterizations().
    mutable std::size_t misses = 0;
};

#endif
