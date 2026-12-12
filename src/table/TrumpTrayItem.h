#ifndef TRUMP_TRAY_ITEM_H
#define TRUMP_TRAY_ITEM_H

#include "paint/CardShadow.h"
#include "paint/PictureMemo.h"
#include "paint/Theme.h"

#include <romanian_whist/Card.h>

#include <QFont>
#include <QGraphicsItem>
#include <QPixmap>
#include <QRectF>
#include <QSizeF>
#include <QString>
#include <QStringList>

#include <cstddef>
#include <optional>

class CardItem;
class CardRenderer;

// The trump's tray in the middle of the felt: a wooden frame round a dark floor, the
// trump in it at a played card's size, and a sash with the tray's name across its
// corner. A tray, so the trump cannot be taken for a played card.
namespace trumptray
{

// The sash's word, and the words cut in the floor, which the trump covers in every
// round but the round of 8.
QString label();
QString floorText();

// `text` in lines no wider than `width` in `font`, broken at its spaces. A number
// never starts a line, so "8" stays with the word before it.
QStringList lines(const QString& text, const QFont& font, qreal width);

// The tray, its frame included, centred on the origin, at a table of `seatCount`.
QRectF trayRect(std::size_t seatCount);

} // namespace trumptray

// Centred on the table at tablespace::z::trumpTray, under the played cards. Hidden
// until TableScene has a game for it.
class TrumpTrayItem : public QGraphicsItem
{
public:
    // `renderer` and `shadowCache` are TableScene's, destroyed before the scene deletes
    // its items, so a destructor here must not use them.
    TrumpTrayItem(const CardRenderer* renderer, cardshadow::Cache* shadowCache);

    // The wood is the rim's texture, so the tray follows the table's colours.
    void setTheme(const Theme& newTheme);

    // The round's trump at a table of `seatCount`, sized as its played cards are; none
    // in a round of 8, which leaves the floor's words showing.
    void setRound(std::size_t seatCount, std::optional<romanian_whist::Card> trump);

    // The trump in the tray, hidden in a round of 8. For tests.
    [[nodiscard]] const CardItem* trumpCard() const { return card; }

    // How many times the tray's own picture has been painted. For tests.
    [[nodiscard]] std::size_t renders() const { return memo.compositions(); }

    // The tray's frame, without its shadow, in the item's own coordinates.
    [[nodiscard]] QRectF frameRect() const;

    [[nodiscard]] QRectF boundingRect() const override;

    void paint(QPainter* painter, const QStyleOptionGraphicsItem* option, QWidget* widget) override;

private:
    class Sash;

    // The frame, the floor and its words, at `ratio`.
    [[nodiscard]] devicepixels::Canvas render(qreal ratio) const;

    Theme theme = Theme::light();
    std::size_t seats = 4;

    cardshadow::Cache* shadows = nullptr;

    // Children, so they move and hide with the tray: the card over the floor, and the
    // sash over the card.
    CardItem* card = nullptr;
    Sash* sash = nullptr;

    mutable PictureMemo memo;
};

#endif
