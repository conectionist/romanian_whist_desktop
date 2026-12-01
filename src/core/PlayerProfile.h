#ifndef PLAYER_PROFILE_H
#define PLAYER_PROFILE_H

#include <string>

// Chosen in New Game, never guessed from the name. Romanian needs it: an adjective
// agrees with the person, so the trick panel says "Ana e prima" but "Bogdan e primul".
enum class Gender
{
    Male,
    Female
};

// What the client knows of a player and the engine does not. The engine's Player
// has only the name, which newgame::buildDeal() hands over from here.
struct PlayerProfile
{
    // UTF-8, as the engine takes it.
    std::string name;
    Gender gender = Gender::Male;

    // An id from avatars::catalogue(), picked by avatars::assign() when the game is
    // dealt: New Game leaves it empty. Braced, so { name, gender } compiles without
    // -Wmissing-field-initializers.
    std::string avatar{};

    bool operator==(const PlayerProfile&) const = default;
};

#endif
