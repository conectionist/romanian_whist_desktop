#include "TrumpTrayItem.h"

#include "paint/DevicePixels.h"
#include "paint/Fonts.h"
#include "paint/Paths.h"
#include "paint/Shadows.h"
#include "table/CardItem.h"
#include "table/TableSpace.h"

#include <QBrush>
#include <QCoreApplication>
#include <QFontMetricsF>
#include <QPainter>
#include <QPainterPath>
#include <QPen>
#include <QTransform>
#include <QtMath>

#include <algorithm>
#include <numbers>

namespace
{

// The tray at four seats, where the trump is 205.2 tall. A table of five or six has
// smaller cards, and every length here shrinks with them (scaleFor()).
constexpr qreal fourSeatCard = 205.2;

constexpr qreal trayRadius = 9.0;
constexpr qreal floorRadius = 5.0;
constexpr qreal edgeWidth = 1.4;
constexpr qreal floorLineWidth = 1.0;
constexpr QPointF trayShadowOffset(0.0, 5.0);
constexpr qreal trayShadowBlur = 16.0;
constexpr QPointF floorShadowOffset(0.0, 1.5);
constexpr qreal floorShadowBlur = 9.0;

// The words in the floor: capitals, 15.5 tall and spaced 2.2, kept 13 in from the
// card's sides, their lines 1.45 apart and centred 18 above the middle, clear of
// the sash.
constexpr qreal floorLetters = 15.5;
constexpr qreal floorSpacing = 2.2;
constexpr qreal floorSideRoom = 13.0;
constexpr qreal floorLineHeight = 1.45;
constexpr qreal floorRaise = 18.0;
constexpr qreal letterLip = 0.7;

// The sash: 34 wide, its middle 37 in from the tray's corner along both sides, a
// gold line 1 wide 2 in from each edge, and its word 18.5 tall, spaced 5.
constexpr qreal sashInset = 37.0;
constexpr qreal sashHalfWidth = 17.0;
constexpr qreal sashEdgeInset = 2.0;
constexpr qreal sashEdgeWidth = 1.0;
constexpr qreal sashLetters = 18.5;
constexpr qreal sashSpacing = 5.0;
constexpr QPointF sashShadowOffset(0.0, 2.0);
constexpr qreal sashShadowBlur = 6.0;

// Letters are set at this many pixels and the painter scaled to the size wanted, as
// a QFont holds only whole pixel sizes.
constexpr int setAt = 100;

qreal scaleFor(std::size_t seatCount)
{
    return tablespace::playedCardHeight(seatCount) / fourSeatCard;
}

// Capitals by the text, not only by the font: QFontMetricsF measures a font's capitals
// as the lowercase letters they replace.
QFont lettering(qreal spacing, qreal size)
{
    QFont font = fonts::heading();
    font.setPixelSize(setAt);
    return fonts::capitals(font, spacing / size);
}

// One line's outline, centred on `middle`, at `size` units tall. The spacing after
// its last letter is not part of the line.
QPainterPath centredLine(const QString& line, const QFont& font, QPointF middle, qreal size)
{
    const QFontMetricsF metrics(font);
    const qreal width = metrics.horizontalAdvance(line) - font.letterSpacing();

    QPainterPath path;
    path.addText(QPointF(-width / 2.0, (metrics.ascent() - metrics.descent()) / 2.0), font, line);

    QTransform place = QTransform::fromTranslate(middle.x(), middle.y());
    place.scale(size / setAt, size / setAt);

    return place.map(path);
}

// The rim's wood, at its grain's size on the rim: the patch of the texture under
// `area` (table units about the centre), scaled once to the pixels it covers.
void fillWithWood(QPainter& painter, const QPixmap& texture, const QPainterPath& shape,
                  const QRectF& area, qreal ratio)
{
    if(texture.isNull())
        return;

    const qreal side = 2.0 * tablespace::woodRadius;
    const qreal perUnitX = texture.width() / side;
    const qreal perUnitY = texture.height() / side;

    const QRect source(qFloor((area.left() + tablespace::woodRadius) * perUnitX),
                       qFloor((area.top() + tablespace::woodRadius) * perUnitY),
                       qCeil(area.width() * perUnitX), qCeil(area.height() * perUnitY));

    const QSize pixels(std::max(1, qCeil(area.width() * ratio)),
                       std::max(1, qCeil(area.height() * ratio)));

    const QPixmap patch = texture.copy(source).scaled(pixels, Qt::IgnoreAspectRatio,
                                                      Qt::SmoothTransformation);

    QTransform placed = QTransform::fromTranslate(area.left(), area.top());
    placed.scale(1.0 / ratio, 1.0 / ratio);

    QBrush brush(patch);
    brush.setTransform(placed);

    painter.fillPath(shape, brush);
}

QRectF shadowed(const QRectF& tray)
{
    const qreal reach = shadows::reach(trayShadowBlur);
    return tray.adjusted(-reach, -reach, reach, reach + trayShadowOffset.y());
}

} // namespace

QString trumptray::label()
{
    return QCoreApplication::translate("trumptray", "Trump", "The word on the trump tray's sash.");
}

QString trumptray::floorText()
{
    return QCoreApplication::translate("trumptray", "No trump in rounds of 8",
                                       "Cut in the trump tray's floor, shown when it is empty.");
}

QStringList trumptray::lines(const QString& text, const QFont& font, qreal width)
{
    const QFontMetricsF metrics(font);
    const QStringList words = text.split(QLatin1Char(' '), Qt::SkipEmptyParts);

    QStringList result;
    QString line;

    for(const QString& word : words)
    {
        bool number = false;
        word.toInt(&number);

        const QString longer = line.isEmpty() ? word : line + QLatin1Char(' ') + word;

        if(line.isEmpty() || number
           || metrics.horizontalAdvance(longer) - font.letterSpacing() <= width)
        {
            line = longer;
            continue;
        }

        result.append(line);
        line = word;
    }

    if(!line.isEmpty())
        result.append(line);

    return result;
}

QRectF trumptray::trayRect(std::size_t seatCount)
{
    const QSizeF size = tablespace::trumpTraySize(seatCount);
    return QRectF(-size.width() / 2.0, -size.height() / 2.0, size.width(), size.height());
}

// Over the card: the sash across the tray's bottom right corner, cut off at its edge.
class TrumpTrayItem::Sash : public QGraphicsItem
{
public:
    explicit Sash(QGraphicsItem* parent) : QGraphicsItem(parent)
    {
        setAcceptedMouseButtons(Qt::NoButton);
    }

    void setLook(std::size_t seatCount, const Theme::TablePalette& newPalette)
    {
        if(seatCount == seats && newPalette == palette)
            return;

        prepareGeometryChange();
        seats = seatCount;
        palette = newPalette;
        memo.invalidate();
        update();
    }

    [[nodiscard]] QRectF boundingRect() const override { return trumptray::trayRect(seats); }

    void paint(QPainter* painter, const QStyleOptionGraphicsItem*, QWidget*) override
    {
        const qreal ratio = devicepixels::effectiveRatio(*painter);

        const devicepixels::Canvas& picture = memo.picture(ratio, devicepixels::frozen(*painter),
                                                           [&] { return render(ratio); });

        if(!picture.pixmap.isNull())
            painter->drawPixmap(picture.offset, picture.pixmap);
    }

private:
    [[nodiscard]] devicepixels::Canvas render(qreal ratio) const
    {
        const QRectF tray = trumptray::trayRect(seats);
        devicepixels::Canvas made = devicepixels::canvas(tray, ratio);

        if(made.pixmap.isNull())
            return made;

        const qreal k = scaleFor(seats);
        const QPainterPath trayShape = paths::rounded(tray, trayRadius);

        // The band's middle, and the line it runs along: up and to the right.
        const QPointF middle(tray.right() - sashInset * k, tray.bottom() - sashInset * k);
        const QPointF along = QPointF(1.0, -1.0) / std::numbers::sqrt2;
        const QPointF across(-along.y(), along.x());
        const qreal reach = tray.width() + tray.height();

        const auto band = [&](qreal from, qreal to)
        {
            QPainterPath path;
            path.moveTo(middle - along * reach + across * from);
            path.lineTo(middle + along * reach + across * from);
            path.lineTo(middle + along * reach + across * to);
            path.lineTo(middle - along * reach + across * to);
            path.closeSubpath();
            return path.intersected(trayShape);
        };

        const qreal half = sashHalfWidth * k;
        const QPainterPath sashPath = band(-half, half);

        QPainter draw(&made.pixmap);
        draw.setRenderHint(QPainter::Antialiasing);
        draw.translate(-made.offset);

        // Its shadow falls on the card and the floor, never past the tray.
        draw.save();
        draw.setClipPath(trayShape);
        shadows::drawShapeShadow(draw, sashPath, sashShadowOffset, sashShadowBlur,
                                 palette.sashShadow);
        draw.restore();

        draw.fillPath(sashPath, palette.sash);

        const qreal edge = sashEdgeWidth * k;
        const qreal inset = sashEdgeInset * k;

        draw.fillPath(band(-half + inset, -half + inset + edge), palette.gold);
        draw.fillPath(band(half - inset - edge, half - inset), palette.gold);

        // The word along the band, reading up from the left.
        const qreal size = sashLetters * k;
        const QPainterPath word = centredLine(trumptray::label().toUpper(),
                                              lettering(sashSpacing * k, size), QPointF(), size);

        QTransform turned = QTransform::fromTranslate(middle.x(), middle.y());
        turned.rotate(-45.0);

        draw.fillPath(turned.map(word), palette.cream);
        draw.end();

        return made;
    }

    std::size_t seats = 4;
    Theme::TablePalette palette = Theme::light().table;

    mutable PictureMemo memo;
};

TrumpTrayItem::TrumpTrayItem(const CardRenderer* renderer, cardshadow::Cache* shadowCache)
    : shadows(shadowCache)
{
    setZValue(tablespace::z::trumpTray);
    setPos(tablespace::centre);
    setAcceptedMouseButtons(Qt::NoButton);

    card = new CardItem(renderer, this);
    sash = new Sash(this);

    setRound(seats, std::nullopt);
    setTheme(theme);
}

void TrumpTrayItem::setTheme(const Theme& newTheme)
{
    const bool changed = newTheme.table != theme.table;

    theme = newTheme;

    card->setPlayed(false, theme.table, shadows);
    sash->setLook(seats, theme.table);

    if(changed)
    {
        memo.invalidate();
        update();
    }
}

void TrumpTrayItem::setRound(std::size_t seatCount, std::optional<romanian_whist::Card> trump)
{
    if(seatCount != seats)
    {
        prepareGeometryChange();
        seats = seatCount;
        memo.invalidate();
        update();
    }

    card->setCardHeight(tablespace::playedCardHeight(seats));
    sash->setLook(seats, theme.table);

    if(trump)
        card->setFace(*trump);

    card->setVisible(trump.has_value());
}

QRectF TrumpTrayItem::frameRect() const
{
    return trumptray::trayRect(seats);
}

QRectF TrumpTrayItem::boundingRect() const
{
    return shadowed(trumptray::trayRect(seats));
}

void TrumpTrayItem::paint(QPainter* painter, const QStyleOptionGraphicsItem*, QWidget*)
{
    const qreal ratio = devicepixels::effectiveRatio(*painter);

    const devicepixels::Canvas& picture = memo.picture(ratio, devicepixels::frozen(*painter),
                                                       [&] { return render(ratio); });

    if(!picture.pixmap.isNull())
        painter->drawPixmap(picture.offset, picture.pixmap);
}

devicepixels::Canvas TrumpTrayItem::render(qreal ratio) const
{
    const QRectF tray = trumptray::trayRect(seats);
    devicepixels::Canvas made = devicepixels::canvas(shadowed(tray), ratio);

    if(made.pixmap.isNull())
        return made;

    const Theme::TablePalette& palette = theme.table;
    const qreal k = scaleFor(seats);

    QPainter draw(&made.pixmap);
    draw.setRenderHint(QPainter::Antialiasing);
    draw.setRenderHint(QPainter::SmoothPixmapTransform);
    draw.translate(-made.offset);

    // The frame: its shadow on the felt, the rim's wood, and the rim's dark edge.
    const QPainterPath frame = paths::rounded(tray, trayRadius);

    shadows::drawShapeShadow(draw, frame, trayShadowOffset, trayShadowBlur, palette.trayShadow,
                             shadows::Side::Beneath);
    draw.fillPath(frame, palette.woodBase);
    fillWithWood(draw, theme.woodTexture(), frame, tray, ratio);

    // The floor, sunk below the frame: the frame's shadow falls on it from above.
    const qreal inset = tablespace::trumpTrayFrame;
    const QRectF floorRect = tray.adjusted(inset, inset, -inset, -inset);
    const QPainterPath floor = paths::rounded(floorRect, floorRadius);

    draw.fillPath(floor, palette.trayFloor);

    QPainterPath overhang;
    overhang.addRect(tray.adjusted(-trayShadowBlur, -trayShadowBlur, trayShadowBlur,
                                   trayShadowBlur));
    overhang.addPath(floor);

    draw.save();
    draw.setClipPath(floor);
    shadows::drawShapeShadow(draw, overhang, floorShadowOffset, floorShadowBlur,
                             palette.trayFloorShadow);
    draw.restore();

    // The words, cut in the floor and gilt: a dark lip above each stroke, a light one
    // below, the gold between.
    const qreal size = floorLetters * k;
    const QFont font = lettering(floorSpacing * k, size);
    const qreal room = (floorRect.width() - 2.0 * (tablespace::trumpTrayAir + floorSideRoom * k))
                     * setAt / size;

    const QStringList lines = trumptray::lines(trumptray::floorText().toUpper(), font, room);
    const qreal lineHeight = size * floorLineHeight;
    const qreal firstLine = -floorRaise * k
                          - lineHeight * static_cast<qreal>(lines.size() - 1) / 2.0;

    QPainterPath letters;

    for(int i = 0; i < lines.size(); i++)
        letters.addPath(centredLine(lines[i], font, QPointF(0.0, firstLine + i * lineHeight),
                                    size));

    draw.fillPath(letters.translated(0.0, -letterLip * k), palette.trayLettersLip);
    draw.fillPath(letters.translated(0.0, letterLip * k), palette.trayLettersLight);
    draw.fillPath(letters, palette.trayLetters);

    // The fine gold line round the floor, and the rim's dark edge round the frame.
    draw.setBrush(Qt::NoBrush);
    draw.setPen(QPen(palette.trayLine, floorLineWidth));
    draw.drawPath(floor);
    draw.setPen(QPen(palette.woodDark, edgeWidth));
    draw.drawPath(frame);
    draw.end();

    return made;
}
