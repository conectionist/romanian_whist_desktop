#ifndef CARD_TEXT_H
#define CARD_TEXT_H

#include <romanian_whist/Card.h>

#include <QString>

// A card as a player reads it in a sentence: the trick panel's "Winning: Costel,
// K♥" and the round sheet's "Trump K♥". Translated, unlike the log's fixed ASCII.
// The glyphs are not, and need no colour here: textruns paints a ♥ red anywhere.
namespace cardtext
{

// ♥ ♦ ♠ ♣: "You must follow ♥", not "You must follow hearts". It needs no
// translation.
QString symbol(romanian_whist::Suit suit);

// The rank and the suit's glyph: "K♥", "10♠", "A♦". The court cards' letters are
// translated - a Romanian deck's king is an R.
QString label(romanian_whist::Card card);

} // namespace cardtext

#endif
