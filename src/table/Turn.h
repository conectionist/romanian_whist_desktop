#ifndef TURN_H
#define TURN_H

#include <QGraphicsItem>

// Turns `item` to `degrees`, and only when it turns. QGraphicsItem::setRotation()
// calls prepareGeometryChange() before it checks whether the angle changed, so the
// same angle set on every snapshot would repaint the item's whole area.
inline void turnTo(QGraphicsItem& item, qreal degrees)
{
    if(item.rotation() != degrees)
        item.setRotation(degrees);
}

// Scales `item` to `factor`, and only when it changes, for the same reason:
// setScale() prepares a geometry change before it compares. A played card at rest
// is set to 1 on every snapshot.
inline void scaleTo(QGraphicsItem& item, qreal factor)
{
    if(item.scale() != factor)
        item.setScale(factor);
}

#endif
