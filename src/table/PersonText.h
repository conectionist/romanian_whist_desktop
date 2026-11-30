#ifndef PERSON_TEXT_H
#define PERSON_TEXT_H

#include "core/GameSnapshot.h"
#include "core/PlayerProfile.h"

#include <QString>

// Sentences that agree with the person they are about. Romanian's adjective agrees
// with its subject ("Ana e prima", "Bogdan e primul") and changes person for your
// own seat, so one English source is filed several times for the translator.
namespace persontext
{
// What QT_TRANSLATE_NOOP3 spells: { source, disambiguation }.
struct Variant
{
    const char* source = nullptr;
    const char* comment = nullptr;
};

// One sentence about one person, as a man and as a woman.
struct Gendered
{
    Variant male;
    Variant female;
};

// One sentence about any seat: said of somebody else, or of you. Each variant is a
// QT_TRANSLATE_NOOP3 literal at the call site: lupdate files a string only where it
// sees it spelt out.
struct Sentence
{
    const char* context = nullptr;
    Gendered others;
    Gendered yours;
};

// The variant for this gender, translated.
QString translate(const char* context, const Gendered& variants, Gender gender);

// The variant for this seat: yours if it is the human's, the others' otherwise,
// in the seat's gender. A seat the snapshot does not have is somebody else's, a
// man's - the defaults SeatView itself has.
QString translate(const Sentence& sentence, const GameSnapshot& snapshot, unsigned int seat);

// The human seat's gender, and Male in a game nobody plays.
Gender yourGender(const GameSnapshot& snapshot);
}

#endif
