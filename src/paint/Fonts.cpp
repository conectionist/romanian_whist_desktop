#include "Fonts.h"

#include <QDir>
#include <QFontDatabase>
#include <QString>
#include <QStringList>
#include <QtLogging>

#include <cmath>

namespace fonts
{

// The .qrc is the list: the resource directory is enumerated, so adding a weight
// is one line in fonts.qrc.
void registerBundled()
{
    const QDir directory(QStringLiteral(":/fonts"));
    const QStringList files = directory.entryList({ QStringLiteral("*.ttf") }, QDir::Files);

    // An empty directory is the one failure the per-file warning below cannot
    // report, because there is no file to name.
    if(files.isEmpty())
    {
        qWarning("fonts: no typefaces under :/fonts - is fonts.qrc compiled into this binary?");
        return;
    }

    for(const QString& file : files)
    {
        const QString path = directory.filePath(file);

        if(QFontDatabase::addApplicationFont(path) < 0)
            qWarning("fonts: could not load %s", qUtf8Printable(path));
    }
}

namespace
{

QFont chain(const QStringList& families, QFont::StyleHint generic)
{
    QFont font;
    font.setFamilies(families);
    font.setStyleHint(generic);

#if defined(Q_OS_MACOS) && QT_VERSION >= QT_VERSION_CHECK(6, 8, 0)
    // Core Text takes a font's taller hhea line, not the typo one Alegreya Sans asks
    // for and Linux and Windows use: every control sized from the text grew 3 px.
    font.setStyleStrategy(QFont::PreferTypoLineMetrics);
#endif

    return font;
}

}

QFont logo()
{
    return chain({ QStringLiteral("Cinzel Decorative"), QStringLiteral("Cinzel"),
                   QStringLiteral("Georgia") },
                 QFont::Serif);
}

QFont heading()
{
    return chain({ QStringLiteral("Belleza"), QStringLiteral("Cinzel"), QStringLiteral("Georgia") },
                 QFont::Serif);
}

Sized sized(QFont font, qreal pixels)
{
    // Tenths are the finest the mock-up writes, so ten is as far as this looks.
    constexpr int finest = 10;

    for(int multiple = 1; multiple < finest; multiple++)
    {
        const qreal whole = pixels * multiple;

        if(std::abs(whole - std::round(whole)) < 1e-6)
        {
            font.setPixelSize(static_cast<int>(std::round(whole)));
            return { font, static_cast<qreal>(multiple) };
        }
    }

    font.setPixelSize(static_cast<int>(std::round(pixels * finest)));
    return { font, static_cast<qreal>(finest) };
}

QFont capitals(QFont font, qreal em)
{
    font.setCapitalization(QFont::AllUppercase);
    font.setLetterSpacing(QFont::AbsoluteSpacing, em * font.pixelSize());
    return font;
}

QFont tabular(QFont font)
{
    font.setFeature(QFont::Tag("tnum"), 1);
    return font;
}

QFont body()
{
    return chain({ QStringLiteral("Alegreya Sans"), QStringLiteral("Gill Sans"),
                   QStringLiteral("Segoe UI") },
                 QFont::SansSerif);
}

} // namespace fonts
