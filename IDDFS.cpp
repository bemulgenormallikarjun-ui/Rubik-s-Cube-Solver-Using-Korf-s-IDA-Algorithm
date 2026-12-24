#include "Solver.h"
#include "MoveGenerator.h"

#include <chrono>

namespace rubiks {

namespace {
struct IDDFSContext {
    uint64_t maxNodes;
    double timeoutMs;
    std::chrono::steady_clock::time_point startTime;

    uint64_t nodesExplored = 0;
    uint64_t nodesGenerated = 0;
    bool hitNodeLimit = false;
    bool timedOut = false;

    std::vector<Move> path;

    bool dls(const CubieCube& state, int remaining, Move prevMove) {
        if (maxNodes > 0 && nodesExplored >= maxNodes) {
            hitNodeLimit = true;
            return false;
        }
        if (timeoutMs > 0 && (nodesExplored & 8191u) == 0) {
            double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - startTime).count();
            if (ms >= timeoutMs) {
                timedOut = true;
                return false;
            }
        }

        ++nodesExplored;
        if (remaining == 0) {
            return state.isSolved();
        }

        Move candidates[MOVE_COUNT];
        int nMoves = MoveGenerator::generateMoves(prevMove, candidates);
        for (int i = 0; i < nMoves; ++i) {
            Move mv = candidates[i];
            CubieCube next = state;
            next.applyMove(mv);
            ++nodesGenerated;

            path.push_back(mv);
            if (dls(next, remaining - 1, mv)) {
                return true;
            }
            path.pop_back();

            if (hitNodeLimit || timedOut) {
                return false;
            }
        }
        return false;
    }
};
} // namespace

SolveResult IDDFSSolver::solve(const CubieCube& start, const SolveOptions& options) {
    SolveResult result;
    result.algorithm = "IDDFS";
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
        result.optimalGuaranteed = true;
        result.iterations = 1;
        return result;
    }

    CubieCube::initTables();

    IDDFSContext ctx;
    ctx.maxNodes = options.maxNodes;
    ctx.timeoutMs = options.timeoutMs;
    ctx.startTime = t0;
    ctx.path.reserve(static_cast<size_t>(options.maxDepth + 1));

    bool found = false;
    int depthReached = 0;
    for (int depth = 1; depth <= options.maxDepth; ++depth) {
        depthReached = depth;
        ctx.path.clear();
        if (ctx.dls(start, depth, MOVE_NONE)) {
            found = true;
            break;
        }
        if (ctx.hitNodeLimit || ctx.timedOut) {
            break;
        }
    }

    result.elapsedMs = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
    result.nodesExplored = ctx.nodesExplored;
    result.nodesGenerated = ctx.nodesGenerated;
    result.hitNodeLimit = ctx.hitNodeLimit;
    result.timedOut = ctx.timedOut;
    result.iterations = depthReached;
    result.estimatedMemoryBytes = static_cast<size_t>(depthReached) * (sizeof(CubieCube) + sizeof(Move));

    if (found) {
        result.solved = true;
        result.optimalGuaranteed = true;
        result.solution = ctx.path;
        result.verified = verifySolution(start, result.solution);
    } else if (result.hitNodeLimit) {
        result.errorMessage = "IDDFS exceeded node limit (" + std::to_string(options.maxNodes) + ")";
    } else if (result.timedOut) {
        result.errorMessage = "IDDFS timed out after " + std::to_string(static_cast<int>(result.elapsedMs)) + " ms";
    } else {
        result.errorMessage = "IDDFS reached max depth " + std::to_string(options.maxDepth) + " without solving";
    }
    return result;
}

} // namespace rubiks
