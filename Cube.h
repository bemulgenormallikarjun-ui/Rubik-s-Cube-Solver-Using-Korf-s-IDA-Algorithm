#pragma once

#include <array>
#include <cstdint>
#include <string>
#include <vector>

namespace rubiks {

enum Face : uint8_t {
    FACE_U = 0,
    FACE_R = 1,
    FACE_F = 2,
    FACE_D = 3,
    FACE_L = 4,
    FACE_B = 5
};

enum Move : uint8_t {
    U  = 0,  U2 = 1,  Up = 2,
    D  = 3,  D2 = 4,  Dp = 5,
    L  = 6,  L2 = 7,  Lp = 8,
    R  = 9,  R2 = 10, Rp = 11,
    F  = 12, F2 = 13, Fp = 14,
    B  = 15, B2 = 16, Bp = 17,
    MOVE_COUNT = 18,
    MOVE_NONE  = 255
};

const char* moveToString(Move m);
Move parseMove(const std::string& token);
std::vector<Move> parseMoveSequence(const std::string& seq);
std::string formatMoveSequence(const std::vector<Move>& moves);
Move invertMove(Move m);
std::vector<Move> invertMoveSequence(const std::vector<Move>& moves);
int moveFace(Move m);
int moveTurns(Move m); // 1 = CW 90, 2 = 180, 3 = CCW 90

// 54-sticker facelet representation (U, R, F, D, L, B; 9 stickers each, row-major)
class Cube {
public:
    static constexpr int NUM_STICKERS = 54;
    static constexpr int STICKERS_PER_FACE = 9;

    Cube();
    explicit Cube(const std::array<uint8_t, NUM_STICKERS>& facelets);

    static Cube solved();
    static bool fromFaceletString(const std::string& str, Cube& out, std::string& error);
    std::string toFaceletString() const;

    uint8_t at(int index) const { return facelets_[index]; }
    uint8_t at(Face face, int row, int col) const {
        return facelets_[static_cast<int>(face) * STICKERS_PER_FACE + row * 3 + col];
    }
    const std::array<uint8_t, NUM_STICKERS>& facelets() const { return facelets_; }

    void set(int index, uint8_t color) { facelets_[index] = color; }

    void applyMove(Move m);
    void applyMoves(const std::vector<Move>& moves);

    bool isSolved() const;
    bool hasValidStickerCounts() const;

    bool operator==(const Cube& other) const { return facelets_ == other.facelets_; }
    bool operator!=(const Cube& other) const { return facelets_ != other.facelets_; }

    std::string toPrettyString() const;

private:
    std::array<uint8_t, NUM_STICKERS> facelets_;

    void applyQuarterTurn(int face);
    void rotateFaceCW(int face);
    void cycle4(int a, int b, int c, int d);
};

} // namespace rubiks
