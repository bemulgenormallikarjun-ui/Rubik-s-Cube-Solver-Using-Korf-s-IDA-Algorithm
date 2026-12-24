import * as THREE from 'three';
import { OrbitControls } from 'three/addons/controls/OrbitControls.js';

// Canonical color palette matching backend faces U, R, F, D, L, B
export const FACE_COLORS = {
    U: '#f8fafc', // White (+Y)
    R: '#dc2626', // Red (+X)
    F: '#16a34a', // Green (+Z)
    D: '#facc15', // Yellow (-Y)
    L: '#ea580c', // Orange (-X)
    B: '#2563eb'  // Blue (-Z)
};

export const SOLVED_FACELETS = 'UUUUUUUUURRRRRRRRRFFFFFFFFFDDDDDDDDDLLLLLLLLLBBBBBBBBB';

// Exact sticker-index <-> 3D grid coordinate mapping matching backend/src/Cube.cpp
// Returns { x, y, z, normal: [nx, ny, nz] } for facelet index 0..53
function faceletIndexToCoord(idx) {
    const face = Math.floor(idx / 9);
    const local = idx % 9;
    const row = Math.floor(local / 3);
    const col = local % 3;
    switch (face) {
        case 0: return { x: col - 1, y: 1, z: row - 1, normal: [0, 1, 0] };       // U
        case 1: return { x: 1, y: 1 - row, z: 1 - col, normal: [1, 0, 0] };       // R
        case 2: return { x: col - 1, y: 1 - row, z: 1, normal: [0, 0, 1] };       // F
        case 3: return { x: col - 1, y: -1, z: 1 - row, normal: [0, -1, 0] };     // D
        case 4: return { x: -1, y: 1 - row, z: col - 1, normal: [-1, 0, 0] };     // L
        case 5: return { x: 1 - col, y: 1 - row, z: -1, normal: [0, 0, -1] };     // B
        default: return { x: 0, y: 0, z: 0, normal: [0, 1, 0] };
    }
}

// Pure JS facelet engine identical to backend/src/Cube.cpp for instant UI state sync
export class LocalCubeModel {
    constructor(facelets = SOLVED_FACELETS) {
        this.facelets = facelets.split('');
    }

    clone() {
        return new LocalCubeModel(this.getString());
    }

    getString() {
        return this.facelets.join('');
    }

    setString(str) {
        this.facelets = str.split('');
    }

    isSolved() {
        return this.getString() === SOLVED_FACELETS;
    }

    cycle4(a, b, c, d) {
        const f = this.facelets;
        const tmp = f[d];
        f[d] = f[c];
        f[c] = f[b];
        f[b] = f[a];
        f[a] = tmp;
    }

    rotateFaceCW(face) {
        const b = face * 9;
        this.cycle4(b + 0, b + 2, b + 8, b + 6);
        this.cycle4(b + 1, b + 5, b + 7, b + 3);
    }

    applyQuarterTurn(faceChar) {
        switch (faceChar) {
            case 'U':
                this.rotateFaceCW(0);
                this.cycle4(18, 36, 45, 9);
                this.cycle4(19, 37, 46, 10);
                this.cycle4(20, 38, 47, 11);
                break;
            case 'D':
                this.rotateFaceCW(3);
                this.cycle4(24, 15, 51, 42);
                this.cycle4(25, 16, 52, 43);
                this.cycle4(26, 17, 53, 44);
                break;
            case 'L':
                this.rotateFaceCW(4);
                this.cycle4(0, 18, 27, 53);
                this.cycle4(3, 21, 30, 50);
                this.cycle4(6, 24, 33, 47);
                break;
            case 'R':
                this.rotateFaceCW(1);
                this.cycle4(20, 2, 51, 29);
                this.cycle4(23, 5, 48, 32);
                this.cycle4(26, 8, 45, 35);
                break;
            case 'F':
                this.rotateFaceCW(2);
                this.cycle4(6, 9, 29, 44);
                this.cycle4(7, 12, 28, 41);
                this.cycle4(8, 15, 27, 38);
                break;
            case 'B':
                this.rotateFaceCW(5);
                this.cycle4(2, 36, 33, 17);
                this.cycle4(1, 39, 34, 14);
                this.cycle4(0, 42, 35, 11);
                break;
        }
    }

    applyMove(moveStr) {
        const tok = moveStr.trim();
        if (!tok) return;
        const f = tok[0].toUpperCase();
        const mod = tok.slice(1);
        const turns = mod === '2' ? 2 : (mod === "'" || mod === 'p' ? 3 : 1);
        for (let i = 0; i < turns; i++) {
            this.applyQuarterTurn(f);
        }
    }

    applyMoves(moves) {
        for (const m of moves) this.applyMove(m);
    }
}

export function invertMoveString(m) {
    const f = m[0].toUpperCase();
    const mod = m.slice(1);
    if (mod === '2') return `${f}2`;
    if (mod === "'") return f;
    return `${f}'`;
}

// Three.js interactive 3D cube renderer with smooth pivot animations
export class RubiksCube3D {
    constructor(container) {
        this.container = container;
        this.speed = 1.5;
        this.animating = false;
        this.queue = [];
        this.currentAnim = null;
        this.cubeModel = new LocalCubeModel();

        this.initScene();
        this.buildCubies();
        this.applyFacelets(SOLVED_FACELETS);

        this.resizeObserver = new ResizeObserver(() => this.resize());
        this.resizeObserver.observe(container);
        this.resize();
        this.animate();
    }

    initScene() {
        this.scene = new THREE.Scene();

        const width = this.container.clientWidth || 640;
        const height = this.container.clientHeight || 480;
        this.camera = new THREE.PerspectiveCamera(38, width / height, 0.1, 100);
        this.defaultCamPos = new THREE.Vector3(5.6, 4.4, 6.2);
        this.camera.position.copy(this.defaultCamPos);

        this.renderer = new THREE.WebGLRenderer({ antialias: true, alpha: true });
        this.renderer.setPixelRatio(Math.min(window.devicePixelRatio, 2));
        this.renderer.setSize(width, height);
        this.container.appendChild(this.renderer.domElement);

        this.controls = new OrbitControls(this.camera, this.renderer.domElement);
        this.controls.enableDamping = true;
        this.controls.dampingFactor = 0.08;
        this.controls.enablePan = false;
        this.controls.minDistance = 4.6;
        this.controls.maxDistance = 14;

        // Lighting
        const ambient = new THREE.AmbientLight(0xffffff, 0.72);
        this.scene.add(ambient);

        const keyLight = new THREE.DirectionalLight(0xffffff, 0.85);
        keyLight.position.set(8, 12, 10);
        this.scene.add(keyLight);

        const fillLight = new THREE.DirectionalLight(0x93c5fd, 0.42);
        fillLight.position.set(-9, -4, -6);
        this.scene.add(fillLight);

        this.cubeRoot = new THREE.Group();
        this.pivot = new THREE.Group();
        this.scene.add(this.cubeRoot);
        this.cubeRoot.add(this.pivot);
    }

    buildCubies() {
        this.cubies = [];
        this.stickerMats = new Map(); // key "x,y,z|nx,ny,nz" -> MeshStandardMaterial

        const bodyGeo = new THREE.BoxGeometry(0.955, 0.955, 0.955);
        const bodyMat = new THREE.MeshStandardMaterial({
            color: 0x0f1218,
            roughness: 0.45,
            metalness: 0.15
        });

        const stickerGeo = new THREE.PlaneGeometry(0.835, 0.835);
        const offset = 0.483;

        for (let x = -1; x <= 1; x++) {
            for (let y = -1; y <= 1; y++) {
                for (let z = -1; z <= 1; z++) {
                    if (x === 0 && y === 0 && z === 0) continue;

                    const group = new THREE.Group();
                    group.position.set(x, y, z);
                    group.userData = { gx: x, gy: y, gz: z };

                    const body = new THREE.Mesh(bodyGeo, bodyMat);
                    group.add(body);

                    const normals = [];
                    if (y === 1) normals.push([0, 1, 0]);
                    if (y === -1) normals.push([0, -1, 0]);
                    if (x === 1) normals.push([1, 0, 0]);
                    if (x === -1) normals.push([-1, 0, 0]);
                    if (z === 1) normals.push([0, 0, 1]);
                    if (z === -1) normals.push([0, 0, -1]);

                    for (const n of normals) {
                        const [nx, ny, nz] = n;
                        const mat = new THREE.MeshStandardMaterial({
                            color: 0x222222,
                            roughness: 0.28,
                            metalness: 0.05
                        });
                        const sticker = new THREE.Mesh(stickerGeo, mat);
                        sticker.position.set(nx * offset, ny * offset, nz * offset);
                        if (ny === 1) sticker.rotation.x = -Math.PI / 2;
                        else if (ny === -1) sticker.rotation.x = Math.PI / 2;
                        else if (nx === 1) sticker.rotation.y = Math.PI / 2;
                        else if (nx === -1) sticker.rotation.y = -Math.PI / 2;
                        else if (nz === -1) sticker.rotation.y = Math.PI;

                        group.add(sticker);
                        this.stickerMats.set(`${x},${y},${z}|${nx},${ny},${nz}`, mat);
                    }

                    this.cubeRoot.add(group);
                    this.cubies.push(group);
                }
            }
        }
    }

    // Repaints all 54 stickers cleanly without mutating cubie transforms
    applyFacelets(faceletsStr) {
        this.cubeModel.setString(faceletsStr);
        // Reset every cubie back to its home grid position/rotation
        this.cancelAnimations();
        for (const cubie of this.cubies) {
            const { gx, gy, gz } = cubie.userData;
            this.cubeRoot.add(cubie);
            cubie.position.set(gx, gy, gz);
            cubie.rotation.set(0, 0, 0);
        }

        for (let i = 0; i < 54; i++) {
            const ch = faceletsStr[i];
            const coord = faceletIndexToCoord(i);
            const key = `${coord.x},${coord.y},${coord.z}|${coord.normal[0]},${coord.normal[1]},${coord.normal[2]}`;
            const mat = this.stickerMats.get(key);
            if (mat && FACE_COLORS[ch]) {
                mat.color.set(FACE_COLORS[ch]);
            }
        }
    }

    getFacelets() {
        return this.cubeModel.getString();
    }

    cancelAnimations() {
        if (this.currentAnim) {
            while (this.pivot.children.length > 0) {
                this.cubeRoot.add(this.pivot.children[0]);
            }
            this.pivot.rotation.set(0, 0, 0);
            this.currentAnim = null;
        }
        this.queue = [];
        this.animating = false;
    }

    resetView() {
        this.camera.position.copy(this.defaultCamPos);
        this.controls.target.set(0, 0, 0);
        this.controls.update();
    }

    getMoveSpec(moveStr) {
        const f = moveStr[0].toUpperCase();
        const mod = moveStr.slice(1);
        const dir = mod === "'" ? -1 : (mod === '2' ? 2 : 1);

        // Right-handed rule: CW looking from outward face normal is negative angle around outward normal
        switch (f) {
            case 'U': return { axis: 'y', layer: 1,  angle: -Math.PI / 2 * dir };
            case 'D': return { axis: 'y', layer: -1, angle:  Math.PI / 2 * dir };
            case 'R': return { axis: 'x', layer: 1,  angle: -Math.PI / 2 * dir };
            case 'L': return { axis: 'x', layer: -1, angle:  Math.PI / 2 * dir };
            case 'F': return { axis: 'z', layer: 1,  angle: -Math.PI / 2 * dir };
            case 'B': return { axis: 'z', layer: -1, angle:  Math.PI / 2 * dir };
            default:  return null;
        }
    }

    // Animates a single move string, returning a Promise resolved when complete
    animateMove(moveStr, instant = false) {
        return new Promise((resolve) => {
            const spec = this.getMoveSpec(moveStr);
            if (!spec) return resolve();

            if (instant) {
                this.cubeModel.applyMove(moveStr);
                this.applyFacelets(this.cubeModel.getString());
                return resolve();
            }

            this.queue.push({ moveStr, spec, resolve });
            this.pumpQueue();
        });
    }

    pumpQueue() {
        if (this.currentAnim || this.queue.length === 0) return;

        const next = this.queue.shift();
        const { moveStr, spec } = next;
        const axis = spec.axis;
        const layer = spec.layer;

        // Collect all cubies currently positioned on that layer (using integer grid coord)
        const activeCubies = this.cubies.filter((c) => Math.round(c.position[axis]) === layer);
        this.pivot.rotation.set(0, 0, 0);
        for (const c of activeCubies) {
            this.pivot.add(c);
        }

        const isDouble = moveStr.endsWith('2');
        const baseMs = isDouble ? 390 : 270;
        const duration = Math.max(95, baseMs / this.speed);

        this.animating = true;
        this.currentAnim = {
            ...next,
            activeCubies,
            startTime: performance.now(),
            duration
        };
    }

    finishCurrentAnim() {
        const anim = this.currentAnim;
        const { spec, activeCubies, moveStr, resolve } = anim;
        this.pivot.rotation[spec.axis] = spec.angle;
        this.pivot.updateMatrixWorld(true);

        // Detach back to root and snap to exact model state so stickers never drift
        for (const c of activeCubies) {
            this.cubeRoot.add(c);
        }
        this.pivot.rotation.set(0, 0, 0);
        this.currentAnim = null;
        this.animating = false;

        this.cubeModel.applyMove(moveStr);
        this.applyFacelets(this.cubeModel.getString());

        resolve();
        this.pumpQueue();
    }

    resize() {
        const w = this.container.clientWidth || 640;
        const h = this.container.clientHeight || 480;
        this.camera.aspect = w / h;
        this.camera.updateProjectionMatrix();
        this.renderer.setSize(w, h);
    }

    animate() {
        requestAnimationFrame(() => this.animate());

        if (this.currentAnim) {
            const elapsed = performance.now() - this.currentAnim.startTime;
            const rawT = Math.min(1, elapsed / this.currentAnim.duration);
            // Smooth cubic ease-out
            const t = 1 - Math.pow(1 - rawT, 3);
            this.pivot.rotation[this.currentAnim.spec.axis] = this.currentAnim.spec.angle * t;
            if (rawT >= 1) {
                this.finishCurrentAnim();
            }
        }

        this.controls.update();
        this.renderer.render(this.scene, this.camera);
    }
}
