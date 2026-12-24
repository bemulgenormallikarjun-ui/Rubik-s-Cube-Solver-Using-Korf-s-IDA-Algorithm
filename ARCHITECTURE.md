# System Architecture

## 1. High-Level Overview

```
+----------------------------------------------------------------------+
|  Browser (HTML5 / CSS3 / Vanilla JS / Three.js)                      |
|  - Interactive 3D Cube (cube3d.js)                                   |
|  - Playback Controls & Manual 54-Sticker Net (script.js)             |
|  - REST Client (solver.js)                                           |
+---------------------------------+------------------------------------+
                                  | HTTP JSON (/api/*)
                                  v
+----------------------------------------------------------------------+
|  Node.js Local API Bridge (server.js)                                |
|  - Serves static files from frontend/                                |
|  - Manages persistent C++ worker (rubiks_solver --server)            |
+---------------------------------+------------------------------------+
                                  | Line-delimited JSON (stdin / stdout)
                                  v
+----------------------------------------------------------------------+
|  C++17-Compatible Solving Engine (build/rubiks_solver)               |
|  - Dual Representation: Cube (54 facelets) <-> CubieCube (8c + 12e)  |
|  - MoveGenerator (same-face & canonical opposite-face pruning)       |
|  - PatternDatabase (nibble-packed Corner-8 + dual Edge-6 PDBs)       |
|  - Heuristic: h(s) = max(h_corner8, h_edge6_1, h_edge6_2)            |
|  - Solvers: BFSSolver, DFSSolver, IDDFSSolver, IDAStarSolver         |
+----------------------------------------------------------------------+
```

## 2. Cube Representation & Exact Mapping

- **Canonical Coordinate System (Right-Handed)**:
  - `+Y` = Up (`U`, White), `-Y` = Down (`D`, Yellow)
  - `+Z` = Front (`F`, Green), `-Z` = Back (`B`, Blue)
  - `+X` = Right (`R`, Red), `-X` = Left (`L`, Orange)
- **`Cube` (Facelet Model)**: 54 `uint8_t` stickers in `U, R, F, D, L, B` order (9 row-major stickers per face looking from outside). Used for UI visualization, manual input, and independent solution cross-verification.
- **`CubieCube` (Group-Theoretic Model)**:
  - `cp[8]`, `co[8]`: 8 corner permutations (`0..7`) and cyclic orientations (`0, 1, 2`).
  - `ep[12]`, `eo[12]`: 12 edge permutations (`0..11`) and flip orientations (`0, 1`).
  - All 18 move cubies are derived directly from `Cube::applyMove()` in `CubieCube::initTables()`, guaranteeing exact equivalence between backend facelets, backend cubies, and frontend Three.js rendering.
- **Validation Invariants**:
  1. 54 valid facelets, canonical centers `U, R, F, D, L, B`, exactly 9 stickers per color.
  2. Valid corner triplets and edge pairs (no impossible/mirrored cubies).
  3. Sum of corner orientations `≡ 0 (mod 3)`.
  4. Sum of edge orientations `≡ 0 (mod 2)`.
  5. Corner permutation parity `==` edge permutation parity.

## 3. Korf-Style Pattern Databases

All three databases use a **nibble-packed array** (4 bits per entry, `0xF` unvisited sentinel):

| Database | Tracked Cubies | Exact State Count | Packed Size | Max HTM Depth |
|---|---|---|---|---|
| `corner.pdb` | All 8 corners | `8! × 3^7 = 88,179,840` | `42.05 MB` | `11` |
| `edge1.pdb` | `{UR, UF, UL, UB, DR, DF}` | `P(12,6) × 2^6 = 42,577,920` | `20.30 MB` | `10` |
| `edge2.pdb` | `{DL, DB, FR, FL, BL, BR}` | `P(12,6) × 2^6 = 42,577,920` | `20.30 MB` | `10` |

### Admissibility & Optimality
- Every single face turn affects corners, edge group 1, and edge group 2 simultaneously.
- Because the three PDBs store the **exact shortest distance** (in Half-Turn Metric) to solve their respective subproblems, taking `max(h_corner, h_edge1, h_edge2)` is **strictly admissible and consistent** (never overestimates the remaining moves).
- Therefore, `IDAStarSolver` mathematically guarantees an **HTM-optimal** solution whenever it completes without hitting a node/time limit.

### Fast Generation Optimizations
- **Amortized coordinate transitions**: `Edge6` BFS unranks each partial permutation once and applies all 64 orientation masks in a tight loop using precomputed position maps and flip masks.
- **Hybrid forward-backward BFS**: Switches from forward expansion to backward scanning once remaining unvisited states drop below half the visited count, exiting on the first neighbor match.
- **Short-circuit heuristic evaluation**: In `IDAStarSolver`, each PDB is checked sequentially against `budget = bound - g`, pruning immediately on the first violation to avoid unnecessary random-memory lookups.

## 4. Persistent Worker Protocol

`server.js` spawns `build/rubiks_solver --server --data-dir backend/data` once at startup. The PDBs (~82.65 MB) stay resident in RAM, so individual `/api/solve` requests skip disk loading completely. Requests and responses are single-line JSON messages correlated by a unique `id`.
