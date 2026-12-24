#include "Solver.h"
#include "MoveGenerator.h"

#include <algorithm>
#include <chrono>
#include <queue>
#include <unordered_set>

namespace rubiks {

namespace {
struct BFSNode {
    CubieCube state;
    int parentIndex;
    Move move;
    uint8_t depth;
};
} // namespace

SolveResult BFSSolver::solve(const CubieCube& start, const SolveOptions& options) {
    SolveResult result;
    result.algorithm = "BFS";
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

    std::vector<BFSNode> pool;
    pool.reserve(65536);
    std::unordered_set<CubieCube::CompactKey, CubieCube::CompactKeyHash> visited;
    visited.reserve(65536);

    pool.push_back({start, -1, MOVE_NONE, 0});
    visited.insert(start.compactKey());
    result.nodesGenerated = 1;

    size_t head = 0;
    Move candidates[MOVE_COUNT];
    int maxDepthSeen = 0;

    while (head < pool.size()) {
        if (options.maxNodes > 0 && result.nodesExplored >= options.maxNodes) {
            result.hitNodeLimit = true;
            result.errorMessage = "BFS exceeded node limit (" + std::to_string(options.maxNodes) + ")";
            break;
        }
        if (options.timeoutMs > 0 && (result.nodesExplored & 1023u) == 0) {
            double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
            if (ms >= options.timeoutMs) {
                result.timedOut = true;
                result.errorMessage = "BFS timed out after " + std::to_string(static_cast<int>(ms)) + " ms";
                break;
            }
        }

        const BFSNode cur = pool[head];
        const int curIdx = static_cast<int>(head);
        ++head;
        ++result.nodesExplored;

        if (cur.depth > maxDepthSeen) {
            maxDepthSeen = cur.depth;
        }
        if (cur.depth >= options.maxDepth) {
            continue;
        }

        int nMoves = MoveGenerator::generateMoves(cur.move, candidates);
        for (int i = 0; i < nMoves; ++i) {
            Move mv = candidates[i];
            CubieCube next = cur.state;
            next.applyMove(mv);
            ++result.nodesGenerated;

            if (next.isSolved()) {
                std::vector<Move> sol;
                sol.push_back(mv);
                int p = curIdx;
                while (p > 0) {
                    sol.push_back(pool[p].move);
                    p = pool[p].parentIndex;
                }
                std::reverse(sol.begin(), sol.end());

                result.solution = sol;
                result.solved = true;
                result.optimalGuaranteed = true;
                result.verified = verifySolution(start, sol);
                result.iterations = cur.depth + 1;
                result.elapsedMs = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
                result.estimatedMemoryBytes = pool.size() * sizeof(BFSNode) +
                                              visited.size() * (sizeof(CubieCube::CompactKey) + sizeof(void*) * 2);
                return result;
            }

            CubieCube::CompactKey key = next.compactKey();
            if (visited.insert(key).second) {
                pool.push_back({next, curIdx, mv, static_cast<uint8_t>(cur.depth + 1)});
            }
        }
    }

    result.iterations = maxDepthSeen + 1;
    result.elapsedMs = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
    result.estimatedMemoryBytes = pool.size() * sizeof(BFSNode) +
                                  visited.size() * (sizeof(CubieCube::CompactKey) + sizeof(void*) * 2);
    if (!result.solved && result.errorMessage.empty()) {
        result.errorMessage = "BFS reached maximum depth (" + std::to_string(options.maxDepth) + ") without finding a solution";
    }
    return result;
}

} // namespace rubiks
