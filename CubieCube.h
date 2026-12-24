#pragma once

#include "Cube.h"
#include <array>
#include <cstdint>
#include <string>

namespace rubiks {

// Corner order (Kociemba convention):
// 0: URF, 1: UFL, 2: ULB, 3: UBR, 4: DFR, 5: DLF, 6: DBL, 7: DRB
// Edge order (Kociemba convention):
// 0: UR, 1: UF, 2: UL, 3: UB, 4: DR, 5: DF, 6: DL, 7: DB, 8: FR, 9: FL, 10: BL, 11: BR

class CubieCube {
public:
    static constexpr int NUM_CORNERS = 8;
    static constexpr int NUM_EDGES   = 12;

    std::array<uint8_t, NUM_CORNERS> cp; // corner permutation: cubie at slot i
    std::array<uint8_t, NUM_CORNERS> co; // corner orientation (0, 1, 2)
    std::array<uint8_t, NUM_EDGES>   ep; // edge permutation: cubie at slot i
    std::array<uint8_t, NUM_EDGES>   eo; // edge orientation (0, 1)

    CubieCube();
    static CubieCube solved();

    // Exact conversion between facelet (54 stickers) and cubie representations
    static bool fromCube(const Cube& cube, CubieCube& out, std::string& error);
    Cube toCube() const;

    // Group multiplication: this = this * other (applies other after this)
    CubieCube multiply(const CubieCube& other) const;

    // Fast move application using precomputed move tables
    void applyMove(Move m);
    void applyMoves(const std::vector<Move>& moves);

    bool isSolved() const;
    bool isValid(std::string& error) const;

    int cornerParity() const;
    int edgeParity() const;

    // Indexing functions for Pattern Databases & compact encoding
    uint32_t cornerPermIndex() const;   // 0 .. 40,319 (8!)
    uint16_t cornerOriIndex() const;    // 0 .. 2,186  (3^7)
    uint32_t cornerPDBIndex() const;    // 0 .. 88,179,839 (8! * 3^7)

    // 6-edge partial permutation + orientation index for Korf edge PDBs
    // groupIndex = 0: edges {0,1,2,3,4,5}  (UR,UF,UL,UB,DR,DF)
    // groupIndex = 1: edges {6,7,8,9,10,11} (DL,DB,FR,FL,BL,BR)
    uint32_t edgeGroupPDBIndex(int groupIndex) const; // 0 .. 42,577,919 (P(12,6) * 2^6)

    // Full state equality & hashing (for BFS / visited sets)
    bool operator==(const CubieCube& other) const;
    bool operator!=(const CubieCube& other) const { return !(*this == other); }

    // Fixed 20-byte canonical key for unordered_set/map in BFS/DFS
    struct CompactKey {
        uint8_t data[20];
        bool operator==(const CompactKey& other) const;
    };
    struct CompactKeyHash {
        size_t operator()(const CompactKey& k) const;
    };
    CompactKey compactKey() const;

    // Precomputed move cubies and coordinate transition tables
    static const CubieCube& moveCubie(Move m);
    static void initTables();

    static uint16_t moveCornerPerm(uint16_t permIdx, Move m);
    static uint16_t moveCornerOri(uint16_t oriIdx, Move m);

    // Maps edge slot s -> new slot after move m, and whether edge flips
    static uint8_t moveEdgeSlot(Move m, uint8_t slot);
    static uint8_t moveEdgeFlip(Move m, uint8_t slot);

    static void unrankCornerPerm(uint32_t index, std::array<uint8_t, NUM_CORNERS>& outPerm);
    static void unrankCornerOri(uint16_t index, std::array<uint8_t, NUM_CORNERS>& outOri);

    // Public lookup tables for facelet <-> cubie mapping
    static const int CORNER_FACELET[NUM_CORNERS][3];
    static const int EDGE_FACELET[NUM_EDGES][2];
    static const uint8_t CORNER_COLOR[NUM_CORNERS][3];
    static const uint8_t EDGE_COLOR[NUM_EDGES][2];

private:
    static bool tablesInitialized_;
    static std::array<CubieCube, MOVE_COUNT> moveCubies_;
    static std::vector<uint16_t> cornerPermMoveTable_; // 40320 * 18
    static std::vector<uint16_t> cornerOriMoveTable_;  // 2187 * 18
    static uint8_t edgeSlotMove_[MOVE_COUNT][NUM_EDGES];
    static uint8_t edgeFlipMove_[MOVE_COUNT][NUM_EDGES];
};

} // namespace rubiks
