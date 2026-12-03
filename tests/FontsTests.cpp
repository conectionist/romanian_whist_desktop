#include <catch2/catch_test_macros.hpp>

#include "paint/Fonts.h"

#include <QFont>
#include <QFontDatabase>
#include <QFontInfo>
#include <QGuiApplication>
#include <QRawFont>
#include <QString>
#include <QStringList>

// The fonts are registered once for the whole binary, by TestApp.cpp, through
// the same fonts::registerBundled() main() calls - so these assert the state the
// application starts in, not one a test set up for itself.

// A missing face is not an error anywhere, only text in Georgia where Belleza was meant, so font
// embedding fails as quietly as any resource. Asking the database is the one place the difference
// is a yes or a no.
TEST_CASE("The bundled typefaces are registered", "[fonts]")
{
    const QStringList families = QFontDatabase::families();

    REQUIRE(families.contains(QStringLiteral("Cinzel Decorative")));
    REQUIRE(families.contains(QStringLiteral("Belleza")));
    REQUIRE(families.contains(QStringLiteral("Alegreya Sans")));

    // Each weight is checked, not only the family: a missing one is matched to the nearest face
    // without an error, and a 500 drawn as 400 looks only slightly off. The Medium row also fails
    // if a platform files that face under its legacy family name, "Alegreya Sans Medium".
    for(const QFont::Weight weight : { QFont::Normal, QFont::Medium, QFont::Bold })
    {
        QFont font(QStringLiteral("Alegreya Sans"));
        font.setWeight(weight);

        const QFontInfo resolved(font);

        INFO("weight " << weight);
        REQUIRE(resolved.family() == QStringLiteral("Alegreya Sans"));
        REQUIRE(resolved.weight() == weight);
    }
}

// The chains are what the table page draws its text in, so a typo in a bundled family's name there
// would be text in the first fallback on every machine, though every family is registered.
// Resolving each chain tests the chain itself.
TEST_CASE("Each fallback chain resolves to its bundled family", "[fonts]")
{
    for(const QFont& font : { fonts::logo(), fonts::heading(), fonts::body() })
    {
        const QStringList chain = font.families();

        INFO(chain.join(QStringLiteral(", ")).toStdString());

        REQUIRE(QFontInfo(font).family() == chain.first());
    }
}

// The generic last step is a style hint and not a name, because fontconfig aliases "serif" and
// "sans-serif" on Linux only. Nothing can make every named face go missing to watch the hint take
// over, so this asserts the hint is there and that no chain ends in a CSS keyword.
TEST_CASE("Each fallback chain ends in a generic family Qt understands", "[fonts]")
{
    REQUIRE(fonts::logo().styleHint() == QFont::Serif);
    REQUIRE(fonts::heading().styleHint() == QFont::Serif);
    REQUIRE(fonts::body().styleHint() == QFont::SansSerif);

    for(const QFont& font : { fonts::logo(), fonts::heading(), fonts::body() })
    {
        REQUIRE_FALSE(font.families().contains(QStringLiteral("serif")));
        REQUIRE_FALSE(font.families().contains(QStringLiteral("sans-serif")));
    }
}

// Bundling a face must not change the default one: on the offscreen platform on Windows a missing
// default family is filled alphabetically, and "Alegreya Sans" sorts before every system face. On
// Windows this asks QFontInfo, so a pinned face missing from the machine fails here too.
TEST_CASE("The default font is none of the bundled typefaces", "[fonts]")
{
    const QString family = QFontInfo(QGuiApplication::font()).family();

    INFO("default font: " << family.toStdString());

    // By prefix, so a default resolved to the Medium face's legacy family name is the same failure.
    for(const QFont& font : { fonts::logo(), fonts::heading(), fonts::body() })
        REQUIRE_FALSE(family.startsWith(font.families().first()));
}

// The Romanian letters, in the faces the Romanian text is drawn in. ș and ț are the comma-below
// letters, U+0219 and U+021B, not the older cedilla ş and ţ.
namespace
{
const QString romanianLetters = QStringLiteral("ăâîșțĂÂÎȘȚ");

// The letters the face's own file has, not what Qt would borrow from another face.
QString missingFrom(QFont font)
{
    font.setPixelSize(24);

    const QRawFont raw = QRawFont::fromFont(font);
    QString missing;

    for(const QChar letter : romanianLetters)
    {
        if(!raw.supportsCharacter(letter))
            missing += letter;
    }

    return missing;
}
}

TEST_CASE("The body and logo faces draw every Romanian letter", "[fonts]")
{
    QFont bold = fonts::body();
    bold.setWeight(QFont::Bold);

    for(const QFont& face : { fonts::body(), bold, fonts::logo() })
    {
        INFO(face.family().toStdString() << " lacks " << missingFrom(face).toStdString());
        REQUIRE(missingFrom(face).isEmpty());
    }
}

// The headings too: a name, a title, a button. A heading face without ș and ț, as the mock-up's
// Marcellus is (it has only the cedilla ş and ţ), would have Qt draw those two in another face.
TEST_CASE("The heading face draws every Romanian letter", "[fonts]")
{
    INFO(fonts::heading().family().toStdString()
         << " lacks " << missingFrom(fonts::heading()).toStdString());
    REQUIRE(missingFrom(fonts::heading()).isEmpty());
}
