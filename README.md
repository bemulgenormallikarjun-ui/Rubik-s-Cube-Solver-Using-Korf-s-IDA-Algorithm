# Rubik's Cube Solver — Korf's IDA* & Pattern Databases

A full-stack **3×3×3 Rubik's Cube Solver** powered by a modular **C++** solving engine implementing **Richard Korf's Iterative Deepening A\* (IDA\*)** algorithm with **genuine nibble-packed Pattern Databases** (`8-corner` + dual `6-edge` databases covering all 20 moving cubies), paired with an interactive **Three.js 3D web interface** and live **algorithm performance dashboard**.

> **Runs Live on GitHub Pages (No Backend Required!)**
> GitHub Pages only serves static files, so [`frontend/engine.js`](frontend/engine.js) provides a complete pure-JavaScript client-side engine (BFS, DFS, IDDFS, admissible `browser-pdb` IDA\*, and a fast Kociemba-style Two-Phase solver that solves any 20-move cube in milliseconds). When run locally via `node server.js`, the UI automatically detects and connects to the full **82.65 MB C++ Korf 3-PDB backend** instead.

---

## Features

- **Dual Cube Representation** (`Cube` 54-sticker facelets ↔ `CubieCube` 8 corners + 12 edges) with mathematically verified round-trip conversion and complete solvability validation (color counts, cubie validity, corner twist mod 3, edge flip mod 2, and permutation parity).
- **All 18 Standard Moves (HTM)**: `U, D, L, R, F, B` including clockwise, inverse (`'`), and double (`2`) turns, guaranteed equivalent across C++ facelets, C++ cubies, and JavaScript Three.js rendering.
- **Four Solving Algorithms**:
  - **BFS** (Breadth-First Search with hash-based visited-state pruning — optimal, exponential memory)
  - **DFS** (Depth-Limited Search with active-path cycle detection — minimal memory, non-optimal)
  - **IDDFS** (Iterative Deepening DFS — optimal, minimal memory, re-explores states)
  - **IDA\*** (Genuine Korf-style Iterative Deepening A\* with admissible Pattern Databases — optimal HTM when completed without timeout)
- **Authentic Korf Pattern Databases** (~82.65 MB total nibble-packed, generated in ~9.3s and cached to disk with header checksum verification):
  - **Corner-8 PDB**: `8! × 3^7 = 88,179,840` entries (`42.05 MB`, max depth `11`)
  - **Edge-6 Group 1 PDB** (`UR, UF, UL, UB, DR, DF`): `P(12,6) × 2^6 = 42,577,920` entries (`20.30 MB`, max depth `10`)
  - **Edge-6 Group 2 PDB** (`DL, DB, FR, FL, BL, BR`): `P(12,6) × 2^6 = 42,577,920` entries (`20.30 MB`, max depth `10`)
- **Interactive Dark-Themed 3D Frontend**:
  - Orbitable Three.js Rubik's Cube with smooth layer pivot animations
  - Scramble generator (depth 1–16), custom sequence input, and manual 18-move deck
  - Interactive 2D unfolded **54-sticker cube net** with live parity validation
  - Step-by-step solution playback (Play/Pause, Next, Previous, Reset, Speed control, clickable move chips)
  - Live **Performance Dashboard** with bar charts comparing BFS, DFS, IDDFS, and IDA\* on real backend measurements
- **Automated Unit Test Suite** (19 assertions covering group identities `(R U)^105` and `(R U R' U')^6`, inverses, conversions, validation, transition tables, rank/unrank bijections, admissibility, and all 4 solvers).

---

## Technology Stack

| Layer | Technologies |
|---|---|
| **Backend Solver** | C++17-compatible C++14/17, STL, CMake / Makefile |
| **Algorithms & Heuristics** | BFS, DFS, IDDFS, Korf's IDA\*, Nibble-Packed Pattern Databases, Lehmer Ranking |
| **Local API Bridge** | Node.js (zero external npm dependencies) — persistent JSON-lines worker over stdin/stdout |
| **Frontend & 3D** | HTML5, CSS3, ES Modules JavaScript, Three.js (OrbitControls) |

---

## Project Structure

```text
Rubiks-Cube-Solver/
  backend/
    include/
      Cube.h
      CubieCube.h
      MoveGenerator.h
      Heuristic.h
      PatternDatabase.h
      Solver.h
    src/
      Cube.cpp
      CubieCube.cpp
      MoveGenerator.cpp
      Heuristic.cpp
      PatternDatabase.cpp
      Solver.cpp
      BFS.cpp
      DFS.cpp
      IDDFS.cpp
      IDAStar.cpp
      main.cpp
    tests/
      test_runner.cpp
    data/
      .gitkeep
      corner.pdb       (generated, gitignored)
      edge1.pdb        (generated, gitignored)
      edge2.pdb        (generated, gitignored)
  frontend/
    index.html
    style.css
    script.js
    cube3d.js
    solver.js
    engine.js          (client-side JS engine for GitHub Pages)
    .nojekyll
  .github/
    workflows/
      pages.yml        (automated GitHub Pages deployment)
  docs/
    ARCHITECTURE.md
  index.html           (redirect fallback to ./frontend/)
  server.js
  CMakeLists.txt
  Makefile
  README.md
  .gitignore
```

---

## Architecture

See [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md) for the full component diagram, coordinate conventions, validation invariants, and worker protocol.

In brief, `server.js` spawns `build/rubiks_solver --server --data-dir backend/data` once at startup so the 82.65 MB pattern databases stay resident in RAM. Every frontend solve/validate/scramble/compare request is dispatched over line-delimited JSON to the C++ process with zero disk reload overhead.

---

## Algorithm Explanations

### 1. Breadth-First Search (BFS)
Explores states strictly by increasing distance from the start using a hash-based visited set (`CompactKey`, 20 bytes/state). Guarantees shortest Half-Turn Metric (HTM) solutions, but RAM and node count grow exponentially (`O(b^d)`).

### 2. Depth-First Search (DFS)
Depth-limited DFS with active-path cycle detection. Uses `O(d)` memory, but plunges down irrelevant subtrees without guidance and **does not guarantee optimality**.

### 3. Iterative Deepening DFS (IDDFS)
Runs depth-limited DFS for `depth = 1, 2, ...` until solved. Combines DFS's `O(d)` memory usage with BFS's shortest-path optimality, but re-expands earlier depths without a heuristic.

### 4. Korf's IDA\* Algorithm
Evaluates every node using:

$$f(n) = g(n) + h(n)$$

where `g(n)` is the number of moves applied so far and `h(n)` is the admissible heuristic estimate of remaining moves:

$$h(s) = \max\big(h_{\text{corner8}}(s),\; h_{\text{edge6}_1}(s),\; h_{\text{edge6}_2}(s)\big)$$

- Starts with `bound = h(start)`.
- Expands depth-first while `f(n) <= bound`, tracking the smallest pruned `f(n) > bound` as the next threshold.
- Applies **same-face pruning** and **opposite-face canonical ordering** (`U` before `D`, `L` before `R`, `F` before `B`), lowering average branching factor from `18` to `~13.34`.
- Uses **short-circuit PDB lookup**: checks Corner-8, Edge-6 Group 1, and Edge-6 Group 2 sequentially against `bound - g`, pruning immediately on the first violation.
- **Optimality Guarantee**: Because every PDB stores exact optimal subproblem distances in HTM and no single face turn can reduce any subproblem distance by more than 1, `h(s)` is strictly admissible and consistent. Any solution found without hitting a timeout or node limit is mathematically guaranteed HTM-optimal.
- **Honest Distinction from Simplified IDA\***: If PDB files are missing, the engine automatically switches to `admissible-fallback` (still admissible, based on misplaced cubies and Manhattan bounds) and explicitly labels the active heuristic mode in both CLI and UI output.

---

## Pattern Database Details

Each database stores exact HTM distances packed into **4 bits per entry** (`0xF` = unvisited sentinel), generated via amortized forward-backward level-by-level BFS:

| Database | Cubies Covered | Total States | Packed Size | Max Depth | Measured Gen Time |
|---|---|---:|---:|---:|---:|
| `corner.pdb` | All 8 corners | 88,179,840 | 42.05 MB | 11 | 4.89 s |
| `edge1.pdb` | `{UR, UF, UL, UB, DR, DF}` | 42,577,920 | 20.30 MB | 10 | 2.23 s |
| `edge2.pdb` | `{DL, DB, FR, FL, BL, BR}` | 42,577,920 | 20.30 MB | 10 | 2.18 s |

The generated Corner-8 distance distribution matches the classic published Rubik's Cube corner counts exactly (`1, 18, 243, 2874, 28000, 205416, 1168516, 5402628, 20776176, 45391616, 15139616, 64736`; sum = `88,179,840`).

---

## Installation & Compilation (VS Code Terminal Commands)

### Option A: Direct `g++` (Windows MinGW / Linux / macOS)

```powershell
# 1. Create build directory
mkdir build

# 2. Compile the solver binary
g++ -std=c++14 -O3 -Wall -Wextra -Ibackend/include backend/src/Cube.cpp backend/src/CubieCube.cpp backend/src/MoveGenerator.cpp backend/src/PatternDatabase.cpp backend/src/Heuristic.cpp backend/src/Solver.cpp backend/src/BFS.cpp backend/src/DFS.cpp backend/src/IDDFS.cpp backend/src/IDAStar.cpp backend/src/main.cpp -o build/rubiks_solver.exe

# 3. Compile the unit test suite
g++ -std=c++14 -O3 -Wall -Wextra -Ibackend/include backend/src/Cube.cpp backend/src/CubieCube.cpp backend/src/MoveGenerator.cpp backend/src/PatternDatabase.cpp backend/src/Heuristic.cpp backend/src/Solver.cpp backend/src/BFS.cpp backend/src/DFS.cpp backend/src/IDDFS.cpp backend/src/IDAStar.cpp backend/tests/test_runner.cpp -o build/rubiks_tests.exe
```

*(On Linux/macOS, omit `.exe` and optionally pass `-std=c++17`.)*

### Option B: CMake (C++17)

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build
ctest --test-dir build --output-on-failure
```

### Option C: Makefile

```bash
make all
make test
make pdb
make run
```

---

## Running the Application

```powershell
# 1. Generate and cache Korf pattern databases (~9s, ~82.65 MB in backend/data/)
./build/rubiks_solver.exe --build-pdb --data-dir backend/data

# 2. Run all unit tests
./build/rubiks_tests.exe

# 3. Inspect loaded heuristic and PDB status
./build/rubiks_solver.exe --info --data-dir backend/data

# 4. Solve a scramble directly from the CLI
./build/rubiks_solver.exe --solve --algo idastar --scramble "R U F' L2 D B' R2 U' F L D2 B" --data-dir backend/data

# 5. Start the web server & open http://localhost:3000
node server.js
```

---

## Measured Benchmarks

All figures below were captured directly from `./build/rubiks_solver.exe` on **Windows (MinGW.org GCC 6.3.0, 32-bit, `-O3`, single-threaded)** with `korf-3pdb` loaded.

### Algorithm Comparison (Shallow Depths, `--benchmark --max-depth 11 --trials 1`)

| Depth | Algorithm | Solved | Solution Length | Nodes Explored | Time (ms) | Status |
|---:|---|---|---:|---:|---:|---|
| 4 | BFS | yes | 4 | 2,440 | 4.157 | optimal |
| 4 | DFS | yes | 4 | 31,420 | 4.992 | valid |
| 4 | IDDFS | yes | 4 | 35,203 | 1.003 | optimal |
| 4 | **IDA\*** | yes | 4 | **5** | **0.000** | optimal |
| 5 | BFS | yes | 5 | 13,514 | 46.126 | optimal |
| 5 | DFS | yes | 5 | 144,452 | 24.483 | valid |
| 5 | IDDFS | yes | 5 | 194,991 | 4.019 | optimal |
| 5 | **IDA\*** | yes | 5 | **6** | **0.000** | optimal |
| 8 | **IDA\*** | yes | 8 | 12 | 0.000 | optimal |
| 9 | **IDA\*** | yes | 9 | 126 | 0.000 | optimal |
| 10 | **IDA\*** | yes | 10 | 50 | 0.000 | optimal |
| 11 | **IDA\*** | yes | 11 | 4,183 | 9.612 | optimal |

*(Note: `0.000 ms` indicates completion faster than timer/display precision at the millisecond-rounded scale.)*

### Deeper Individual IDA\* Runs (`korf-3pdb`)

| Scramble Length | Initial `h0` | Solved | Length | Nodes Explored | Time | Outcome |
|---:|---:|---|---:|---:|---:|---|
| 12 | 10 | yes | 12 | 14,188 | 35.008 ms | verified optimal |
| 14 | 8 | yes | 14 | 2,745,973 | 7,835.039 ms | verified optimal |
| 15 | 9 | no | — | 4,857,856 | 15,023.121 ms | timed out (15s cap) |

### Benchmarking Methodology
- Every scramble is generated deterministically from fixed seeds using `MoveGenerator::generateScramble()`.
- Node counts measure actual expanded states during search.
- Solutions are independently cross-verified on both `CubieCube` and `Cube` facelet representations.
- Random 15–20 move scrambles can require minutes to hours for strictly optimal single-threaded Korf IDA\* with 6-edge PDBs; the solver enforces explicit node/time limits and never fakes optimality on timed-out runs.

---

## Deploy Live on GitHub Pages

This project is pre-configured to run **100% live on GitHub Pages** with zero server setup:

- [`frontend/solver.js`](frontend/solver.js) automatically detects static hosting (`*.github.io`, `file:`, or unreachable `/api/status`) and switches seamlessly to [`frontend/engine.js`](frontend/engine.js).
- [`.github/workflows/pages.yml`](.github/workflows/pages.yml) deploys `./frontend` automatically on every push to `main`.
- Root [`index.html`](index.html) also redirects to `./frontend/` if you ever deploy from branch root instead of GitHub Actions.

### Step 1: Push to GitHub

```powershell
git init
git add .
git commit -m "Initial commit: Rubik's Cube Solver (Korf IDA* + 3D UI + GitHub Pages)"
git branch -M main
git remote add origin https://github.com/<YOUR_USERNAME>/<YOUR_REPO_NAME>.git
git push -u origin main
```

### Step 2: Enable GitHub Pages

1. Open your repository on GitHub.
2. Go to **Settings → Pages**.
3. Under **Build and deployment → Source**, choose **GitHub Actions**.
4. Wait ~30 seconds for the **Deploy GitHub Pages** workflow to finish under the **Actions** tab.
5. Your live app will be available at `https://<YOUR_USERNAME>.github.io/<YOUR_REPO_NAME>/`.

> **Note**: Large generated `backend/data/*.pdb` files (`82.65 MB`) and compiled `build/` binaries are excluded by `.gitignore` so the repository stays lightweight. Local users can regenerate them anytime with `./build/rubiks_solver.exe --build-pdb --data-dir backend/data`.

---

## Screenshots

Run `node server.js` and open `http://localhost:3000` to capture screenshots of:
- *Main 3D Cube Solver View (Dashboard + Playback Bar)*
- *Manual 54-Sticker Net Input & Parity Validation*
- *Live Performance Comparison Charts (BFS vs DFS vs IDDFS vs IDA\*)*

*(Add images under `docs/screenshots/` and link them here for your GitHub repository.)*

---

## Future Improvements

- **7-Edge Pattern Databases + Cube Symmetry Reduction (48× octahedral symmetries)** to boost average `h(s)` and solve random 17–20 move scrambles much faster.
- **64-bit / Multithreaded Search** with parallel top-level IDA\* subtree expansion.
- **Kociemba Two-Phase Solver** option for sub-second near-optimal solves of arbitrary 20-move WCA scrambles.
- **WebAssembly Build (`emcc`)** to run the C++ engine directly inside the browser without a local Node.js bridge.
- **Move-Ordering & Transposition Table** caching for high-threshold IDA\* iterations.
