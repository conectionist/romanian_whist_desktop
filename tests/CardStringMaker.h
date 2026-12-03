#ifndef DESKTOP_CARD_STRING_MAKER_H
#define DESKTOP_CARD_STRING_MAKER_H

#include <romanian_whist/Card.h>

#include <catch2/catch_tostring.hpp>

#include <string>

// Without this, a mismatched hand prints as "{ {?}, {?} }", which says two hands differ but not
// how. A near-copy of the engine's and the terminal's tests/CardStringMaker.h: theirs sit in test
// directories, which are not exported include paths.
namespace Catch
{
// Visible in every translation unit that compares Cards: one that instantiates the primary template
// while another specialises it is ill-formed with no diagnostic required. So include it at the top
// of every test file.
template<>
struct StringMaker<romanian_whist::Card>
{
    // Catch's optional StringMaker, switched on by CATCH_CONFIG_ENABLE_OPTIONAL_STRINGMAKER on the
    // test target in CMakeLists.txt, prints a std::optional<Card> through this.
    static std::string convert(const romanian_whist::Card& card) { return card.toString(); }
};
}

#endif
