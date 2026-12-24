// Dual-mode solver client:
//   1. Local C++ Backend (via Node.js server.js) — full 82.65 MB Korf 3-PDB engine.
//   2. Pure Client-Side Browser Engine (engine.js) — automatic fallback on GitHub Pages
//      and any static host with zero backend required.

import { BrowserCubeEngine } from './engine.js';

function isStaticHost() {
    if (typeof window === 'undefined') return true;
    const host = window.location.hostname || '';
    const proto = window.location.protocol || '';
    const params = new URLSearchParams(window.location.search);
    if (params.get('mode') === 'browser') return true;
    if (proto === 'file:') return true;
    if (host.endsWith('.github.io') || host.endsWith('.netlify.app') || host.endsWith('.vercel.app') || host.endsWith('.pages.dev')) {
        return true;
    }
    return false;
}

export class SolverAPI {
    constructor(baseUrl = '') {
        this.baseUrl = baseUrl;
        this.mode = 'detecting'; // 'cpp' | 'browser'
        this.browserEngine = new BrowserCubeEngine();
        this.detectPromise = null;
    }

    async ensureMode() {
        if (this.mode !== 'detecting') return this.mode;
        if (!this.detectPromise) {
            this.detectPromise = this.detectBackend();
        }
        return this.detectPromise;
    }

    async detectBackend() {
        if (isStaticHost()) {
            this.mode = 'browser';
            return 'browser';
        }
        try {
            const controller = new AbortController();
            const timer = setTimeout(() => controller.abort(), 1200);
            const res = await fetch(`${this.baseUrl}/api/status`, {
                signal: controller.signal,
                cache: 'no-store'
            });
            clearTimeout(timer);
            const ct = res.headers.get('content-type') || '';
            if (res.ok && ct.includes('application/json')) {
                const data = await res.json();
                if (data && data.ready) {
                    this.mode = 'cpp';
                    this.cachedStatus = { ...data, engine: 'cpp' };
                    return 'cpp';
                }
            }
        } catch (_) {
            // Static host or local server not running -> seamlessly use browser engine
        }
        this.mode = 'browser';
        return 'browser';
    }

    async request(path, options = {}) {
        const res = await fetch(`${this.baseUrl}${path}`, {
            headers: { 'Content-Type': 'application/json' },
            ...options
        });
        let data;
        try {
            data = await res.json();
        } catch (_) {
            throw new Error(`Unexpected response from server (${res.status})`);
        }
        if (!res.ok && data && data.error) {
            throw new Error(data.error);
        }
        return data;
    }

    async getStatus() {
        const mode = await this.ensureMode();
        if (mode === 'cpp') {
            if (this.cachedStatus) {
                const s = this.cachedStatus;
                this.cachedStatus = null;
                return s;
            }
            const data = await this.request('/api/status');
            return { ...data, engine: 'cpp' };
        }
        return this.browserEngine.getStatus();
    }

    async generateScramble(length = 10, seed = 0) {
        const mode = await this.ensureMode();
        if (mode === 'cpp') {
            return this.request('/api/scramble', {
                method: 'POST',
                body: JSON.stringify({ length, seed })
            });
        }
        return this.browserEngine.generateScramble(length, seed);
    }

    async validate(facelets) {
        const mode = await this.ensureMode();
        if (mode === 'cpp') {
            return this.request('/api/validate', {
                method: 'POST',
                body: JSON.stringify({ facelets })
            });
        }
        return this.browserEngine.validate(facelets);
    }

    async solve({ algo = 'idastar', facelets = '', scramble = '', maxDepth = 20, timeoutMs = 20000, maxNodes = 50000000 }) {
        const mode = await this.ensureMode();
        // Two-Phase solver runs directly in the browser in both local and static modes
        if (mode === 'cpp' && String(algo).toLowerCase() !== 'twophase') {
            return this.request('/api/solve', {
                method: 'POST',
                body: JSON.stringify({ algo, facelets, scramble, maxDepth, timeoutMs, maxNodes })
            });
        }
        // Yield a frame so UI shows "Solving..." before synchronous JS search
        await new Promise((r) => setTimeout(r, 16));
        return this.browserEngine.solve({
            algo,
            facelets,
            scramble,
            maxDepth,
            timeoutMs,
            maxNodes: Math.min(maxNodes, 5000000)
        });
    }

    async compare({ facelets = '', scramble = '', maxDepth = 5, timeoutMs = 4000, maxNodes = 3000000 }) {
        const mode = await this.ensureMode();
        if (mode === 'cpp') {
            return this.request('/api/compare', {
                method: 'POST',
                body: JSON.stringify({ facelets, scramble, maxDepth, timeoutMs, maxNodes })
            });
        }
        await new Promise((r) => setTimeout(r, 16));
        return this.browserEngine.compare({
            facelets,
            scramble,
            maxDepth,
            timeoutMs,
            maxNodes: Math.min(maxNodes, 1200000)
        });
    }

    async benchmark({ maxDepth = 8, trials = 1 }) {
        const mode = await this.ensureMode();
        if (mode === 'cpp') {
            return this.request('/api/benchmark', {
                method: 'POST',
                body: JSON.stringify({ maxDepth, trials })
            });
        }
        await new Promise((r) => setTimeout(r, 16));
        return this.browserEngine.benchmark({ maxDepth, trials });
    }
}
