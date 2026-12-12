#include "TutorialDeal.h"

#include "ScriptedMoveProvider.h"

#include "paint/Avatars.h"
#include "ui/LanguageDialog.h"

#include <romanian_whist/GameEngine.h>

#include <QCoreApplication>
#include <QString>

#include <algorithm>
#include <memory>
#include <random>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

using romanian_whist::GameStructure;
using romanian_whist::SeatSetup;

namespace tutorial
{
namespace
{
// The three bots' seats, by seat: the same man in the first and the last, and in the second a
// woman, or in Romanian a man, whose name the translation changes too. Each string is spelled
// out where it is translated, which is where lupdate finds it.
std::vector<PlayerProfile> botProfiles()
{
    const std::string john = QCoreApplication::translate("tutorial", "John").toStdString();
    const std::string carol = QCoreApplication::translate("tutorial", "Carol").toStdString();
    const std::string bob = QCoreApplication::translate("tutorial", "Bob").toStdString();

    const bool romanian = language::current() == language::Language::Romanian;

    return {
        PlayerProfile{ john, Gender::Male, "man-white-hair-hat" },
        romanian ? PlayerProfile{ carol, Gender::Male, "man-hat-mustache" }
                 : PlayerProfile{ carol, Gender::Female, "woman-long-brown-hair" },
        PlayerProfile{ bob, Gender::Male, "man-black-hair-beard" },
    };
}

// Your face, drawn among those the bots do not wear. Plain people only: a face dedicated to a
// strategy is not offered to somebody who has none.
std::string faceFor(Gender gender, const std::vector<PlayerProfile>& bots,
                    std::optional<std::uint32_t> seed)
{
    std::vector<avatars::Avatar> free = avatars::catalogue();

    std::erase_if(free, [&bots](const avatars::Avatar& avatar)
    {
        return std::ranges::any_of(bots, [&avatar](const PlayerProfile& bot)
        { return bot.avatar == avatar.id; });
    });

    std::mt19937 random(seed ? *seed : std::random_device{}());
    const std::vector<std::string> faces =
        avatars::assign({ avatars::Wearer{ gender, std::string() } }, free, random);

    return faces.empty() ? std::string() : faces.front();
}
}

GameDeal buildDeal(const Lesson& script, Gender humanGender, std::optional<std::uint32_t> seed)
{
    if(script.hands.size() != kSeatCount)
        throw std::logic_error("the lesson has " + std::to_string(script.hands.size()) + " hands");

    const std::vector<PlayerProfile> bots = botProfiles();

    GameDeal deal;

    // In seat order, which is also profile order. Seats 0 and 1 are bots, then you, then the
    // last bot.
    std::size_t bot = 0;

    for(unsigned int seat = 0; seat < kSeatCount; seat++)
    {
        if(seat == kHumanSeat)
        {
            PlayerProfile human{ QCoreApplication::translate("tutorial", "You").toStdString(),
                                 humanGender };
            human.avatar = faceFor(humanGender, bots, seed);

            deal.setup.seats.push_back(SeatSetup{ human.name, nullptr });
            deal.profiles.push_back(std::move(human));
            continue;
        }

        const PlayerProfile& profile = bots[bot++];

        deal.setup.seats.push_back(SeatSetup{
            profile.name,
            std::make_unique<ScriptedMoveProvider>(seat, profile.name,
                                                   std::vector<unsigned int>{ script.bidOf(seat) },
                                                   script.playsOf(seat)) });
        deal.profiles.push_back(profile);
    }

    // The given round replaces the schedule, so these only say what the game is.
    deal.setup.structure = GameStructure::S_181;
    deal.setup.endWithForeheadAndHidden = false;
    deal.setup.all1GamesAreForehead = false;
    deal.setup.shuffleSeed = seed;
    deal.setup.rounds = { script.round() };

    return deal;
}

GameDeal buildDeal(Gender humanGender, std::optional<std::uint32_t> seed)
{
    return buildDeal(lesson(), humanGender, seed);
}
}
