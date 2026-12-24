#include "Solver.h"

#include <algorithm>
#include <cctype>

namespace rubiks {

const char* algorithmToString(AlgorithmType type) {
    switch (type) {
        case AlgorithmType::BFS:     return "BFS";
        case AlgorithmType::DFS:     return "DFS";
        case AlgorithmType::IDDFS:   return "IDDFS";
        case AlgorithmType::IDAStar: return "IDA*";
    }
    return "Unknown";
}

bool parseAlgorithmType(const std::string& name, AlgorithmType& out) {
    std::string lower;
    lower.reserve(name.size());
    for (char c : name) {
        lower.push_back(static_cast<char>(std::tolower(static_cast<unsigned char>(c))));
    }
    if (lower == "bfs") {
        out = AlgorithmType::BFS;
        return true;
    }
    if (lower == "dfs") {
        out = AlgorithmType::DFS;
        return true;
    }
    if (lower == "iddfs") {
        out = AlgorithmType::IDDFS;
        return true;
    }
    if (lower == "idastar" || lower == "ida*" || lower == "ida_star" || lower == "ida-star") {
        out = AlgorithmType::IDAStar;
        return true;
    }
    return false;
}

bool Solver::verifySolution(const CubieCube& start, const std::vector<Move>& moves) {
    CubieCube copy = start;
    copy.applyMoves(moves);
    if (!copy.isSolved()) return false;

    // Cross-check on the independent facelet representation as well
    Cube fc = start.toCube();
    fc.applyMoves(moves);
    return fc.isSolved();
}

std::unique_ptr<Solver> Solver::create(AlgorithmType type, const Heuristic& heuristic) {
    switch (type) {
        case AlgorithmType::BFS:
            return std::unique_ptr<Solver>(new BFSSolver());
        case AlgorithmType::DFS:
            return std::unique_ptr<Solver>(new DFSSolver());
        case AlgorithmType::IDDFS:
            return std::unique_ptr<Solver>(new IDDFSSolver());
        case AlgorithmType::IDAStar:
            return std::unique_ptr<Solver>(new IDAStarSolver(heuristic));
    }
    return std::unique_ptr<Solver>(new IDAStarSolver(heuristic));
}

} // namespace rubiks
