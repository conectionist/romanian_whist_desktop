#ifndef TEST_TIMING_H
#define TEST_TIMING_H

#include <chrono>

namespace fixtures
{

// How long a test watches something it expects to stay blocked. Only for proving a negative,
// never for waiting on progress. Raise it here on a slow machine. The paused-dwell case takes
// its dwell and bound from it, so it has a floor.
inline constexpr auto kStaysBlocked = std::chrono::milliseconds(150);

static_assert(kStaysBlocked >= std::chrono::milliseconds(100),
              "kStaysBlocked is below the 100 ms the paused-dwell case needs");

} // namespace fixtures

#endif
