#include "PatternDatabase.h"

#include <chrono>
#include <cstring>
#include <fstream>
#include <iostream>

namespace rubiks {

namespace {
constexpr uint32_t PDB_MAGIC   = 0x42445052u; // "RPDB"
constexpr uint32_t PDB_VERSION = 1u;
constexpr uint32_t CORNER_PERM_COUNT = 40320u;
constexpr uint32_t CORNER_ORI_COUNT  = 2187u;
constexpr uint32_t EDGE6_PERM_COUNT  = 665280u;
constexpr uint32_t EDGE6_ORI_COUNT   = 64u;

struct PDBHeader {
    uint32_t magic;
    uint32_t version;
    uint32_t kind;
    uint32_t entryCount;
    uint32_t maxDepth;
    uint32_t reserved;
    uint64_t byteSize;
    uint64_t checksum;
};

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

inline uint32_t rankEdge6Pos(const uint8_t pos[6]) {
    uint32_t rank = 0;
    uint32_t used = 0;
    for (int i = 0; i < 6; ++i) {
        uint8_t p = pos[i];
        uint32_t smaller = p - static_cast<uint32_t>(popcount16(used & ((1u << p) - 1u)));
        rank = rank * static_cast<uint32_t>(12 - i) + smaller;
        used |= (1u << p);
    }
    return rank;
}

inline void unrankEdge6Pos(uint32_t rank, uint8_t outPos[6]) {
    uint8_t digits[6];
    for (int i = 5; i >= 0; --i) {
        uint32_t base = static_cast<uint32_t>(12 - i);
        digits[i] = static_cast<uint8_t>(rank % base);
        rank /= base;
    }
    uint8_t avail[12] = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11};
    int availCount = 12;
    for (int i = 0; i < 6; ++i) {
        uint8_t d = digits[i];
        outPos[i] = avail[d];
        for (int j = d; j < availCount - 1; ++j) {
            avail[j] = avail[j + 1];
        }
        --availCount;
    }
}
} // namespace

NibbleArray::NibbleArray() : size_(0) {}

NibbleArray::NibbleArray(size_t size, uint8_t initValue) : size_(0) {
    reset(size, initValue);
}

void NibbleArray::reset(size_t size, uint8_t initValue) {
    size_ = size;
    uint8_t packed = static_cast<uint8_t>(((initValue & 0x0F) << 4) | (initValue & 0x0F));
    data_.assign((size + 1) >> 1, packed);
}

void NibbleArray::clear() {
    size_ = 0;
    std::vector<uint8_t>().swap(data_);
}

PatternDatabase::PatternDatabase(PDBKind kind)
    : kind_(kind),
      entryCount_(kind == PDBKind::Corner8 ? CORNER_ENTRIES : EDGE6_ENTRIES),
      maxDepth_(0),
      loaded_(false) {}

const char* PatternDatabase::name() const {
    switch (kind_) {
        case PDBKind::Corner8:   return "Corner-8 PDB";
        case PDBKind::Edge6Grp1: return "Edge-6 Group 1 PDB";
        case PDBKind::Edge6Grp2: return "Edge-6 Group 2 PDB";
    }
    return "Unknown PDB";
}

uint64_t PatternDatabase::computeChecksum(const uint8_t* data, size_t len) {
    uint64_t h = 14695981039346656037ULL;
    const size_t step = len > 4194304 ? 17 : 1; // fast deterministic sampling for huge buffers
    for (size_t i = 0; i < len; i += step) {
        h ^= data[i];
        h *= 1099511628211ULL;
    }
    h ^= static_cast<uint64_t>(len);
    h *= 1099511628211ULL;
    return h;
}

bool PatternDatabase::generate(bool verbose) {
    CubieCube::initTables();
    if (kind_ == PDBKind::Corner8) {
        return generateCorner8(verbose);
    }
    if (kind_ == PDBKind::Edge6Grp1) {
        return generateEdge6(0, verbose);
    }
    return generateEdge6(1, verbose);
}

bool PatternDatabase::generateCorner8(bool verbose) {
    auto tStart = std::chrono::steady_clock::now();
    table_.reset(CORNER_ENTRIES, 0xF);
    depthDist_.clear();

    const uint32_t solvedIdx = CubieCube::solved().cornerPDBIndex();
    table_.set(solvedIdx, 0);
    depthDist_.push_back(1);
    uint64_t visited = 1;
    maxDepth_ = 0;

    if (verbose) {
        std::cout << "[PDB] Generating " << name() << " (" << CORNER_ENTRIES
                  << " entries, " << (table_.byteSize() / (1024.0 * 1024.0)) << " MB)\n";
        std::cout << "  Depth 0: 1 states\n" << std::flush;
    }

    // Store next permutation base offsets per move in stack array for cache efficiency
    uint32_t npBase[MOVE_COUNT];
    uint16_t noRow[MOVE_COUNT];

    for (uint8_t d = 0; d < 14 && visited < CORNER_ENTRIES; ++d) {
        auto td0 = std::chrono::steady_clock::now();
        uint64_t discovered = 0;
        const uint8_t nextD = static_cast<uint8_t>(d + 1);
        const uint64_t remaining = CORNER_ENTRIES - visited;

        if (remaining < visited / 2) {
            // Backward pass: scan unvisited entries, stop at first neighbor at depth d
            for (uint32_t p = 0; p < CORNER_PERM_COUNT; ++p) {
                const uint32_t pBase = p * CORNER_ORI_COUNT;
                bool anyUnvisited = false;
                for (uint32_t o = 0; o < CORNER_ORI_COUNT; ++o) {
                    if (table_.get(pBase + o) == 0xF) {
                        anyUnvisited = true;
                        break;
                    }
                }
                if (!anyUnvisited) continue;

                for (int m = 0; m < MOVE_COUNT; ++m) {
                    npBase[m] = static_cast<uint32_t>(CubieCube::moveCornerPerm(static_cast<uint16_t>(p), static_cast<Move>(m))) * CORNER_ORI_COUNT;
                }
                for (uint32_t o = 0; o < CORNER_ORI_COUNT; ++o) {
                    const uint32_t idx = pBase + o;
                    if (table_.get(idx) != 0xF) continue;
                    for (int m = 0; m < MOVE_COUNT; ++m) {
                        uint16_t no = CubieCube::moveCornerOri(static_cast<uint16_t>(o), static_cast<Move>(m));
                        if (table_.get(npBase[m] + no) == d) {
                            table_.set(idx, nextD);
                            ++discovered;
                            break;
                        }
                    }
                }
            }
        } else {
            // Forward pass: expand states at depth d
            for (uint32_t p = 0; p < CORNER_PERM_COUNT; ++p) {
                const uint32_t pBase = p * CORNER_ORI_COUNT;
                // Quick byte-level check to skip permutations with no nodes at depth d
                bool anyAtD = false;
                const uint32_t end = pBase + CORNER_ORI_COUNT;
                for (uint32_t idx = pBase; idx < end; ++idx) {
                    if (table_.get(idx) == d) {
                        anyAtD = true;
                        break;
                    }
                }
                if (!anyAtD) continue;

                for (int m = 0; m < MOVE_COUNT; ++m) {
                    npBase[m] = static_cast<uint32_t>(CubieCube::moveCornerPerm(static_cast<uint16_t>(p), static_cast<Move>(m))) * CORNER_ORI_COUNT;
                }
                for (uint32_t o = 0; o < CORNER_ORI_COUNT; ++o) {
                    if (table_.get(pBase + o) != d) continue;
                    for (int m = 0; m < MOVE_COUNT; ++m) {
                        noRow[m] = CubieCube::moveCornerOri(static_cast<uint16_t>(o), static_cast<Move>(m));
                        if (table_.setIfUnvisited(npBase[m] + noRow[m], nextD)) {
                            ++discovered;
                        }
                    }
                }
            }
        }

        if (discovered == 0) break;
        visited += discovered;
        maxDepth_ = nextD;
        depthDist_.push_back(discovered);

        if (verbose) {
            auto td1 = std::chrono::steady_clock::now();
            double sec = std::chrono::duration<double>(td1 - td0).count();
            std::cout << "  Depth " << static_cast<int>(nextD) << ": " << discovered
                      << " states (total " << visited << "/" << CORNER_ENTRIES
                      << ", " << sec << "s)\n" << std::flush;
        }
    }

    loaded_ = (visited == CORNER_ENTRIES);
    if (verbose) {
        auto tEnd = std::chrono::steady_clock::now();
        double totalSec = std::chrono::duration<double>(tEnd - tStart).count();
        std::cout << "[PDB] Completed " << name() << " in " << totalSec
                  << "s (max depth " << static_cast<int>(maxDepth_) << ")\n" << std::flush;
    }
    return loaded_;
}

bool PatternDatabase::generateEdge6(int groupIndex, bool verbose) {
    auto tStart = std::chrono::steady_clock::now();
    table_.reset(EDGE6_ENTRIES, 0xF);
    depthDist_.clear();

    const uint32_t solvedIdx = CubieCube::solved().edgeGroupPDBIndex(groupIndex);
    table_.set(solvedIdx, 0);
    depthDist_.push_back(1);
    uint64_t visited = 1;
    maxDepth_ = 0;

    if (verbose) {
        std::cout << "[PDB] Generating " << name() << " (" << EDGE6_ENTRIES
                  << " entries, " << (table_.byteSize() / (1024.0 * 1024.0)) << " MB)\n";
        std::cout << "  Depth 0: 1 states\n" << std::flush;
    }

    uint8_t pos[6];
    uint8_t npos[6];
    uint32_t nextBase[MOVE_COUNT];
    uint8_t flipMask[MOVE_COUNT];

    for (uint8_t d = 0; d < 14 && visited < EDGE6_ENTRIES; ++d) {
        auto td0 = std::chrono::steady_clock::now();
        uint64_t discovered = 0;
        const uint8_t nextD = static_cast<uint8_t>(d + 1);
        const uint64_t remaining = EDGE6_ENTRIES - visited;

        if (remaining < visited / 2) {
            // Backward pass: scan 32-byte blocks (64 orientations = 32 contiguous bytes!)
            const uint8_t* raw = table_.rawData();
            for (uint32_t rank = 0; rank < EDGE6_PERM_COUNT; ++rank) {
                const uint32_t base = rank << 6;
                const uint8_t* blk = raw + (base >> 1);
                bool anyUnvisited = false;
                for (int b = 0; b < 32; ++b) {
                    if ((blk[b] & 0x0F) == 0x0F || (blk[b] & 0xF0) == 0xF0) {
                        anyUnvisited = true;
                        break;
                    }
                }
                if (!anyUnvisited) continue;

                unrankEdge6Pos(rank, pos);
                for (int m = 0; m < MOVE_COUNT; ++m) {
                    Move mv = static_cast<Move>(m);
                    uint8_t fm = 0;
                    for (int k = 0; k < 6; ++k) {
                        npos[k] = CubieCube::moveEdgeSlot(mv, pos[k]);
                        fm |= static_cast<uint8_t>(CubieCube::moveEdgeFlip(mv, pos[k]) << k);
                    }
                    nextBase[m] = rankEdge6Pos(npos) << 6;
                    flipMask[m] = fm;
                }

                for (uint32_t ori = 0; ori < EDGE6_ORI_COUNT; ++ori) {
                    const uint32_t idx = base | ori;
                    if (table_.get(idx) != 0xF) continue;
                    for (int m = 0; m < MOVE_COUNT; ++m) {
                        if (table_.get(nextBase[m] | (ori ^ flipMask[m])) == d) {
                            table_.set(idx, nextD);
                            ++discovered;
                            break;
                        }
                    }
                }
            }
        } else {
            // Forward pass: 64 orientations occupy 32 contiguous bytes per rank
            const uint8_t* raw = table_.rawData();
            for (uint32_t rank = 0; rank < EDGE6_PERM_COUNT; ++rank) {
                const uint32_t base = rank << 6;
                const uint8_t* blk = raw + (base >> 1);
                bool anyAtD = false;
                for (int b = 0; b < 32; ++b) {
                    if ((blk[b] & 0x0F) == d || ((blk[b] >> 4) & 0x0F) == d) {
                        anyAtD = true;
                        break;
                    }
                }
                if (!anyAtD) continue;

                unrankEdge6Pos(rank, pos);
                for (int m = 0; m < MOVE_COUNT; ++m) {
                    Move mv = static_cast<Move>(m);
                    uint8_t fm = 0;
                    for (int k = 0; k < 6; ++k) {
                        npos[k] = CubieCube::moveEdgeSlot(mv, pos[k]);
                        fm |= static_cast<uint8_t>(CubieCube::moveEdgeFlip(mv, pos[k]) << k);
                    }
                    nextBase[m] = rankEdge6Pos(npos) << 6;
                    flipMask[m] = fm;
                }

                for (uint32_t ori = 0; ori < EDGE6_ORI_COUNT; ++ori) {
                    if (table_.get(base | ori) != d) continue;
                    for (int m = 0; m < MOVE_COUNT; ++m) {
                        if (table_.setIfUnvisited(nextBase[m] | (ori ^ flipMask[m]), nextD)) {
                            ++discovered;
                        }
                    }
                }
            }
        }

        if (discovered == 0) break;
        visited += discovered;
        maxDepth_ = nextD;
        depthDist_.push_back(discovered);

        if (verbose) {
            auto td1 = std::chrono::steady_clock::now();
            double sec = std::chrono::duration<double>(td1 - td0).count();
            std::cout << "  Depth " << static_cast<int>(nextD) << ": " << discovered
                      << " states (total " << visited << "/" << EDGE6_ENTRIES
                      << ", " << sec << "s)\n" << std::flush;
        }
    }

    loaded_ = (visited == EDGE6_ENTRIES);
    if (verbose) {
        auto tEnd = std::chrono::steady_clock::now();
        double totalSec = std::chrono::duration<double>(tEnd - tStart).count();
        std::cout << "[PDB] Completed " << name() << " in " << totalSec
                  << "s (max depth " << static_cast<int>(maxDepth_) << ")\n" << std::flush;
    }
    return loaded_;
}

bool PatternDatabase::saveToFile(const std::string& path, std::string& error) const {
    if (!loaded_) {
        error = "Pattern database is not populated";
        return false;
    }
    std::ofstream ofs(path, std::ios::binary | std::ios::trunc);
    if (!ofs) {
        error = "Failed to open PDB output file: " + path;
        return false;
    }

    PDBHeader hdr;
    hdr.magic      = PDB_MAGIC;
    hdr.version    = PDB_VERSION;
    hdr.kind       = static_cast<uint32_t>(kind_);
    hdr.entryCount = entryCount_;
    hdr.maxDepth   = maxDepth_;
    hdr.reserved   = static_cast<uint32_t>(depthDist_.size());
    hdr.byteSize   = static_cast<uint64_t>(table_.byteSize());
    hdr.checksum   = computeChecksum(table_.rawData(), table_.byteSize());

    ofs.write(reinterpret_cast<const char*>(&hdr), sizeof(hdr));
    if (!depthDist_.empty()) {
        ofs.write(reinterpret_cast<const char*>(depthDist_.data()),
                  static_cast<std::streamsize>(depthDist_.size() * sizeof(uint64_t)));
    }
    ofs.write(reinterpret_cast<const char*>(table_.rawData()),
              static_cast<std::streamsize>(table_.byteSize()));
    if (!ofs) {
        error = "Failed while writing PDB file: " + path;
        return false;
    }
    return true;
}

bool PatternDatabase::loadFromFile(const std::string& path, std::string& error) {
    std::ifstream ifs(path, std::ios::binary);
    if (!ifs) {
        error = "PDB file not found: " + path;
        return false;
    }

    PDBHeader hdr;
    ifs.read(reinterpret_cast<char*>(&hdr), sizeof(hdr));
    if (!ifs || hdr.magic != PDB_MAGIC || hdr.version != PDB_VERSION) {
        error = "Invalid PDB file header: " + path;
        return false;
    }
    if (hdr.kind != static_cast<uint32_t>(kind_) || hdr.entryCount != entryCount_) {
        error = "PDB kind or entry count mismatch: " + path;
        return false;
    }

    size_t expectedBytes = (static_cast<size_t>(entryCount_) + 1) >> 1;
    if (hdr.byteSize != expectedBytes) {
        error = "PDB byte size mismatch: " + path;
        return false;
    }

    depthDist_.assign(hdr.reserved, 0);
    if (!depthDist_.empty()) {
        ifs.read(reinterpret_cast<char*>(depthDist_.data()),
                 static_cast<std::streamsize>(depthDist_.size() * sizeof(uint64_t)));
    }

    table_.reset(entryCount_, 0xF);
    ifs.read(reinterpret_cast<char*>(table_.rawData()), static_cast<std::streamsize>(expectedBytes));
    if (!ifs) {
        table_.clear();
        loaded_ = false;
        error = "Truncated PDB payload: " + path;
        return false;
    }

    if (computeChecksum(table_.rawData(), expectedBytes) != hdr.checksum) {
        table_.clear();
        loaded_ = false;
        error = "PDB checksum verification failed: " + path;
        return false;
    }

    maxDepth_ = static_cast<uint8_t>(hdr.maxDepth);
    loaded_ = true;
    return true;
}

uint8_t PatternDatabase::lookup(const CubieCube& cube) const {
    if (!loaded_) return 0;
    if (kind_ == PDBKind::Corner8) {
        return table_.get(cube.cornerPDBIndex());
    }
    if (kind_ == PDBKind::Edge6Grp1) {
        return table_.get(cube.edgeGroupPDBIndex(0));
    }
    return table_.get(cube.edgeGroupPDBIndex(1));
}

} // namespace rubiks
