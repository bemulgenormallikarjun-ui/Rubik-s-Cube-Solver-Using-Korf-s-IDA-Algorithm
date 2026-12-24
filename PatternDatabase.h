#pragma once

#include "CubieCube.h"
#include <cstdint>
#include <string>
#include <vector>

namespace rubiks {

enum class PDBKind : uint32_t {
    Corner8   = 1, // All 8 corners: 8! * 3^7 = 88,179,840 entries (42.05 MB)
    Edge6Grp1 = 2, // Edges {UR,UF,UL,UB,DR,DF}: P(12,6) * 2^6 = 42,577,920 entries (20.30 MB)
    Edge6Grp2 = 3  // Edges {DL,DB,FR,FL,BL,BR}: P(12,6) * 2^6 = 42,577,920 entries (20.30 MB)
};

// Packed 4-bit-per-entry array (stores values 0..14; 0xF is unvisited sentinel)
class NibbleArray {
public:
    NibbleArray();
    explicit NibbleArray(size_t size, uint8_t initValue = 0xF);

    void reset(size_t size, uint8_t initValue = 0xF);
    void clear();

    uint8_t get(size_t index) const {
        uint8_t byte = data_[index >> 1];
        return (index & 1) ? static_cast<uint8_t>(byte >> 4) : static_cast<uint8_t>(byte & 0x0F);
    }

    void set(size_t index, uint8_t value) {
        uint8_t& byte = data_[index >> 1];
        if (index & 1) {
            byte = static_cast<uint8_t>((byte & 0x0F) | ((value & 0x0F) << 4));
        } else {
            byte = static_cast<uint8_t>((byte & 0xF0) | (value & 0x0F));
        }
    }

    bool setIfUnvisited(size_t index, uint8_t value) {
        uint8_t& byte = data_[index >> 1];
        if (index & 1) {
            if ((byte & 0xF0) == 0xF0) {
                byte = static_cast<uint8_t>((byte & 0x0F) | ((value & 0x0F) << 4));
                return true;
            }
        } else {
            if ((byte & 0x0F) == 0x0F) {
                byte = static_cast<uint8_t>((byte & 0xF0) | (value & 0x0F));
                return true;
            }
        }
        return false;
    }

    size_t size() const { return size_; }
    size_t byteSize() const { return data_.size(); }
    const uint8_t* rawData() const { return data_.data(); }
    uint8_t* rawData() { return data_.data(); }

private:
    size_t size_;
    std::vector<uint8_t> data_;
};

class PatternDatabase {
public:
    static constexpr uint32_t CORNER_ENTRIES = 40320u * 2187u;    // 88,179,840
    static constexpr uint32_t EDGE6_ENTRIES  = 665280u * 64u;     // 42,577,920

    explicit PatternDatabase(PDBKind kind);

    bool generate(bool verbose = true);
    bool saveToFile(const std::string& path, std::string& error) const;
    bool loadFromFile(const std::string& path, std::string& error);

    bool isLoaded() const { return loaded_; }
    PDBKind kind() const { return kind_; }
    uint32_t entryCount() const { return entryCount_; }
    uint8_t maxDepth() const { return maxDepth_; }
    size_t memoryBytes() const { return table_.byteSize(); }
    const std::vector<uint64_t>& depthDistribution() const { return depthDist_; }

    uint8_t lookup(const CubieCube& cube) const;
    uint8_t lookupIndex(uint32_t index) const { return table_.get(index); }

    const char* name() const;

private:
    PDBKind kind_;
    uint32_t entryCount_;
    uint8_t maxDepth_;
    bool loaded_;
    NibbleArray table_;
    std::vector<uint64_t> depthDist_;

    bool generateCorner8(bool verbose);
    bool generateEdge6(int groupIndex, bool verbose);
    static uint64_t computeChecksum(const uint8_t* data, size_t len);
};

} // namespace rubiks
