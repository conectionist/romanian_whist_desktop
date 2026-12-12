#include "RoundPanelItem.h"

#include "paint/DevicePixels.h"
#include "paint/Fonts.h"
#include "table/HudText.h"
#include "table/RoundText.h"

#include <QCoreApplication>
#include <QFont>
#include <QFontMetricsF>
#include <QGraphicsSceneMouseEvent>
#include <QPainter>
#include <QStringList>

#include <algorithm>
#include <utility>

namespace
{

// page.html's .score, in the panel's own units: a border of 1, padding of 12 above
// and below and 14 either side.
constexpr qreal borderWidth = 1.0;
constexpr qreal paddingX = 14.0;
constexpr qreal paddingY = 12.0;

// .round: Marcellus 22. .sub: 15, 1 under it.
constexpr qreal roundSize = 22.0;
constexpr qreal subSize = 15.0;
constexpr qreal subGap = 1.0;

// .tension: 14.5 on lines 1.3 tall, 8 under the .sub.
constexpr qreal tensionSize = 14.5;
constexpr qreal tensionGap = 8.0;
constexpr qreal tensionLine = 1.3;

// One style for every piece of the panel's text.
struct Styles
{
    textruns::Style round;
    textruns::Style sub;
    textruns::Style tension;
};

Styles stylesFor(const Theme::TablePalette& palette)
{
    QFont bold = fonts::body();
    bold.setWeight(QFont::Bold);

    Styles styles;

    styles.round = hudtext::style(fonts::heading(), roundSize, palette.cream, palette);
    styles.sub = hudtext::style(fonts::body(), subSize, palette.muted, palette);

    // .tension b: the number in bold cream, in a muted line.
    styles.tension = hudtext::style(fonts::body(), tensionSize, palette.muted, palette);
    styles.tension.strong = fonts::sized(bold, tensionSize).font;
    styles.tension.strongColour = palette.cream;

    return styles;
}

// The styles the panel is measured in. The colours do not change a width, so any
// palette's would do; the dark one is the table's.
const Styles& measuring()
{
    static const Styles styles = stylesFor(Theme::dark().table);
    return styles;
}

// The second line's two runs: the cards dealt, then the round type in bold.
textruns::Line subLine(const roundpanel::Header& header)
{
    return { textruns::Run{ header.dealt + QStringLiteral(" · ") },
             textruns::Run{ header.roundType, textruns::Emphasis::Strong } };
}

}

// ---- the words ----

QString roundpanel::dealtText(unsigned int trickCount)
{
    // Two strings and not Qt's %n, which shows "1 card(s)" with no translator loaded.
    return trickCount == 1
             ? QCoreApplication::translate("roundpanel", "1 card dealt")
             : QCoreApplication::translate("roundpanel", "%1 cards dealt").arg(trickCount);
}

roundpanel::Header roundpanel::headerFor(const GameSnapshot& snapshot)
{
    const infostrip::Fields fields = infostrip::fieldsFor(snapshot);

    return { fields.round, dealtText(snapshot.trickCount), fields.roundType,
             infostrip::isCalledOut(snapshot.roundType) };
}

namespace
{

// The tension's four sentences: while the bids come in, then over, under or even.
enum class Tension
{
    SoFar,
    Over,
    Under,
    Even
};

// One of them with its numbers in, the bid total bold. `difference` is the "by" of
// Over and Under; `oneTrick` picks the singular. The numbers are text, so
// widestTension() can write them in the font's widest digit.
textruns::Line tensionText(Tension form, const QString& bids, const QString& tricks,
                           const QString& difference, bool oneTrick)
{
    QString sentence;

    // Singular or plural on the trick count, not Qt's %n, which shows "trick(s)" with no
    // translator loaded.
    switch(form)
    {
    case Tension::SoFar:
        sentence = oneTrick
                     ? QCoreApplication::translate("roundpanel", "Bids so far: %1 of %2 trick")
                     : QCoreApplication::translate("roundpanel", "Bids so far: %1 of %2 tricks");
        break;

    case Tension::Over:
        sentence = oneTrick
                     ? QCoreApplication::translate("roundpanel",
                                                   "Bids total %1 for %2 trick: over by %3")
                     : QCoreApplication::translate("roundpanel",
                                                   "Bids total %1 for %2 tricks: over by %3");
        break;

    case Tension::Under:
        sentence = oneTrick
                     ? QCoreApplication::translate("roundpanel",
                                                   "Bids total %1 for %2 trick: under by %3")
                     : QCoreApplication::translate("roundpanel",
                                                   "Bids total %1 for %2 tricks: under by %3");
        break;

    case Tension::Even:
        sentence = oneTrick
                     ? QCoreApplication::translate("roundpanel", "Bids total %1 for %2 trick")
                     : QCoreApplication::translate("roundpanel", "Bids total %1 for %2 tricks");
        break;
    }

    const bool by = form == Tension::Over || form == Tension::Under;

    // The bid total is the bold part, so it is cut out of the sentence: %1 is swapped
    // for a character no translation contains, the rest filled in, and the sentence
    // split at that character.
    const QChar cut(0xE000);

    sentence.replace(QStringLiteral("%1"), QString(cut));

    // %2 and %3 by name, each into its own marker, because a translation may leave
    // one out: the Romanian says nothing of the tricks. arg() would fill the lowest
    // marker still standing, and put the trick count in %3.
    sentence.replace(QStringLiteral("%2"), tricks);

    if(by)
        sentence.replace(QStringLiteral("%3"), difference);

    const qsizetype at = sentence.indexOf(cut);

    if(at < 0)
        return { textruns::Run{ sentence } };

    textruns::Line line;

    if(at > 0)
        line.push_back({ sentence.left(at) });

    line.push_back({ bids, textruns::Emphasis::Strong });

    if(at + 1 < sentence.size())
        line.push_back({ sentence.mid(at + 1) });

    return line;
}

// The widest of the ten digits in `font`.
QChar widestDigit(const QFont& font)
{
    const QFontMetricsF metrics(font);
    QChar widest(u'0');

    for(char16_t digit = u'1'; digit <= u'9'; digit++)
    {
        if(metrics.horizontalAdvance(QChar(digit)) > metrics.horizontalAdvance(widest))
            widest = QChar(digit);
    }

    return widest;
}

// The four sentences widestTension() measures, as the installed translation words
// them: what its measurement depends on.
QString tensionWording()
{
    return QStringList{
        QCoreApplication::translate("roundpanel", "Bids so far: %1 of %2 tricks"),
        QCoreApplication::translate("roundpanel", "Bids total %1 for %2 tricks: over by %3"),
        QCoreApplication::translate("roundpanel", "Bids total %1 for %2 tricks: under by %3"),
        QCoreApplication::translate("roundpanel", "Bids total %1 for %2 tricks")
    }
        .join(QChar(u'\n'));
}

// The tension at its widest, so the line never wraps and the panel keeps its size
// as the bids come in. Two digits for a bid total or an excess and one for the
// tricks, each the font's widest: a 0 and a 4 are wider than an 8.
qreal widestTension(const textruns::Style& style)
{
    const QString one(1, widestDigit(style.plain));
    const QString two(2, widestDigit(style.plain));
    const QString boldOne(1, widestDigit(style.strong));
    const QString boldTwo(2, widestDigit(style.strong));

    return std::max(
        { textruns::width(tensionText(Tension::SoFar, boldTwo, one, QString(), false), style),
          textruns::width(tensionText(Tension::Over, boldTwo, one, two, false), style),
          textruns::width(tensionText(Tension::Under, boldOne, one, one, false), style),
          textruns::width(tensionText(Tension::Even, boldOne, one, QString(), false), style) });
}

}

textruns::Line roundpanel::tensionFor(const GameSnapshot& snapshot)
{
    const unsigned int tricks = snapshot.trickCount;
    const unsigned int bids = snapshot.betSum;

    // Over or under once every bid is in. The forbidden bid means the total never
    // equals the tricks once the last bid is made, but the sentence says nothing
    // wrong if it ever does.
    const auto text = [tricks](Tension form, unsigned int total, unsigned int difference)
    {
        return tensionText(form, QString::number(total), QString::number(tricks),
                           QString::number(difference), tricks == 1);
    };

    if(snapshot.betsPlaced < snapshot.seats.size())
        return text(Tension::SoFar, bids, 0);

    if(bids > tricks)
        return text(Tension::Over, bids, bids - tricks);

    if(bids < tricks)
        return text(Tension::Under, bids, tricks - bids);

    return text(Tension::Even, bids, 0);
}

roundpanel::Shown roundpanel::shownFor(const GameSnapshot& snapshot)
{
    return { headerFor(snapshot), tensionFor(snapshot) };
}

namespace
{

// The content's width: the bid line at its widest, or the first two lines where
// they are wider. Measured once per wording, not once a run: the widest sentences
// change with the translation, which a test can install later.
qreal contentWidth(const roundpanel::Shown& shown, const Styles& styles)
{
    static QString measuredWording;
    static qreal least = 0.0;

    if(const QString wording = tensionWording(); wording != measuredWording)
    {
        least = widestTension(styles.tension);
        measuredWording = wording;
    }

    return std::max({ least, textruns::width({ textruns::Run{ shown.header.round } }, styles.round),
                      textruns::width(subLine(shown.header), styles.sub) });
}

// Lays the panel out from its top-left, painting as it goes if there is a painter,
// and returns its height. Every line is centred in `width`. `dealt`, if given, is set to
// where the cards dealt stand in the second line.
qreal layOut(const roundpanel::Shown& shown, qreal width, const Styles& styles, QPainter* painter,
             const Theme::TablePalette* palette, QRectF* dealt = nullptr)
{
    const qreal left = borderWidth + paddingX;

    const auto centred =
        [&](const textruns::Line& line, const textruns::Style& style, qreal top, qreal height)
    {
        if(!painter)
            return;

        const qreal drawn = textruns::width(line, style);

        textruns::paint(*painter,
                        QPointF(left + (width - drawn) / 2.0,
                                textruns::baselineIn(style, top, height)),
                        line, style);
    };

    qreal y = borderWidth + paddingY;

    // "Round 11 of 30".
    const qreal roundHeight = textruns::metrics(styles.round).lineSpacing;
    centred({ textruns::Run{ shown.header.round } }, styles.round, y, roundHeight);
    y += roundHeight;

    // "6 cards dealt · Normal", the round type gold-bright when it is called out.
    y += subGap;

    textruns::Style sub = styles.sub;

    if(palette && shown.header.calledOut)
        sub.strongColour = palette->goldBright;

    const qreal subHeight = textruns::metrics(sub).lineSpacing;
    centred(subLine(shown.header), sub, y, subHeight);

    if(dealt)
    {
        // The line is centred as a whole, and the cards dealt are its first words.
        const qreal whole = textruns::width(subLine(shown.header), sub);
        const qreal words = textruns::width({ textruns::Run{ shown.header.dealt } }, sub);

        *dealt = QRectF(left + (width - whole) / 2.0, y, words, subHeight);
    }

    y += subHeight;

    // The bid line, wrapped if it has to be, each line centred. It never is at the
    // panel's own width, which is the line at its widest.
    y += tensionGap;

    const qreal tensionHeight = tensionSize * tensionLine;

    for(const textruns::Line& line : textruns::wrap(shown.tension, styles.tension, width))
    {
        centred(line, styles.tension, y, tensionHeight);
        y += tensionHeight;
    }

    return y + paddingY + borderWidth;
}

}

QSizeF roundpanel::sizeFor(const Shown& shown)
{
    const Styles& styles = measuring();
    const qreal width = contentWidth(shown, styles);

    return QSizeF(width + 2.0 * (borderWidth + paddingX),
                  layOut(shown, width, styles, nullptr, nullptr));
}

// ---- the item ----

RoundPanelItem::RoundPanelItem(panel::Cache* _panels, QGraphicsItem* parent)
    : QGraphicsObject(parent), panels(_panels ? _panels : &ownPanels)
{
}

void RoundPanelItem::setSnapshot(const GameSnapshot& snapshot, const Theme& newTheme)
{
    roundpanel::Shown now = roundpanel::shownFor(snapshot);

    // Repainted only when it changes: this runs on every snapshot, and an update() of
    // a panel that shows the same as before repaints it, and what is beneath it, for
    // nothing.
    if(now == showing && theme.table == newTheme.table && !panelSize.isEmpty())
        return;

    theme = newTheme;

    const QSizeF size = roundpanel::sizeFor(now);

    if(size != panelSize)
    {
        prepareGeometryChange();
        panelSize = size;
    }

    showing = std::move(now);
    memo.invalidate();
    update();
}

QRectF RoundPanelItem::dealtRect() const
{
    if(panelSize.isEmpty())
        return QRectF();

    const Styles& styles = measuring();
    QRectF dealt;

    layOut(showing, panelSize.width() - 2.0 * (borderWidth + paddingX), styles, nullptr, nullptr,
           &dealt);

    return dealt;
}

QRectF RoundPanelItem::boundingRect() const
{
    if(panelSize.isEmpty())
        return QRectF();

    return QRectF(QPointF(), panelSize).marginsAdded(panel::reach());
}

QPainterPath RoundPanelItem::shape() const
{
    if(panelSize.isEmpty())
        return QPainterPath();

    return panel::shape(QRectF(QPointF(), panelSize));
}

void RoundPanelItem::mousePressEvent(QGraphicsSceneMouseEvent* event)
{
    event->accept();
}

void RoundPanelItem::paint(QPainter* painter, const QStyleOptionGraphicsItem*, QWidget*)
{
    if(panelSize.isEmpty())
        return;

    const panel::Picture& made = picture(devicepixels::effectiveRatio(*painter),
                                         devicepixels::frozen(*painter));

    if(made.pixmap.isNull())
        return;

    painter->drawPixmap(devicepixels::snapped(*painter, made.offset), made.pixmap);
}

const panel::Picture& RoundPanelItem::picture(qreal ratio, bool frozen) const
{
    return memo.picture(ratio, frozen, [&]() -> panel::Picture
    {
        const panel::Picture frame = panels->picture(panelSize, theme.table, panel::State::Plain,
                                                     ratio);

        if(frame.pixmap.isNull())
            return {};

        panel::Picture composed;
        composed.pixmap = QPixmap(frame.pixmap.size());
        composed.pixmap.setDevicePixelRatio(ratio);
        composed.pixmap.fill(Qt::transparent);
        composed.offset = frame.offset;

        QPainter painter(&composed.pixmap);
        painter.setRenderHint(QPainter::Antialiasing);
        painter.setRenderHint(QPainter::SmoothPixmapTransform);
        painter.drawPixmap(QPointF(0.0, 0.0), frame.pixmap);

        // The panel's own units from here, its top-left at the origin.
        painter.translate(-frame.offset);

        layOut(showing, panelSize.width() - 2.0 * (borderWidth + paddingX), stylesFor(theme.table),
               &painter, &theme.table);
        painter.end();

        return composed;
    });
}
