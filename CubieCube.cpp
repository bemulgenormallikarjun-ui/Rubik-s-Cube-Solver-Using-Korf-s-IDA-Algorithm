#include "CubieCube.h"

#include <cstring>

namespace rubiks {

namespace {
constexpr uint32_t FACT8[8] = {1, 1, 2, 6, 24, 120, 720, 5040};
constexpr uint32_t CORNER_PERM_COUNT = 40320;
constexpr uint32_t CORNER_ORI_COUNT  = 2187;

inline int popcount16(uint32_t x) {
#if defined(__GNUC__) || defined(__clang__)
    return __builtin_popcount(x);
#else
    int c = 0;
    while (x) {
        x &= (x - 1);
        ++c;
    }
    return c;
#endif
}
} // namespace

// Corner order: 0:URF, 1:UFL, 2:ULB, 3:UBR, 4:DFR, 5:DLF, 6:DBL, 7:DRB
const int CubieCube::CORNER_FACELET[NUM_CORNERS][3] = {
    { 8,  9, 20}, // URF: U8, R0, F2
    { 6, 18, 38}, // UFL: U6, F0, L2
    { 0, 36, 47}, // ULB: U0, L0, B2
    { 2, 45, 11}, // UBR: U2, B0, R2
    {29, 26, 15}, // DFR: D2, F8, R6
    {27, 44, 24}, // DLF: D0, L8, F6
    {33, 53, 42}, // DBL: D6, B8, L6
    {35, 17, 51}  // DRB: D8, R8, B6
};

const uint8_t CubieCube::CORNER_COLOR[NUM_CORNERS][3] = {
    {FACE_U, FACE_R, FACE_F},
    {FACE_U, FACE_F, FACE_L},
    {FACE_U, FACE_L, FACE_B},
    {FACE_U, FACE_B, FACE_R},
    {FACE_D, FACE_F, FACE_R},
    {FACE_D, FACE_L, FACE_F},
    {FACE_D, FACE_B, FACE_L},
    {FACE_D, FACE_R, FACE_B}
};

// Edge order: 0:UR, 1:UF, 2:UL, 3:UB, 4:DR, 5:DF, 6:DL, 7:DB, 8:FR, 9:FL, 10:BL, 11:BR
const int CubieCube::EDGE_FACELET[NUM_EDGES][2] = {
    { 5, 10}, // UR: U5, R1
    { 7, 19}, // UF: U7, F1
    { 3, 37}, // UL: U3, L1
    { 1, 46}, // UB: U1, B1
    {32, 16}, // DR: D5, R7
    {28, 25}, // DF: D1, F7
    {30, 43}, // DL: D3, L7
    {34, 52}, // DB: D7, B7
    {23, 12}, // FR: F5, R3
    {21, 41}, // FL: F3, L5
    {50, 39}, // BL: B5, L3
    {48, 14}  // BR: B3, R5
};

const uint8_t CubieCube::EDGE_COLOR[NUM_EDGES][2] = {
    {FACE_U, FACE_R},
    {FACE_U, FACE_F},
    {FACE_U, FACE_L},
    {FACE_U, FACE_B},
    {FACE_D, FACE_R},
    {FACE_D, FACE_F},
    {FACE_D, FACE_L},
    {FACE_D, FACE_B},
    {FACE_F, FACE_R},
    {FACE_F, FACE_L},
    {FACE_B, FACE_L},
    {FACE_B, FACE_R}
};

bool CubieCube::tablesInitialized_ = false;
std::array<CubieCube, MOVE_COUNT> CubieCube::moveCubies_;
std::vector<uint16_t> CubieCube::cornerPermMoveTable_;
std::vector<uint16_t> CubieCube::cornerOriMoveTable_;
uint8_t CubieCube::edgeSlotMove_[MOVE_COUNT][CubieCube::NUM_EDGES];
uint8_t CubieCube::edgeFlipMove_[MOVE_COUNT][CubieCube::NUM_EDGES];

CubieCube::CubieCube() {
    for (uint8_t i = 0; i < NUM_CORNERS; ++i) {
        cp[i] = i;
        co[i] = 0;
    }
    for (uint8_t i = 0; i < NUM_EDGES; ++i) {
        ep[i] = i;
        eo[i] = 0;
    }
}

CubieCube CubieCube::solved() {
    return CubieCube();
}

bool CubieCube::fromCube(const Cube& cube, CubieCube& out, std::string& error) {
    if (!cube.hasValidStickerCounts()) {
        error = "Invalid sticker counts or center colors";
        return false;
    }

    CubieCube cc;
    const auto& f = cube.facelets();

    // Decode corners
    for (int i = 0; i < NUM_CORNERS; ++i) {
        uint8_t c0 = f[CORNER_FACELET[i][0]];
        uint8_t c1 = f[CORNER_FACELET[i][1]];
        uint8_t c2 = f[CORNER_FACELET[i][2]];

        int ori = -1;
        if (c0 == FACE_U || c0 == FACE_D) ori = 0;
        else if (c1 == FACE_U || c1 == FACE_D) ori = 1;
        else if (c2 == FACE_U || c2 == FACE_D) ori = 2;
        if (ori < 0) {
            error = "Invalid corner at slot " + std::to_string(i) + ": missing U/D sticker";
            return false;
        }

        uint8_t col0 = f[CORNER_FACELET[i][ori]];
        uint8_t col1 = f[CORNER_FACELET[i][(ori + 1) % 3]];
        uint8_t col2 = f[CORNER_FACELET[i][(ori + 2) % 3]];

        bool matched = false;
        for (int j = 0; j < NUM_CORNERS; ++j) {
            if (col0 == CORNER_COLOR[j][0] && col1 == CORNER_COLOR[j][1] && col2 == CORNER_COLOR[j][2]) {
                cc.cp[i] = static_cast<uint8_t>(j);
                cc.co[i] = static_cast<uint8_t>(ori);
                matched = true;
                break;
            }
        }
        if (!matched) {
            error = "Invalid or mirrored corner piece at slot " + std::to_string(i);
            return false;
        }
    }

    // Decode edges
    for (int i = 0; i < NUM_EDGES; ++i) {
        uint8_t c0 = f[EDGE_FACELET[i][0]];
        uint8_t c1 = f[EDGE_FACELET[i][1]];
        bool matched = false;
        for (int j = 0; j < NUM_EDGES; ++j) {
            if (c0 == EDGE_COLOR[j][0] && c1 == EDGE_COLOR[j][1]) {
                cc.ep[i] = static_cast<uint8_t>(j);
                cc.eo[i] = 0;
                matched = true;
                break;
            }
            if (c0 == EDGE_COLOR[j][1] && c1 == EDGE_COLOR[j][0]) {
                cc.ep[i] = static_cast<uint8_t>(j);
                cc.eo[i] = 1;
                matched = true;
                break;
            }
        }
        if (!matched) {
            error = "Invalid edge piece at slot " + std::to_string(i);
            return false;
        }
    }

    if (!cc.isValid(error)) {
        return false;
    }
    out = cc;
    return true;
}

Cube CubieCube::toCube() const {
    Cube cube = Cube::solved();
    for (int i = 0; i < NUM_CORNERS; ++i) {
        uint8_t piece = cp[i];
        uint8_t ori = co[i];
        for (int k = 0; k < 3; ++k) {
            cube.set(CORNER_FACELET[i][(k + ori) % 3], CORNER_COLOR[piece][k]);
        }
    }
    for (int i = 0; i < NUM_EDGES; ++i) {
        uint8_t piece = ep[i];
        uint8_t ori = eo[i];
        for (int k = 0; k < 2; ++k) {
            cube.set(EDGE_FACELET[i][(k + ori) % 2], EDGE_COLOR[piece][k]);
        }
    }
    return cube;
}

CubieCube CubieCube::multiply(const CubieCube& other) const {
    CubieCube res;
    for (int i = 0; i < NUM_CORNERS; ++i) {
        res.cp[i] = cp[other.cp[i]];
        res.co[i] = static_cast<uint8_t>((co[other.cp[i]] + other.co[i]) % 3);
    }
    for (int i = 0; i < NUM_EDGES; ++i) {
        res.ep[i] = ep[other.ep[i]];
        res.eo[i] = static_cast<uint8_t>((eo[other.ep[i]] + other.eo[i]) & 1);
    }
    return res;
}

void CubieCube::applyMove(Move m) {
    if (!tablesInitialized_) initTables();
    if (m >= MOVE_COUNT) return;
    *this = multiply(moveCubies_[m]);
}

void CubieCube::applyMoves(const std::vector<Move>& moves) {
    if (!tablesInitialized_) initTables();
    for (Move m : moves) {
        *this = multiply(moveCubies_[m]);
    }
}

bool CubieCube::isSolved() const {
    for (uint8_t i = 0; i < NUM_CORNERS; ++i) {
        if (cp[i] != i || co[i] != 0) return false;
    }
    for (uint8_t i = 0; i < NUM_EDGES; ++i) {
        if (ep[i] != i || eo[i] != 0) return false;
    }
    return true;
}

int CubieCube::cornerParity() const {
    int inv = 0;
    for (int i = 0; i < NUM_CORNERS; ++i) {
        for (int j = i + 1; j < NUM_CORNERS; ++j) {
            if (cp[i] > cp[j]) inv ^= 1;
        }
    }
    return inv;
}

int CubieCube::edgeParity() const {
    int inv = 0;
    for (int i = 0; i < NUM_EDGES; ++i) {
        for (int j = i + 1; j < NUM_EDGES; ++j) {
            if (ep[i] > ep[j]) inv ^= 1;
        }
    }
    return inv;
}

bool CubieCube::isValid(std::string& error) const {
    bool cSeen[NUM_CORNERS] = {false};
    int cOriSum = 0;
    for (int i = 0; i < NUM_CORNERS; ++i) {
        if (cp[i] >= NUM_CORNERS || cSeen[cp[i]]) {
            error = "Duplicate or out-of-range corner piece";
            return false;
        }
        cSeen[cp[i]] = true;
        if (co[i] >= 3) {
            error = "Invalid corner orientation value";
            return false;
        }
        cOriSum += co[i];
    }
    if (cOriSum % 3 != 0) {
        error = "Unsolvable cube: corner twist parity violation (sum mod 3 != 0)";
        return false;
    }

    bool eSeen[NUM_EDGES] = {false};
    int eOriSum = 0;
    for (int i = 0; i < NUM_EDGES; ++i) {
        if (ep[i] >= NUM_EDGES || eSeen[ep[i]]) {
            error = "Duplicate or out-of-range edge piece";
            return false;
        }
        eSeen[ep[i]] = true;
        if (eo[i] >= 2) {
            error = "Invalid edge orientation value";
            return false;
        }
        eOriSum += eo[i];
    }
    if (eOriSum % 2 != 0) {
        error = "Unsolvable cube: edge flip parity violation (sum mod 2 != 0)";
        return false;
    }

    if (cornerParity() != edgeParity()) {
        error = "Unsolvable cube: corner and edge permutation parities do not match";
        return false;
    }

    return true;
}

uint32_t CubieCube::cornerPermIndex() const {
    uint32_t rank = 0;
    uint32_t used = 0;
    for (int i = 0; i < NUM_CORNERS; ++i) {
        uint8_t val = cp[i];
        int smaller = val - popcount16(used & ((1u << val) - 1u));
        rank += static_cast<uint32_t>(smaller) * FACT8[NUM_CORNERS - 1 - i];
        used |= (1u << val);
    }
    return rank;
}

uint16_t CubieCube::cornerOriIndex() const {
    uint16_t idx = 0;
    for (int i = 0; i < NUM_CORNERS - 1; ++i) {
        idx = static_cast<uint16_t>(idx * 3 + co[i]);
    }
    return idx;
}

uint32_t CubieCube::cornerPDBIndex() const {
    return cornerPermIndex() * CORNER_ORI_COUNT + cornerOriIndex();
}

uint32_t CubieCube::edgeGroupPDBIndex(int groupIndex) const {
    const uint8_t base = static_cast<uint8_t>(groupIndex == 0 ? 0 : 6);
    uint8_t pos[6];
    uint8_t oriBits = 0;

    for (uint8_t slot = 0; slot < NUM_EDGES; ++slot) {
        uint8_t piece = ep[slot];
        if (piece >= base && piece < base + 6) {
            int k = piece - base;
            pos[k] = slot;
            oriBits |= static_cast<uint8_t>(eo[slot] << k);
        }
    }

    uint32_t rank = 0;
    uint32_t used = 0;
    for (int i = 0; i < 6; ++i) {
        uint8_t p = pos[i];
        uint32_t smaller = p - static_cast<uint32_t>(popcount16(used & ((1u << p) - 1u)));
        rank = rank * static_cast<uint32_t>(12 - i) + smaller;
        used |= (1u << p);
    }
    return (rank << 6) | oriBits;
}

void CubieCube::unrankCornerPerm(uint32_t index, std::array<uint8_t, NUM_CORNERS>& outPerm) {
    uint8_t available[NUM_CORNERS] = {0, 1, 2, 3, 4, 5, 6, 7};
    int availCount = NUM_CORNERS;
    for (int i = 0; i < NUM_CORNERS; ++i) {
        uint32_t f = FACT8[NUM_CORNERS - 1 - i];
        uint32_t d = index / f;
        index %= f;
        outPerm[i] = available[d];
        for (int j = static_cast<int>(d); j < availCount - 1; ++j) {
            available[j] = available[j + 1];
        }
        --availCount;
    }
}

void CubieCube::unrankCornerOri(uint16_t index, std::array<uint8_t, NUM_CORNERS>& outOri) {
    int sum = 0;
    for (int i = NUM_CORNERS - 2; i >= 0; --i) {
        outOri[i] = static_cast<uint8_t>(index % 3);
        sum += outOri[i];
        index = static_cast<uint16_t>(index / 3);
    }
    outOri[NUM_CORNERS - 1] = static_cast<uint8_t>((3 - (sum % 3)) % 3);
}

bool CubieCube::operator==(const CubieCube& other) const {
    return cp == other.cp && co == other.co && ep == other.ep && eo == other.eo;
}

bool CubieCube::CompactKey::operator==(const CompactKey& other) const {
    return std::memcmp(data, other.data, sizeof(data)) == 0;
}

size_t CubieCube::CompactKeyHash::operator()(const CompactKey& k) const {
    // FNV-1a 64-bit (works cleanly on 32-bit and 64-bit)
    uint64_t h = 14695981039346656037ULL;
    for (int i = 0; i < 20; ++i) {
        h ^= k.data[i];
        h *= 1099511628211ULL;
    }
    return static_cast<size_t>(h ^ (h >> 32));
}

CubieCube::CompactKey CubieCube::compactKey() const {
    CompactKey k;
    for (int i = 0; i < NUM_CORNERS; ++i) {
        k.data[i] = static_cast<uint8_t>((cp[i] << 2) | co[i]);
    }
    for (int i = 0; i < NUM_EDGES; ++i) {
        k.data[NUM_CORNERS + i] = static_cast<uint8_t>((ep[i] << 1) | eo[i]);
    }
    return k;
}

const CubieCube& CubieCube::moveCubie(Move m) {
    if (!tablesInitialized_) initTables();
    return moveCubies_[m];
}

uint16_t CubieCube::moveCornerPerm(uint16_t permIdx, Move m) {
    return cornerPermMoveTable_[static_cast<size_t>(permIdx) * MOVE_COUNT + m];
}

uint16_t CubieCube::moveCornerOri(uint16_t oriIdx, Move m) {
    return cornerOriMoveTable_[static_cast<size_t>(oriIdx) * MOVE_COUNT + m];
}

uint8_t CubieCube::moveEdgeSlot(Move m, uint8_t slot) {
    return edgeSlotMove_[m][slot];
}

uint8_t CubieCube::moveEdgeFlip(Move m, uint8_t slot) {
    return edgeFlipMove_[m][slot];
}

void CubieCube::initTables() {
    if (tablesInitialized_) return;

    // 1. Derive all 18 move cubies directly from the facelet Cube engine
    //    so both representations are guaranteed 100% consistent.
    for (int m = 0; m < MOVE_COUNT; ++m) {
        Cube c = Cube::solved();
        c.applyMove(static_cast<Move>(m));
        std::string err;
        CubieCube cc;
        fromCube(c, cc, err);
        moveCubies_[m] = cc;

        // Edge inverse slot mapping:
        // After multiplying state * moveCubie[m]:
        //   new.ep[dst] = old.ep[src] where src = moveCubie[m].ep[dst]
        //   new.eo[dst] = old.eo[src] ^ moveCubie[m].eo[dst]
        // So an edge sitting at slot `src` moves to slot `dst` and flips by `moveCubie[m].eo[dst]`.
        for (int dst = 0; dst < NUM_EDGES; ++dst) {
            uint8_t src = cc.ep[dst];
            edgeSlotMove_[m][src] = static_cast<uint8_t>(dst);
            edgeFlipMove_[m][src] = cc.eo[dst];
        }
    }

    // 2. Corner permutation coordinate transition table (40320 * 18)
    cornerPermMoveTable_.assign(CORNER_PERM_COUNT * MOVE_COUNT, 0);
    CubieCube base;
    for (uint32_t p = 0; p < CORNER_PERM_COUNT; ++p) {
        unrankCornerPerm(p, base.cp);
        base.co.fill(0);
        for (int m = 0; m < MOVE_COUNT; ++m) {
            const auto& mc = moveCubies_[m];
            CubieCube next;
            for (int i = 0; i < NUM_CORNERS; ++i) {
                next.cp[i] = base.cp[mc.cp[i]];
            }
            cornerPermMoveTable_[p * MOVE_COUNT + m] = static_cast<uint16_t>(next.cornerPermIndex());
        }
    }

    // 3. Corner orientation coordinate transition table (2187 * 18)
    cornerOriMoveTable_.assign(CORNER_ORI_COUNT * MOVE_COUNT, 0);
    for (uint16_t o = 0; o < CORNER_ORI_COUNT; ++o) {
        unrankCornerOri(o, base.co);
        for (int m = 0; m < MOVE_COUNT; ++m) {
            const auto& mc = moveCubies_[m];
            uint16_t idx = 0;
            for (int i = 0; i < NUM_CORNERS - 1; ++i) {
                uint8_t no = static_cast<uint8_t>((base.co[mc.cp[i]] + mc.co[i]) % 3);
                idx = static_cast<uint16_t>(idx * 3 + no);
            }
            cornerOriMoveTable_[static_cast<size_t>(o) * MOVE_COUNT + m] = idx;
        }
    }

    tablesInitialized_ = true;
}

} // namespace rubiks
