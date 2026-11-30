#ifndef CARD_ART_WINDOW_H
#define CARD_ART_WINDOW_H

#include "paint/CardRenderer.h"
#include "paint/Theme.h"

#include <QWidget>

QT_BEGIN_NAMESPACE
class QLabel;
QT_END_NAMESPACE

// A developer's view of the card art: one card at three sizes, the back, a dimmed
// face and an avatar, over Theme::background(). It shows the live devicePixelRatio,
// so that crispness on a HiDPI display is checked against a number.
class CardArtCanvas : public QWidget
{
    Q_OBJECT

public:
    explicit CardArtCanvas(QWidget* parent = nullptr);

    void setTheme(const Theme& theme);

signals:
    // Emitted from paintEvent() with the ratio the cards were actually
    // rasterized at. Reported from there rather than read out of the screen on
    // demand because that is the number that matters: a label saying 2 while the
    // painter used 1 would be worse than no label at all.
    void devicePixelRatioSeen(qreal dpr);

protected:
    void paintEvent(QPaintEvent* event) override;

private:
    Theme theme = Theme::light();

    // By value, so its cache lives as long as the window and a repaint costs
    // nothing after the first. Also the reason this class is not const-correct
    // about it: CardRenderer's cache is mutable and its methods are const.
    CardRenderer cards;
};

class CardArtWindow : public QWidget
{
    Q_OBJECT

public:
    explicit CardArtWindow(QWidget* parent = nullptr);

private:
    CardArtCanvas* canvas;
    QLabel* ratio;
};

#endif
