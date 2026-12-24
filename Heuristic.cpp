#include "Heuristic.h"

#include <algorithm>
#include <cstdlib>
#include <sstream>

namespace rubiks {

namespace {
// 3D grid positions (x, y, z) in {-1, 0, +1}^3 for each corner/edge slot
const int CORNER_POS[8][3] = {
    { 1,  1,  1}, // URF
    {-1,  1,  1}, // UFL
    {-1,  1, -1}, // ULB
    { 1,  1, -1}, // UBR
    { 1, -1,  1}, // DFR
    {-1, -1,  1}, // DLF
    {-1, -1, -1}, // DBL
    { 1, -1, -1}  // DRB
};

const int EDGE_POS[12][3] = {
    { 1,  1,  0}, // UR
    { 0,  1,  1}, // UF
    {-1,  1,  0}, // UL
    { 0,  1, -1}, // UB
    { 1, -1,  0}, // DR
    { 0, -1,  1}, // DF
    {-1, -1,  0}, // DL
    { 0, -1, -1}, // DB
    { 1,  0,  1}, // FR
    {-1,  0,  1}, // FL
    {-1,  0, -1}, // BL
    { 1,  0, -1}  // BR
};

std::string joinPath(const std::string& dir, const std::string& file) {
    if (dir.empty()) return file;
    char back = dir.back();
    if (back == '/' || back == '\\') return dir + file;
    return dir + "/" + file;
}
} // namespace

Heuristic::Heuristic()
    : cornerPDB_(PDBKind::Corner8),
      edge1PDB_(PDBKind::Edge6Grp1),
      edge2PDB_(PDBKind::Edge6Grp2) {}

int Heuristic::loadDatabases(const std::string& dataDir, std::string& report) {
    std::ostringstream oss;
    int loaded = 0;
    std::string err;

    if (cornerPDB_.loadFromFile(joinPath(dataDir, "corner.pdb"), err)) {
        ++loaded;
        oss << "corner.pdb(ok) ";
    } else {
        oss << "corner.pdb(missing) ";
    }

    if (edge1PDB_.loadFromFile(joinPath(dataDir, "edge1.pdb"), err)) {
        ++loaded;
        oss << "edge1.pdb(ok) ";
    } else {
        oss << "edge1.pdb(missing) ";
    }

    if (edge2PDB_.loadFromFile(joinPath(dataDir, "edge2.pdb"), err)) {
        ++loaded;
        oss << "edge2.pdb(ok)";
    } else {
        oss << "edge2.pdb(missing)";
    }

    report = oss.str();
    return loaded;
}

bool Heuristic::buildAndSaveDatabases(const std::string& dataDir, bool force, bool verbose, std::string& error) {
    auto ensure = [&](PatternDatabase& pdb, const std::string& filename) -> bool {
        const std::string fullPath = joinPath(dataDir, filename);
        if (!force) {
            std::string loadErr;
            if (pdb.loadFromFile(fullPath, loadErr)) {
                return true;
            }
        }
        if (!pdb.generate(verbose)) {
            error = std::string("Generation failed for ") + pdb.name();
            return false;
        }
        if (!pdb.saveToFile(fullPath, error)) {
            return false;
        }
        return true;
    };

    if (!ensure(cornerPDB_, "corner.pdb")) return false;
    if (!ensure(edge1PDB_,  "edge1.pdb"))  return false;
    if (!ensure(edge2PDB_,  "edge2.pdb"))  return false;
    return true;
}

int Heuristic::cubieLowerBound(const CubieCube& cube) {
    // 1. Half-turn corner Manhattan lower bound:
    //    Any single face turn can move a corner at most 2 Manhattan steps (actually wait:
    //    a 180-deg turn moves a corner diagonally across a face, changing 2 coords by 2 each = L1 distance 4!).
    //    So max L1 change per corner per HTM move is 4; across 4 moved corners, total L1 change <= 16.
    //    Wait: even tighter admissible bound is simply count of misplaced corners/edges divided by 4!
    int misplacedCorners = 0;
    int cornerMaxTurns = 0;
    for (int i = 0; i < CubieCube::NUM_CORNERS; ++i) {
        if (cube.cp[i] != i || cube.co[i] != 0) {
            ++misplacedCorners;
        }
        int dx = (CORNER_POS[i][0] != CORNER_POS[cube.cp[i]][0]) ? 1 : 0;
        int dy = (CORNER_POS[i][1] != CORNER_POS[cube.cp[i]][1]) ? 1 : 0;
        int dz = (CORNER_POS[i][2] != CORNER_POS[cube.cp[i]][2]) ? 1 : 0;
        // Wait: in HTM, flipping all 3 coords needs at least 2 moves; flipping 1 or 2 needs at least 1 move.
        // Sum of (dx+dy+dz) can drop by at most 8 per single HTM turn (4 corners * 2 coords on same face).
        cornerMaxTurns += (dx + dy + dz);
    }

    int misplacedEdges = 0;
    int edgeDistSum = 0;
    for (int i = 0; i < CubieCube::NUM_EDGES; ++i) {
        if (cube.ep[i] != i || cube.eo[i] != 0) {
            ++misplacedEdges;
        }
        int dx = std::abs(EDGE_POS[i][0] - EDGE_POS[cube.ep[i]][0]);
        int dy = std::abs(EDGE_POS[i][1] - EDGE_POS[cube.ep[i]][1]);
        int dz = std::abs(EDGE_POS[i][2] - EDGE_POS[cube.ep[i]][2]);
        edgeDistSum += (dx + dy + dz);
    }

    int hC = (misplacedCorners + 3) / 4; // Each move affects exactly 4 corners
    int hE = (misplacedEdges + 3) / 4;   // Each move affects exactly 4 edges
    int hCM = (cornerMaxTurns + 7) / 8;  // Each move changes at most 2 coords on each of 4 corners = 8
    int hEM = (edgeDistSum + 15) / 16;   // Wait: a 180° move flips 2 coords by 2 each = 4 per edge * 4 edges = 16!

    return std::max(std::max(hC, hE), std::max(hCM, hEM));
}

int Heuristic::estimate(const CubieCube& cube) const {
    if (cube.isSolved()) return 0;

    int h = 0;
    if (cornerPDB_.isLoaded()) {
        h = std::max(h, static_cast<int>(cornerPDB_.lookup(cube)));
    }
    if (edge1PDB_.isLoaded()) {
        h = std::max(h, static_cast<int>(edge1PDB_.lookup(cube)));
    }
    if (edge2PDB_.isLoaded()) {
        h = std::max(h, static_cast<int>(edge2PDB_.lookup(cube)));
    }
    if (h == 0) {
        h = cubieLowerBound(cube);
    }
    return h;
}

std::string Heuristic::modeName() const {
    if (hasFullKorfPDB()) return "korf-3pdb";
    if (cornerPDB_.isLoaded() && (edge1PDB_.isLoaded() || edge2PDB_.isLoaded())) return "partial-korf-pdb";
    if (cornerPDB_.isLoaded()) return "corner-pdb";
    if (edge1PDB_.isLoaded() || edge2PDB_.isLoaded()) return "edge-pdb";
    return "admissible-fallback";
}

size_t Heuristic::totalMemoryBytes() const {
    return cornerPDB_.memoryBytes() + edge1PDB_.memoryBytes() + edge2PDB_.memoryBytes();
}

} // namespace rubiks
