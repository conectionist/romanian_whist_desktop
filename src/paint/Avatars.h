#ifndef AVATARS_H
#define AVATARS_H

#include "core/PlayerProfile.h"

#include <QByteArray>
#include <QString>

#include <optional>
#include <random>
#include <string>
#include <string_view>
#include <vector>

// The portraits a seat can wear, as files: resources/avatars.qrc, listed by
// :/avatars/avatars.json. Adding one is a file, a line in the .qrc and an entry
// in the catalogue. Theme::avatar() draws one by its id.
namespace avatars
{
struct Avatar
{
    // What a PlayerProfile names it by. Stable across reordering the catalogue.
    std::string id;

    // Who can wear it: a man, a woman, or - empty, "any" in the catalogue - either.
    std::optional<Gender> gender;

    // DEDICATED TO ONE BOT STRATEGY when set: worn only by a bot that plays it,
    // and by nobody else, the player included. Empty for an avatar anyone of its
    // gender may wear. The keys are newgame::avatarStrategyOf()'s.
    std::string strategy;

    // Its resource path, ":/avatars/<file>".
    QString path;
};

// Whether somebody of this gender can wear it.
bool suits(const Avatar& avatar, Gender gender);

// The catalogue, in the manifest's order, read once. An entry with no id, a
// gender other than "male", "female" or "any", a strategy that is not text, no
// file, or an id already taken is skipped with a warning rather than taking the rest down with it; AvatarTests
// fails on any such entry.
const std::vector<Avatar>& catalogue();

// The avatar with this id, or null.
const Avatar* find(std::string_view id);

// A catalogue's entries from its JSON, as catalogue() reads avatars.json: what a
// test hands a manifest of its own to. Paths are under ":/avatars/".
std::vector<Avatar> parse(const QByteArray& json);

// Who an avatar is being chosen for: a gender, and the strategy a bot plays
// (newgame::avatarStrategyOf()), empty for you.
struct Wearer
{
    Gender gender = Gender::Male;
    std::string strategy;
};

// One avatar id per player, in order: at random among those dedicated to the
// player's strategy that suit their gender, or else the undedicated ones that
// do, taking faces nobody wears yet and then those worn least. Empty if none.
std::vector<std::string> assign(const std::vector<Wearer>& wearers, const std::vector<Avatar>& catalogue,
                                std::mt19937& random);
}

#endif
