import {
    FACE_COLORS,
    SOLVED_FACELETS,
    LocalCubeModel,
    RubiksCube3D,
    invertMoveString
} from './cube3d.js';
import { SolverAPI } from './solver.js';

const ALL_MOVES = [
    'U', "U'", 'U2',
    'D', "D'", 'D2',
    'L', "L'", 'L2',
    'R', "R'", 'R2',
    'F', "F'", 'F2',
    'B', "B'", 'B2'
];

const ALGO_INFO = {
    idastar: 'Uses f(n) = g(n) + h(n) with admissible Pattern Databases (82.7 MB Korf 3-PDB locally via C++, or compact 600 KB browser PDBs on GitHub Pages). Guaranteed optimal HTM when completed.',
    twophase: 'Kociemba-style G0 → G1 → Solved solver running directly in the browser. Solves any legal 20-move scramble in milliseconds (typically 18–22 moves, near-optimal).',
    bfs: 'Explores states level by level using a hash-based visited set. Guaranteed optimal HTM solution, but memory grows exponentially (recommended for depth ≤ 5).',
    iddfs: 'Repeats depth-limited DFS from depth 1 upward. Guaranteed optimal with minimal memory, but re-explores nodes without heuristic guidance (depth ≤ 5).',
    dfs: 'Depth-limited search with active-path cycle detection. Uses minimal memory, but does NOT guarantee shortest solution and can explore irrelevant subtrees.'
};

const api = new SolverAPI();
let cube3d = null;

// Application state
let currentScrambleMoves = [];
let solutionMoves = [];
let baseFaceletsBeforeSolve = SOLVED_FACELETS;
let animStep = 0; // 0..solutionMoves.length
let isPlaying = false;
let isBusy = false;

// Manual net editor state
let selectedBrush = 'U';
let netFacelets = SOLVED_FACELETS.split('');

// DOM helpers
const $ = (id) => document.getElementById(id);

function init3D() {
    try {
        cube3d = new RubiksCube3D($('cube-viewport'));
    } catch (err) {
        console.error('Failed to initialize Three.js:', err);
        $('webgl-fallback').classList.remove('hidden');
    }
}

function setBusy(busy, label) {
    isBusy = busy;
    $('btn-solve').disabled = busy;
    $('btn-scramble').disabled = busy;
    $('btn-reset').disabled = busy;
    $('btn-apply-scramble').disabled = busy;
    document.querySelectorAll('.move-btn').forEach((b) => (b.disabled = busy));
    if (label !== undefined) {
        $('solve-btn-label').textContent = label;
    } else if (!busy) {
        $('solve-btn-label').textContent = 'Solve Cube';
    }
}

function updateCubeBadges() {
    const facelets = cube3d ? cube3d.getFacelets() : netFacelets.join('');
    const solved = facelets === SOLVED_FACELETS;
    const badge = $('cube-state-badge');
    badge.textContent = solved ? 'Solved' : 'Scrambled';
    badge.className = `chip ${solved ? 'chip-solved' : 'chip-scrambled'}`;

    const depthLabel = $('scramble-depth-label');
    if (solved) {
        depthLabel.textContent = 'Ready';
    } else if (currentScrambleMoves.length > 0) {
        depthLabel.textContent = `${currentScrambleMoves.length} move scramble`;
    } else {
        depthLabel.textContent = 'Custom state';
    }
}

function showAlert(el, msg, kind = 'error') {
    if (!msg) {
        el.classList.add('hidden');
        return;
    }
    el.textContent = msg;
    el.className = `alert alert-${kind}`;
    el.classList.remove('hidden');
}

function formatNumber(n) {
    return Number(n).toLocaleString();
}

function updatePlaybackUI() {
    const total = solutionMoves.length;
    const hasSolution = total > 0;

    $('btn-anim-reset').disabled = !hasSolution || animStep === 0;
    $('btn-anim-prev').disabled = !hasSolution || animStep === 0;
    $('btn-anim-next').disabled = !hasSolution || animStep >= total;
    $('btn-anim-play').disabled = !hasSolution;

    $('play-icon').innerHTML = isPlaying ? '&#10074;&#10074;' : '&#9654;';
    $('play-label').textContent = isPlaying ? 'Pause' : 'Play';

    $('anim-step-label').textContent = `Step ${animStep} / ${total}`;
    const activeMove = animStep > 0 ? solutionMoves[animStep - 1] : '—';
    $('anim-current-move').textContent = activeMove;
    const pct = hasSolution ? (animStep / total) * 100 : 0;
    $('anim-progress-fill').style.width = `${pct}%`;

    document.querySelectorAll('.move-chip').forEach((chip, idx) => {
        chip.classList.toggle('done', idx < animStep - 1);
        chip.classList.toggle('active', idx === animStep - 1);
    });
}

function renderSolutionChips() {
    const wrap = $('solution-chips');
    wrap.innerHTML = '';
    solutionMoves.forEach((mv, idx) => {
        const chip = document.createElement('button');
        chip.type = 'button';
        chip.className = 'move-chip';
        chip.textContent = mv;
        chip.title = `Jump to step ${idx + 1}`;
        chip.addEventListener('click', () => jumpToStep(idx + 1));
        wrap.appendChild(chip);
    });
}

function clearSolution() {
    isPlaying = false;
    solutionMoves = [];
    animStep = 0;
    $('solution-card').classList.add('hidden');
    showAlert($('solve-error'), '');
    updatePlaybackUI();
}

async function jumpToStep(targetStep) {
    if (!cube3d || solutionMoves.length === 0) return;
    isPlaying = false;
    cube3d.cancelAnimations();
    const model = new LocalCubeModel(baseFaceletsBeforeSolve);
    model.applyMoves(solutionMoves.slice(0, targetStep));
    cube3d.applyFacelets(model.getString());
    animStep = targetStep;
    updatePlaybackUI();
    updateCubeBadges();
}

async function stepForward() {
    if (!cube3d || animStep >= solutionMoves.length) return;
    const mv = solutionMoves[animStep];
    animStep++;
    updatePlaybackUI();
    await cube3d.animateMove(mv);
    updateCubeBadges();
}

async function stepBackward() {
    if (!cube3d || animStep <= 0) return;
    isPlaying = false;
    animStep--;
    const inv = invertMoveString(solutionMoves[animStep]);
    updatePlaybackUI();
    await cube3d.animateMove(inv);
    updateCubeBadges();
}

async function togglePlay() {
    if (!cube3d || solutionMoves.length === 0) return;
    if (isPlaying) {
        isPlaying = false;
        updatePlaybackUI();
        return;
    }
    if (animStep >= solutionMoves.length) {
        await jumpToStep(0);
    }
    isPlaying = true;
    updatePlaybackUI();
    while (isPlaying && animStep < solutionMoves.length) {
        await stepForward();
        if (isPlaying && animStep < solutionMoves.length) {
            await new Promise((r) => setTimeout(r, Math.max(40, 120 / cube3d.speed)));
        }
    }
    isPlaying = false;
    updatePlaybackUI();
}

// Backend / Engine status check (auto-detects local C++ vs GitHub Pages browser mode)
async function refreshStatus() {
    try {
        const s = await api.getStatus();
        const pill = $('backend-status');
        if (s.ready && s.engine === 'cpp') {
            pill.className = 'status-pill status-online';
            $('backend-status-text').textContent = 'C++ Engine Online';
            const mb = (s.memoryBytes / (1024 * 1024)).toFixed(1);
            $('pdb-badge').textContent = `PDB: ${s.heuristicMode} (${mb} MB)`;
            $('pdb-badge').title = s.pdbReport || '';
        } else if (s.ready && s.engine === 'browser') {
            pill.className = 'status-pill status-online';
            $('backend-status-text').textContent = 'Browser Engine Live';
            const kb = Math.round((s.memoryBytes || 0) / 1024);
            $('pdb-badge').textContent = `PDB: browser-pdb (${kb} KB) + 2-Phase`;
            $('pdb-badge').title = s.pdbReport || '';
            // Default to Two-Phase in static browser mode so 10-16 move scrambles solve instantly
            $('algo-select').value = 'twophase';
            $('algo-desc').textContent = ALGO_INFO.twophase;
        } else {
            pill.className = 'status-pill status-warn';
            $('backend-status-text').textContent = 'Engine Not Ready';
            $('pdb-badge').textContent = 'PDB: offline';
        }
    } catch (_) {
        $('backend-status').className = 'status-pill status-error';
        $('backend-status-text').textContent = 'Engine Error';
        $('pdb-badge').textContent = 'Check console';
    }
}

// Move buttons
function buildMoveButtons() {
    const grid = $('move-buttons');
    ALL_MOVES.forEach((mv) => {
        const btn = document.createElement('button');
        btn.type = 'button';
        btn.className = 'move-btn';
        btn.textContent = mv;
        btn.addEventListener('click', async () => {
            if (!cube3d || isBusy) return;
            clearSolution();
            currentScrambleMoves = [];
            await cube3d.animateMove(mv);
            syncNetFromCube();
            updateCubeBadges();
        });
        grid.appendChild(btn);
    });
}

// Manual cube net editor
function buildColorPalette() {
    const wrap = $('color-palette');
    const names = { U: 'White', R: 'Red', F: 'Green', D: 'Yellow', L: 'Orange', B: 'Blue' };
    Object.entries(names).forEach(([code, label]) => {
        const btn = document.createElement('button');
        btn.type = 'button';
        btn.className = `swatch ${code === selectedBrush ? 'active' : ''}`;
        btn.innerHTML = `<span class="swatch-box" style="background:${FACE_COLORS[code]}"></span><span>${code}</span>`;
        btn.title = `${label} (${code})`;
        btn.addEventListener('click', () => {
            selectedBrush = code;
            document.querySelectorAll('.swatch').forEach((el) => el.classList.remove('active'));
            btn.classList.add('active');
        });
        wrap.appendChild(btn);
    });
}

function renderCubeNet() {
    const net = $('cube-net');
    net.innerHTML = '';
    // Grid placement: (row, col) in 3x4 cross layout
    const layout = [
        { face: 0, row: 1, col: 2, label: 'U' },
        { face: 4, row: 2, col: 1, label: 'L' },
        { face: 2, row: 2, col: 2, label: 'F' },
        { face: 1, row: 2, col: 3, label: 'R' },
        { face: 5, row: 2, col: 4, label: 'B' },
        { face: 3, row: 3, col: 2, label: 'D' }
    ];

    layout.forEach(({ face, row, col, label }) => {
        const box = document.createElement('div');
        box.className = 'net-face';
        box.style.gridRow = String(row);
        box.style.gridColumn = String(col);

        for (let i = 0; i < 9; i++) {
            const idx = face * 9 + i;
            const st = document.createElement('button');
            st.type = 'button';
            const isCenter = i === 4;
            st.className = `net-sticker ${isCenter ? 'center' : ''}`;
            st.style.background = FACE_COLORS[netFacelets[idx]] || '#333';
            if (isCenter) st.textContent = label;
            st.addEventListener('click', () => {
                if (isCenter) return;
                netFacelets[idx] = selectedBrush;
                st.style.background = FACE_COLORS[selectedBrush];
                $('facelet-string').value = netFacelets.join('');
            });
            box.appendChild(st);
        }
        net.appendChild(box);
    });

    $('facelet-string').value = netFacelets.join('');
}

function syncNetFromCube() {
    if (!cube3d) return;
    netFacelets = cube3d.getFacelets().split('');
    renderCubeNet();
}

// Actions
async function handleScramble() {
    if (!cube3d || isBusy) return;
    clearSolution();
    const len = Number($('scramble-slider').value);
    try {
        const resp = await api.generateScramble(len);
        if (!resp.ok) throw new Error(resp.error || 'Scramble failed');
        currentScrambleMoves = resp.moves;
        $('applied-scramble-text').textContent = resp.scramble;
        $('applied-scramble-box').classList.remove('hidden');
        cube3d.applyFacelets(resp.facelets);
        syncNetFromCube();
        updateCubeBadges();
    } catch (err) {
        showAlert($('solve-error'), err.message, 'error');
    }
}

async function handleApplyCustomScramble() {
    if (!cube3d || isBusy) return;
    const raw = $('custom-scramble').value.trim();
    if (!raw) return;
    const tokens = raw.split(/\s+/);
    const valid = tokens.every((t) => /^[UDLRFB](2|')?$/i.test(t));
    if (!valid) {
        showAlert($('solve-error'), 'Invalid move notation. Use space-separated moves like: R U R\' U\' F2', 'error');
        return;
    }
    const normalized = tokens.map((t) => t[0].toUpperCase() + t.slice(1));
    clearSolution();
    currentScrambleMoves = normalized;
    $('applied-scramble-text').textContent = normalized.join(' ');
    $('applied-scramble-box').classList.remove('hidden');

    const model = new LocalCubeModel(SOLVED_FACELETS);
    model.applyMoves(normalized);
    cube3d.applyFacelets(model.getString());
    syncNetFromCube();
    updateCubeBadges();
}

function handleResetCube() {
    if (!cube3d) return;
    clearSolution();
    currentScrambleMoves = [];
    $('applied-scramble-box').classList.add('hidden');
    cube3d.applyFacelets(SOLVED_FACELETS);
    syncNetFromCube();
    updateCubeBadges();
}

async function handleSolve() {
    if (!cube3d || isBusy) return;
    clearSolution();
    const algo = $('algo-select').value;
    const maxDepth = Number($('param-max-depth').value) || 20;
    const timeoutMs = (Number($('param-timeout').value) || 20) * 1000;
    baseFaceletsBeforeSolve = cube3d.getFacelets();

    setBusy(true, 'Solving…');
    try {
        const resp = await api.solve({
            algo,
            facelets: baseFaceletsBeforeSolve,
            maxDepth,
            timeoutMs
        });
        if (!resp.ok) throw new Error(resp.error || 'Solver error');
        const r = resp.result;

        if (!r.solved) {
            showAlert($('solve-error'), r.error || 'No solution found within limits.', 'error');
            return;
        }

        solutionMoves = r.solutionMoves || [];
        animStep = 0;

        $('metric-length').textContent = `${r.solutionLength} moves`;
        $('metric-time').textContent = r.elapsedMs < 1 ? `${r.elapsedMs.toFixed(3)} ms` : `${r.elapsedMs.toFixed(2)} ms`;
        $('metric-nodes').textContent = formatNumber(r.nodesExplored);
        $('metric-iter').textContent = String(r.iterations);
        $('metric-h0').textContent = String(r.initialHeuristic);
        $('metric-heur').textContent = r.heuristicMode;

        const verBadge = $('verified-badge');
        verBadge.textContent = r.verified ? 'Verified ✓' : 'Unverified';
        verBadge.className = `badge ${r.verified ? 'badge-ok' : 'badge-warn'}`;

        const optBadge = $('optimal-badge');
        if (r.optimalGuaranteed) {
            optBadge.textContent = 'Optimal HTM';
            optBadge.className = 'badge badge-info';
        } else if (r.algorithm === 'Two-Phase') {
            optBadge.textContent = 'Near-Optimal';
            optBadge.className = 'badge badge-info';
        } else {
            optBadge.textContent = 'Non-Optimal';
            optBadge.className = 'badge badge-warn';
        }

        renderSolutionChips();
        $('solution-card').classList.remove('hidden');
        updatePlaybackUI();

        if (solutionMoves.length === 0) {
            showAlert($('solve-error'), 'Cube is already solved (0 moves needed).', 'ok');
        }
    } catch (err) {
        showAlert($('solve-error'), err.message, 'error');
    } finally {
        setBusy(false);
    }
}

async function handleValidateFacelets() {
    const str = $('facelet-string').value.replace(/\s+/g, '').toUpperCase();
    try {
        const r = await api.validate(str);
        if (r.valid) {
            showAlert(
                $('validation-result'),
                r.solved
                    ? 'Valid solved cube state (h₀ = 0).'
                    : `Valid reachable cube state! Admissible lower bound h₀ = ${r.initialHeuristic} moves.`,
                'ok'
            );
            netFacelets = str.split('');
            renderCubeNet();
        } else {
            showAlert($('validation-result'), r.error || 'Invalid cube state.', 'error');
        }
    } catch (err) {
        showAlert($('validation-result'), err.message, 'error');
    }
}

async function handleLoadFacelets() {
    const str = $('facelet-string').value.replace(/\s+/g, '').toUpperCase();
    try {
        const r = await api.validate(str);
        if (!r.valid) {
            showAlert($('validation-result'), r.error || 'Cannot apply invalid cube state.', 'error');
            return;
        }
        clearSolution();
        currentScrambleMoves = [];
        $('applied-scramble-box').classList.add('hidden');
        cube3d.applyFacelets(str);
        netFacelets = str.split('');
        renderCubeNet();
        updateCubeBadges();
        showAlert($('validation-result'), 'Cube state validated and applied to 3D cube.', 'ok');
    } catch (err) {
        showAlert($('validation-result'), err.message, 'error');
    }
}

// Charts & Benchmarks
function renderBarChart(containerId, items, getValue, formatValue, useLog = false) {
    const el = $(containerId);
    el.innerHTML = '';
    const values = items.map((it) => (it.solved ? Math.max(0, getValue(it)) : 0));
    const maxVal = Math.max(1, ...values.map((v) => (useLog ? Math.log10(v + 1) : v)));

    items.forEach((it) => {
        const v = getValue(it);
        const scaled = it.solved ? (useLog ? Math.log10(Math.max(0, v) + 1) : v) : 0;
        const pct = it.solved ? Math.max(4, (scaled / maxVal) * 100) : 0;
        const cls = it.algorithm.toLowerCase().replace('*', 'star');

        const row = document.createElement('div');
        row.className = 'bar-row';
        row.innerHTML = `
            <span class="bar-label">${it.algorithm}</span>
            <div class="bar-track"><div class="bar-fill ${cls}" style="width:${pct.toFixed(1)}%"></div></div>
            <span class="bar-val">${it.solved ? formatValue(v) : 'limit'}</span>
        `;
        el.appendChild(row);
    });
}

function renderBenchmarkTable(rows) {
    const tbody = $('bench-table-body');
    tbody.innerHTML = '';
    rows.forEach((r) => {
        const tr = document.createElement('tr');
        const status = r.solved ? (r.optimalGuaranteed || r.note === 'optimal' ? 'optimal' : 'valid') : 'limit/timeout';
        tr.innerHTML = `
            <td>${r.depth !== undefined ? r.depth : 'cur'}</td>
            <td>${r.algorithm}</td>
            <td>${r.solved ? (r.solutionLength !== undefined ? r.solutionLength : r.length) : '—'}</td>
            <td>${formatNumber(r.nodesExplored !== undefined ? r.nodesExplored : r.nodes)}</td>
            <td>${Number(r.elapsedMs).toFixed(2)}</td>
            <td>${status}</td>
        `;
        tbody.appendChild(tr);
    });
    $('bench-table-wrap').classList.remove('hidden');
}

async function handleCompareCurrent() {
    if (!cube3d) return;
    const facelets = cube3d.getFacelets();
    const limitDepth = Number($('bench-shallow-depth').value) || 5;
    showAlert($('bench-status'), 'Running BFS, DFS, IDDFS, and IDA* on current cube state…', 'info');
    try {
        const resp = await api.compare({ facelets, maxDepth: limitDepth, timeoutMs: 4000 });
        if (!resp.ok) throw new Error(resp.error || 'Comparison failed');
        const results = resp.results;
        renderBarChart('chart-nodes', results, (r) => r.nodesExplored, (v) => formatNumber(v), true);
        renderBarChart('chart-time', results, (r) => r.elapsedMs, (v) => `${v.toFixed(2)} ms`, false);
        renderBarChart('chart-length', results, (r) => r.solutionLength, (v) => `${v} moves`, false);
        $('compare-charts').classList.remove('hidden');
        renderBenchmarkTable(results);
        const engineLabel = api.mode === 'cpp' ? 'C++ backend' : 'browser engine';
        showAlert($('bench-status'), `Comparison complete using live ${engineLabel} measurements.`, 'ok');
    } catch (err) {
        showAlert($('bench-status'), err.message, 'error');
    }
}

async function handleRunSuite() {
    const maxDepth = Number($('bench-max-depth').value) || 8;
    showAlert($('bench-status'), `Running live benchmark suite (depths 1..${maxDepth})…`, 'info');
    $('btn-run-benchmark').disabled = true;
    try {
        const resp = await api.benchmark({ maxDepth, trials: 1 });
        if (!resp.ok) throw new Error(resp.error || 'Benchmark failed');
        renderBenchmarkTable(resp.rows);
        // Show charts for the deepest shallow comparison depth available
        const shallowRows = resp.rows.filter((r) => r.depth === Math.min(4, maxDepth));
        if (shallowRows.length > 0) {
            renderBarChart('chart-nodes', shallowRows, (r) => r.nodes, (v) => formatNumber(v), true);
            renderBarChart('chart-time', shallowRows, (r) => r.elapsedMs, (v) => `${v.toFixed(2)} ms`, false);
            renderBarChart('chart-length', shallowRows, (r) => r.length, (v) => `${v} moves`, false);
            $('compare-charts').classList.remove('hidden');
        }
        showAlert($('bench-status'), `Benchmark suite finished (heuristic: ${resp.heuristicMode}).`, 'ok');
    } catch (err) {
        showAlert($('bench-status'), err.message, 'error');
    } finally {
        $('btn-run-benchmark').disabled = false;
    }
}

// Tabs
function bindTabs() {
    document.querySelectorAll('.tab').forEach((tab) => {
        tab.addEventListener('click', () => {
            const target = tab.dataset.tab;
            document.querySelectorAll('.tab').forEach((t) => {
                t.classList.toggle('active', t === tab);
                t.setAttribute('aria-selected', t === tab ? 'true' : 'false');
            });
            document.querySelectorAll('.tab-pane').forEach((p) => {
                p.classList.toggle('active', p.id === `tab-${target}`);
            });
        });
    });
}

function bindEvents() {
    $('btn-reset-view').addEventListener('click', () => cube3d && cube3d.resetView());
    $('btn-scramble').addEventListener('click', handleScramble);
    $('btn-reset').addEventListener('click', handleResetCube);
    $('btn-apply-scramble').addEventListener('click', handleApplyCustomScramble);
    $('btn-solve').addEventListener('click', handleSolve);

    $('scramble-slider').addEventListener('input', (e) => {
        $('scramble-slider-val').textContent = e.target.value;
    });

    $('algo-select').addEventListener('change', (e) => {
        $('algo-desc').textContent = ALGO_INFO[e.target.value] || '';
        if (e.target.value === 'bfs' || e.target.value === 'iddfs') {
            $('param-max-depth').value = '6';
        } else if (e.target.value === 'dfs') {
            $('param-max-depth').value = '5';
        } else {
            $('param-max-depth').value = '20';
        }
    });

    $('speed-slider').addEventListener('input', (e) => {
        const s = Number(e.target.value);
        $('speed-label').textContent = `${s}x`;
        if (cube3d) cube3d.speed = s;
    });

    $('btn-anim-reset').addEventListener('click', () => jumpToStep(0));
    $('btn-anim-prev').addEventListener('click', stepBackward);
    $('btn-anim-next').addEventListener('click', stepForward);
    $('btn-anim-play').addEventListener('click', togglePlay);

    $('btn-copy-solution').addEventListener('click', async () => {
        if (!solutionMoves.length) return;
        await navigator.clipboard.writeText(solutionMoves.join(' '));
        $('btn-copy-solution').textContent = 'Copied!';
        setTimeout(() => ($('btn-copy-solution').textContent = 'Copy'), 1400);
    });

    $('btn-validate-facelets').addEventListener('click', handleValidateFacelets);
    $('btn-load-facelets').addEventListener('click', handleLoadFacelets);
    $('btn-sync-from-cube').addEventListener('click', () => {
        syncNetFromCube();
        showAlert($('validation-result'), 'Synced net from current 3D cube state.', 'info');
    });
    $('btn-reset-net').addEventListener('click', () => {
        netFacelets = SOLVED_FACELETS.split('');
        renderCubeNet();
        showAlert($('validation-result'), '');
    });

    $('btn-compare-current').addEventListener('click', handleCompareCurrent);
    $('btn-run-benchmark').addEventListener('click', handleRunSuite);
}

// Boot
init3D();
buildMoveButtons();
buildColorPalette();
renderCubeNet();
bindTabs();
bindEvents();
updatePlaybackUI();
updateCubeBadges();
refreshStatus();
