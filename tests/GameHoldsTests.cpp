#include <catch2/catch_test_macros.hpp>

#include "engine/GameHolds.h"

#include <array>
#include <cstddef>

namespace
{

constexpr std::array<HoldReason, 5> allReasons = {
    HoldReason::PauseMenu, HoldReason::RoundSheet,     HoldReason::NewGameDialog,
    HoldReason::MenuSheet, HoldReason::ForeheadNotice,
};

static_assert(allReasons.size() == static_cast<std::size_t>(HoldReason::Count),
              "a new reason has to be in allReasons, or the tests below skip it");

}

TEST_CASE("A new GameHolds holds nothing", "[holds]")
{
    const GameHolds holds;

    REQUIRE_FALSE(holds.any());

    for(const HoldReason reason : allReasons)
        REQUIRE_FALSE(holds.has(reason));
}

TEST_CASE("One reason holds the game and no other reason does", "[holds]")
{
    for(const HoldReason held : allReasons)
    {
        GameHolds holds;
        holds.set(held, true);

        REQUIRE(holds.any());

        for(const HoldReason reason : allReasons)
            REQUIRE(holds.has(reason) == (reason == held));
    }
}

TEST_CASE("Releasing one reason leaves another standing", "[holds]")
{
    GameHolds holds;
    holds.set(HoldReason::PauseMenu, true);
    holds.set(HoldReason::RoundSheet, true);

    holds.set(HoldReason::PauseMenu, false);
    REQUIRE_FALSE(holds.has(HoldReason::PauseMenu));
    REQUIRE(holds.has(HoldReason::RoundSheet));
    REQUIRE(holds.any());

    holds.set(HoldReason::RoundSheet, false);
    REQUIRE_FALSE(holds.any());
}

TEST_CASE("A reason is a flag, not a count", "[holds]")
{
    GameHolds holds;
    holds.set(HoldReason::NewGameDialog, true);
    holds.set(HoldReason::NewGameDialog, true);

    holds.set(HoldReason::NewGameDialog, false);
    REQUIRE_FALSE(holds.has(HoldReason::NewGameDialog));
    REQUIRE_FALSE(holds.any());
}

TEST_CASE("Releasing a reason that was never set changes nothing", "[holds]")
{
    GameHolds holds;
    holds.set(HoldReason::MenuSheet, false);
    REQUIRE_FALSE(holds.any());

    holds.set(HoldReason::PauseMenu, true);
    holds.set(HoldReason::MenuSheet, false);
    REQUIRE(holds.has(HoldReason::PauseMenu));
    REQUIRE_FALSE(holds.has(HoldReason::MenuSheet));
    REQUIRE(holds.any());
}
