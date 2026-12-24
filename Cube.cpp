#include "Cube.h"

#include <algorithm>
#include <cctype>
#include <sstream>

namespace rubiks {

namespace {
const char FACE_CHARS[6] = {'U', 'R', 'F', 'D', 'L', 'B'};

const char* MOVE_STRINGS[MOVE_COUNT] = {
    "U", "U2", "U'",
    "D", "D2", "D'",
    "L", "L2", "L'",
    "R", "R2", "R'",
    "F", "F2", "F'",
    "B", "B2", "B'"
};

int faceletCharToColor(char c) {
    switch (c) {
        case 'U': case 'W': return FACE_U;
        case 'R': return FACE_R;
        case 'F': case 'G': return FACE_F;
        case 'D': case 'Y': return FACE_D;
        case 'L': case 'O': return FACE_L;
        case 'B': return FACE_B;
        default: return -1;
    }
}
} // namespace

const char* moveToString(Move m) {
    if (m >= MOVE_COUNT) return "?";
    return MOVE_STRINGS[m];
}

Move parseMove(const std::string& token) {
    if (token.empty()) return MOVE_NONE;
    char base = static_cast<char>(std::toupper(static_cast<unsigned char>(token[0])));
    int baseIdx = -1;
    switch (base) {
        case 'U': baseIdx = 0; break;
        case 'D': baseIdx = 3; break;
        case 'L': baseIdx = 6; break;
        case 'R': baseIdx = 9; break;
        case 'F': baseIdx = 12; break;
        case 'B': baseIdx = 15; break;
        default: return MOVE_NONE;
    }
    if (token.size() == 1) return static_cast<Move>(baseIdx);
    if (token.size() == 2) {
        if (token[1] == '2') return static_cast<Move>(baseIdx + 1);
        if (token[1] == '\'' || token[1] == 'p' || token[1] == 'P') {
            return static_cast<Move>(baseIdx + 2);
        }
    }
    return MOVE_NONE;
}

std::vector<Move> parseMoveSequence(const std::string& seq) {
    std::vector<Move> result;
    std::istringstream iss(seq);
    std::string tok;
    while (iss >> tok) {
        Move m = parseMove(tok);
        if (m != MOVE_NONE) {
            result.push_back(m);
        } else {
            return {};
        }
    }
    return result;
}

std::string formatMoveSequence(const std::vector<Move>& moves) {
    std::string out;
    for (size_t i = 0; i < moves.size(); ++i) {
        if (i > 0) out.push_back(' ');
        out += moveToString(moves[i]);
    }
    return out;
}

Move invertMove(Move m) {
    if (m >= MOVE_COUNT) return MOVE_NONE;
    int face = static_cast<int>(m) / 3;
    int turns = static_cast<int>(m) % 3;
    if (turns == 0) return static_cast<Move>(face * 3 + 2);
    if (turns == 2) return static_cast<Move>(face * 3 + 0);
    return m; // half-turn is self-inverse
}

std::vector<Move> invertMoveSequence(const std::vector<Move>& moves) {
    std::vector<Move> inv;
    inv.reserve(moves.size());
    for (auto it = moves.rbegin(); it != moves.rend(); ++it) {
        inv.push_back(invertMove(*it));
    }
    return inv;
}

int moveFace(Move m) {
    return static_cast<int>(m) / 3;
}

int moveTurns(Move m) {
    return (static_cast<int>(m) % 3) + 1;
}

Cube::Cube() {
    for (int f = 0; f < 6; ++f) {
        for (int i = 0; i < 9; ++i) {
            facelets_[f * 9 + i] = static_cast<uint8_t>(f);
        }
    }
}

Cube::Cube(const std::array<uint8_t, NUM_STICKERS>& facelets) : facelets_(facelets) {}

Cube Cube::solved() {
    return Cube();
}

bool Cube::fromFaceletString(const std::string& str, Cube& out, std::string& error) {
    std::string cleaned;
    cleaned.reserve(str.size());
    for (char c : str) {
        if (!std::isspace(static_cast<unsigned char>(c))) {
            cleaned.push_back(static_cast<char>(std::toupper(static_cast<unsigned char>(c))));
        }
    }
    if (cleaned.size() != NUM_STICKERS) {
        error = "Expected 54 facelet characters, got " + std::to_string(cleaned.size());
        return false;
    }

    // Check if the string uses U/R/F/D/L/B directly
    bool isURFDLB = true;
    for (char c : cleaned) {
        if (c != 'U' && c != 'R' && c != 'F' && c != 'D' && c != 'L' && c != 'B') {
            isURFDLB = false;
            break;
        }
    }

    std::array<uint8_t, NUM_STICKERS> arr{};
    if (isURFDLB) {
        for (int i = 0; i < NUM_STICKERS; ++i) {
            arr[i] = static_cast<uint8_t>(faceletCharToColor(cleaned[i]));
        }
    } else {
        // Accept arbitrary 6-color symbols mapped by the 6 center stickers
        int centerChars[6] = {
            cleaned[4], cleaned[13], cleaned[22], cleaned[31], cleaned[40], cleaned[49]
        };
        for (int i = 0; i < 6; ++i) {
            for (int j = i + 1; j < 6; ++j) {
                if (centerChars[i] == centerChars[j]) {
                    error = "Duplicate center sticker symbol detected";
                    return false;
                }
            }
        }
        for (int i = 0; i < NUM_STICKERS; ++i) {
            int mapped = -1;
            for (int f = 0; f < 6; ++f) {
                if (cleaned[i] == centerChars[f]) {
                    mapped = f;
                    break;
                }
            }
            if (mapped < 0) {
                error = std::string("Invalid facelet symbol: ") + cleaned[i];
                return false;
            }
            arr[i] = static_cast<uint8_t>(mapped);
        }
    }

    out = Cube(arr);
    if (!out.hasValidStickerCounts()) {
        error = "Each of the 6 colors must appear exactly 9 times";
        return false;
    }
    return true;
}

std::string Cube::toFaceletString() const {
    std::string s;
    s.reserve(NUM_STICKERS);
    for (int i = 0; i < NUM_STICKERS; ++i) {
        s.push_back(facelets_[i] < 6 ? FACE_CHARS[facelets_[i]] : '?');
    }
    return s;
}

void Cube::rotateFaceCW(int face) {
    int b = face * 9;
    cycle4(b + 0, b + 2, b + 8, b + 6);
    cycle4(b + 1, b + 5, b + 7, b + 3);
}

void Cube::cycle4(int a, int b, int c, int d) {
    uint8_t tmp = facelets_[d];
    facelets_[d] = facelets_[c];
    facelets_[c] = facelets_[b];
    facelets_[b] = facelets_[a];
    facelets_[a] = tmp;
}

void Cube::applyQuarterTurn(int face) {
    switch (face) {
        case 0: // U (+Y CW): F -> L -> B -> R
            rotateFaceCW(FACE_U);
            cycle4(18, 36, 45, 9);
            cycle4(19, 37, 46, 10);
            cycle4(20, 38, 47, 11);
            break;
        case 1: // D (-Y CW): F -> R -> B -> L
            rotateFaceCW(FACE_D);
            cycle4(24, 15, 51, 42);
            cycle4(25, 16, 52, 43);
            cycle4(26, 17, 53, 44);
            break;
        case 2: // L (-X CW): U -> F -> D -> B
            rotateFaceCW(FACE_L);
            cycle4(0, 18, 27, 53);
            cycle4(3, 21, 30, 50);
            cycle4(6, 24, 33, 47);
            break;
        case 3: // R (+X CW): F -> U -> B -> D
            rotateFaceCW(FACE_R);
            cycle4(20, 2, 51, 29);
            cycle4(23, 5, 48, 32);
            cycle4(26, 8, 45, 35);
            break;
        case 4: // F (+Z CW): U -> R -> D -> L
            rotateFaceCW(FACE_F);
            cycle4(6, 9, 29, 44);
            cycle4(7, 12, 28, 41);
            cycle4(8, 15, 27, 38);
            break;
        case 5: // B (-Z CW): U -> L -> D -> R
            rotateFaceCW(FACE_B);
            cycle4(2, 36, 33, 17);
            cycle4(1, 39, 34, 14);
            cycle4(0, 42, 35, 11);
            break;
        default:
            break;
    }
}

void Cube::applyMove(Move m) {
    if (m >= MOVE_COUNT) return;
    int face = moveFace(m);
    int turns = moveTurns(m);
    for (int t = 0; t < turns; ++t) {
        applyQuarterTurn(face);
    }
}

void Cube::applyMoves(const std::vector<Move>& moves) {
    for (Move m : moves) {
        applyMove(m);
    }
}

bool Cube::isSolved() const {
    for (int f = 0; f < 6; ++f) {
        uint8_t c = facelets_[f * 9 + 4];
        for (int i = 0; i < 9; ++i) {
            if (facelets_[f * 9 + i] != c) return false;
        }
    }
    // Enforce canonical centers U,R,F,D,L,B
    for (int f = 0; f < 6; ++f) {
        if (facelets_[f * 9 + 4] != static_cast<uint8_t>(f)) return false;
    }
    return true;
}

bool Cube::hasValidStickerCounts() const {
    int counts[6] = {0, 0, 0, 0, 0, 0};
    for (int i = 0; i < NUM_STICKERS; ++i) {
        if (facelets_[i] >= 6) return false;
        counts[facelets_[i]]++;
    }
    for (int f = 0; f < 6; ++f) {
        if (counts[f] != 9) return false;
        if (facelets_[f * 9 + 4] != static_cast<uint8_t>(f)) return false;
    }
    return true;
}

std::string Cube::toPrettyString() const {
    std::ostringstream oss;
    auto ch = [&](int idx) { return FACE_CHARS[facelets_[idx]]; };
    for (int r = 0; r < 3; ++r) {
        oss << "      " << ch(r * 3) << ' ' << ch(r * 3 + 1) << ' ' << ch(r * 3 + 2) << '\n';
    }
    for (int r = 0; r < 3; ++r) {
        oss << ch(36 + r * 3) << ' ' << ch(36 + r * 3 + 1) << ' ' << ch(36 + r * 3 + 2) << ' ';
        oss << ch(18 + r * 3) << ' ' << ch(18 + r * 3 + 1) << ' ' << ch(18 + r * 3 + 2) << ' ';
        oss << ch(9  + r * 3) << ' ' << ch(9  + r * 3 + 1) << ' ' << ch(9  + r * 3 + 2) << ' ';
        oss << ch(45 + r * 3) << ' ' << ch(45 + r * 3 + 1) << ' ' << ch(45 + r * 3 + 2) << '\n';
    }
    for (int r = 0; r < 3; ++r) {
        oss << "      " << ch(27 + r * 3) << ' ' << ch(27 + r * 3 + 1) << ' ' << ch(27 + r * 3 + 2) << '\n';
    }
    return oss.str();
}

} // namespace rubiks
