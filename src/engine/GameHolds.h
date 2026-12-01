#ifndef GAME_HOLDS_H
#define GAME_HOLDS_H

#include <bitset>
#include <cstddef>

enum class HoldReason
{
    PauseMenu,
    RoundSheet,
    NewGameDialog,
    MenuSheet,
    Count
};

// Why the game is held, one flag per reason: releasing one must not release another.
// The game is held while any reason stands.
class GameHolds
{
public:
    void set(HoldReason reason, bool held)
    {
        reasons.set(static_cast<std::size_t>(reason), held);
    }

    [[nodiscard]] bool has(HoldReason reason) const
    {
        return reasons.test(static_cast<std::size_t>(reason));
    }

    [[nodiscard]] bool any() const
    {
        return reasons.any();
    }

private:
    std::bitset<static_cast<std::size_t>(HoldReason::Count)> reasons;
};

#endif
