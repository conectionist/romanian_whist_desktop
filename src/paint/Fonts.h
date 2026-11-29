#ifndef FONTS_H
#define FONTS_H

#include <QFont>
#include <QFontMetricsF>

// The three bundled typefaces, none of them a system font: Cinzel Decorative for
// the logo, Belleza for names, titles and buttons, Alegreya Sans for the rest.
// Belleza replaces the Marcellus of page.html's CSS, which has no ș or ț.
namespace fonts
{

// Adds every .ttf under :/fonts/ to the application's font database. Call it
// once, after the QApplication exists and before the first widget does.
//
// THE TEST SUITE CALLS IT TOO (tests/TestApp.cpp), for MetaTypes.h's reason:
// registered in the application alone, every test would lay text out in a
// fallback face the shipped program never uses.
//
// A file that fails to load is a qWarning naming it, not silence. The likeliest
// cause is fonts.qrc not being compiled into the binary at all - CMakeLists.txt
// lists the three ways that happens with nothing on stderr - and the symptom
// otherwise is text that looks slightly wrong and no clue why.
void registerBundled();

// The fallback chains: each leads with its bundled family, then the mock-up CSS's
// own. A QFont and not a list of names, because CSS's "serif" and "sans-serif"
// are style hints to Qt, not families. No size or weight: set both on a copy.
QFont logo();
QFont heading();
QFont body();

// A FONT OF A FRACTIONAL PIXEL SIZE, which QFont cannot hold: its pixel size is a
// whole number. The mock-up writes 14.5 and 19.8, so the font is set at the least
// whole multiple of the size - 14.5 at 29, 19.8 at 99 - and drawn scaled down by
// that multiple, `scale`. A whole size comes back as it is, at a scale of 1.
//
// NOT A POINT SIZE, which would be fractional and is the obvious answer: Qt turns
// points into pixels at the device's logical DPI, which is the screen's, so the
// panels would be laid out differently on every screen.
struct Sized
{
    QFont font;
    qreal scale = 1.0;
};

Sized sized(QFont font, qreal pixels);

// IN CAPITALS, SPACED `em` OF THE FONT'S PIXEL SIZE, as page.html's .label and its
// table headings are: CSS's letter-spacing is a fixed amount after every letter,
// which is QFont::AbsoluteSpacing. The font's pixel size must already be set.
QFont capitals(QFont font, qreal em);

// TABULAR FIGURES (CSS's font-variant-numeric: tabular-nums), so a 1 and a 0 take
// the same box and a column of numbers lines up on its own.
QFont tabular(QFont font);

// Where a line of text puts its baseline in a line box of `height` at `top`: CSS's
// half-leading, which centres the font's ascent-plus-descent in the line box. In
// one place because every panel that sets text the way the mock-up does - the
// logo, the seats, later the HUD - needs the same answer.
inline qreal baselineIn(const QFontMetricsF& metrics, qreal top, qreal height)
{
    return top + (height - (metrics.ascent() + metrics.descent())) / 2.0 + metrics.ascent();
}

} // namespace fonts

#endif
