#include "TableSpace.h"

#include "paint/CardRenderer.h"

#include <algorithm>

qreal tablespace::fitScale(QSizeF viewport)
{
    const qreal width = viewport.width() - 2.0 * marginX;
    const qreal height = viewport.height() - marginTop - marginBottom;

    if(width <= 0.0 || height <= 0.0)
        return 0.0;

    return std::min(width / fitBox.width(), height / fitBox.height());
}

qreal tablespace::playedCardHeight(std::size_t seatCount)
{
    return seatCount <= 4 ? 205.2 : 181.2;
}

QSizeF tablespace::trumpTraySize(std::size_t seatCount)
{
    const qreal margin = 2.0 * (trumpTrayAir + trumpTrayFrame);

    return QSizeF(CardRenderer::sizeForHeight(playedCardHeight(seatCount)))
         + QSizeF(margin, margin);
}
