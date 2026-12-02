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

    // `size` is in logical pixels. The pixmap is rasterized at size * dpr physical
    // pixels and carries the ratio, so it is crisp on a HiDPI display and still
    // laid out as `size`.
    [[nodiscard]] QPixmap face(romanian_whist::Card card, QSize size, qreal dpr,
                               State state = State::Normal) const;

    // The back, drawn in one place for a Forehead round, a Hidden round and every
    // opponent's rack.
    [[nodiscard]] QPixmap back(QSize size, qreal dpr) const;

    // The art's aspect ratio, and the only place it is known. Static, since the
    // aspect is the art's: a sheet with no renderer yet can still lay out cards.
    static QSize sizeForHeight(qreal height);

    // How many pictures, faces and backs, this has painted because its cache did not
    // hold them. For tests, which show that a window being resized leaves the cards
    // alone until it settles.
    [[nodiscard]] std::size_t rasterizations() const { return misses; }

private:
    // Both take physical pixels and return a QImage, which the dimming pass works
    // on. The ratio is stamped on in finish(), the one path out of this class.
    // paintBack() paints because resources/ holds 52 faces and no back.
    static QImage paintBack(QSize physical);

    [[nodiscard]] QImage rasterizeFace(romanian_whist::Card card, QSize physical) const;

    // Stamps the ratio, stores under the key, and hands back a copy.
    [[nodiscard]] QPixmap finish(const QImage& image, quint64 key, qreal dpr) const;

    // Each card's art, parsed once: a resize misses the pixmap cache on every frame,
    // and parsing is most of what a miss would cost. Keyed by indexOf() in a map,
    // not an array of 52, which a new Rank would overrun.
    mutable std::unordered_map<unsigned int, std::unique_ptr<QSvgRenderer>> art;

    // Bounded, because the size in the key is the window's: a window being resized
    // asks for a new size every frame, and QCache evicts the least recently used.
    mutable QCache<quint64, QPixmap> cache;

    mutable std::size_t misses = 0;
};

#endif
