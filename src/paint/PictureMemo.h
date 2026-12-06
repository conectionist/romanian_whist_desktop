#ifndef PICTURE_MEMO_H
#define PICTURE_MEMO_H

#include "paint/DevicePixels.h"

#include <QtGlobal>

#include <cstddef>
#include <utility>

// One item's picture, kept between paints. Each item paints a picture it composes,
// or asks a PictureCache for, and keeps it until what it shows changes
// (invalidate()) or it is painted at another ratio.
class PictureMemo
{
public:
    // What the picture shows has changed: the next request composes it again.
    void invalidate() { stale = true; }

    // The picture at `ratio`, composed again only if out of date or made at another ratio;
    // while `frozen` (devicepixels::frozen()), the one kept at any ratio, for Qt to scale.
    // A null picture is returned but never kept, and never replaces the one kept.
    template<typename Compose>
    const devicepixels::Canvas& picture(qreal ratio, bool frozen, Compose&& compose)
    {
        static const devicepixels::Canvas none;

        const int key = devicepixels::ratioKey(ratio);

        if(!stale && (key == ratioKey || frozen) && !held.pixmap.isNull())
            return held;

        devicepixels::Canvas made = std::forward<Compose>(compose)();

        if(made.pixmap.isNull())
            return none;

        held = std::move(made);
        ratioKey = key;
        stale = false;
        composed++;

        return held;
    }

    template<typename Compose>
    const devicepixels::Canvas& picture(qreal ratio, Compose&& compose)
    {
        return picture(ratio, false, std::forward<Compose>(compose));
    }

    // How many pictures this has made. For tests, which show that a resize settling,
    // or a snapshot that changes nothing, leaves an item's picture alone.
    [[nodiscard]] std::size_t compositions() const { return composed; }

private:
    devicepixels::Canvas held;
    int ratioKey = 0;
    bool stale = true;
    std::size_t composed = 0;
};

#endif
