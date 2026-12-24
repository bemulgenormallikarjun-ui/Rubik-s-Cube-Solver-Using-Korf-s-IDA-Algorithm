#include "Cube.h"
#include "CubieCube.h"
#include "Heuristic.h"
#include "MoveGenerator.h"
#include "Solver.h"

#include <cassert>
#include <iostream>
#include <string>
#include <vector>

using namespace rubiks;

namespace {
int testsPassed = 0;
int testsFailed = 0;

void check(bool cond, const std::string& name) {
    if (cond) {
        ++testsPassed;
        std::cout << "[PASS] " << name << "\n";
    } else {
        ++testsFailed;
        std::cout << "[FAIL] " << name << "\n";
    }
}

void testSolvedInit() {
    Cube c = Cube::solved();
    CubieCube cc = CubieCube::solved();
    std::string err;
    check(c.isSolved(), "Solved facelet cube initializes solved");
    check(cc.isSolved(), "Solved cubie cube initializes solved");
    check(cc.isValid(err), "Solved cubie cube passes validation");
    check(c.toFaceletString() == "UUUUUUUUURRRRRRRRRFFFFFFFFFDDDDDDDDDLLLLLLLLLBBBBBBBBB",
          "Solved facelet string matches canonical URFDLB order");
}

void testFaceRotationsOrder4() {
    const Move cwMoves[6] = {U, D, L, R, F, B};
    bool allOk = true;
    for (Move m : cwMoves) {
        Cube c = Cube::solved();
        CubieCube cc = CubieCube::solved();
        c.applyMove(m);
        cc.applyMove(m);
        if (c.isSolved() || cc.isSolved()) allOk = false;
        for (int i = 0; i < 3; ++i) {
            c.applyMove(m);
            cc.applyMove(m);
        }
        if (!c.isSolved() || !cc.isSolved()) allOk = false;
    }
    check(allOk, "All 6 face quarter turns have order 4 in Cube and CubieCube");
}

void testInversesAndDoubleMoves() {
    bool allOk = true;
    for (int m = 0; m < MOVE_COUNT; ++m) {
        Move mv = static_cast<Move>(m);
        Move inv = invertMove(mv);
        Cube c = Cube::solved();
        CubieCube cc = CubieCube::solved();
        c.applyMove(mv);
        c.applyMove(inv);
        cc.applyMove(mv);
        cc.applyMove(inv);
        if (!c.isSolved() || !cc.isSolved()) allOk = false;
    }
    const Move cwMoves[6] = {U, D, L, R, F, B};
    for (Move m : cwMoves) {
        Move dbl = static_cast<Move>(static_cast<int>(m) + 1);
        Cube c1 = Cube::solved();
        Cube c2 = Cube::solved();
        c1.applyMove(m);
        c1.applyMove(m);
        c2.applyMove(dbl);
        if (c1 != c2) allOk = false;
    }
    check(allOk, "All 18 moves invert properly and double turns equal two quarter turns");
}

void testGroupIdentities() {
    // (R U R' U') has order 6
    std::vector<Move> sexy = parseMoveSequence("R U R' U'");
    Cube c = Cube::solved();
    for (int i = 0; i < 6; ++i) c.applyMoves(sexy);
    check(c.isSolved(), "Sexy move (R U R' U')^6 returns to solved");

    // (R U) has order 105
    std::vector<Move> ru = parseMoveSequence("R U");
    c = Cube::solved();
    bool earlySolved = false;
    for (int i = 1; i <= 105; ++i) {
        c.applyMoves(ru);
        if (i < 105 && c.isSolved()) earlySolved = true;
    }
    check(!earlySolved && c.isSolved(), "Sequence (R U) has exact group order 105");
}

void testFaceletCubieRoundTripAndReversibility() {
    bool ok = true;
    for (int seed = 1; seed <= 10; ++seed) {
        std::vector<Move> scr = MoveGenerator::generateScramble(20, static_cast<uint32_t>(seed * 31));
        Cube c = Cube::solved();
        c.applyMoves(scr);

        CubieCube cc;
        std::string err;
        if (!CubieCube::fromCube(c, cc, err)) ok = false;
        if (!cc.isValid(err)) ok = false;
        if (cc.toCube() != c) ok = false;

        CubieCube cc2 = CubieCube::solved();
        cc2.applyMoves(scr);
        if (cc != cc2) ok = false;

        std::vector<Move> inv = invertMoveSequence(scr);
        c.applyMoves(inv);
        cc.applyMoves(inv);
        if (!c.isSolved() || !cc.isSolved()) ok = false;
    }
    check(ok, "Facelet<->Cubie conversion and scramble reversibility hold over 10 random 20-move scrambles");
}

void testCubeValidation() {
    std::string err;
    // 1. Single twisted corner
    CubieCube twisted = CubieCube::solved();
    twisted.co[0] = 1;
    check(!twisted.isValid(err), "Validation rejects single twisted corner");

    // 2. Single flipped edge
    CubieCube flipped = CubieCube::solved();
    flipped.eo[0] = 1;
    check(!flipped.isValid(err), "Validation rejects single flipped edge");

    // 3. Single corner swap (parity violation)
    CubieCube swapped = CubieCube::solved();
    std::swap(swapped.cp[0], swapped.cp[1]);
    check(!swapped.isValid(err), "Validation rejects illegal single corner swap (parity mismatch)");

    // 4. Bad facelet length
    Cube bad;
    check(!Cube::fromFaceletString("UUUUUU", bad, err), "Validation rejects non-54-char facelet string");

    // 5. Wrong color counts
    std::string badCounts = "UUUUUUUUUURRRRRRRRFFFFFFFFFDDDDDDDDDLLLLLLLLLBBBBBBBBB";
    check(!Cube::fromFaceletString(badCounts, bad, err), "Validation rejects invalid sticker color counts");
}

void testMoveTransitionTables() {
    bool ok = true;
    CubieCube cc = CubieCube::solved();
    std::vector<Move> scr = MoveGenerator::generateScramble(15, 777);
    cc.applyMoves(scr);

    uint16_t p = static_cast<uint16_t>(cc.cornerPermIndex());
    uint16_t o = cc.cornerOriIndex();
    for (int m = 0; m < MOVE_COUNT; ++m) {
        Move mv = static_cast<Move>(m);
        CubieCube next = cc;
        next.applyMove(mv);
        if (CubieCube::moveCornerPerm(p, mv) != next.cornerPermIndex()) ok = false;
        if (CubieCube::moveCornerOri(o, mv) != next.cornerOriIndex()) ok = false;
    }
    check(ok, "Corner permutation & orientation move transition tables match exact cubie multiplication");
}

void testEdgeAndCornerPDBIndexing() {
    CubieCube solved = CubieCube::solved();
    bool ok = true;
    // Check unrank(rank(p)) == p
    std::array<uint8_t, 8> permOut;
    for (uint32_t i = 0; i < 40320; i += 37) {
        CubieCube::unrankCornerPerm(i, permOut);
        CubieCube tmp;
        tmp.cp = permOut;
        if (tmp.cornerPermIndex() != i) ok = false;
    }
    std::array<uint8_t, 8> oriOut;
    for (uint16_t i = 0; i < 2187; ++i) {
        CubieCube::unrankCornerOri(i, oriOut);
        CubieCube tmp;
        tmp.co = oriOut;
        if (tmp.cornerOriIndex() != i) ok = false;
    }
    // Check edge slot/flip move tables match cubie multiplication
    CubieCube cc = solved;
    cc.applyMoves(parseMoveSequence("F R U' B' L2 D"));
    for (int m = 0; m < MOVE_COUNT; ++m) {
        Move mv = static_cast<Move>(m);
        CubieCube next = cc;
        next.applyMove(mv);
        for (int slot = 0; slot < 12; ++slot) {
            uint8_t piece = cc.ep[slot];
            uint8_t newSlot = CubieCube::moveEdgeSlot(mv, static_cast<uint8_t>(slot));
            uint8_t flip = CubieCube::moveEdgeFlip(mv, static_cast<uint8_t>(slot));
            if (next.ep[newSlot] != piece) ok = false;
            if (next.eo[newSlot] != (cc.eo[slot] ^ flip)) ok = false;
        }
    }
    check(ok, "Corner rank/unrank bijection and edge slot/flip transition tables are exact");
}

void testHeuristicAdmissibility(const Heuristic& h) {
    bool ok = true;
    for (int d = 0; d <= 6; ++d) {
        for (int t = 0; t < 10; ++t) {
            std::vector<Move> scr = MoveGenerator::generateScramble(d, static_cast<uint32_t>(500 + d * 19 + t));
            CubieCube cc = CubieCube::solved();
            cc.applyMoves(scr);
            if (h.estimate(cc) > d) ok = false;
            if (Heuristic::cubieLowerBound(cc) > d) ok = false;
        }
    }
    check(ok, "Heuristic (" + h.modeName() + ") and fallback lower bound are admissible (h(s) <= d)");
}

void testAllSolversShallow(const Heuristic& h) {
    std::vector<std::string> cases = {
        "R",
        "U R",
        "F R' U",
        "R U R' U'",
        "F2 L' B D"
    };
    bool ok = true;
    for (const auto& scrStr : cases) {
        std::vector<Move> scr = parseMoveSequence(scrStr);
        CubieCube start = CubieCube::solved();
        start.applyMoves(scr);

        SolveOptions opts;
        opts.maxDepth = 7;
        opts.timeoutMs = 5000.0;
        opts.maxNodes = 2000000;

        for (AlgorithmType a : {AlgorithmType::BFS, AlgorithmType::DFS, AlgorithmType::IDDFS, AlgorithmType::IDAStar}) {
            SolveOptions caseOpts = opts;
            if (a == AlgorithmType::DFS) {
                caseOpts.maxDepth = static_cast<int>(scr.size());
                caseOpts.maxNodes = 5000000;
            }
            auto solver = Solver::create(a, h);
            SolveResult res = solver->solve(start, caseOpts);
            if (!res.solved || !res.verified || !Solver::verifySolution(start, res.solution)) {
                std::cout << "  Solver " << algorithmToString(a) << " failed on: " << scrStr << " (" << res.errorMessage << ")\n";
                ok = false;
            }
            if (a != AlgorithmType::DFS && res.solution.size() > scr.size()) {
                std::cout << "  Optimal solver " << algorithmToString(a)
                          << " returned suboptimal length " << res.solution.size()
                          << " > " << scr.size() << "\n";
                ok = false;
            }
        }
    }
    check(ok, "BFS, DFS, IDDFS, and IDA* solve and verify all shallow test cases (optimal where guaranteed)");
}

void testIDAStarDeeper(const Heuristic& h) {
    int maxDepth = h.hasFullKorfPDB() ? 11 : 7;
    bool ok = true;
    for (int d = 6; d <= maxDepth; ++d) {
        std::vector<Move> scr = MoveGenerator::generateScramble(d, static_cast<uint32_t>(9000 + d * 41));
        CubieCube start = CubieCube::solved();
        start.applyMoves(scr);
        SolveOptions opts;
        opts.maxDepth = d + 1;
        opts.timeoutMs = 15000.0;
        opts.maxNodes = 30000000;
        auto solver = Solver::create(AlgorithmType::IDAStar, h);
        SolveResult res = solver->solve(start, opts);
        if (!res.solved || !res.verified || res.solution.size() > scr.size()) {
            std::cout << "  IDA* failed at depth " << d << " (" << res.errorMessage << ")\n";
            ok = false;
        }
    }
    check(ok, "IDA* solves and verifies random scrambles up to depth " + std::to_string(maxDepth));
}
} // namespace

int main() {
    std::cout << "=== Rubik's Cube Solver Unit Test Suite ===\n";
    CubieCube::initTables();

    testSolvedInit();
    testFaceRotationsOrder4();
    testInversesAndDoubleMoves();
    testGroupIdentities();
    testFaceletCubieRoundTripAndReversibility();
    testCubeValidation();
    testMoveTransitionTables();
    testEdgeAndCornerPDBIndexing();

    Heuristic h;
    std::string report;
    h.loadDatabases("backend/data", report);
    std::cout << "[INFO] Loaded heuristic mode: " << h.modeName() << " (" << report << ")\n";

    testHeuristicAdmissibility(h);
    testAllSolversShallow(h);
    testIDAStarDeeper(h);

    std::cout << "\nResults: " << testsPassed << " passed, " << testsFailed << " failed.\n";
    return testsFailed == 0 ? 0 : 1;
}
