'use strict';

const http = require('http');
const fs = require('fs');
const path = require('path');
const { spawn } = require('child_process');

const PORT = Number(process.env.PORT || 3000);
const ROOT_DIR = __dirname;
const FRONTEND_DIR = path.join(ROOT_DIR, 'frontend');
const DATA_DIR = path.join(ROOT_DIR, 'backend', 'data');
const SOLVER_BIN = path.join(
    ROOT_DIR,
    'build',
    process.platform === 'win32' ? 'rubiks_solver.exe' : 'rubiks_solver'
);

const MIME_TYPES = {
    '.html': 'text/html; charset=utf-8',
    '.css': 'text/css; charset=utf-8',
    '.js': 'application/javascript; charset=utf-8',
    '.json': 'application/json; charset=utf-8',
    '.svg': 'image/svg+xml',
    '.png': 'image/png',
    '.ico': 'image/x-icon'
};

// Persistent C++ solver worker speaking line-delimited JSON over stdin/stdout
class SolverWorker {
    constructor() {
        this.proc = null;
        this.ready = false;
        this.statusInfo = null;
        this.buffer = '';
        this.pending = new Map();
        this.reqCounter = 0;
        this.start();
    }

    start() {
        if (!fs.existsSync(SOLVER_BIN)) {
            console.error(`[SolverWorker] Binary not found at ${SOLVER_BIN}. Compile the C++ backend first.`);
            return;
        }
        this.ready = false;
        this.buffer = '';
        this.proc = spawn(SOLVER_BIN, ['--server', '--data-dir', DATA_DIR], {
            stdio: ['pipe', 'pipe', 'pipe']
        });

        this.proc.stdout.setEncoding('utf8');
        this.proc.stdout.on('data', (chunk) => {
            this.buffer += chunk;
            let nlIdx;
            while ((nlIdx = this.buffer.indexOf('\n')) !== -1) {
                const line = this.buffer.slice(0, nlIdx).trim();
                this.buffer = this.buffer.slice(nlIdx + 1);
                if (!line) continue;
                this.handleLine(line);
            }
        });

        this.proc.stderr.setEncoding('utf8');
        this.proc.stderr.on('data', (chunk) => {
            process.stderr.write(`[C++] ${chunk}`);
        });

        this.proc.on('exit', (code) => {
            console.warn(`[SolverWorker] Process exited with code ${code}`);
            this.ready = false;
            this.proc = null;
            for (const { reject, timer } of this.pending.values()) {
                clearTimeout(timer);
                reject(new Error('Solver process exited unexpectedly'));
            }
            this.pending.clear();
        });
    }

    handleLine(line) {
        let msg;
        try {
            msg = JSON.parse(line);
        } catch (err) {
            console.error('[SolverWorker] Invalid JSON from backend:', line);
            return;
        }

        if (msg.type === 'ready') {
            this.ready = true;
            this.statusInfo = msg;
            console.log(
                `[SolverWorker] Ready | heuristic=${msg.heuristicMode} | memory=${(msg.memoryBytes / (1024 * 1024)).toFixed(2)} MB | ${msg.pdbReport}`
            );
            return;
        }

        const entry = this.pending.get(msg.id);
        if (entry) {
            clearTimeout(entry.timer);
            this.pending.delete(msg.id);
            entry.resolve(msg);
        }
    }

    send(payload, timeoutMs = 45000) {
        return new Promise((resolve, reject) => {
            if (!this.proc || !this.ready) {
                reject(new Error('C++ solver worker is not ready. Ensure build/rubiks_solver is compiled.'));
                return;
            }
            const id = `req_${++this.reqCounter}`;
            const timer = setTimeout(() => {
                this.pending.delete(id);
                reject(new Error('Solver request timed out'));
            }, timeoutMs);
            this.pending.set(id, { resolve, reject, timer });
            this.proc.stdin.write(JSON.stringify({ id, ...payload }) + '\n');
        });
    }

    runBenchmark(maxDepth = 9, trials = 1) {
        return new Promise((resolve, reject) => {
            if (!fs.existsSync(SOLVER_BIN)) {
                reject(new Error('Solver binary not found'));
                return;
            }
            const safeDepth = Math.max(1, Math.min(12, Number(maxDepth) || 9));
            const safeTrials = Math.max(1, Math.min(3, Number(trials) || 1));
            const bench = spawn(
                SOLVER_BIN,
                ['--benchmark', '--max-depth', String(safeDepth), '--trials', String(safeTrials), '--json', '--data-dir', DATA_DIR],
                { stdio: ['ignore', 'pipe', 'pipe'] }
            );
            let stdout = '';
            let stderr = '';
            bench.stdout.setEncoding('utf8');
            bench.stderr.setEncoding('utf8');
            bench.stdout.on('data', (d) => (stdout += d));
            bench.stderr.on('data', (d) => (stderr += d));
            bench.on('error', reject);
            bench.on('close', (code) => {
                if (code !== 0) {
                    reject(new Error(stderr || `Benchmark exited with code ${code}`));
                    return;
                }
                try {
                    resolve(JSON.parse(stdout));
                } catch (err) {
                    reject(new Error('Failed to parse benchmark JSON output'));
                }
            });
        });
    }
}

const worker = new SolverWorker();

function sendJson(res, statusCode, data) {
    const body = JSON.stringify(data);
    res.writeHead(statusCode, {
        'Content-Type': 'application/json; charset=utf-8',
        'Access-Control-Allow-Origin': '*',
        'Access-Control-Allow-Headers': 'Content-Type',
        'Access-Control-Allow-Methods': 'GET, POST, OPTIONS'
    });
    res.end(body);
}

function readJsonBody(req) {
    return new Promise((resolve, reject) => {
        let data = '';
        req.on('data', (chunk) => {
            data += chunk;
            if (data.length > 1024 * 64) {
                reject(new Error('Request body too large'));
                req.destroy();
            }
        });
        req.on('end', () => {
            if (!data) return resolve({});
            try {
                resolve(JSON.parse(data));
            } catch (err) {
                reject(new Error('Invalid JSON body'));
            }
        });
        req.on('error', reject);
    });
}

function serveStatic(req, res, pathname) {
    let relPath = pathname === '/' ? '/index.html' : pathname;
    const safePath = path.normalize(path.join(FRONTEND_DIR, relPath));
    if (!safePath.startsWith(FRONTEND_DIR)) {
        res.writeHead(403);
        res.end('Forbidden');
        return;
    }
    fs.readFile(safePath, (err, content) => {
        if (err) {
            res.writeHead(404, { 'Content-Type': 'text/plain; charset=utf-8' });
            res.end('Not found');
            return;
        }
        const ext = path.extname(safePath).toLowerCase();
        res.writeHead(200, { 'Content-Type': MIME_TYPES[ext] || 'application/octet-stream' });
        res.end(content);
    });
}

const server = http.createServer(async (req, res) => {
    const urlObj = new URL(req.url, `http://${req.headers.host || 'localhost'}`);
    const pathname = urlObj.pathname;

    if (req.method === 'OPTIONS') {
        res.writeHead(204, {
            'Access-Control-Allow-Origin': '*',
            'Access-Control-Allow-Headers': 'Content-Type',
            'Access-Control-Allow-Methods': 'GET, POST, OPTIONS'
        });
        res.end();
        return;
    }

    try {
        if (pathname === '/api/status' && req.method === 'GET') {
            if (!worker.ready) {
                return sendJson(res, 200, { ok: false, ready: false, error: 'C++ solver worker starting or missing binary' });
            }
            const status = await worker.send({ cmd: 'status' }, 5000);
            return sendJson(res, 200, { ...status, ready: true });
        }

        if (pathname === '/api/scramble' && req.method === 'POST') {
            const body = await readJsonBody(req);
            const resp = await worker.send({
                cmd: 'scramble',
                length: Number(body.length) || 12,
                seed: Number(body.seed) || 0
            });
            return sendJson(res, 200, resp);
        }

        if (pathname === '/api/validate' && req.method === 'POST') {
            const body = await readJsonBody(req);
            const resp = await worker.send({
                cmd: 'validate',
                facelets: String(body.facelets || '')
            });
            return sendJson(res, 200, resp);
        }

        if (pathname === '/api/solve' && req.method === 'POST') {
            const body = await readJsonBody(req);
            const resp = await worker.send({
                cmd: 'solve',
                algo: String(body.algo || 'idastar'),
                facelets: String(body.facelets || ''),
                scramble: String(body.scramble || ''),
                maxDepth: Number(body.maxDepth) || 20,
                maxNodes: body.maxNodes !== undefined ? Number(body.maxNodes) : 50000000,
                timeoutMs: body.timeoutMs !== undefined ? Number(body.timeoutMs) : 30000
            }, Math.max(45000, (Number(body.timeoutMs) || 30000) + 5000));
            return sendJson(res, 200, resp);
        }

        if (pathname === '/api/compare' && req.method === 'POST') {
            const body = await readJsonBody(req);
            const resp = await worker.send({
                cmd: 'compare',
                facelets: String(body.facelets || ''),
                scramble: String(body.scramble || ''),
                maxDepth: Number(body.maxDepth) || 7,
                timeoutMs: Number(body.timeoutMs) || 4000,
                maxNodes: Number(body.maxNodes) || 2000000
            }, 60000);
            return sendJson(res, 200, resp);
        }

        if (pathname === '/api/benchmark' && req.method === 'POST') {
            const body = await readJsonBody(req);
            const data = await worker.runBenchmark(body.maxDepth || 8, body.trials || 1);
            return sendJson(res, 200, { ok: true, ...data });
        }

        serveStatic(req, res, pathname);
    } catch (err) {
        sendJson(res, 500, { ok: false, error: err.message || String(err) });
    }
});

server.listen(PORT, () => {
    console.log(`Rubik's Cube Solver Web App running at http://localhost:${PORT}`);
});

process.on('SIGINT', () => {
    if (worker.proc) {
        try { worker.proc.stdin.write('{"id":"exit","cmd":"quit"}\n'); } catch (_) {}
        worker.proc.kill();
    }
    process.exit(0);
});
