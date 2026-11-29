#ifndef ROUND_TEXT_H
#define ROUND_TEXT_H

#include "core/GameSnapshot.h"

#include <romanian_whist/Card.h>
#include <romanian_whist/RoundType.h>

#include <QString>

// The round's words: the round, the cards dealt, the round type and the trump, for
// the scoreboard and the round sheet's title. Translated by an explicit
// QCoreApplication::translate() at each call: lupdate cannot see through a wrapper.
namespace infostrip
{

// What the strip said, from one snapshot. The trump is handed over as a CARD
// rather than as text: this struct is the seam between "which card" and "how it
// is drawn".
struct Fields
{
    QString round;      // "Round 7 of 24"
    QString cards;      // "6 cards"
    QString roundType;  // "Normal", through tr()

    // hasTrump is false in the eight-card round, which has no trump at all -
    // and `trump` is then Card's default, which is a REAL two of clubs.
    // SnapshotLog.cpp carries the same trap; drawing it unguarded is how the
    // scoreboard would claim a trump that does not exist.
    bool hasTrump = false;
    romanian_whist::Card trump{};
};

Fields fieldsFor(const GameSnapshot& snapshot);

// The round type as a PLAYER reads it. THE SECOND SPELLING, NOT THE THIRD:
// snapshotlog has fixed ASCII for the reason above, and that duplication is
// deliberate. The client has exactly two: one for machines and one for people.
QString roundTypeText(romanian_whist::RoundType type);

// "6 cards", or "1 card". Shared with the round sheet, which names the same fact
// about the same round in its title - two spellings of it would be two entries in
// the catalogue and two chances for them to drift. See the body for why this is
// two strings rather than Qt's "%n card(s)".
QString cardsText(unsigned int trickCount);

// Whether this round type is called out in an accent colour: Forehead and Hidden.
// Never the only cue, since the word itself is already on screen.
bool isCalledOut(romanian_whist::RoundType type);

} // namespace infostrip

#endif
