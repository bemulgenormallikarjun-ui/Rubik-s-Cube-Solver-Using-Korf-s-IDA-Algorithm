#pragma once

#include "CubieCube.h"
#include "Heuristic.h"
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace rubiks {

enum class AlgorithmType {
    BFS,
    DFS,
    IDDFS,
    IDAStar
};

const char* algorithmToString(AlgorithmType type);
bool parseAlgorithmType(const std::string& name, AlgorithmType& out);

struct SolveOptions {
    int maxDepth = 20;            // Maximum search depth (for DFS/IDDFS/IDA*)
    uint64_t maxNodes = 50000000; // Safety node limit (0 = unlimited)
    double timeoutMs = 30000.0;   // Safety time limit in ms (0 = unlimited)
};

struct SolveResult {
    bool solved = false;
    bool timedOut = false;
    bool hitNodeLimit = false;
    bool verified = false;
    bool optimalGuaranteed = false;

    std::string algorithm;
    std::string heuristicMode;
    std::string errorMessage;

    std::vector<Move> solution;
    uint64_t nodesExplored = 0;
    uint64_t nodesGenerated = 0;
    int iterations = 0;
    int initialHeuristic = 0;
    double elapsedMs = 0.0;
    size_t estimatedMemoryBytes = 0;
};

class Solver {
public:
    virtual ~Solver() = default;
    virtual SolveResult solve(const CubieCube& start, const SolveOptions& options) = 0;
    virtual AlgorithmType type() const = 0;

    static bool verifySolution(const CubieCube& start, const std::vector<Move>& moves);
    static std::unique_ptr<Solver> create(AlgorithmType type, const Heuristic& heuristic);
};

class BFSSolver : public Solver {
public:
    SolveResult solve(const CubieCube& start, const SolveOptions& options) override;
    AlgorithmType type() const override { return AlgorithmType::BFS; }
};

class DFSSolver : public Solver {
public:
    SolveResult solve(const CubieCube& start, const SolveOptions& options) override;
    AlgorithmType type() const override { return AlgorithmType::DFS; }
};

class IDDFSSolver : public Solver {
public:
    SolveResult solve(const CubieCube& start, const SolveOptions& options) override;
    AlgorithmType type() const override { return AlgorithmType::IDDFS; }
};

class IDAStarSolver : public Solver {
public:
    explicit IDAStarSolver(const Heuristic& heuristic);
    SolveResult solve(const CubieCube& start, const SolveOptions& options) override;
    AlgorithmType type() const override { return AlgorithmType::IDAStar; }

private:
    const Heuristic& heuristic_;
};

} // namespace rubiks
