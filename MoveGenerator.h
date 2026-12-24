#pragma once

#include "Cube.h"
#include <cstdint>
#include <random>
#include <vector>

namespace rubiks {

class MoveGenerator {
public:
    // Checks whether move `next` is redundant after `prev` (same face or canonical opposite order)
    static bool isPruned(Move prev, Move next);

    // Populates `out` with valid non-redundant next moves given the previous move
    static int generateMoves(Move prev, Move out[MOVE_COUNT]);

    // Generates a random scramble of given length with no redundant consecutive/opposite moves
    static std::vector<Move> generateScramble(int length, uint32_t seed = 0);
};

} // namespace rubiks
