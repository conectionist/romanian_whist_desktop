#ifndef ITEM_CURSOR_H
#define ITEM_CURSOR_H

#include <QGraphicsItem>
#include <Qt>

#include <optional>

// The cursor over a table item: page.html's `cursor: pointer` and `not-allowed`,
// shown by the item that knows which part of it is under the mouse - a card in your
// fan, a bid on the strip.
namespace itemcursor
{

// Shows `shape` over `item`, or the arrow with none, at once. Never use
// QGraphicsItem::unsetCursor(): it keeps the old cursor while a child is topmost,
// and crashes in a view with no mouse event yet. Call this before hiding an item.
void show(QGraphicsItem& item, std::optional<Qt::CursorShape> shape);

} // namespace itemcursor

#endif
