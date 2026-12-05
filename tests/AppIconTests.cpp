#include <catch2/catch_test_macros.hpp>

#include <QByteArray>
#include <QFile>
#include <QImage>
#include <QRect>
#include <QString>
#include <QtEndian>

#include <algorithm>
#include <cstdlib>
#include <string>
#include <utility>
#include <vector>

// The three files the icon is committed as (see tests/IconTool.cpp) must agree: the window's
// picture, the one in the executable and the one in the bundle. The executable's and the bundle's
// are read from the source tree because the app never loads them, so they are not embedded.
namespace
{
QByteArray readFile(const QString& path)
{
    QFile file(path);
    INFO(path.toStdString());
    REQUIRE(file.open(QIODevice::ReadOnly));
    return file.readAll();
}

QByteArray committed(const char* name)
{
    return readFile(QString::fromUtf8(WHIST_ICON_DIR "/") + QString::fromUtf8(name));
}

QByteArray windowPicture()
{
    return readFile(QStringLiteral(":/icon/romanian_whist_desktop.png"));
}

struct Entry
{
    std::string label;
    int side;
    QByteArray data;
};

const uchar* bytesAt(const QByteArray& file, qsizetype offset)
{
    return reinterpret_cast<const uchar*>(file.constData()) + offset;
}

// Little-endian: a 6-byte header, a 16-byte directory entry per picture, then the pictures, which
// must fill the rest of the file.
std::vector<Entry> readExecutableIcon(const QByteArray& file)
{
    constexpr qsizetype headerSize = 6;
    constexpr qsizetype directoryEntrySize = 16;

    REQUIRE(file.size() >= headerSize);
    REQUIRE(qFromLittleEndian<quint16>(bytesAt(file, 0)) == 0);
    REQUIRE(qFromLittleEndian<quint16>(bytesAt(file, 2)) == 1);
    const qsizetype count = qFromLittleEndian<quint16>(bytesAt(file, 4));
    REQUIRE(file.size() >= headerSize + count * directoryEntrySize);

    std::vector<Entry> entries;
    qsizetype next = headerSize + count * directoryEntrySize;
    for(qsizetype i = 0; i < count; ++i)
    {
        const uchar* entry = bytesAt(file, headerSize + i * directoryEntrySize);
        const int width = entry[0] == 0 ? 256 : entry[0];
        const int height = entry[1] == 0 ? 256 : entry[1];
        REQUIRE(width == height);
        REQUIRE(qFromLittleEndian<quint16>(entry + 4) == 1);
        REQUIRE(qFromLittleEndian<quint16>(entry + 6) == 32);

        const qsizetype length = qFromLittleEndian<quint32>(entry + 8);
        const qsizetype offset = qFromLittleEndian<quint32>(entry + 12);
        REQUIRE(offset == next);
        REQUIRE(length <= file.size() - offset);
        entries.push_back({ std::string(), width, file.mid(offset, length) });
        next = offset + length;
    }
    REQUIRE(next == file.size());
    return entries;
}

// Big-endian: the tag `icns` and the file's length, then per picture its type, its length and
// the picture. Both lengths count their own 8-byte header.
std::vector<Entry> readBundleIcon(const QByteArray& file)
{
    constexpr qsizetype headerSize = 8;

    REQUIRE(file.size() >= headerSize);
    REQUIRE(std::string(file.constData(), 4) == "icns");
    REQUIRE(qFromBigEndian<quint32>(bytesAt(file, 4)) == static_cast<quint32>(file.size()));

    std::vector<Entry> entries;
    qsizetype offset = headerSize;
    while(offset < file.size())
    {
        REQUIRE(file.size() - offset >= headerSize);
        const qsizetype length = qFromBigEndian<quint32>(bytesAt(file, offset + 4));
        REQUIRE(length >= headerSize);
        REQUIRE(length <= file.size() - offset);
        entries.push_back({ std::string(file.constData() + offset, 4), 0,
                            file.mid(offset + headerSize, length - headerSize) });
        offset += length;
    }
    return entries;
}

// The mean over all four channels of the pixels' difference, from 0 to 255. Both pictures are
// premultiplied, so the colour of a transparent pixel counts for nothing.
double meanDifference(const QImage& a, const QImage& b)
{
    REQUIRE(a.size() == b.size());
    REQUIRE(a.format() == QImage::Format_ARGB32_Premultiplied);
    REQUIRE(b.format() == QImage::Format_ARGB32_Premultiplied);

    long long sum = 0;
    for(int y = 0; y < a.height(); ++y)
    {
        const auto* rowA = reinterpret_cast<const QRgb*>(a.constScanLine(y));
        const auto* rowB = reinterpret_cast<const QRgb*>(b.constScanLine(y));
        for(int x = 0; x < a.width(); ++x)
        {
            sum += std::abs(qAlpha(rowA[x]) - qAlpha(rowB[x]));
            sum += std::abs(qRed(rowA[x]) - qRed(rowB[x]));
            sum += std::abs(qGreen(rowA[x]) - qGreen(rowB[x]));
            sum += std::abs(qBlue(rowA[x]) - qBlue(rowB[x]));
        }
    }
    return static_cast<double>(sum) / (4.0 * a.width() * a.height());
}

QImage small(const QImage& picture)
{
    return picture.convertToFormat(QImage::Format_ARGB32_Premultiplied)
        .scaled(64, 64, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
}
}

TEST_CASE("The executable's icon holds the sizes Windows asks for", "[app-icon]")
{
    const std::vector<Entry> entries = readExecutableIcon(committed("romanian_whist_desktop.ico"));

    std::vector<int> sides;
    for(const Entry& entry : entries)
    {
        sides.push_back(entry.side);
        INFO("the " << entry.side << " px entry");
        const QImage picture = QImage::fromData(entry.data, "PNG");
        REQUIRE_FALSE(picture.isNull());
        REQUIRE(picture.size() == QSize(entry.side, entry.side));
    }
    std::sort(sides.begin(), sides.end());
    REQUIRE(sides == std::vector<int>{ 16, 20, 24, 32, 40, 48, 64, 256 });

    // The window's picture is already in the executable through the resources, so the 256
    // entry proves nothing about the .rc: the deploy check in the workflow looks at the smaller ones.
    const auto largest = std::find_if(entries.begin(), entries.end(),
                                      [](const Entry& entry) { return entry.side == 256; });
    REQUIRE(largest != entries.end());
    REQUIRE((largest->data == windowPicture()));
}

TEST_CASE("The bundle's icon holds an iconset's ten pictures", "[app-icon]")
{
    const std::vector<Entry> entries = readBundleIcon(committed("romanian_whist_desktop.icns"));

    const std::vector<std::pair<std::string, int>> expected{
        { "icp4", 16 },  { "ic11", 32 },  { "icp5", 32 },  { "ic12", 64 },  { "ic07", 128 },
        { "ic13", 256 }, { "ic08", 256 }, { "ic14", 512 }, { "ic09", 512 }, { "ic10", 1024 },
    };

    std::vector<std::pair<std::string, int>> found;
    for(Entry entry : entries)
    {
        const auto known = std::find_if(expected.begin(), expected.end(), [&](const auto& pair)
        { return pair.first == entry.label; });
        REQUIRE(known != expected.end());
        entry.side = known->second;

        INFO("the " << entry.label << " entry");
        const QImage picture = QImage::fromData(entry.data, "PNG");
        REQUIRE_FALSE(picture.isNull());
        REQUIRE(picture.size() == QSize(entry.side, entry.side));
        found.emplace_back(entry.label, entry.side);
    }
    std::sort(found.begin(), found.end());
    std::vector<std::pair<std::string, int>> sorted = expected;
    std::sort(sorted.begin(), sorted.end());
    REQUIRE(found == sorted);
}

TEST_CASE("The bundle's icon is the window's picture with a margin", "[app-icon]")
{
    const std::vector<Entry> entries = readBundleIcon(committed("romanian_whist_desktop.icns"));
    const auto largest = std::find_if(entries.begin(), entries.end(),
                                      [](const Entry& entry) { return entry.label == "ic10"; });
    REQUIRE(largest != entries.end());

    const QImage bundle = QImage::fromData(largest->data, "PNG");
    REQUIRE(bundle.size() == QSize(1024, 1024));
    const QImage window = QImage::fromData(windowPicture(), "PNG");
    REQUIRE(window.size() == QSize(256, 256));

    // The box the medallion is painted in is 832 px of the 1024. Painting at two sizes differs in
    // antialiasing by a fraction of a level; a changed word differs by several.
    constexpr double bound = 1.0;
    const double difference = meanDifference(small(bundle.copy(QRect(96, 96, 832, 832))),
                                             small(window));
    INFO("mean difference " << difference);
    CHECK(difference < bound);
}
