#include <catch2/catch_test_macros.hpp>

#include "paint/Theme.h"
#include "table/TableTopItem.h"

#include <QBuffer>
#include <QByteArray>
#include <QDataStream>
#include <QDir>
#include <QFile>
#include <QImage>
#include <QList>
#include <QPainter>
#include <QString>
#include <QStringList>

#include <array>
#include <iostream>
#include <map>

// The application's icon, from the table's medallion: a tool behind a hidden tag. It writes the
// window's, the executable's and the bundle's picture, to commit together in resources/images/icon/
// after a logo change: WHIST_SHOTS_DIR=/some/dir ./build/tests/desktop_tests "[.icon]"
namespace
{
constexpr int windowSide = 256;

// Small, because the lettering stops growing with the medallion: in a small one the word fills
// more of the disc, and that is what keeps it readable at 32 px.
constexpr qreal medallionDiameter = 140.0;

// One word, as in the language dialog: the two-line English logo cannot be read at icon sizes.
const QStringList iconWords{ QStringLiteral("Whist") };

// Windows draws a 16 px icon at 100% scaling and 20, 24, 32, 40, 48 and 64 px at 125% to 400%,
// and takes the 256 px one for large views.
constexpr std::array<int, 8> executableSides{ 16, 20, 24, 32, 40, 48, 64, 256 };

// The pictures of an Apple iconset, by their type in the bundle's icon file.
struct BundleEntry
{
    const char* type;
    int side;
};
constexpr std::array<BundleEntry, 10> bundleEntries{ {
    { "icp4", 16 },
    { "ic11", 32 },
    { "icp5", 32 },
    { "ic12", 64 },
    { "ic07", 128 },
    { "ic13", 256 },
    { "ic08", 256 },
    { "ic14", 512 },
    { "ic09", 512 },
    { "ic10", 1024 },
} };

// Apple draws an icon 824 px across on a 1024 px canvas. 13/16 is 832, near that, and keeps the
// box a whole number of pixels from 32 px up.
constexpr qreal bundleBoxShare = 13.0 / 16.0;

// A picture of `side` px square with the medallion's disc in a centred square of `boxSide`: the
// disc as large as the box allows, with room for the antialiased edge.
QImage iconPicture(int side, qreal boxSide)
{
    const QPointF centre(side / 2.0, side / 2.0);
    const qreal discRadius = boxSide / 2.0 - boxSide / 64.0;

    QImage icon(side, side, QImage::Format_ARGB32_Premultiplied);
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
    return icon;
}

QByteArray pngData(const QImage& picture)
{
    QByteArray data;
    QBuffer buffer(&data);
    REQUIRE(buffer.open(QIODevice::WriteOnly));
    REQUIRE(picture.save(&buffer, "PNG"));
    return data;
}

void writeRaw(QDataStream& out, const QByteArray& data)
{
    REQUIRE(out.writeRawData(data.constData(), static_cast<int>(data.size())) == data.size());
}

// Little-endian: a header, one 16-byte directory entry per picture, then the pictures. Each is
// stored as PNG data, which Windows reads at any size.
QByteArray executableIcon(const std::map<int, QByteArray>& pictures)
{
    constexpr quint32 headerSize = 6;
    constexpr quint32 directoryEntrySize = 16;

    QByteArray file;
    QDataStream out(&file, QIODevice::WriteOnly);
    out.setByteOrder(QDataStream::LittleEndian);
    out << quint16(0) << quint16(1) << quint16(pictures.size());

    quint32 offset = headerSize + directoryEntrySize * static_cast<quint32>(pictures.size());
    for(const auto& [side, data] : pictures)
    {
        // A byte cannot hold 256, so the format reads 0 as 256.
        const quint8 sideByte = side >= 256 ? 0 : static_cast<quint8>(side);
        out << sideByte << sideByte << quint8(0) << quint8(0) << quint16(1) << quint16(32)
            << static_cast<quint32>(data.size()) << offset;
        offset += static_cast<quint32>(data.size());
    }
    for(const auto& [side, data] : pictures)
        writeRaw(out, data);
    return file;
}

// Big-endian: a tag and the file's length, then per picture its type, its length and PNG data.
// Both lengths count their own 8-byte header.
QByteArray bundleIcon(const std::map<int, QByteArray>& pictures)
{
    QByteArray entries;
    QDataStream entriesOut(&entries, QIODevice::WriteOnly);
    entriesOut.setByteOrder(QDataStream::BigEndian);
    for(const BundleEntry& entry : bundleEntries)
    {
        const QByteArray& data = pictures.at(entry.side);
        entriesOut.writeRawData(entry.type, 4);
        entriesOut << static_cast<quint32>(8 + data.size());
        writeRaw(entriesOut, data);
    }

    QByteArray file;
    QDataStream out(&file, QIODevice::WriteOnly);
    out.setByteOrder(QDataStream::BigEndian);
    out.writeRawData("icns", 4);
    out << static_cast<quint32>(8 + entries.size());
    writeRaw(out, entries);
    return file;
}

void writeFile(const QString& directory, const QString& name, const QByteArray& data)
{
    const QString path = QDir(directory).filePath(name);
    QFile file(path);
    REQUIRE(file.open(QIODevice::WriteOnly));
    REQUIRE(file.write(data) == data.size());
    file.close();
    std::cout << "Wrote " << path.toStdString() << '\n';
}
}

TEST_CASE("The application icon, from the table's medallion", "[.icon]")
{
    const QString directory = qEnvironmentVariableIsEmpty("WHIST_SHOTS_DIR")
                                ? QStringLiteral("shots")
                                : qEnvironmentVariable("WHIST_SHOTS_DIR");
    REQUIRE(QDir().mkpath(directory));

    // The 256 entry of the executable's icon is the window's file, byte for byte: encoded once.
    std::map<int, QByteArray> executable;
    for(const int side : executableSides)
        executable[side] = pngData(iconPicture(side, side));

    // Entries of one pixel size share their picture.
    std::map<int, QByteArray> bundle;
    for(const BundleEntry& entry : bundleEntries)
        if(!bundle.contains(entry.side))
            bundle[entry.side] = pngData(iconPicture(entry.side, entry.side * bundleBoxShare));

    writeFile(directory, QStringLiteral("romanian_whist_desktop.png"), executable.at(windowSide));
    writeFile(directory, QStringLiteral("romanian_whist_desktop.ico"), executableIcon(executable));
    writeFile(directory, QStringLiteral("romanian_whist_desktop.icns"), bundleIcon(bundle));
}
