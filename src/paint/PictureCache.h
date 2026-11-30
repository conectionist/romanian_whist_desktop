#ifndef PICTURE_CACHE_H
#define PICTURE_CACHE_H

#include "paint/DevicePixels.h"

#include <algorithm>
#include <cstddef>
#include <utility>
#include <vector>

// Pictures shared by every item that draws the same one, found by key. One ratio and
// one style at a time: after a resize or a theme change the old pictures are
// dropped. At `Most`, only the least recently asked for goes.
template<typename Key, typename Style, std::size_t Most>
class PictureCache
{
public:
    // The picture for `key` at `ratio` in `style`, from `render()` if it is not
    // held already.
    template<typename Render>
    devicepixels::Canvas picture(const Key& key, const Style& style, qreal ratio, Render&& render)
    {
        const int wanted = devicepixels::ratioKey(ratio);

        if(wanted != ratioKey || !(style == held))
        {
            entries.clear();
            ratioKey = wanted;
            held = style;
        }

        for(auto entry = entries.begin() ; entry != entries.end() ; ++entry)
        {
            if(entry->key == key)
            {
                // To the back, the most recently asked for.
                std::rotate(entry, entry + 1, entries.end());
                return entries.back().picture;
            }
        }

        devicepixels::Canvas made = std::forward<Render>(render)();

        // A null picture is never held, as PictureMemo never keeps one as current:
        // held, it would be found by every later request and the item would go on
        // drawing nothing.
        if(made.pixmap.isNull())
            return made;

        if(entries.size() >= Most)
            entries.erase(entries.begin());

        entries.push_back({ key, std::move(made) });
        rendered++;

        return entries.back().picture;
    }

    // How many pictures this has rendered and holds, so not the null ones:
    // READ-ONLY and for tests.
    std::size_t renders() const { return rendered; }

private:
    struct Entry
    {
        Key key;
        devicepixels::Canvas picture;
    };

    int ratioKey = 0;
    Style held{};
    std::vector<Entry> entries;
    std::size_t rendered = 0;
};

#endif
