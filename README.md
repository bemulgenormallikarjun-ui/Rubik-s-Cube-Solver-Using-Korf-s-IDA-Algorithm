# Rubik's Cube Solver 🧩

An interactive **3×3 Rubik's Cube Solver** built using C++ and JavaScript, powered by advanced search algorithms and Korf's IDA* algorithm with Pattern Databases. The project combines an optimized solving engine with an interactive Three.js 3D interface for cube visualization, solution playback, and algorithm performance comparison.

## Features

- **Interactive 3D Visualization:** Realistic Rubik's Cube with smooth layer rotations and camera controls using Three.js.
- **Multiple Solving Algorithms:** Implementation of BFS, DFS, IDDFS, and IDA* for exploring and comparing different search strategies.
- **Korf's IDA* Algorithm:** Heuristic-based optimal search using admissible Pattern Database heuristics.
- **Pattern Databases:** Three databases covering all 8 corners and two groups of 6 edges, using compact 4-bit storage.
- **Custom Scrambles:** Generate random scrambles or enter custom move sequences.
- **Step-by-Step Solution Playback:** Visualize solutions with play, pause, next, previous, reset, and speed controls.
- **Cube Validation:** Interactive 54-sticker cube input with checks for valid cube configurations.
- **Performance Dashboard:** Compare algorithms using execution time, explored nodes, and solution length.
- **Browser-Based Solver:** JavaScript solving engine allows the application to run directly on GitHub Pages without requiring a backend.

## Technology Stack

| Technology | Application |
|---|---|
| C++ | Core solving engine and search algorithms |
| JavaScript | Frontend logic and browser-based solver |
| Three.js | Interactive 3D cube rendering |
| HTML5 | Application structure |
| CSS3 | Styling and responsive interface |
| Node.js | Local backend integration |
| CMake / Makefile | Build automation |

## Algorithms Implemented

| Algorithm | Description |
|---|---|
| **BFS** | Explores states level by level and guarantees shortest solutions. |
| **DFS** | Uses depth-limited search with low memory consumption but does not guarantee optimality. |
| **IDDFS** | Combines depth-first search with iterative deepening to find shortest solutions. |
| **IDA\*** | Uses heuristic-guided iterative deepening to efficiently search for optimal solutions. |

## Korf's IDA* with Pattern Databases

The core solving engine implements Korf's Iterative Deepening A* algorithm using the evaluation function:

\[
f(n) = g(n) + h(n)
\]

Where:

- \(g(n)\) represents the number of moves taken from the initial state.
- \(h(n)\) estimates the remaining moves required to solve the cube.
- \(f(n)\) represents the estimated total solution cost.

The heuristic combines three Pattern Databases:

\[
h(n)=\max(h_{corner},h_{edge1},h_{edge2})
\]

### Pattern Database Configuration

| Database | Coverage | Entries |
|---|---|---:|
| Corner Database | All 8 corners | 88,179,840 |
| Edge Database 1 | 6 edges | 42,577,920 |
| Edge Database 2 | Remaining 6 edges | 42,577,920 |

Each database stores exact subproblem distances using compact 4-bit entries. Their maximum heuristic value provides an admissible estimate that guides IDA* towards optimal solutions.

## Future Improvements

- WebAssembly integration for running the C++ solver directly in the browser.
- Multithreaded IDA* search for improved performance.
- Advanced move ordering and transposition table optimization.
- Enhanced solving performance for deeper scrambles.

---

## Live Demo
Rubik's Cube Solver – Try It Live : 
https://bemulgenormallikarjun-ui.github.io/Rubik-s-Cube-Solver-Using-Korf-s-IDA-Algorithm/
