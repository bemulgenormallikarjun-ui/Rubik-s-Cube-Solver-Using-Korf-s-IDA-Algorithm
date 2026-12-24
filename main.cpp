#include "Cube.h"
#include "CubieCube.h"
#include "Heuristic.h"
#include "MoveGenerator.h"
#include "Solver.h"

#include <cstdlib>
#include <iomanip>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>

using namespace rubiks;

namespace {

std::string jsonEscape(const std::string& s) {
    std::string out;
    out.reserve(s.size() + 4);
    for (char c : s) {
        switch (c) {
            case '\"': out += "\\\""; break;
            case '\\': out += "\\\\"; break;
            case '\b': out += "\\b"; break;
            case '\f': out += "\\f"; break;
            case '\n': out += "\\n"; break;
            case '\r': out += "\\r"; break;
            case '\t': out += "\\t"; break;
            default: out.push_back(c); break;
        }
    }
    return out;
}

std::string solveResultToJson(const SolveResult& r, const std::string& faceletsAfter = "") {
    std::ostringstream oss;
    oss << std::fixed << std::setprecision(3);
    oss << "{";
    oss << "\"solved\":" << (r.solved ? "true" : "false") << ",";
    oss << "\"verified\":" << (r.verified ? "true" : "false") << ",";
    oss << "\"optimalGuaranteed\":" << (r.optimalGuaranteed ? "true" : "false") << ",";
    oss << "\"timedOut\":" << (r.timedOut ? "true" : "false") << ",";
    oss << "\"hitNodeLimit\":" << (r.hitNodeLimit ? "true" : "false") << ",";
    oss << "\"algorithm\":\"" << jsonEscape(r.algorithm) << "\",";
    oss << "\"heuristicMode\":\"" << jsonEscape(r.heuristicMode) << "\",";
    oss << "\"solution\":\"" << jsonEscape(formatMoveSequence(r.solution)) << "\",";
    oss << "\"solutionMoves\":[";
    for (size_t i = 0; i < r.solution.size(); ++i) {
        if (i > 0) oss << ",";
        oss << "\"" << moveToString(r.solution[i]) << "\"";
    }
    oss << "],";
    oss << "\"solutionLength\":" << r.solution.size() << ",";
    oss << "\"nodesExplored\":" << r.nodesExplored << ",";
    oss << "\"nodesGenerated\":" << r.nodesGenerated << ",";
    oss << "\"iterations\":" << r.iterations << ",";
    oss << "\"initialHeuristic\":" << r.initialHeuristic << ",";
    oss << "\"elapsedMs\":" << r.elapsedMs << ",";
    oss << "\"memoryBytes\":" << r.estimatedMemoryBytes << ",";
    oss << "\"error\":\"" << jsonEscape(r.errorMessage) << "\"";
    if (!faceletsAfter.empty()) {
        oss << ",\"facelets\":\"" << jsonEscape(faceletsAfter) << "\"";
    }
    oss << "}";
    return oss.str();
}

// Minimal JSON field extractors for the trusted local stdin/stdout protocol
std::string extractJsonString(const std::string& json, const std::string& key) {
    std::string pattern = "\"" + key + "\"";
    size_t pos = json.find(pattern);
    if (pos == std::string::npos) return "";
    pos = json.find(':', pos + pattern.size());
    if (pos == std::string::npos) return "";
    pos = json.find_first_not_of(" \t\r\n", pos + 1);
    if (pos == std::string::npos || json[pos] != '"') return "";
    ++pos;
    std::string val;
    while (pos < json.size()) {
        char c = json[pos++];
        if (c == '\\' && pos < json.size()) {
            char next = json[pos++];
            switch (next) {
                case '"': val.push_back('"'); break;
                case '\\': val.push_back('\\'); break;
                case 'n': val.push_back('\n'); break;
                case 't': val.push_back('\t'); break;
                default: val.push_back(next); break;
            }
        } else if (c == '"') {
            break;
        } else {
            val.push_back(c);
        }
    }
    return val;
}

bool extractJsonNumber(const std::string& json, const std::string& key, double& out) {
    std::string pattern = "\"" + key + "\"";
    size_t pos = json.find(pattern);
    if (pos == std::string::npos) return false;
    pos = json.find(':', pos + pattern.size());
    if (pos == std::string::npos) return false;
    pos = json.find_first_not_of(" \t\r\n", pos + 1);
    if (pos == std::string::npos) return false;
    const char* start = json.c_str() + pos;
    char* end = nullptr;
    out = std::strtod(start, &end);
    return end != start;
}

bool parseStateFromInput(const std::string& facelets, const std::string& scramble,
                         CubieCube& outCubie, Cube& outCube, std::string& error) {
    if (!facelets.empty()) {
        if (!Cube::fromFaceletString(facelets, outCube, error)) {
            return false;
        }
        return CubieCube::fromCube(outCube, outCubie, error);
    }
    outCube = Cube::solved();
    outCubie = CubieCube::solved();
    if (!scramble.empty()) {
        std::vector<Move> moves = parseMoveSequence(scramble);
        if (moves.empty()) {
            error = "Invalid scramble move sequence: " + scramble;
            return false;
        }
        outCube.applyMoves(moves);
        outCubie.applyMoves(moves);
    }
    return true;
}

void runBenchmarks(const Heuristic& heuristic, int maxDepth, int trials, bool asJson) {
    struct BenchRow {
        int depth;
        int trial;
        std::string scramble;
        std::string algo;
        bool solved;
        size_t length;
        uint64_t nodes;
        double ms;
        std::string note;
    };

    std::vector<BenchRow> rows;
    const int shallowMax = maxDepth < 5 ? maxDepth : 5;

    for (int d = 1; d <= maxDepth; ++d) {
        for (int t = 0; t < trials; ++t) {
            uint32_t seed = static_cast<uint32_t>(1000 + d * 97 + t * 13);
            std::vector<Move> scramble = MoveGenerator::generateScramble(d, seed);
            CubieCube start = CubieCube::solved();
            start.applyMoves(scramble);
            std::string scrambleStr = formatMoveSequence(scramble);

            std::vector<AlgorithmType> algos;
            if (d <= shallowMax) {
                algos = {AlgorithmType::BFS, AlgorithmType::DFS, AlgorithmType::IDDFS, AlgorithmType::IDAStar};
            } else {
                algos = {AlgorithmType::IDAStar};
            }

            for (AlgorithmType a : algos) {
                SolveOptions opts;
                opts.maxDepth = (a == AlgorithmType::DFS) ? d : (d + 2);
                opts.timeoutMs = (a == AlgorithmType::IDAStar) ? 15000.0 : 5000.0;
                opts.maxNodes = (a == AlgorithmType::IDAStar) ? 30000000 : 3000000;

                auto solver = Solver::create(a, heuristic);
                SolveResult res = solver->solve(start, opts);
                rows.push_back({
                    d, t + 1, scrambleStr, res.algorithm, res.solved,
                    res.solution.size(), res.nodesExplored, res.elapsedMs,
                    res.solved ? (res.optimalGuaranteed ? "optimal" : "valid") : res.errorMessage
                });
            }
        }
    }

    if (asJson) {
        std::cout << std::fixed << std::setprecision(3);
        std::cout << "{\"heuristicMode\":\"" << jsonEscape(heuristic.modeName()) << "\",\"rows\":[";
        for (size_t i = 0; i < rows.size(); ++i) {
            if (i > 0) std::cout << ",";
            const auto& r = rows[i];
            std::cout << "{\"depth\":" << r.depth
                      << ",\"trial\":" << r.trial
                      << ",\"scramble\":\"" << jsonEscape(r.scramble) << "\""
                      << ",\"algorithm\":\"" << jsonEscape(r.algo) << "\""
                      << ",\"solved\":" << (r.solved ? "true" : "false")
                      << ",\"length\":" << r.length
                      << ",\"nodes\":" << r.nodes
                      << ",\"elapsedMs\":" << r.ms
                      << ",\"note\":\"" << jsonEscape(r.note) << "\"}";
        }
        std::cout << "]}\n";
    } else {
        std::cout << "Benchmark Results (heuristic: " << heuristic.modeName() << ")\n";
        std::cout << std::left << std::setw(7) << "Depth"
                  << std::setw(7) << "Trial"
                  << std::setw(8) << "Algo"
                  << std::setw(8) << "Solved"
                  << std::setw(7) << "Len"
                  << std::setw(14) << "Nodes"
                  << std::setw(12) << "Time(ms)"
                  << "Note\n";
        std::cout << std::string(78, '-') << "\n";
        std::cout << std::fixed << std::setprecision(3);
        for (const auto& r : rows) {
            std::cout << std::left << std::setw(7) << r.depth
                      << std::setw(7) << r.trial
                      << std::setw(8) << r.algo
                      << std::setw(8) << (r.solved ? "yes" : "no")
                      << std::setw(7) << r.length
                      << std::setw(14) << r.nodes
                      << std::setw(12) << r.ms
                      << r.note << "\n";
        }
    }
}

void runServerLoop(const Heuristic& heuristic, const std::string& pdbReport) {
    // Ready handshake line
    std::cout << "{"
              << "\"type\":\"ready\","
              << "\"heuristicMode\":\"" << jsonEscape(heuristic.modeName()) << "\","
              << "\"cornerPDB\":" << (heuristic.hasCornerPDB() ? "true" : "false") << ","
              << "\"edge1PDB\":" << (heuristic.hasEdge1PDB() ? "true" : "false") << ","
              << "\"edge2PDB\":" << (heuristic.hasEdge2PDB() ? "true" : "false") << ","
              << "\"memoryBytes\":" << heuristic.totalMemoryBytes() << ","
              << "\"pdbReport\":\"" << jsonEscape(pdbReport) << "\""
              << "}\n" << std::flush;

    std::string line;
    while (std::getline(std::cin, line)) {
        if (line.empty()) continue;
        std::string id = extractJsonString(line, "id");
        std::string cmd = extractJsonString(line, "cmd");

        if (cmd == "quit") {
            std::cout << "{\"id\":\"" << jsonEscape(id) << "\",\"ok\":true,\"bye\":true}\n" << std::flush;
            break;
        }

        if (cmd == "status") {
            std::cout << "{\"id\":\"" << jsonEscape(id) << "\",\"ok\":true"
                      << ",\"heuristicMode\":\"" << jsonEscape(heuristic.modeName()) << "\""
                      << ",\"cornerPDB\":" << (heuristic.hasCornerPDB() ? "true" : "false")
                      << ",\"edge1PDB\":" << (heuristic.hasEdge1PDB() ? "true" : "false")
                      << ",\"edge2PDB\":" << (heuristic.hasEdge2PDB() ? "true" : "false")
                      << ",\"memoryBytes\":" << heuristic.totalMemoryBytes()
                      << ",\"pdbReport\":\"" << jsonEscape(pdbReport) << "\"}\n" << std::flush;
            continue;
        }

        if (cmd == "scramble") {
            double lenD = 12.0;
            double seedD = 0.0;
            extractJsonNumber(line, "length", lenD);
            extractJsonNumber(line, "seed", seedD);
            int len = static_cast<int>(lenD);
            if (len < 1) len = 1;
            if (len > 40) len = 40;
            auto seq = MoveGenerator::generateScramble(len, static_cast<uint32_t>(seedD));
            Cube cube = Cube::solved();
            cube.applyMoves(seq);
            std::cout << "{\"id\":\"" << jsonEscape(id) << "\",\"ok\":true"
                      << ",\"scramble\":\"" << jsonEscape(formatMoveSequence(seq)) << "\""
                      << ",\"moves\":[";
            for (size_t i = 0; i < seq.size(); ++i) {
                if (i > 0) std::cout << ",";
                std::cout << "\"" << moveToString(seq[i]) << "\"";
            }
            std::cout << "],\"facelets\":\"" << cube.toFaceletString() << "\"}\n" << std::flush;
            continue;
        }

        if (cmd == "validate") {
            std::string facelets = extractJsonString(line, "facelets");
            Cube c;
            CubieCube cc;
            std::string err;
            bool ok = Cube::fromFaceletString(facelets, c, err) && CubieCube::fromCube(c, cc, err);
            int h = ok ? heuristic.estimate(cc) : 0;
            std::cout << "{\"id\":\"" << jsonEscape(id) << "\",\"ok\":true"
                      << ",\"valid\":" << (ok ? "true" : "false")
                      << ",\"solved\":" << ((ok && cc.isSolved()) ? "true" : "false")
                      << ",\"initialHeuristic\":" << h
                      << ",\"error\":\"" << jsonEscape(err) << "\"}\n" << std::flush;
            continue;
        }

        if (cmd == "solve") {
            std::string algoStr = extractJsonString(line, "algo");
            std::string facelets = extractJsonString(line, "facelets");
            std::string scramble = extractJsonString(line, "scramble");

            AlgorithmType algo = AlgorithmType::IDAStar;
            if (!algoStr.empty() && !parseAlgorithmType(algoStr, algo)) {
                std::cout << "{\"id\":\"" << jsonEscape(id) << "\",\"ok\":false,\"error\":\"Unknown algorithm\"}\n" << std::flush;
                continue;
            }

            CubieCube start;
            Cube startCube;
            std::string err;
            if (!parseStateFromInput(facelets, scramble, start, startCube, err)) {
                std::cout << "{\"id\":\"" << jsonEscape(id) << "\",\"ok\":false,\"error\":\"" << jsonEscape(err) << "\"}\n" << std::flush;
                continue;
            }

            SolveOptions opts;
            double v = 0.0;
            if (extractJsonNumber(line, "maxDepth", v) && v > 0) opts.maxDepth = static_cast<int>(v);
            if (extractJsonNumber(line, "maxNodes", v) && v >= 0) opts.maxNodes = static_cast<uint64_t>(v);
            if (extractJsonNumber(line, "timeoutMs", v) && v >= 0) opts.timeoutMs = v;

            auto solver = Solver::create(algo, heuristic);
            SolveResult res = solver->solve(start, opts);
            Cube after = startCube;
            if (res.solved) after.applyMoves(res.solution);

            std::cout << "{\"id\":\"" << jsonEscape(id) << "\",\"ok\":true,\"result\":"
                      << solveResultToJson(res, after.toFaceletString()) << "}\n" << std::flush;
            continue;
        }

        if (cmd == "compare") {
            std::string facelets = extractJsonString(line, "facelets");
            std::string scramble = extractJsonString(line, "scramble");
            CubieCube start;
            Cube startCube;
            std::string err;
            if (!parseStateFromInput(facelets, scramble, start, startCube, err)) {
                std::cout << "{\"id\":\"" << jsonEscape(id) << "\",\"ok\":false,\"error\":\"" << jsonEscape(err) << "\"}\n" << std::flush;
                continue;
            }

            double maxDepthD = 7.0;
            double timeoutD = 4000.0;
            double maxNodesD = 2000000.0;
            extractJsonNumber(line, "maxDepth", maxDepthD);
            extractJsonNumber(line, "timeoutMs", timeoutD);
            extractJsonNumber(line, "maxNodes", maxNodesD);

            AlgorithmType algos[4] = {
                AlgorithmType::BFS, AlgorithmType::DFS, AlgorithmType::IDDFS, AlgorithmType::IDAStar
            };

            std::cout << "{\"id\":\"" << jsonEscape(id) << "\",\"ok\":true,\"results\":[";
            for (int i = 0; i < 4; ++i) {
                if (i > 0) std::cout << ",";
                SolveOptions opts;
                opts.maxDepth = (algos[i] == AlgorithmType::IDAStar) ? 20 : static_cast<int>(maxDepthD);
                opts.timeoutMs = (algos[i] == AlgorithmType::IDAStar) ? 15000.0 : timeoutD;
                opts.maxNodes = (algos[i] == AlgorithmType::IDAStar) ? 30000000 : static_cast<uint64_t>(maxNodesD);

                auto solver = Solver::create(algos[i], heuristic);
                SolveResult res = solver->solve(start, opts);
                std::cout << solveResultToJson(res);
            }
            std::cout << "]}\n" << std::flush;
            continue;
        }

        std::cout << "{\"id\":\"" << jsonEscape(id) << "\",\"ok\":false,\"error\":\"Unknown command\"}\n" << std::flush;
    }
}

void printUsage() {
    std::cout
        << "Rubik's Cube Solver (Korf IDA* & Pattern Databases)\n"
        << "Usage:\n"
        << "  rubiks_solver --build-pdb [--force] [--data-dir <dir>]\n"
        << "  rubiks_solver --info [--data-dir <dir>]\n"
        << "  rubiks_solver --validate --facelets <54-char> [--json]\n"
        << "  rubiks_solver --solve [--algo bfs|dfs|iddfs|idastar]\n"
        << "                (--scramble \"R U F'\" | --facelets <54-char>)\n"
        << "                [--max-depth N] [--max-nodes N] [--timeout-ms N] [--json] [--data-dir <dir>]\n"
        << "  rubiks_solver --benchmark [--max-depth N] [--trials N] [--json] [--data-dir <dir>]\n"
        << "  rubiks_solver --server [--data-dir <dir>]\n";
}

} // namespace

int main(int argc, char** argv) {
    std::string mode;
    std::string dataDir = "backend/data";
    std::string algoStr = "idastar";
    std::string scramble;
    std::string facelets;
    bool forcePdb = false;
    bool asJson = false;
    int maxDepth = 20;
    int trials = 2;
    uint64_t maxNodes = 50000000;
    double timeoutMs = 30000.0;
    bool benchDepthOverride = false;

    for (int i = 1; i < argc; ++i) {
        std::string arg = argv[i];
        if (arg == "--build-pdb" || arg == "--info" || arg == "--solve" ||
            arg == "--benchmark" || arg == "--validate" || arg == "--server") {
            mode = arg;
        } else if (arg == "--force") {
            forcePdb = true;
        } else if (arg == "--json") {
            asJson = true;
        } else if (arg == "--data-dir" && i + 1 < argc) {
            dataDir = argv[++i];
        } else if (arg == "--algo" && i + 1 < argc) {
            algoStr = argv[++i];
        } else if (arg == "--scramble" && i + 1 < argc) {
            scramble = argv[++i];
        } else if (arg == "--facelets" && i + 1 < argc) {
            facelets = argv[++i];
        } else if (arg == "--max-depth" && i + 1 < argc) {
            maxDepth = std::atoi(argv[++i]);
            benchDepthOverride = true;
        } else if (arg == "--trials" && i + 1 < argc) {
            trials = std::atoi(argv[++i]);
        } else if (arg == "--max-nodes" && i + 1 < argc) {
            maxNodes = std::strtoull(argv[++i], nullptr, 10);
        } else if (arg == "--timeout-ms" && i + 1 < argc) {
            timeoutMs = std::strtod(argv[++i], nullptr);
        } else if (arg == "--help" || arg == "-h") {
            printUsage();
            return 0;
        }
    }

    if (mode.empty()) {
        printUsage();
        return 0;
    }

    CubieCube::initTables();
    Heuristic heuristic;

    if (mode == "--build-pdb") {
        std::string err;
        if (!heuristic.buildAndSaveDatabases(dataDir, forcePdb, true, err)) {
            std::cerr << "Error building PDBs: " << err << "\n";
            return 1;
        }
        std::cout << "All pattern databases ready in " << dataDir
                  << " (" << (heuristic.totalMemoryBytes() / (1024.0 * 1024.0)) << " MB total)\n";
        return 0;
    }

    std::string pdbReport;
    heuristic.loadDatabases(dataDir, pdbReport);

    if (mode == "--info") {
        std::cout << "Heuristic Mode: " << heuristic.modeName() << "\n"
                  << "PDB Status:     " << pdbReport << "\n"
                  << "Memory Loaded:  " << std::fixed << std::setprecision(2)
                  << (heuristic.totalMemoryBytes() / (1024.0 * 1024.0)) << " MB\n";
        return 0;
    }

    if (mode == "--validate") {
        Cube c;
        CubieCube cc;
        std::string err;
        bool ok = Cube::fromFaceletString(facelets, c, err) && CubieCube::fromCube(c, cc, err);
        if (asJson) {
            std::cout << "{\"valid\":" << (ok ? "true" : "false")
                      << ",\"solved\":" << ((ok && cc.isSolved()) ? "true" : "false")
                      << ",\"error\":\"" << jsonEscape(err) << "\"}\n";
        } else {
            std::cout << (ok ? "Valid cube state" : ("Invalid: " + err)) << "\n";
        }
        return ok ? 0 : 1;
    }

    if (mode == "--server") {
        runServerLoop(heuristic, pdbReport);
        return 0;
    }

    if (mode == "--benchmark") {
        if (!benchDepthOverride) maxDepth = 10;
        if (trials < 1) trials = 1;
        runBenchmarks(heuristic, maxDepth, trials, asJson);
        return 0;
    }

    if (mode == "--solve") {
        AlgorithmType algo = AlgorithmType::IDAStar;
        if (!parseAlgorithmType(algoStr, algo)) {
            std::cerr << "Unknown algorithm: " << algoStr << "\n";
            return 1;
        }
        CubieCube start;
        Cube startCube;
        std::string err;
        if (!parseStateFromInput(facelets, scramble, start, startCube, err)) {
            if (asJson) {
                std::cout << "{\"solved\":false,\"error\":\"" << jsonEscape(err) << "\"}\n";
            } else {
                std::cerr << "Invalid input state: " << err << "\n";
            }
            return 1;
        }

        SolveOptions opts;
        opts.maxDepth = maxDepth;
        opts.maxNodes = maxNodes;
        opts.timeoutMs = timeoutMs;

        auto solver = Solver::create(algo, heuristic);
        SolveResult res = solver->solve(start, opts);
        Cube after = startCube;
        if (res.solved) after.applyMoves(res.solution);

        if (asJson) {
            std::cout << solveResultToJson(res, after.toFaceletString()) << "\n";
        } else {
            std::cout << "Algorithm:      " << res.algorithm << "\n"
                      << "Heuristic:      " << res.heuristicMode << " (h0=" << res.initialHeuristic << ")\n"
                      << "Solved:         " << (res.solved ? "yes" : "no") << "\n"
                      << "Verified:       " << (res.verified ? "yes" : "no") << "\n"
                      << "Optimal:        " << (res.optimalGuaranteed ? "guaranteed" : "not guaranteed") << "\n"
                      << "Solution (" << res.solution.size() << "):  " << formatMoveSequence(res.solution) << "\n"
                      << "Nodes Explored: " << res.nodesExplored << "\n"
                      << "Iterations:     " << res.iterations << "\n"
                      << "Time:           " << std::fixed << std::setprecision(3) << res.elapsedMs << " ms\n";
            if (!res.errorMessage.empty()) {
                std::cout << "Message:        " << res.errorMessage << "\n";
            }
        }
        return res.solved ? 0 : 1;
    }

    return 0;
}
