#include "Solver.h"
#include "MoveGenerator.h"

#include <chrono>
#include <unordered_set>

namespace rubiks {

namespace {
struct DFSContext {
    int maxDepth;
    uint64_t maxNodes;
    double timeoutMs;
    std::chrono::steady_clock::time_point startTime;

    uint64_t nodesExplored = 0;
    uint64_t nodesGenerated = 0;
    bool hitNodeLimit = false;
    bool timedOut = false;

    std::vector<Move> path;
    std::unordered_set<CubieCube::CompactKey, CubieCube::CompactKeyHash> activePath;

    bool dfs(const CubieCube& state, int depth, Move prevMove) {
        if (maxNodes > 0 && nodesExplored >= maxNodes) {
            hitNodeLimit = true;
            return false;
        }
        if (timeoutMs > 0 && (nodesExplored & 4095u) == 0) {
            double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - startTime).count();
            if (ms >= timeoutMs) {
                timedOut = true;
                return false;
            }
        }

        ++nodesExplored;
        if (state.isSolved()) {
            return true;
        }
        if (depth >= maxDepth) {
            return false;
        }

        Move candidates[MOVE_COUNT];
        int nMoves = MoveGenerator::generateMoves(prevMove, candidates);
        for (int i = 0; i < nMoves; ++i) {
            Move mv = candidates[i];
            CubieCube next = state;
            next.applyMove(mv);
            ++nodesGenerated;

            CubieCube::CompactKey key = next.compactKey();
            if (activePath.find(key) != activePath.end()) {
                continue;
            }

            activePath.insert(key);
            path.push_back(mv);
            if (dfs(next, depth + 1, mv)) {
                return true;
            }
            path.pop_back();
            activePath.erase(key);

            if (hitNodeLimit || timedOut) {
                return false;
            }
        }
        return false;
    }
};
} // namespace

SolveResult DFSSolver::solve(const CubieCube& start, const SolveOptions& options) {
    SolveResult result;
    result.algorithm = "DFS";
    result.heuristicMode = "none";

    auto t0 = std::chrono::steady_clock::now();
    std::string validErr;
    if (!start.isValid(validErr)) {
        result.errorMessage = validErr;
        return result;
    }

    if (start.isSolved()) {
        result.solved = true;
        result.verified = true;
        result.optimalGuaranteed = false;
        result.iterations = 1;
        return result;
    }

    CubieCube::initTables();

    DFSContext ctx;
    ctx.maxDepth = options.maxDepth;
    ctx.maxNodes = options.maxNodes;
    ctx.timeoutMs = options.timeoutMs;
    ctx.startTime = t0;
    ctx.path.reserve(static_cast<size_t>(options.maxDepth + 1));
    ctx.activePath.insert(start.compactKey());

    bool found = ctx.dfs(start, 0, MOVE_NONE);

    result.elapsedMs = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
    result.nodesExplored = ctx.nodesExplored;
    result.nodesGenerated = ctx.nodesGenerated;
    result.hitNodeLimit = ctx.hitNodeLimit;
    result.timedOut = ctx.timedOut;
    result.iterations = 1;
    result.optimalGuaranteed = false; // DFS does not guarantee shortest path
    result.estimatedMemoryBytes = static_cast<size_t>(options.maxDepth) *
                                  (sizeof(CubieCube) + sizeof(Move) + sizeof(CubieCube::CompactKey) + sizeof(void*) * 2);

    if (found) {
        result.solved = true;
        result.solution = ctx.path;
        result.verified = verifySolution(start, result.solution);
    } else if (result.hitNodeLimit) {
        result.errorMessage = "DFS exceeded node limit (" + std::to_string(options.maxNodes) + ")";
    } else if (result.timedOut) {
        result.errorMessage = "DFS timed out after " + std::to_string(static_cast<int>(result.elapsedMs)) + " ms";
    } else {
        result.errorMessage = "DFS found no solution within depth limit " + std::to_string(options.maxDepth);
    }
    return result;
}

} // namespace rubiks
