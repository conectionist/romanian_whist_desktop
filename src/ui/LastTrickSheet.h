#ifndef LAST_TRICK_SHEET_H
#define LAST_TRICK_SHEET_H

#include "ui/LastTrick.h"
#include "ui/Overlay.h"

#include <QRectF>
#include <QSizeF>
#include <QString>

#include <cstddef>
#include <optional>

QT_BEGIN_NAMESPACE
class QLabel;
QT_END_NAMESPACE

class CardRenderer;

// The last trick: the trick most recently won in the game, its cards in the order
// they were played, each over its player's name and the winner's ringed in gold.
// The mock-up's showLastTrick(), but not only this round's.
namespace lasttrick
{

// The line under the title: "You won it" or "Ana won it", and for a trick from a
// round before `currentRound`, which one: "Ana won it · round 4". With none yet,
// "No trick has finished yet.". Whole sentences, for the translator.
QString metaFor(const std::optional<Trick>& trick, unsigned int currentRound);

// .sheet .mini: each card 88 wide at the art's own shape, 12 apart, and its
// player's name in .note's 15 under it, 6 below the card. The winner is ringed
// 2 wide in gold-bright and glows 16 round it.
inline constexpr qreal cardWidth = 88.0;
inline constexpr qreal cardGap = 12.0;
inline constexpr qreal cardRadius = 6.0;
inline constexpr qreal nameAbove = 6.0;
inline constexpr qreal ringWidth = 2.0;
inline constexpr qreal glowBlur = 16.0;

// The size of a card in the sheet: 88 wide, as tall as the art makes it
// (CardRenderer::sizeForHeight()) - with or without a renderer to draw it.
QSizeF cardSize();

// The i-th card's rect, from the row's top-left.
QRectF cardRect(std::size_t i, QSizeF card);

} // namespace lasttrick

// The widget, an Overlay like every sheet. Centred and no wider than it needs,
// unlike the mock-up's 720: the title, the line under it, the cards and Close down
// the middle of a sheet as wide as the widest of them.
class LastTrickSheet : public Overlay
{
    Q_OBJECT

public:
    explicit LastTrickSheet(QWidget* parent = nullptr);

    // The table's card art, which this draws from and whose pictures it shares.
    // Until it is given one the sheet draws its names but no cards.
    void setCards(const CardRenderer* renderer);

    // Fills the sheet: the trick's cards, or - with none finished yet - the line
    // that says so, and no cards. `currentRound` is the round on the table, which
    // says whether the trick needs its round named.
    void showTrick(const std::optional<lasttrick::Trick>& trick, unsigned int currentRound);

    // Close, so Enter closes.
    void focusDefault() override;

    // What the sheet shows, for tests: the trick, and the rect its row of cards
    // takes in the sheet's body.
    [[nodiscard]] const std::optional<lasttrick::Trick>& shownTrick() const { return shown; }
    [[nodiscard]] QRect cardsArea() const;

signals:
    void closeRequested();

protected:
    // As wide as the widest of the row of cards, the title, the line under it and
    // Close, inside the sheet's padding, and never past 720.
    [[nodiscard]] int preferredWidth() const override;

    // The row of cards is painted on the sheet's body, under the place a widget
    // keeps for it: the winner's glow reaches past that place, into the sheet's
    // padding, as the mock-up's box-shadow does.
    bool eventFilter(QObject* watched, QEvent* event) override;

private:
    void paintCards(QPainter& painter) const;

    // How big the row is for the trick shown.
    [[nodiscard]] QSize rowSize() const;

    const CardRenderer* renderer = nullptr;
    std::optional<lasttrick::Trick> shown;

    QLabel* title = nullptr;
    QLabel* meta = nullptr;

    // Holds the row's place in the sheet's column. Paints nothing itself.
    QWidget* row = nullptr;

    SheetButton* closeButton = nullptr;
};

#endif
