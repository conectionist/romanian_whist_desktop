#include <catch2/catch_test_macros.hpp>

#include "paint/Theme.h"
#include "table/TableTopItem.h"

#include <QDir>
#include <QImage>
#include <QPainter>
#include <QString>
#include <QStringList>

#include <iostream>

// The application's icon, painted from the table's medallion. A tool, not a test: the tag is
// hidden. Its picture is committed as resources/images/icon/romanian_whist_desktop.png, so run it
// again only when the logo changes, and copy the result there:
//
//     WHIST_SHOTS_DIR=/some/dir ./build/tests/desktop_tests "[.icon]"
namespace
{
constexpr int iconSide = 256;

// Room for the antialiased edge, and the disc as large as the icon's square allows.
constexpr qreal iconMargin = 4.0;

// Small, because the lettering stops growing with the medallion: in a small one the word fills
// more of the disc, and that is what keeps it readable at 32 px.
constexpr qreal medallionDiameter = 140.0;

// One word, as in the language dialog: the two-line English logo cannot be read at icon sizes.
const QStringList iconWords{ QStringLiteral("Whist") };
}

TEST_CASE("The application icon, from the table's medallion", "[.icon]")
{
    const QPointF centre(iconSide / 2.0, iconSide / 2.0);
    const qreal discRadius = iconSide / 2.0 - iconMargin;

    QImage icon(iconSide, iconSide, QImage::Format_ARGB32_Premultiplied);
    icon.fill(Qt::transparent);

    QPainter painter(&icon);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setRenderHint(QPainter::SmoothPixmapTransform);

    painter.save();
    painter.translate(centre);
    painter.scale(2.0 * discRadius / medallionDiameter, 2.0 * discRadius / medallionDiameter);
    tabletop::paintLogo(painter, Theme::light(), QPointF(0.0, 0.0), iconWords,
                        tabletop::medallion(medallionDiameter));
    painter.restore();

    // The logo's drop shadow is drawn around the disc, where the icon has no room for it, so
    // only the disc is kept. The mask is a whole image because DestinationIn leaves the pixels
    // outside what is drawn as they are.
    QImage disc(icon.size(), QImage::Format_ARGB32_Premultiplied);
    disc.fill(Qt::transparent);
    QPainter discPainter(&disc);
    discPainter.setRenderHint(QPainter::Antialiasing);
    discPainter.setPen(Qt::NoPen);
    discPainter.setBrush(Qt::black);
    discPainter.drawEllipse(centre, discRadius, discRadius);
    discPainter.end();

    painter.setCompositionMode(QPainter::CompositionMode_DestinationIn);
    painter.drawImage(0, 0, disc);
    painter.end();

    const QString directory = qEnvironmentVariableIsEmpty("WHIST_SHOTS_DIR") ? QStringLiteral("shots")
                                                                             : qEnvironmentVariable("WHIST_SHOTS_DIR");
    REQUIRE(QDir().mkpath(directory));
    const QString path = QDir(directory).filePath(QStringLiteral("romanian_whist_desktop.png"));
    REQUIRE(icon.save(path));
    std::cout << "Wrote " << path.toStdString() << '\n';
}
