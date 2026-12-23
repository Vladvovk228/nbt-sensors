// Кузов: пересечение трёх силуэтов (сбоку, сверху, спереди) со скруглением, затем marching cubes.
// Метры. x: назад от переднего бампера, y: вверх, z: влево (+) от оси. Размеры по габаритам F10: 4.91 x 1.86 x 1.46,
// колёсная база 2.97. Форма построена на глаз, это не чертёж.
import * as THREE from 'three';
import { edgeTable, triTable } from 'three/addons/objects/MarchingCubes.js';

export const AX = [0.845, 3.813], WR = 0.338, TRACK = 0.80;

const smax = (a, b, k) => { const h = Math.max(k - Math.abs(a - b), 0) / k; return Math.max(a, b) + h * h * k / 4; };
const smin = (a, b, k) => -smax(-a, -b, k);
// Гладкая ломаная через точки (Catmull-Rom)
function smooth(pts, n = 6, closed = true) {
  const o = [], L = pts.length, g = i => closed ? pts[(i + L) % L] : pts[Math.max(0, Math.min(L - 1, i))];
  for (let i = 0; i < (closed ? L : L - 1); i++) {
    const [a, b, c, d] = [g(i - 1), g(i), g(i + 1), g(i + 2)];
    if (b[2]) { o.push(b); if (c[2]) continue; }   // третий элемент: острый угол
    for (let j = b[2] ? 1 : 0; j < n; j++) {
      const t = j / n, f = k => 0.5 * (2 * b[k] + (c[k] - a[k]) * t + (2 * a[k] - 5 * b[k] + 4 * c[k] - d[k]) * t * t + (3 * b[k] - a[k] - 3 * c[k] + d[k]) * t * t * t);
      o.push([f(0), f(1)]);
    }
  }
  return o;
}
// Таблица расстояний до многоугольника, билинейная выборка
class Sdf2 {
  constructor(poly, x0, y0, x1, y1, st = 0.02) {
    this.x0 = x0; this.y0 = y0; this.st = st; this.nx = Math.ceil((x1 - x0) / st) + 2; this.ny = Math.ceil((y1 - y0) / st) + 2;
    this.d = new Float32Array(this.nx * this.ny);
    for (let j = 0; j < this.ny; j++) for (let i = 0; i < this.nx; i++) {
      const px = x0 + i * st, py = y0 + j * st; let m = 1e9, s = 1;
      for (let k = 0, q = poly.length - 1; k < poly.length; q = k++) {
        const [ax, ay] = poly[k], [bx, by] = poly[q], ex = bx - ax, ey = by - ay, wx = px - ax, wy = py - ay;
        const t = Math.max(0, Math.min(1, (wx * ex + wy * ey) / (ex * ex + ey * ey || 1)));
        m = Math.min(m, (wx - ex * t) ** 2 + (wy - ey * t) ** 2);
        if ((ay > py) !== (by > py) && px < (bx - ax) * (py - ay) / (by - ay) + ax) s = -s;
      }
      this.d[j * this.nx + i] = s * Math.sqrt(m);
    }
  }
  at(x, y) {
    const u = Math.max(0, Math.min(this.nx - 1.001, (x - this.x0) / this.st)), v = Math.max(0, Math.min(this.ny - 1.001, (y - this.y0) / this.st));
    const i = u | 0, j = v | 0, a = u - i, b = v - j, d = this.d, k = j * this.nx + i;
    return (d[k] * (1 - a) + d[k + 1] * a) * (1 - b) + (d[k + this.nx] * (1 - a) + d[k + this.nx + 1] * a) * b;
  }
}
const mirror = h => [...h, ...h.slice().reverse().map(([x, z, c]) => [x, -z, c])];

const lowerSide = smooth([[0.16, 0.17], [0.03, 0.21], [-0.005, 0.30], [0.0, 0.42], [0.01, 0.53], [0.035, 0.64], [0.075, 0.745], [0.15, 0.80], [0.32, 0.855],
  [0.62, 0.915], [1.0, 0.955], [1.40, 0.985], [2.0, 0.99], [3.0, 1.005], [3.9, 1.04], [4.40, 1.07], [4.72, 1.082], [4.785, 1.058], [4.815, 0.95],
  [4.875, 0.80], [4.905, 0.62], [4.90, 0.42], [4.85, 0.26], [4.70, 0.19], [3.0, 0.165], [1.5, 0.165]]);
const lowerPlan = smooth(mirror([[0.0, 0.18], [0.012, 0.40], [0.055, 0.58], [0.14, 0.72], [0.27, 0.815], [0.45, 0.873], [0.845, 0.915], [1.5, 0.925], [3.0, 0.93],
  [3.813, 0.922], [4.2, 0.885], [4.5, 0.815], [4.70, 0.725], [4.83, 0.59], [4.895, 0.38], [4.91, 0.15]]));
const lowerFront = smooth(mirror([[0.02, 0.80], [0.17, 0.84], [0.28, 0.885], [0.50, 0.915], [0.68, 0.925], [0.79, 0.928], [0.86, 0.905], [0.96, 0.862],
  [1.04, 0.80], [1.12, 0.70], [1.20, 0.50], [1.24, 0.2]]));
const cabSide = smooth([[1.36, 0.90, 1], [1.38, 0.985], [1.62, 1.135], [1.86, 1.27], [2.06, 1.36], [2.32, 1.425], [2.72, 1.455], [3.12, 1.442], [3.46, 1.40],
  [3.80, 1.305], [4.10, 1.18], [4.32, 1.075], [4.32, 0.90, 1]]);
const cabPlan = smooth(mirror([[1.34, 0.12], [1.40, 0.42], [1.55, 0.66], [1.80, 0.775], [2.3, 0.80], [3.2, 0.80], [3.7, 0.775], [4.05, 0.69], [4.24, 0.45], [4.31, 0.15]]));
const cabFront = smooth(mirror([[0.80, 0.83], [0.98, 0.815], [1.10, 0.76], [1.22, 0.70], [1.33, 0.635], [1.40, 0.56], [1.445, 0.42], [1.462, 0.2]]));

const S = { ls: new Sdf2(lowerSide, -0.3, -0.2, 5.2, 1.8), lp: new Sdf2(lowerPlan, -0.3, -1.3, 5.2, 1.3), lf: new Sdf2(lowerFront, -0.2, -1.3, 1.8, 1.3),
            cs: new Sdf2(cabSide, -0.3, -0.2, 5.2, 1.8), cp: new Sdf2(cabPlan, -0.3, -1.3, 5.2, 1.3), cf: new Sdf2(cabFront, -0.2, -1.3, 1.8, 1.3) };
const bump = (d, w) => Math.exp(-d * d / (w * w));
const step = (a, b, x) => { const t = Math.max(0, Math.min(1, (x - a) / (b - a))); return t * t * (3 - 2 * t); };

export function lower(x, y, z) {
  const az = Math.abs(z);
  let d = smax(smax(S.ls.at(x, y + 0.055 * (z / 0.9) ** 2), S.lp.at(x, z), 0.09), S.lf.at(y, z), 0.05);
  // рёбра капота, от ноздрей к стойкам
  const front = step(0.12, 0.4, x) * (1 - step(1.25, 1.5, x));
  d -= front * step(0.7, 0.85, y) * (0.013 * bump(az - (0.33 + 0.24 * (x - 0.1)), 0.05) + 0.006 * bump(az - (0.12 + 0.1 * x), 0.06));
  // линия по ручкам дверей и выштамповка порога
  const side = step(0.6, 0.8, az) * step(0.55, 1.1, x) * (1 - step(4.4, 4.7, x));
  d -= side * (0.012 * bump(y - (0.775 + 0.028 * (x - 0.8)), 0.03) - 0.010 * bump(y - (0.70 + 0.028 * (x - 0.8)), 0.05));
  d += side * step(1.2, 1.5, x) * (1 - step(3.2, 3.5, x)) * 0.013 * bump(y - (0.37 + 0.02 * (x - 1.3)), 0.045);
  // губа М-бампера спереди
  d -= (1 - step(0.25, 0.5, x)) * 0.014 * bump(y - 0.215, 0.022);
  // арки
  for (const a of AX) {
    const r = Math.hypot(x - a, y - WR);
    d -= 0.010 * bump(r - 0.40, 0.03) * step(0.75, 0.88, az) * step(0.24, 0.42, y);
    d = smax(d, -Math.max(r - 0.372, 0.60 - az), 0.015);
  }
  return d;
}
export const cab = (x, y, z) => smax(smax(S.cs.at(x, y + 0.045 * (z / 0.7) ** 2), S.cp.at(x, z), 0.07), S.cf.at(y, z), 0.05);
export const body = (x, y, z) => smin(lower(x, y, z), cab(x, y, z), 0.03);

export function mesh(f, [x0, y0, z0], [x1, y1, z1], h) {
  const nx = Math.ceil((x1 - x0) / h) + 1, ny = Math.ceil((y1 - y0) / h) + 1, nz = Math.ceil((z1 - z0) / h) + 1, v = new Float32Array(nx * ny * nz);
  const id = (i, j, k) => (k * ny + j) * nx + i;
  for (let k = 0; k < nz; k++) for (let j = 0; j < ny; j++) for (let i = 0; i < nx; i++) v[id(i, j, k)] = f(x0 + i * h, y0 + j * h, z0 + k * h);
  const pos = [], idx = [], seen = new Map();
  const O = [[0, 0, 0], [1, 0, 0], [0, 1, 0], [1, 1, 0], [0, 0, 1], [1, 0, 1], [0, 1, 1], [1, 1, 1]];
  const E = [[0, 1], [1, 3], [2, 3], [0, 2], [4, 5], [5, 7], [6, 7], [4, 6], [0, 4], [1, 5], [3, 7], [2, 6]];
  const B = [1, 2, 8, 4, 16, 32, 128, 64];
  for (let k = 0; k < nz - 1; k++) for (let j = 0; j < ny - 1; j++) for (let i = 0; i < nx - 1; i++) {
    const c = O.map(([a, b, d]) => id(i + a, j + b, k + d)); let q = 0;
    for (let n = 0; n < 8; n++) if (v[c[n]] < 0) q |= B[n];
    if (!edgeTable[q]) continue;
    const e = [];
    for (let n = 0; n < 12; n++) if (edgeTable[q] & (1 << n)) {
      const a = c[E[n][0]], b = c[E[n][1]], key = a * 3 + (b - a === 1 ? 0 : b - a === nx ? 1 : 2);
      let m = seen.get(key);
      if (m === undefined) {
        const t = v[a] / (v[a] - v[b]), p = O[E[n][0]], r = O[E[n][1]];
        m = pos.length / 3; seen.set(key, m);
        pos.push(x0 + (i + p[0] + (r[0] - p[0]) * t) * h, y0 + (j + p[1] + (r[1] - p[1]) * t) * h, z0 + (k + p[2] + (r[2] - p[2]) * t) * h);
      }
      e[n] = m;
    }
    for (let n = q * 16; triTable[n] !== -1; n += 3) idx.push(e[triTable[n]], e[triTable[n + 1]], e[triTable[n + 2]]);
  }
  const nor = new Float32Array(pos.length), s = 0.012;
  for (let i = 0; i < pos.length; i += 3) {
    const [x, y, z] = [pos[i], pos[i + 1], pos[i + 2]];
    const n = new THREE.Vector3(f(x + s, y, z) - f(x - s, y, z), f(x, y + s, z) - f(x, y - s, z), f(x, y, z + s) - f(x, y, z - s)).normalize();
    n.toArray(nor, i);
  }
  const g = new THREE.BufferGeometry();
  g.setAttribute('position', new THREE.Float32BufferAttribute(pos, 3)); g.setAttribute('normal', new THREE.BufferAttribute(nor, 3)); g.setIndex(idx);
  return g;
}

// Луч снаружи до поверхности
export function hit(f, o, d, max = 3) {
  let t = 0;
  for (let i = 0; i < 300 && t < max; i++) { const v = f(o[0] + d[0] * t, o[1] + d[1] * t, o[2] + d[2] * t); if (v < 0.0008) break; t += Math.max(0.0008, v * 0.6); }
  return t < max ? [o[0] + d[0] * t, o[1] + d[1] * t, o[2] + d[2] * t] : null;
}
export { smooth };
