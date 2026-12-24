// Pure JavaScript Rubik's Cube Engine for static hosting (GitHub Pages)
// Mirrors backend/src/Cube.cpp, CubieCube.cpp, MoveGenerator.cpp, and Solver*.cpp
// so the full web app works seamlessly with zero backend server.

import { LocalCubeModel, SOLVED_FACELETS } from './cube3d.js';

export const MOVE_NAMES = [
    'U', 'U2', "U'",
    'D', 'D2', "D'",
    'L', 'L2', "L'",
    'R', 'R2', "R'",
    'F', 'F2', "F'",
    'B', 'B2', "B'"
];

// G1 subgroup moves for Kociemba-style Two-Phase solver:
// {U, U2, U', D, D2, D', L2, R2, F2, B2}
const G1_MOVES = [0, 1, 2, 3, 4, 5, 7, 10, 13, 16];

const FACE_U = 0, FACE_R = 1, FACE_F = 2, FACE_D = 3, FACE_L = 4, FACE_B = 5;
const FACE_CHARS = ['U', 'R', 'F', 'D', 'L', 'B'];

const CORNER_FACELET = [
    [8, 9, 20],   // 0: URF
    [6, 18, 38],  // 1: UFL
    [0, 36, 47],  // 2: ULB
    [2, 45, 11],  // 3: UBR
    [29, 26, 15], // 4: DFR
    [27, 44, 24], // 5: DLF
    [33, 53, 42], // 6: DBL
    [35, 17, 51]  // 7: DRB
];

const CORNER_COLOR = [
    [FACE_U, FACE_R, FACE_F],
    [FACE_U, FACE_F, FACE_L],
    [FACE_U, FACE_L, FACE_B],
    [FACE_U, FACE_B, FACE_R],
    [FACE_D, FACE_F, FACE_R],
    [FACE_D, FACE_L, FACE_F],
    [FACE_D, FACE_B, FACE_L],
    [FACE_D, FACE_R, FACE_B]
];

const EDGE_FACELET = [
    [5, 10],  // 0: UR
    [7, 19],  // 1: UF
    [3, 37],  // 2: UL
    [1, 46],  // 3: UB
    [32, 16], // 4: DR
    [28, 25], // 5: DF
    [30, 43], // 6: DL
    [34, 52], // 7: DB
    [23, 12], // 8: FR
    [21, 41], // 9: FL
    [50, 39], // 10: BL
    [48, 14]  // 11: BR
];

const EDGE_COLOR = [
    [FACE_U, FACE_R],
    [FACE_U, FACE_F],
    [FACE_U, FACE_L],
    [FACE_U, FACE_B],
    [FACE_D, FACE_R],
    [FACE_D, FACE_F],
    [FACE_D, FACE_L],
    [FACE_D, FACE_B],
    [FACE_F, FACE_R],
    [FACE_F, FACE_L],
    [FACE_B, FACE_L],
    [FACE_B, FACE_R]
];

const FACT8 = [1, 1, 2, 6, 24, 120, 720, 5040];

// Binomial coefficients C[n][k] for n=0..12, k=0..4
const NCR = Array.from({ length: 13 }, (_, n) => {
    const row = new Int32Array(5);
    row[0] = 1;
    for (let k = 1; k <= Math.min(n, 4); k++) {
        row[k] = (n === k) ? 1 : (NCR_CALC(n, k));
    }
    return row;
});
function NCR_CALC(n, k) {
    let res = 1;
    for (let i = 1; i <= k; i++) res = (res * (n - k + i)) / i;
    return Math.round(res);
}

function popcount12(x) {
    let c = 0;
    while (x) {
        x &= x - 1;
        c++;
    }
    return c;
}

function isMovePruned(prev, next) {
    if (prev < 0) return false;
    const pf = Math.floor(prev / 3);
    const nf = Math.floor(next / 3);
    if (pf === nf) return true;
    if (Math.floor(pf / 2) === Math.floor(nf / 2) && pf > nf) return true;
    return false;
}

function isG1MovePruned(prev, next) {
    if (prev < 0) return false;
    const pf = Math.floor(prev / 3);
    const nf = Math.floor(next / 3);
    if (pf === nf) return true;
    if (Math.floor(pf / 2) === Math.floor(nf / 2) && pf > nf) return true;
    return false;
}

// Fast cubie-level representation matching C++ CubieCube
export class CubieState {
    constructor(cp, co, ep, eo) {
        this.cp = cp || new Uint8Array([0, 1, 2, 3, 4, 5, 6, 7]);
        this.co = co || new Uint8Array(8);
        this.ep = ep || new Uint8Array([0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11]);
        this.eo = eo || new Uint8Array(12);
    }

    clone() {
        return new CubieState(
            new Uint8Array(this.cp),
            new Uint8Array(this.co),
            new Uint8Array(this.ep),
            new Uint8Array(this.eo)
        );
    }

    isSolved() {
        for (let i = 0; i < 8; i++) {
            if (this.cp[i] !== i || this.co[i] !== 0) return false;
        }
        for (let i = 0; i < 12; i++) {
            if (this.ep[i] !== i || this.eo[i] !== 0) return false;
        }
        return true;
    }

    applyMove(moveIdx, moveCubies) {
        const mc = moveCubies[moveIdx];
        const ncp = new Uint8Array(8);
        const nco = new Uint8Array(8);
        const nep = new Uint8Array(12);
        const neo = new Uint8Array(12);
        for (let i = 0; i < 8; i++) {
            ncp[i] = this.cp[mc.cp[i]];
            nco[i] = (this.co[mc.cp[i]] + mc.co[i]) % 3;
        }
        for (let i = 0; i < 12; i++) {
            nep[i] = this.ep[mc.ep[i]];
            neo[i] = (this.eo[mc.ep[i]] + mc.eo[i]) & 1;
        }
        this.cp = ncp;
        this.co = nco;
        this.ep = nep;
        this.eo = neo;
    }

    key() {
        let s = '';
        for (let i = 0; i < 8; i++) s += String.fromCharCode((this.cp[i] << 2) | this.co[i]);
        for (let i = 0; i < 12; i++) s += String.fromCharCode((this.ep[i] << 1) | this.eo[i]);
        return s;
    }

    cornerPermIndex() {
        return rankPerm8(this.cp);
    }

    cornerOriIndex() {
        let idx = 0;
        for (let i = 0; i < 7; i++) idx = idx * 3 + this.co[i];
        return idx;
    }

    edgeOriIndex() {
        let idx = 0;
        for (let i = 0; i < 11; i++) idx = (idx << 1) | this.eo[i];
        return idx;
    }

    sliceIndex() {
        let idx = 0;
        let r = 4;
        for (let s = 0; s < 12 && r > 0; s++) {
            if (this.ep[s] >= 8) {
                r--;
            } else {
                idx += NCR[11 - s][r - 1];
            }
        }
        return idx;
    }

    udEdgePermIndex() {
        return rankPerm8(this.ep);
    }

    sliceEdgePermIndex() {
        const sub = [this.ep[8] - 8, this.ep[9] - 8, this.ep[10] - 8, this.ep[11] - 8];
        let rank = 0;
        let used = 0;
        for (let i = 0; i < 4; i++) {
            const v = sub[i];
            const smaller = v - popcount12(used & ((1 << v) - 1));
            rank = rank * (4 - i) + smaller;
            used |= (1 << v);
        }
        return rank;
    }

    edge4Index(groupIndex) {
        const base = groupIndex * 4;
        const pos = [0, 0, 0, 0];
        let oriBits = 0;
        for (let slot = 0; slot < 12; slot++) {
            const p = this.ep[slot];
            if (p >= base && p < base + 4) {
                const k = p - base;
                pos[k] = slot;
                oriBits |= (this.eo[slot] << k);
            }
        }
        let rank = 0;
        let used = 0;
        for (let i = 0; i < 4; i++) {
            const p = pos[i];
            const smaller = p - popcount12(used & ((1 << p) - 1));
            rank = rank * (12 - i) + smaller;
            used |= (1 << p);
        }
        return (rank << 4) | oriBits;
    }
}

function rankPerm8(arr) {
    let rank = 0;
    let used = 0;
    for (let i = 0; i < 8; i++) {
        const v = arr[i];
        const smaller = v - popcount12(used & ((1 << v) - 1));
        rank += smaller * FACT8[7 - i];
        used |= (1 << v);
    }
    return rank;
}

function unrankPerm8(idx, out) {
    const avail = [0, 1, 2, 3, 4, 5, 6, 7];
    let len = 8;
    for (let i = 0; i < 8; i++) {
        const f = FACT8[7 - i];
        const d = Math.floor(idx / f);
        idx %= f;
        out[i] = avail[d];
        for (let j = d; j < len - 1; j++) avail[j] = avail[j + 1];
        len--;
    }
}

function unrankCornerOri(idx, out) {
    let sum = 0;
    for (let i = 6; i >= 0; i--) {
        out[i] = idx % 3;
        sum += out[i];
        idx = Math.floor(idx / 3);
    }
    out[7] = (3 - (sum % 3)) % 3;
}

function unrankEdgeOri(idx, out) {
    let sum = 0;
    for (let i = 10; i >= 0; i--) {
        out[i] = idx & 1;
        sum += out[i];
        idx >>= 1;
    }
    out[11] = sum & 1;
}

function rankEdge4Pos(pos) {
    let rank = 0;
    let used = 0;
    for (let i = 0; i < 4; i++) {
        const p = pos[i];
        const smaller = p - popcount12(used & ((1 << p) - 1));
        rank = rank * (12 - i) + smaller;
        used |= (1 << p);
    }
    return rank;
}

function unrankEdge4Pos(rank, outPos) {
    const d = [0, 0, 0, 0];
    for (let i = 3; i >= 0; i--) {
        const base = 12 - i;
        d[i] = rank % base;
        rank = Math.floor(rank / base);
    }
    const avail = [0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11];
    let len = 12;
    for (let i = 0; i < 4; i++) {
        outPos[i] = avail[d[i]];
        for (let j = d[i]; j < len - 1; j++) avail[j] = avail[j + 1];
        len--;
    }
}

function rankSlice(isSlice) {
    let idx = 0;
    let r = 4;
    for (let s = 0; s < 12 && r > 0; s++) {
        if (isSlice[s]) {
            r--;
        } else {
            idx += NCR[11 - s][r - 1];
        }
    }
    return idx;
}

function unrankSlice(idx, isSlice) {
    isSlice.fill(0);
    let r = 4;
    for (let s = 0; s < 12 && r > 0; s++) {
        const c = NCR[11 - s][r - 1];
        if (idx >= c) {
            idx -= c;
        } else {
            isSlice[s] = 1;
            r--;
        }
    }
}

function rankPerm4(arr) {
    let rank = 0;
    let used = 0;
    for (let i = 0; i < 4; i++) {
        const v = arr[i];
        const smaller = v - popcount12(used & ((1 << v) - 1));
        rank = rank * (4 - i) + smaller;
        used |= (1 << v);
    }
    return rank;
}

function unrankPerm4(idx, out) {
    const avail = [0, 1, 2, 3];
    let len = 4;
    const bases = [6, 2, 1, 1];
    for (let i = 0; i < 4; i++) {
        const d = Math.floor(idx / bases[i]);
        idx %= bases[i];
        out[i] = avail[d];
        for (let j = d; j < len - 1; j++) avail[j] = avail[j + 1];
        len--;
    }
}

function parity(arr) {
    let inv = 0;
    for (let i = 0; i < arr.length; i++) {
        for (let j = i + 1; j < arr.length; j++) {
            if (arr[i] > arr[j]) inv ^= 1;
        }
    }
    return inv;
}

function faceletStringToCubie(rawStr) {
    const cleaned = String(rawStr || '').replace(/\s+/g, '').toUpperCase();
    if (cleaned.length !== 54) {
        return { ok: false, error: `Expected 54 facelet characters, got ${cleaned.length}` };
    }

    const nums = new Uint8Array(54);
    const counts = [0, 0, 0, 0, 0, 0];
    for (let i = 0; i < 54; i++) {
        const c = FACE_CHARS.indexOf(cleaned[i]);
        if (c < 0) return { ok: false, error: `Invalid facelet character: ${cleaned[i]}` };
        nums[i] = c;
        counts[c]++;
    }
    for (let f = 0; f < 6; f++) {
        if (counts[f] !== 9) {
            return { ok: false, error: 'Each of the 6 colors must appear exactly 9 times' };
        }
        if (nums[f * 9 + 4] !== f) {
            return { ok: false, error: `Center sticker of face ${FACE_CHARS[f]} must be ${FACE_CHARS[f]}` };
        }
    }

    const cp = new Uint8Array(8);
    const co = new Uint8Array(8);
    for (let i = 0; i < 8; i++) {
        const c0 = nums[CORNER_FACELET[i][0]];
        const c1 = nums[CORNER_FACELET[i][1]];
        const c2 = nums[CORNER_FACELET[i][2]];
        let ori = -1;
        if (c0 === FACE_U || c0 === FACE_D) ori = 0;
        else if (c1 === FACE_U || c1 === FACE_D) ori = 1;
        else if (c2 === FACE_U || c2 === FACE_D) ori = 2;
        if (ori < 0) return { ok: false, error: `Invalid corner at slot ${i}: missing U/D sticker` };

        const col0 = nums[CORNER_FACELET[i][ori]];
        const col1 = nums[CORNER_FACELET[i][(ori + 1) % 3]];
        const col2 = nums[CORNER_FACELET[i][(ori + 2) % 3]];
        let found = -1;
        for (let j = 0; j < 8; j++) {
            if (col0 === CORNER_COLOR[j][0] && col1 === CORNER_COLOR[j][1] && col2 === CORNER_COLOR[j][2]) {
                found = j;
                break;
            }
        }
        if (found < 0) return { ok: false, error: `Invalid or mirrored corner piece at slot ${i}` };
        cp[i] = found;
        co[i] = ori;
    }

    const ep = new Uint8Array(12);
    const eo = new Uint8Array(12);
    for (let i = 0; i < 12; i++) {
        const c0 = nums[EDGE_FACELET[i][0]];
        const c1 = nums[EDGE_FACELET[i][1]];
        let found = -1;
        let ori = 0;
        for (let j = 0; j < 12; j++) {
            if (c0 === EDGE_COLOR[j][0] && c1 === EDGE_COLOR[j][1]) {
                found = j; ori = 0; break;
            }
            if (c0 === EDGE_COLOR[j][1] && c1 === EDGE_COLOR[j][0]) {
                found = j; ori = 1; break;
            }
        }
        if (found < 0) return { ok: false, error: `Invalid edge piece at slot ${i}` };
        ep[i] = found;
        eo[i] = ori;
    }

    const cSeen = new Uint8Array(8);
    let cOriSum = 0;
    for (let i = 0; i < 8; i++) {
        if (cSeen[cp[i]]) return { ok: false, error: 'Duplicate corner piece detected' };
        cSeen[cp[i]] = 1;
        cOriSum += co[i];
    }
    if (cOriSum % 3 !== 0) {
        return { ok: false, error: 'Unsolvable cube: corner twist parity violation (sum mod 3 != 0)' };
    }

    const eSeen = new Uint8Array(12);
    let eOriSum = 0;
    for (let i = 0; i < 12; i++) {
        if (eSeen[ep[i]]) return { ok: false, error: 'Duplicate edge piece detected' };
        eSeen[ep[i]] = 1;
        eOriSum += eo[i];
    }
    if (eOriSum % 2 !== 0) {
        return { ok: false, error: 'Unsolvable cube: edge flip parity violation (sum mod 2 != 0)' };
    }

    if (parity(cp) !== parity(ep)) {
        return { ok: false, error: 'Unsolvable cube: corner and edge permutation parities do not match' };
    }

    return { ok: true, cubie: new CubieState(cp, co, ep, eo), facelets: cleaned };
}

function parseScrambleToCubie(scrambleStr) {
    const tokens = String(scrambleStr || '').trim().split(/\s+/).filter(Boolean);
    const model = new LocalCubeModel(SOLVED_FACELETS);
    for (const t of tokens) {
        if (!/^[UDLRFB](2|')?$/i.test(t)) {
            return { ok: false, error: `Invalid move token: ${t}` };
        }
        model.applyMove(t);
    }
    return faceletStringToCubie(model.getString());
}

function verifySolutionMoves(startFacelets, moveStrings) {
    const model = new LocalCubeModel(startFacelets);
    model.applyMoves(moveStrings);
    return { solved: model.isSolved(), facelets: model.getString() };
}

export class BrowserCubeEngine {
    constructor() {
        this.baseReady = false;
        this.pdbReady = false;
        this.twoPhaseReady = false;
    }

    initBase() {
        if (this.baseReady) return;
        this.moveCubies = [];
        this.edgeSlotMove = Array.from({ length: 18 }, () => new Uint8Array(12));
        this.edgeFlipMove = Array.from({ length: 18 }, () => new Uint8Array(12));

        for (let m = 0; m < 18; m++) {
            const model = new LocalCubeModel(SOLVED_FACELETS);
            model.applyMove(MOVE_NAMES[m]);
            const parsed = faceletStringToCubie(model.getString());
            const cc = parsed.cubie;
            this.moveCubies.push(cc);
            for (let dst = 0; dst < 12; dst++) {
                const src = cc.ep[dst];
                this.edgeSlotMove[m][src] = dst;
                this.edgeFlipMove[m][src] = cc.eo[dst];
            }
        }

        // Corner permutation & orientation move tables
        this.cpMove = new Uint16Array(40320 * 18);
        const tmpP = new Uint8Array(8);
        const nextP = new Uint8Array(8);
        for (let p = 0; p < 40320; p++) {
            unrankPerm8(p, tmpP);
            for (let m = 0; m < 18; m++) {
                const mc = this.moveCubies[m];
                for (let i = 0; i < 8; i++) nextP[i] = tmpP[mc.cp[i]];
                this.cpMove[p * 18 + m] = rankPerm8(nextP);
            }
        }

        this.coMove = new Uint16Array(2187 * 18);
        const tmpO = new Uint8Array(8);
        for (let o = 0; o < 2187; o++) {
            unrankCornerOri(o, tmpO);
            for (let m = 0; m < 18; m++) {
                const mc = this.moveCubies[m];
                let idx = 0;
                for (let i = 0; i < 7; i++) {
                    idx = idx * 3 + ((tmpO[mc.cp[i]] + mc.co[i]) % 3);
                }
                this.coMove[o * 18 + m] = idx;
            }
        }

        this.eoMove = new Uint16Array(2048 * 18);
        const tmpEO = new Uint8Array(12);
        for (let o = 0; o < 2048; o++) {
            unrankEdgeOri(o, tmpEO);
            for (let m = 0; m < 18; m++) {
                const mc = this.moveCubies[m];
                let idx = 0;
                for (let i = 0; i < 11; i++) {
                    idx = (idx << 1) | ((tmpEO[mc.ep[i]] + mc.eo[i]) & 1);
                }
                this.eoMove[o * 18 + m] = idx;
            }
        }

        this.baseReady = true;
    }

    initBrowserPDB() {
        if (this.pdbReady) return;
        this.initBase();

        // 1. Exact Corner-Perm (40,320)
        this.cpPrun = this.bfs1D(40320, 0, this.cpMove, 18);
        // 2. Exact Corner-Ori (2,187)
        this.coPrun = this.bfs1D(2187, 0, this.coMove, 18);
        // 3. Exact Edge-Ori (2,048)
        this.eoPrun = this.bfs1D(2048, 0, this.eoMove, 18);
        // 4. Three disjoint 4-edge subset PDBs covering all 12 edges (190,080 entries each = ~557 KB total)
        this.edge4Prun = [
            this.buildEdge4PDB(0),
            this.buildEdge4PDB(1),
            this.buildEdge4PDB(2)
        ];
        this.pdbReady = true;
    }

    bfs1D(size, solvedIdx, moveTable, stride) {
        const dist = new Uint8Array(size);
        dist.fill(0xFF);
        const queue = new Int32Array(size);
        let head = 0, tail = 0;
        dist[solvedIdx] = 0;
        queue[tail++] = solvedIdx;
        while (head < tail) {
            const cur = queue[head++];
            const nextD = dist[cur] + 1;
            const row = cur * stride;
            for (let m = 0; m < stride; m++) {
                const nxt = moveTable[row + m];
                if (dist[nxt] === 0xFF) {
                    dist[nxt] = nextD;
                    queue[tail++] = nxt;
                }
            }
        }
        return dist;
    }

    buildEdge4PDB(groupIndex) {
        const PERMS = 11880; // P(12, 4)
        const TOTAL = PERMS * 16; // 190,080
        const dist = new Uint8Array(TOTAL);
        dist.fill(0xFF);

        const solvedIdx = new CubieState().edge4Index(groupIndex);
        dist[solvedIdx] = 0;

        const pos = [0, 0, 0, 0];
        const npos = [0, 0, 0, 0];
        const nextBase = new Int32Array(18);
        const flipMask = new Uint8Array(18);

        let visited = 1;
        for (let d = 0; d < 12 && visited < TOTAL; d++) {
            let discovered = 0;
            const nextD = d + 1;
            for (let rank = 0; rank < PERMS; rank++) {
                const base = rank << 4;
                let any = false;
                for (let o = 0; o < 16; o++) {
                    if (dist[base | o] === d) { any = true; break; }
                }
                if (!any) continue;

                unrankEdge4Pos(rank, pos);
                for (let m = 0; m < 18; m++) {
                    let fm = 0;
                    for (let k = 0; k < 4; k++) {
                        npos[k] = this.edgeSlotMove[m][pos[k]];
                        fm |= (this.edgeFlipMove[m][pos[k]] << k);
                    }
                    nextBase[m] = rankEdge4Pos(npos) << 4;
                    flipMask[m] = fm;
                }
                for (let o = 0; o < 16; o++) {
                    if (dist[base | o] !== d) continue;
                    for (let m = 0; m < 18; m++) {
                        const ni = nextBase[m] | (o ^ flipMask[m]);
                        if (dist[ni] === 0xFF) {
                            dist[ni] = nextD;
                            discovered++;
                        }
                    }
                }
            }
            if (discovered === 0) break;
            visited += discovered;
        }
        return dist;
    }

    initTwoPhase() {
        if (this.twoPhaseReady) return;
        this.initBase();

        // Phase 1 slice move table (495 * 18)
        this.sliceMove = new Uint16Array(495 * 18);
        const isSl = new Uint8Array(12);
        const nSl = new Uint8Array(12);
        for (let s = 0; s < 495; s++) {
            unrankSlice(s, isSl);
            for (let m = 0; m < 18; m++) {
                const mc = this.moveCubies[m];
                for (let i = 0; i < 12; i++) nSl[i] = isSl[mc.ep[i]];
                this.sliceMove[s * 18 + m] = rankSlice(nSl);
            }
        }
        const solvedSlice = new CubieState().sliceIndex(); // 494

        // Phase 1 pruning tables
        this.coSlicePrun = this.bfs2D(2187, 495, 0, solvedSlice, this.coMove, this.sliceMove, 18);
        this.eoSlicePrun = this.bfs2D(2048, 495, 0, solvedSlice, this.eoMove, this.sliceMove, 18);

        // Phase 2 G1 move tables (10 moves)
        this.cpG1Move = new Uint16Array(40320 * 10);
        for (let p = 0; p < 40320; p++) {
            for (let k = 0; k < 10; k++) {
                this.cpG1Move[p * 10 + k] = this.cpMove[p * 18 + G1_MOVES[k]];
            }
        }

        this.udepG1Move = new Uint16Array(40320 * 10);
        const tmpEP = new Uint8Array(8);
        const nextEP = new Uint8Array(8);
        for (let p = 0; p < 40320; p++) {
            unrankPerm8(p, tmpEP);
            for (let k = 0; k < 10; k++) {
                const mc = this.moveCubies[G1_MOVES[k]];
                for (let i = 0; i < 8; i++) nextEP[i] = tmpEP[mc.ep[i]];
                this.udepG1Move[p * 10 + k] = rankPerm8(nextEP);
            }
        }

        this.slepG1Move = new Uint8Array(24 * 10);
        const tmpSL = new Uint8Array(4);
        const nextSL = new Uint8Array(4);
        for (let p = 0; p < 24; p++) {
            unrankPerm4(p, tmpSL);
            for (let k = 0; k < 10; k++) {
                const mc = this.moveCubies[G1_MOVES[k]];
                for (let i = 0; i < 4; i++) nextSL[i] = tmpSL[mc.ep[8 + i] - 8];
                this.slepG1Move[p * 10 + k] = rankPerm4(nextSL);
            }
        }

        // Phase 2 pruning tables
        this.cpSlepPrun = this.bfs2D(40320, 24, 0, 0, this.cpG1Move, this.slepG1Move, 10);
        this.udepSlepPrun = this.bfs2D(40320, 24, 0, 0, this.udepG1Move, this.slepG1Move, 10);

        this.twoPhaseReady = true;
    }

    bfs2D(sizeA, sizeB, solvedA, solvedB, moveA, moveB, stride) {
        const total = sizeA * sizeB;
        const dist = new Uint8Array(total);
        dist.fill(0xFF);
        const queue = new Int32Array(total);
        let head = 0, tail = 0;
        const start = solvedA * sizeB + solvedB;
        dist[start] = 0;
        queue[tail++] = start;

        while (head < tail) {
            const cur = queue[head++];
            const a = Math.floor(cur / sizeB);
            const b = cur % sizeB;
            const nextD = dist[cur] + 1;
            const rowA = a * stride;
            const rowB = b * stride;
            for (let m = 0; m < stride; m++) {
                const na = moveA[rowA + m];
                const nb = moveB[rowB + m];
                const ni = na * sizeB + nb;
                if (dist[ni] === 0xFF) {
                    dist[ni] = nextD;
                    queue[tail++] = ni;
                }
            }
        }
        return dist;
    }

    estimateAdmissible(cubie) {
        this.initBrowserPDB();
        if (cubie.isSolved()) return 0;
        let h = this.cpPrun[cubie.cornerPermIndex()];
        const hc = this.coPrun[cubie.cornerOriIndex()];
        if (hc > h) h = hc;
        const he = this.eoPrun[cubie.edgeOriIndex()];
        if (he > h) h = he;
        for (let g = 0; g < 3; g++) {
            const hg = this.edge4Prun[g][cubie.edge4Index(g)];
            if (hg > h) h = hg;
        }
        return h;
    }

    getStatus() {
        this.initBrowserPDB();
        const memBytes = this.cpPrun.byteLength + this.coPrun.byteLength + this.eoPrun.byteLength +
            this.edge4Prun[0].byteLength + this.edge4Prun[1].byteLength + this.edge4Prun[2].byteLength +
            (this.twoPhaseReady ? (this.coSlicePrun.byteLength + this.eoSlicePrun.byteLength + this.cpSlepPrun.byteLength + this.udepSlepPrun.byteLength) : 0);
        return {
            ok: true,
            ready: true,
            engine: 'browser',
            heuristicMode: 'browser-pdb',
            cornerPDB: false,
            edge1PDB: false,
            edge2PDB: false,
            memoryBytes: memBytes,
            pdbReport: 'Client-side admissible PDBs (CornerPerm-8, CornerOri-7, EdgeOri-11, 3×Edge-4) + Kociemba Two-Phase'
        };
    }

    generateScramble(length = 10, seed = 0) {
        this.initBase();
        const safeLen = Math.max(1, Math.min(40, Number(length) || 10));
        let s = (Number(seed) || (Date.now() & 0xFFFFFFFF)) >>> 0;
        if (s === 0) s = 42;
        const nextRand = () => {
            s = (s + 0x6D2B79F5) >>> 0;
            let t = Math.imul(s ^ (s >>> 15), 1 | s);
            t = (t + Math.imul(t ^ (t >>> 7), 61 | t)) ^ t;
            return ((t ^ (t >>> 14)) >>> 0) / 4294967296;
        };

        const moves = [];
        const model = new LocalCubeModel(SOLVED_FACELETS);
        let prev = -1;
        for (let i = 0; i < safeLen; i++) {
            const cands = [];
            for (let m = 0; m < 18; m++) {
                if (!isMovePruned(prev, m)) cands.push(m);
            }
            const chosen = cands[Math.floor(nextRand() * cands.length)];
            moves.push(MOVE_NAMES[chosen]);
            model.applyMove(MOVE_NAMES[chosen]);
            prev = chosen;
        }
        return {
            ok: true,
            scramble: moves.join(' '),
            moves,
            facelets: model.getString()
        };
    }

    validate(facelets) {
        this.initBrowserPDB();
        const parsed = faceletStringToCubie(facelets);
        if (!parsed.ok) {
            return { ok: true, valid: false, solved: false, initialHeuristic: 0, error: parsed.error };
        }
        const solved = parsed.cubie.isSolved();
        return {
            ok: true,
            valid: true,
            solved,
            initialHeuristic: solved ? 0 : this.estimateAdmissible(parsed.cubie),
            error: ''
        };
    }

    solve({ algo = 'idastar', facelets = '', scramble = '', maxDepth = 20, timeoutMs = 20000, maxNodes = 5000000 }) {
        const parsed = facelets ? faceletStringToCubie(facelets) : parseScrambleToCubie(scramble);
        if (!parsed.ok) {
            return { ok: false, error: parsed.error };
        }

        const startCubie = parsed.cubie;
        const startFacelets = parsed.facelets;
        const norm = String(algo || 'idastar').toLowerCase();
        let res;
        if (norm === 'bfs') {
            res = this.solveBFS(startCubie, startFacelets, Math.min(maxDepth, 7), timeoutMs, Math.min(maxNodes, 500000));
        } else if (norm === 'dfs') {
            res = this.solveDFS(startCubie, startFacelets, Math.min(maxDepth, 6), timeoutMs, Math.min(maxNodes, 1500000));
        } else if (norm === 'iddfs') {
            res = this.solveIDDFS(startCubie, startFacelets, Math.min(maxDepth, 7), timeoutMs, Math.min(maxNodes, 1500000));
        } else if (norm === 'twophase' || norm === 'kociemba') {
            res = this.solveTwoPhase(startCubie, startFacelets, timeoutMs);
        } else {
            res = this.solveIDAStar(startCubie, startFacelets, maxDepth, timeoutMs, maxNodes);
        }
        return { ok: true, result: res };
    }

    solveBFS(start, startFacelets, maxDepth, timeoutMs, maxNodes) {
        this.initBase();
        const t0 = performance.now();
        if (start.isSolved()) {
            return this.makeResult('BFS', 'none', true, true, true, [], startFacelets, 0, 0, 1, 0, 0);
        }

        const pool = [{ state: start, parent: -1, move: -1, depth: 0 }];
        const visited = new Set([start.key()]);
        let head = 0, explored = 0, generated = 1, maxDepthSeen = 0;

        while (head < pool.length) {
            if (maxNodes > 0 && explored >= maxNodes) {
                return this.makeFail('BFS', 'none', explored, generated, maxDepthSeen + 1, performance.now() - t0, `BFS exceeded node limit (${maxNodes})`, false, true);
            }
            if (timeoutMs > 0 && (explored & 1023) === 0 && performance.now() - t0 >= timeoutMs) {
                return this.makeFail('BFS', 'none', explored, generated, maxDepthSeen + 1, performance.now() - t0, 'BFS timed out', true, false);
            }

            const cur = pool[head];
            const curIdx = head++;
            explored++;
            if (cur.depth > maxDepthSeen) maxDepthSeen = cur.depth;
            if (cur.depth >= maxDepth) continue;

            for (let m = 0; m < 18; m++) {
                if (isMovePruned(cur.move, m)) continue;
                const nxt = cur.state.clone();
                nxt.applyMove(m, this.moveCubies);
                generated++;
                if (nxt.isSolved()) {
                    const moves = [MOVE_NAMES[m]];
                    let p = curIdx;
                    while (p > 0) {
                        moves.push(MOVE_NAMES[pool[p].move]);
                        p = pool[p].parent;
                    }
                    moves.reverse();
                    return this.makeResult('BFS', 'none', true, true, true, moves, startFacelets, explored, generated, cur.depth + 1, 0, performance.now() - t0);
                }
                const k = nxt.key();
                if (!visited.has(k)) {
                    visited.add(k);
                    pool.push({ state: nxt, parent: curIdx, move: m, depth: cur.depth + 1 });
                }
            }
        }
        return this.makeFail('BFS', 'none', explored, generated, maxDepthSeen + 1, performance.now() - t0, `BFS reached max depth (${maxDepth})`);
    }

    solveDFS(start, startFacelets, maxDepth, timeoutMs, maxNodes) {
        this.initBase();
        const t0 = performance.now();
        if (start.isSolved()) {
            return this.makeResult('DFS', 'none', true, true, false, [], startFacelets, 0, 0, 1, 0, 0);
        }

        const path = [];
        const active = new Set([start.key()]);
        let explored = 0, generated = 0, timedOut = false, hitLimit = false;
        const self = this;

        function dfs(state, depth, prev) {
            if (maxNodes > 0 && explored >= maxNodes) { hitLimit = true; return false; }
            if (timeoutMs > 0 && (explored & 4095) === 0 && performance.now() - t0 >= timeoutMs) { timedOut = true; return false; }
            explored++;
            if (state.isSolved()) return true;
            if (depth >= maxDepth) return false;
            for (let m = 0; m < 18; m++) {
                if (isMovePruned(prev, m)) continue;
                const nxt = state.clone();
                nxt.applyMove(m, self.moveCubies);
                generated++;
                const k = nxt.key();
                if (active.has(k)) continue;
                active.add(k);
                path.push(MOVE_NAMES[m]);
                if (dfs(nxt, depth + 1, m)) return true;
                path.pop();
                active.delete(k);
                if (hitLimit || timedOut) return false;
            }
            return false;
        }

        const found = dfs(start, 0, -1);
        const ms = performance.now() - t0;
        if (found) {
            return this.makeResult('DFS', 'none', true, true, false, path, startFacelets, explored, generated, 1, 0, ms);
        }
        return this.makeFail('DFS', 'none', explored, generated, 1, ms, timedOut ? 'DFS timed out' : (hitLimit ? `DFS exceeded node limit (${maxNodes})` : `DFS found no solution within depth ${maxDepth}`), timedOut, hitLimit);
    }

    solveIDDFS(start, startFacelets, maxDepth, timeoutMs, maxNodes) {
        this.initBase();
        const t0 = performance.now();
        if (start.isSolved()) {
            return this.makeResult('IDDFS', 'none', true, true, true, [], startFacelets, 0, 0, 1, 0, 0);
        }

        const path = [];
        let explored = 0, generated = 0, timedOut = false, hitLimit = false;
        const self = this;

        function dls(state, rem, prev) {
            if (maxNodes > 0 && explored >= maxNodes) { hitLimit = true; return false; }
            if (timeoutMs > 0 && (explored & 4095) === 0 && performance.now() - t0 >= timeoutMs) { timedOut = true; return false; }
            explored++;
            if (rem === 0) return state.isSolved();
            for (let m = 0; m < 18; m++) {
                if (isMovePruned(prev, m)) continue;
                const nxt = state.clone();
                nxt.applyMove(m, self.moveCubies);
                generated++;
                path.push(MOVE_NAMES[m]);
                if (dls(nxt, rem - 1, m)) return true;
                path.pop();
                if (hitLimit || timedOut) return false;
            }
            return false;
        }

        let depthReached = 0;
        for (let d = 1; d <= maxDepth; d++) {
            depthReached = d;
            path.length = 0;
            if (dls(start, d, -1)) {
                return this.makeResult('IDDFS', 'none', true, true, true, path.slice(), startFacelets, explored, generated, depthReached, 0, performance.now() - t0);
            }
            if (hitLimit || timedOut) break;
        }
        return this.makeFail('IDDFS', 'none', explored, generated, depthReached, performance.now() - t0, timedOut ? 'IDDFS timed out' : (hitLimit ? `IDDFS exceeded node limit (${maxNodes})` : `IDDFS reached max depth ${maxDepth}`), timedOut, hitLimit);
    }

    solveIDAStar(start, startFacelets, maxDepth, timeoutMs, maxNodes) {
        this.initBrowserPDB();
        const t0 = performance.now();
        const h0 = this.estimateAdmissible(start);
        if (start.isSolved()) {
            return this.makeResult('IDA*', 'browser-pdb', true, true, true, [], startFacelets, 0, 0, 0, 0, 0);
        }

        const path = [];
        let explored = 0, generated = 0, timedOut = false, hitLimit = false;
        let bound = h0, iterations = 0;
        const self = this;

        function search(state, g, prev, stateNextBound) {
            if (maxNodes > 0 && explored >= maxNodes) { hitLimit = true; return false; }
            if (timeoutMs > 0 && (explored & 4095) === 0 && performance.now() - t0 >= timeoutMs) { timedOut = true; return false; }
            explored++;
            if (state.isSolved()) return true;

            const budget = bound - (g + 1);
            for (let m = 0; m < 18; m++) {
                if (isMovePruned(prev, m)) continue;
                const nxt = state.clone();
                nxt.applyMove(m, self.moveCubies);
                generated++;

                const h = self.estimateAdmissible(nxt);
                if (h > budget) {
                    const f = g + 1 + h;
                    if (f < stateNextBound.val) stateNextBound.val = f;
                    continue;
                }

                path.push(MOVE_NAMES[m]);
                if (search(nxt, g + 1, m, stateNextBound)) return true;
                path.pop();
                if (hitLimit || timedOut) return false;
            }
            return false;
        }

        while (bound <= maxDepth) {
            iterations++;
            const nextBound = { val: 1000000 };
            path.length = 0;
            if (search(start, 0, -1, nextBound)) {
                return this.makeResult('IDA*', 'browser-pdb', true, true, true, path.slice(), startFacelets, explored, generated, iterations, h0, performance.now() - t0);
            }
            if (hitLimit || timedOut || nextBound.val >= 1000000) break;
            bound = nextBound.val;
        }

        const ms = performance.now() - t0;
        const hint = ' (Try "Two-Phase" for fast ≤22-move browser solves of deep scrambles, or run node server.js locally for the 82.7 MB C++ Korf 3-PDB engine.)';
        return this.makeFail(
            'IDA*', 'browser-pdb', explored, generated, iterations, ms,
            (timedOut ? 'IDA* timed out' : (hitLimit ? `IDA* exceeded node limit (${maxNodes})` : `IDA* reached max depth ${maxDepth}`)) + hint,
            timedOut, hitLimit, h0
        );
    }

    solveTwoPhase(start, startFacelets, timeoutMs = 15000) {
        this.initTwoPhase();
        const t0 = performance.now();
        if (start.isSolved()) {
            return this.makeResult('Two-Phase', 'kociemba-2phase', true, true, false, [], startFacelets, 0, 0, 0, 0, 0);
        }

        const co0 = start.cornerOriIndex();
        const eo0 = start.edgeOriIndex();
        const sl0 = start.sliceIndex();
        const h1_0 = Math.max(this.coSlicePrun[co0 * 495 + sl0], this.eoSlicePrun[eo0 * 495 + sl0]);

        let explored = 0, generated = 0, iterations = 0;
        const path1 = [];
        const path2 = [];
        let solution = null;
        const self = this;

        function searchPhase2(cp, udep, slep, g, bound2, prevG1Move) {
            explored++;
            if (cp === 0 && udep === 0 && slep === 0) return true;
            if (g >= bound2) return false;
            const budget = bound2 - (g + 1);
            for (let k = 0; k < 10; k++) {
                const mv = G1_MOVES[k];
                if (isG1MovePruned(prevG1Move, mv)) continue;
                const ncp = self.cpG1Move[cp * 10 + k];
                const nud = self.udepG1Move[udep * 10 + k];
                const nsl = self.slepG1Move[slep * 10 + k];
                generated++;
                const h = Math.max(self.cpSlepPrun[ncp * 24 + nsl], self.udepSlepPrun[nud * 24 + nsl]);
                if (h > budget) continue;
                path2.push(mv);
                if (searchPhase2(ncp, nud, nsl, g + 1, bound2, mv)) return true;
                path2.pop();
            }
            return false;
        }

        function tryPhase2(depth1) {
            const g1State = start.clone();
            for (let i = 0; i < depth1; i++) g1State.applyMove(path1[i], self.moveCubies);
            const cp = g1State.cornerPermIndex();
            const udep = g1State.udEdgePermIndex();
            const slep = g1State.sliceEdgePermIndex();
            const h2 = Math.max(self.cpSlepPrun[cp * 24 + slep], self.udepSlepPrun[udep * 24 + slep]);
            const maxP2 = Math.min(18, 22 - depth1);
            for (let b2 = h2; b2 <= maxP2; b2++) {
                path2.length = 0;
                if (searchPhase2(cp, udep, slep, 0, b2, depth1 > 0 ? path1[depth1 - 1] : -1)) {
                    solution = path1.slice(0, depth1).concat(path2).map((m) => MOVE_NAMES[m]);
                    return true;
                }
            }
            return false;
        }

        function searchPhase1(co, eo, sl, g, bound1, prev) {
            if (performance.now() - t0 >= timeoutMs) return false;
            explored++;
            if (g === bound1) {
                if (co === 0 && eo === 0 && sl === 494) {
                    return tryPhase2(g);
                }
                return false;
            }
            const budget = bound1 - (g + 1);
            for (let m = 0; m < 18; m++) {
                if (isMovePruned(prev, m)) continue;
                const nco = self.coMove[co * 18 + m];
                const neo = self.eoMove[eo * 18 + m];
                const nsl = self.sliceMove[sl * 18 + m];
                generated++;
                const h = Math.max(self.coSlicePrun[nco * 495 + nsl], self.eoSlicePrun[neo * 495 + nsl]);
                if (h > budget) continue;
                path1.push(m);
                if (searchPhase1(nco, neo, nsl, g + 1, bound1, m)) return true;
                path1.pop();
                if (performance.now() - t0 >= timeoutMs) return false;
            }
            return false;
        }

        for (let b1 = h1_0; b1 <= 12; b1++) {
            iterations++;
            path1.length = 0;
            if (searchPhase1(co0, eo0, sl0, 0, b1, -1) && solution) {
                return this.makeResult('Two-Phase', 'kociemba-2phase', true, true, false, solution, startFacelets, explored, generated, iterations, h1_0, performance.now() - t0);
            }
            if (performance.now() - t0 >= timeoutMs) break;
        }

        return this.makeFail('Two-Phase', 'kociemba-2phase', explored, generated, iterations, performance.now() - t0, 'Two-Phase solver timed out', true, false, h1_0);
    }

    compare({ facelets = '', scramble = '', maxDepth = 5, timeoutMs = 3500, maxNodes = 800000 }) {
        const algos = ['bfs', 'dfs', 'iddfs', 'idastar'];
        const results = algos.map((a) => {
            const resp = this.solve({
                algo: a,
                facelets,
                scramble,
                maxDepth: a === 'idastar' ? 12 : (a === 'dfs' ? Math.min(maxDepth, 5) : maxDepth),
                timeoutMs,
                maxNodes: a === 'idastar' ? 2500000 : maxNodes
            });
            return resp.ok ? resp.result : this.makeFail(a.toUpperCase(), 'none', 0, 0, 0, 0, resp.error);
        });
        return { ok: true, results };
    }

    benchmark({ maxDepth = 7, trials = 1 }) {
        this.initBrowserPDB();
        const rows = [];
        const safeMax = Math.max(1, Math.min(10, Number(maxDepth) || 7));
        const safeTrials = Math.max(1, Math.min(2, Number(trials) || 1));
        const shallowMax = Math.min(4, safeMax);

        for (let d = 1; d <= safeMax; d++) {
            for (let t = 0; t < safeTrials; t++) {
                const sc = this.generateScramble(d, 1000 + d * 97 + t * 13);
                const algos = d <= shallowMax ? ['bfs', 'dfs', 'iddfs', 'idastar'] : (d <= 7 ? ['idastar', 'twophase'] : ['twophase']);
                for (const a of algos) {
                    const r = this.solve({
                        algo: a,
                        facelets: sc.facelets,
                        maxDepth: a === 'dfs' ? d : (a === 'idastar' ? d + 2 : 20),
                        timeoutMs: 4000,
                        maxNodes: 1500000
                    }).result;
                    rows.push({
                        depth: d,
                        trial: t + 1,
                        scramble: sc.scramble,
                        algorithm: r.algorithm,
                        solved: r.solved,
                        length: r.solutionLength,
                        nodes: r.nodesExplored,
                        elapsedMs: r.elapsedMs,
                        note: r.solved ? (r.optimalGuaranteed ? 'optimal' : 'valid') : r.error
                    });
                }
            }
        }
        return { ok: true, heuristicMode: 'browser-pdb + 2phase', rows };
    }

    makeResult(algorithm, heuristicMode, solved, verifiedFlag, optimalGuaranteed, moves, startFacelets, nodesExplored, nodesGenerated, iterations, initialHeuristic, elapsedMs) {
        const check = verifySolutionMoves(startFacelets, moves);
        return {
            solved: solved && check.solved,
            verified: verifiedFlag && check.solved,
            optimalGuaranteed,
            timedOut: false,
            hitNodeLimit: false,
            algorithm,
            heuristicMode,
            solution: moves.join(' '),
            solutionMoves: moves,
            solutionLength: moves.length,
            nodesExplored,
            nodesGenerated,
            iterations,
            initialHeuristic,
            elapsedMs: Number(elapsedMs.toFixed(3)),
            memoryBytes: 0,
            error: '',
            facelets: check.facelets
        };
    }

    makeFail(algorithm, heuristicMode, nodesExplored, nodesGenerated, iterations, elapsedMs, error, timedOut = false, hitNodeLimit = false, initialHeuristic = 0) {
        return {
            solved: false,
            verified: false,
            optimalGuaranteed: false,
            timedOut,
            hitNodeLimit,
            algorithm,
            heuristicMode,
            solution: '',
            solutionMoves: [],
            solutionLength: 0,
            nodesExplored,
            nodesGenerated,
            iterations,
            initialHeuristic,
            elapsedMs: Number(elapsedMs.toFixed(3)),
            memoryBytes: 0,
            error
        };
    }
}
