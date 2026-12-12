#ifndef TUTORIAL_DEAL_H
#define TUTORIAL_DEAL_H

#include "Lesson.h"

#include "core/PlayerProfile.h"
#include "engine/GameController.h"

#include <cstdint>
#include <optional>

namespace tutorial
{
// The lesson's one round, three bots that play it from a script, and kHumanSeat left without a
// provider, as newgame::buildDeal() leaves yours. The bots' names and one bot's gender follow
// language::current(). A `seed` fixes your face. Throws std::logic_error for other than four hands.
[[nodiscard]] GameDeal buildDeal(const Lesson& script, Gender humanGender,
                                 std::optional<std::uint32_t> seed = std::nullopt);

// The deal of lesson().
[[nodiscard]] GameDeal buildDeal(Gender humanGender,
                                 std::optional<std::uint32_t> seed = std::nullopt);
}

#endif
