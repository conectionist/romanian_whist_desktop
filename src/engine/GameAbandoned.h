#ifndef GAME_ABANDONED_H
#define GAME_ABANDONED_H

#include <exception>

// Thrown out of QtMoveProvider when the game is stopped on the human's turn, or
// before a turn it then reaches: IMoveProvider has no return value that says so.
// The run slot catches it, and the engine it unwound cannot be resumed.
struct GameAbandoned : std::exception
{
    [[nodiscard]] const char* what() const noexcept override
    {
        return "the game was abandoned while a move provider was parked";
    }
};

#endif
