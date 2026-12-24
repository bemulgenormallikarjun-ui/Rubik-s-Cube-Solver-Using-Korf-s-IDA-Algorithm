#include "MoveGenerator.h"

#include <chrono>

namespace rubiks {

bool MoveGenerator::isPruned(Move prev, Move next) {
    if (prev == MOVE_NONE) return false;
    int pf = moveFace(prev);
    int nf = moveFace(next);

    // Never turn the same face twice in a row
    if (pf == nf) return true;

    // Canonical ordering for opposite commutative faces:
    // (U=0, D=1), (L=2, R=3), (F=4, B=5)
    // Allow U before D, disallow U after D (same for L/R and F/B).
    if ((pf / 2) == (nf / 2) && pf > nf) return true;

    return false;
}

int MoveGenerator::generateMoves(Move prev, Move out[MOVE_COUNT]) {
    int count = 0;
    for (int m = 0; m < MOVE_COUNT; ++m) {
        Move mv = static_cast<Move>(m);
        if (!isPruned(prev, mv)) {
            out[count++] = mv;
        }
    }
    return count;
}

std::vector<Move> MoveGenerator::generateScramble(int length, uint32_t seed) {
    if (length <= 0) return {};
    if (seed == 0) {
        auto now = std::chrono::high_resolution_clock::now().time_since_epoch().count();
        seed = static_cast<uint32_t>(now ^ (now >> 32));
        if (seed == 0) seed = 42;
    }
    std::mt19937 rng(seed);
    std::vector<Move> seq;
    seq.reserve(static_cast<size_t>(length));

    Move prev = MOVE_NONE;
    Move candidates[MOVE_COUNT];
    for (int i = 0; i < length; ++i) {
        int n = generateMoves(prev, candidates);
        std::uniform_int_distribution<int> dist(0, n - 1);
        Move chosen = candidates[dist(rng)];
        seq.push_back(chosen);
        prev = chosen;
    }
    return seq;
}

} // namespace rubiks
