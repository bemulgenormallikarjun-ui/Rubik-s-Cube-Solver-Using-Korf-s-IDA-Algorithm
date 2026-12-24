#include "Solver.h"
#include "MoveGenerator.h"

#include <algorithm>
#include <chrono>
#include <limits>

namespace rubiks {

namespace {
constexpr int INF = 1000000;

struct IDAStarContext {
    const Heuristic& heuristic;
    bool useCornerPDB;
    bool useEdge1PDB;
    bool useEdge2PDB;

    uint64_t maxNodes;
    double timeoutMs;
    std::chrono::steady_clock::time_point startTime;

    uint64_t nodesExplored = 0;
    uint64_t nodesGenerated = 0;
    bool hitNodeLimit = false;
    bool timedOut = false;

    std::vector<Move> path;

    // Short-circuit admissible lower-bound check against bound - g.
    // Returns true if pruned (and updates nextBound); false if state must be expanded.
    inline bool evaluateHeuristic(const CubieCube& state, int g, int bound, int& hOut, int& nextBound) const {
        const int budget = bound - g;
        int h = 0;

        if (useCornerPDB) {
            int hc = static_cast<int>(heuristic.cornerPDB().lookup(state));
            if (hc > budget) {
                nextBound = std::min(nextBound, g + hc);
                hOut = hc;
                return true;
            }
            if (hc > h) h = hc;
        }
        if (useEdge1PDB) {
            int he1 = static_cast<int>(heuristic.edge1PDB().lookup(state));
            if (he1 > budget) {
                nextBound = std::min(nextBound, g + he1);
                hOut = he1;
                return true;
            }
            if (he1 > h) h = he1;
        }
        if (useEdge2PDB) {
            int he2 = static_cast<int>(heuristic.edge2PDB().lookup(state));
            if (he2 > budget) {
                nextBound = std::min(nextBound, g + he2);
                hOut = he2;
                return true;
            }
            if (he2 > h) h = he2;
        }
        if (!useCornerPDB && !useEdge1PDB && !useEdge2PDB) {
            h = Heuristic::cubieLowerBound(state);
            if (h > budget) {
                nextBound = std::min(nextBound, g + h);
                hOut = h;
                return true;
            }
        }

        hOut = h;
        return false;
    }

    bool search(const CubieCube& state, int g, int bound, Move prevMove, int& nextBound) {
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
        if (state.isSolved()) {
            return true;
        }

        Move candidates[MOVE_COUNT];
        int nMoves = MoveGenerator::generateMoves(prevMove, candidates);

        for (int i = 0; i < nMoves; ++i) {
            Move mv = candidates[i];
            CubieCube next = state;
            next.applyMove(mv);
            ++nodesGenerated;

            int hChild = 0;
            if (evaluateHeuristic(next, g + 1, bound, hChild, nextBound)) {
                continue;
            }

            path.push_back(mv);
            if (search(next, g + 1, bound, mv, nextBound)) {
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

IDAStarSolver::IDAStarSolver(const Heuristic& heuristic) : heuristic_(heuristic) {}

SolveResult IDAStarSolver::solve(const CubieCube& start, const SolveOptions& options) {
    SolveResult result;
    result.algorithm = "IDA*";
    result.heuristicMode = heuristic_.modeName();

    auto t0 = std::chrono::steady_clock::now();
    std::string validErr;
    if (!start.isValid(validErr)) {
        result.errorMessage = validErr;
        return result;
    }

    CubieCube::initTables();
    const int initialH = heuristic_.estimate(start);
    result.initialHeuristic = initialH;

    if (start.isSolved()) {
        result.solved = true;
        result.verified = true;
        result.optimalGuaranteed = true;
        result.iterations = 0;
        return result;
    }

    IDAStarContext ctx{
        heuristic_,
        heuristic_.hasCornerPDB(),
        heuristic_.hasEdge1PDB(),
        heuristic_.hasEdge2PDB(),
        options.maxNodes,
        options.timeoutMs,
        t0,
        0,
        0,
        false,
        false,
        {}
    };
    ctx.path.reserve(static_cast<size_t>(options.maxDepth + 1));

    int bound = initialH;
    bool found = false;
    int iterations = 0;

    while (bound <= options.maxDepth) {
        ++iterations;
        int nextBound = INF;
        ctx.path.clear();

        if (ctx.search(start, 0, bound, MOVE_NONE, nextBound)) {
            found = true;
            break;
        }
        if (ctx.hitNodeLimit || ctx.timedOut) {
            break;
        }
        if (nextBound >= INF) {
            break;
        }
        bound = nextBound;
    }

    result.elapsedMs = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
    result.nodesExplored = ctx.nodesExplored;
    result.nodesGenerated = ctx.nodesGenerated;
    result.iterations = iterations;
    result.hitNodeLimit = ctx.hitNodeLimit;
    result.timedOut = ctx.timedOut;
    result.estimatedMemoryBytes = heuristic_.totalMemoryBytes() +
                                  static_cast<size_t>(bound > 0 ? bound : 0) * (sizeof(CubieCube) + sizeof(Move));

    if (found) {
        result.solved = true;
        // Guaranteed HTM-optimal because f(n) = g(n) + h(n) uses strictly admissible lower bounds
        // and IDA* explores thresholds in strictly non-decreasing order.
        result.optimalGuaranteed = true;
        result.solution = ctx.path;
        result.verified = verifySolution(start, result.solution);
    } else if (result.hitNodeLimit) {
        result.errorMessage = "IDA* exceeded node limit (" + std::to_string(options.maxNodes) + ")";
    } else if (result.timedOut) {
        result.errorMessage = "IDA* timed out after " + std::to_string(static_cast<int>(result.elapsedMs)) + " ms";
    } else {
        result.errorMessage = "IDA* exceeded max depth " + std::to_string(options.maxDepth);
    }
    return result;
}

} // namespace rubiks
