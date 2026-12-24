#pragma once

#include "CubieCube.h"
#include "PatternDatabase.h"
#include <cstdint>
#include <string>

namespace rubiks {

// Combined admissible heuristic using Korf's Pattern Databases:
//   h(s) = max(h_corner8(s), h_edge6_grp1(s), h_edge6_grp2(s), h_fallback(s))
// Because every term is a true lower bound on the number of HTM moves needed to solve
// the cube, taking their maximum preserves both admissibility and consistency.
class Heuristic {
public:
    Heuristic();

    // Loads corner.pdb, edge1.pdb, edge2.pdb from `dataDir` if present.
    // Returns number of PDBs successfully loaded (0..3).
    int loadDatabases(const std::string& dataDir, std::string& report);

    // Generates and saves any missing (or all, if force=true) PDB files into `dataDir`.
    bool buildAndSaveDatabases(const std::string& dataDir, bool force, bool verbose, std::string& error);

    int estimate(const CubieCube& cube) const;

    bool hasFullKorfPDB() const {
        return cornerPDB_.isLoaded() && edge1PDB_.isLoaded() && edge2PDB_.isLoaded();
    }
    bool hasCornerPDB() const { return cornerPDB_.isLoaded(); }
    bool hasEdge1PDB()  const { return edge1PDB_.isLoaded(); }
    bool hasEdge2PDB()  const { return edge2PDB_.isLoaded(); }

    const PatternDatabase& cornerPDB() const { return cornerPDB_; }
    const PatternDatabase& edge1PDB()  const { return edge1PDB_; }
    const PatternDatabase& edge2PDB()  const { return edge2PDB_; }

    std::string modeName() const;
    size_t totalMemoryBytes() const;

    // Admissible zero-memory fallback lower bound when PDBs are absent
    static int cubieLowerBound(const CubieCube& cube);

private:
    PatternDatabase cornerPDB_;
    PatternDatabase edge1PDB_;
    PatternDatabase edge2PDB_;
};

} // namespace rubiks
