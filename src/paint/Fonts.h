#ifndef FONTS_H
#define FONTS_H

#include <QFont>
#include <QFontMetricsF>

// The three bundled typefaces, none of them a system font: Cinzel Decorative for the
// logo, Belleza for names, titles and buttons, Alegreya Sans for the rest. Comments
// that quote page.html's "Marcellus" mean Belleza: Marcellus has no ș or ț.
namespace fonts
{

// Adds every .ttf under :/fonts/ to the application's font database. Call it once,
// after the QApplication exists and before the first widget. The tests call it
// too, or they would lay text out in a fallback face. A file that fails warns.
void registerBundled();

// The fallback chains, each led by its bundled family. A QFont and not a list of
// names: fontconfig aliases CSS's "serif" and "sans-serif" on Linux only, so in
// setFamilies() they match nothing on Windows or macOS.
QFont logo();
QFont heading();
QFont body();

// A font of a fractional pixel size, which QFont cannot hold: set at the least
// whole multiple of the size, 14.5 at 29, and drawn scaled down by `scale`. Not a
// point size, which Qt turns into pixels by the screen's DPI.
struct Sized
{
    QFont font;
    qreal scale = 1.0;
};

Sized sized(QFont font, qreal pixels);

// In capitals, spaced `em` of the font's pixel size, as page.html's .label is:
// CSS's letter-spacing, which is QFont::AbsoluteSpacing. Set the pixel size first.
QFont capitals(QFont font, qreal em);

// Tabular figures (CSS's tabular-nums), so a column of numbers lines up.
QFont tabular(QFont font);

// Where a line's baseline goes in a line box of `height` at `top`: CSS's
// half-leading, which centres the ascent plus descent in the box.
inline qreal baselineIn(const QFontMetricsF& metrics, qreal top, qreal height)
{
    return top + (height - (metrics.ascent() + metrics.descent())) / 2.0 + metrics.ascent();
}

} // namespace fonts

#endif
