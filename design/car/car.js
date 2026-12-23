import * as THREE from 'three';
import { AX, WR, TRACK, body, cab, lower, mesh, hit, smooth } from './body.js';

const V = (...a) => new THREE.Vector3(...a);
// Проекции деталей на кузов: спереди цилиндрическая (угол в градусах, высота), сбоку вдоль z, сверху вдоль y.
const front = s => (a, y) => { const t = a * Math.PI / 180, d = [Math.cos(t), 0, -s * Math.sin(t)]; return hit(body, [0.95 - d[0] * 1.6, y, -d[2] * 1.6], d); };
const side = s => (x, y) => hit(body, [x, y, s * 1.5], [0, 0, -s]);
const top = s => (x, z) => hit(body, [x, 2, s * z], [0, -1, 0]);
const LIFT = 0.004;
const off = (p, l = LIFT) => { const e = 0.01, n = V(body(p[0] + e, p[1], p[2]) - body(p[0] - e, p[1], p[2]), body(p[0], p[1] + e, p[2]) - body(p[0], p[1] - e, p[2]), body(p[0], p[1], p[2] + e) - body(p[0], p[1], p[2] - e)).normalize(); return V(...p).addScaledVector(n, l); };

function line(scene, proj, pts, r, mat, { closed = false, n = 8, lift = LIFT, soft = true } = {}) {
  const src = soft ? smooth(pts, n, closed) : pts.flatMap((p, i) => { const q = pts[(i + 1) % pts.length]; if (!closed && i === pts.length - 1) return [p]; return Array.from({ length: n }, (_, k) => [p[0] + (q[0] - p[0]) * k / n, p[1] + (q[1] - p[1]) * k / n]); });
  if (soft && !closed) src.push(pts[pts.length - 1]);
  const v = src.map(p => proj(p[0], p[1])).filter(Boolean).map(p => off(p, lift));
  if (v.length < 2) return;
  const m = new THREE.Mesh(new THREE.TubeGeometry(new THREE.CatmullRomCurve3(v, closed), v.length * 2, r, 6, closed), mat);
  m.renderOrder = 6; scene.add(m);
}
let glowTex;
function glow(scene, p, size, k) {
  if (!glowTex) {
    const c = document.createElement('canvas'); c.width = c.height = 128; const g = c.getContext('2d'), q = g.createRadialGradient(64, 64, 0, 64, 64, 64);
    q.addColorStop(0, 'rgba(255,255,255,1)'); q.addColorStop(.35, 'rgba(210,230,255,.35)'); q.addColorStop(1, 'rgba(190,220,255,0)'); g.fillStyle = q; g.fillRect(0, 0, 128, 128); glowTex = new THREE.CanvasTexture(c);
  }
  const m = new THREE.Sprite(new THREE.SpriteMaterial({ map: glowTex, transparent: true, opacity: k, depthWrite: false, blending: THREE.AdditiveBlending })); m.position.copy(p); m.scale.setScalar(size); m.renderOrder = 10; scene.add(m);
}
function patch(scene, proj, pts, mat, { step, lift = LIFT, soft = true, order = 4 } = {}) {
  const c = soft ? smooth(pts, 6) : pts, shape = new THREE.Shape(c.map(p => new THREE.Vector2(...p)));
  // мелкая сетка, чтобы деталь легла по кузову
  let tri = new THREE.ShapeGeometry(shape).toNonIndexed().attributes.position, T = [];
  for (let i = 0; i < tri.count; i += 3) T.push([0, 1, 2].map(k => [tri.getX(i + k), tri.getY(i + k)]));
  const L = step || [3, 0.03], len = (a, b) => Math.hypot((a[0] - b[0]) / L[0], (a[1] - b[1]) / L[1]);
  for (let guard = 0; guard < 14; guard++) {
    let split = false; const N = [];
    for (const t of T) {
      const l = [len(t[0], t[1]), len(t[1], t[2]), len(t[2], t[0])], k = l.indexOf(Math.max(...l));
      if (l[k] <= 1) { N.push(t); continue; }
      split = true;
      const a = t[k], b = t[(k + 1) % 3], d = t[(k + 2) % 3], m = [(a[0] + b[0]) / 2, (a[1] + b[1]) / 2];
      N.push([a, m, d], [m, b, d]);
    }
    T = N; if (!split) break;
  }
  const pos = [], nor = [], memo = new Map(), nv = p => { const e = 0.02; return V(body(p.x + e, p.y, p.z) - body(p.x - e, p.y, p.z), body(p.x, p.y + e, p.z) - body(p.x, p.y - e, p.z), body(p.x, p.y, p.z + e) - body(p.x, p.y, p.z - e)).normalize(); };
  for (const t of T) {
    const q = t.map(p => { const k = p.map(v => v.toFixed(5)).join(); if (!memo.has(k)) { const h = proj(p[0], p[1]); memo.set(k, h && off(h, lift)); } return memo.get(k); });
    if (q.every(Boolean)) q.forEach(v => { pos.push(...v); nor.push(...(v.n ??= nv(v))); });
  }
  const g = new THREE.BufferGeometry(); g.setAttribute('position', new THREE.Float32BufferAttribute(pos, 3)); g.setAttribute('normal', new THREE.Float32BufferAttribute(nor, 3));
  const m = new THREE.Mesh(g, mat); m.renderOrder = order; scene.add(m); return m;
}

export function build(o) {
  const scene = new THREE.Scene();
  const std = (color, metalness, roughness, x = {}) => new THREE.MeshStandardMaterial({ color, metalness, roughness, side: THREE.DoubleSide, ...x });
  const M = {
    chrome: std(0xe9edf0, 1, 0.16), trim: new THREE.MeshBasicMaterial({ color: 0xaab3ba }), black: std(0x050607, 0.3, 0.35), mesh: std(0x16181a, 0.6, 0.5), metal: std(0xb9bdc0, 0.55, 0.42), dark: std(0x5a5e62, 0.6, 0.45),
    seam: new THREE.MeshBasicMaterial({ color: 0x020303 }), edge: new THREE.MeshBasicMaterial({ color: 0x9aa3aa, transparent: true, opacity: 0.55 }),
    led: new THREE.MeshBasicMaterial({ color: 0xffffff }), lamp: std(0x20262b, 0.7, 0.18), red: new THREE.MeshBasicMaterial({ color: 0xc01a12 }), rim: std(0xd3d7da, 0.75, 0.28)
  };
  // Кузов чёрный и слегка прозрачный: на грани видны блики, напролёт видна силовая установка
  const paint = new THREE.MeshPhysicalMaterial({ color: 0x07080a, metalness: 0.35, roughness: 0.2, clearcoat: 1, clearcoatRoughness: 0.05, transparent: true, envMapIntensity: 1.15 });
  const compile = paint.onBeforeCompile = s => {
    s.uniforms.uA = { value: o.xray ?? 0.72 };
    s.vertexShader = s.vertexShader.replace('#include <common>', '#include <common>\nvarying vec3 vW;').replace('#include <begin_vertex>', '#include <begin_vertex>\nvW = position;');
    s.fragmentShader = s.fragmentShader.replace('#include <common>', '#include <common>\nvarying vec3 vW;\nuniform float uA;')
      .replace('#include <opaque_fragment>', `
        float fr = pow(1.0 - abs(dot(normalize(normal), normalize(vViewPosition))), 4.2);
        outgoingLight = outgoingLight * .85 + vec3(.55,.63,.70) * fr * .95;
        // окно в кузове там, где моторный отсек, тоннель и оси
        float k = smoothstep(1.02, .80, vW.y) * smoothstep(-.02, .28, vW.x) * smoothstep(4.75, 4.3, vW.x);
        diffuseColor.a = clamp(mix(1.0, uA, k) + fr * .7 + dot(outgoingLight, vec3(.5)) , 0.0, 1.0);
        // тут альфа
        #include <opaque_fragment>`);
  };
  const g = mesh(body, [-0.05, 0.1, -1.0], [4.96, 1.52, 1.0], o.h || 0.016);
  const depth = new THREE.Mesh(g, new THREE.MeshBasicMaterial({ colorWrite: false })); depth.renderOrder = 2; scene.add(depth);   // задние стенки не просвечивают
  // Дальние колёса помечены в трафарете: над ними кузов и стекло прозрачнее, чтобы был виден их цвет, как в штатной графике
  const masked = (m, on) => { m.stencilWrite = true; m.stencilRef = 1; m.stencilFunc = on ? THREE.EqualStencilFunc : THREE.NotEqualStencilFunc; return m; };
  const paint2 = paint.clone(); paint2.onBeforeCompile = s => { compile(s); s.fragmentShader = s.fragmentShader.replace('// тут альфа', 'diffuseColor.a *= .38;'); }; paint2.customProgramCacheKey = () => 'far';
  for (const m of [masked(paint, false), masked(paint2, true)]) { const q = new THREE.Mesh(g, m); q.renderOrder = 3; scene.add(q); }

  const glass = new THREE.MeshPhysicalMaterial({ color: 0x040607, metalness: 0.2, roughness: 0.06, clearcoat: 1, envMapIntensity: 1.5, side: THREE.DoubleSide, transparent: true, opacity: 0.93 });
  const glass2 = masked(glass.clone(), true); glass2.opacity = 0.42; masked(glass, false);
  const pane = (proj, pts, step) => { for (const m of [glass, glass2]) patch(scene, proj, pts, m, { step, lift: 0.009 }); };
  for (const s of [1, -1]) {
    const F = front(s), D = side(s), U = top(s);
    // боковые окна, хромированная окантовка, стойка B, излом Хофмайстера
    const win = [[1.71, 1.062], [1.90, 1.175], [2.12, 1.285], [2.34, 1.350], [2.70, 1.378], [3.08, 1.366], [3.38, 1.328], [3.62, 1.262], [3.80, 1.190], [3.845, 1.158], [3.80, 1.130], [3.70, 1.108], [3.62, 1.082], [3.40, 1.073], [2.8, 1.062], [2.1, 1.052]];
    pane(D, win, [0.04, 0.02]);
    line(scene, D, win, 0.0075, M.trim, { closed: true, lift: 0.012 });
    patch(scene, D, [[2.72, 1.064], [2.80, 1.064], [2.83, 1.372], [2.76, 1.374]], M.black, { step: [0.05, 0.03], lift: 0.012, soft: false, order: 5 });
    line(scene, D, [[3.52, 1.08], [3.48, 1.295]], 0.006, M.black, { lift: 0.012 });
    // двери, ручки, лючок
    for (const d of [[[1.64, 1.03], [1.575, 0.90], [1.55, 0.75], [1.545, 0.60], [1.56, 0.42], [1.60, 0.345], [1.75, 0.325], [2.2, 0.322], [2.60, 0.325], [2.69, 0.35], [2.72, 0.42], [2.735, 0.60], [2.745, 0.80], [2.75, 1.05]],
      [[2.70, 0.36], [2.76, 0.326], [3.0, 0.325], [3.22, 0.33], [3.32, 0.38], [3.38, 0.48], [3.46, 0.62], [3.58, 0.76], [3.70, 0.87], [3.76, 0.97], [3.77, 1.10]]])
    for (const x of [2.46, 3.44]) line(scene, D, [[x, 0.862 + (x - 2.46) * .02], [x + 0.21, 0.868 + (x - 2.46) * .02]], 0.011, M.chrome, { lift: 0.012 });
    // М-накладка порога и жабра с шильдиком
    line(scene, D, [[1.30, 0.255], [2.2, 0.25], [3.36, 0.265]], 0.008, M.edge);
    line(scene, D, [[1.25, 0.71], [1.40, 0.715]], 0.007, M.chrome, { lift: 0.006 });
    for (const [k, c] of [[0, 0x5aa9e6], [1, 0x23407f], [2, 0xd8322a]]) line(scene, D, [[1.29 + k * .022, 0.735], [1.305 + k * .022, 0.765]], 0.008, new THREE.MeshBasicMaterial({ color: c }), { lift: 0.008, n: 3 });
    for (const a of AX) line(scene, D, Array.from({ length: 21 }, (_, i) => { const t = (-8 + i * 196 / 20) * Math.PI / 180; return [a - 0.392 * Math.cos(t), WR + 0.392 * Math.sin(t)]; }), 0.004, M.edge, { lift: 0.002 });
    // капот
    line(scene, U, [[0.13, 0.335], [0.5, 0.45], [0.95, 0.63], [1.36, 0.73]], 0.003, M.edge, { lift: 0.001 });
    line(scene, U, [[0.155, 0.36], [0.34, 0.60], [0.62, 0.755], [1.1, 0.80], [1.5, 0.80]], 0.0035, M.seam, { lift: 0.001 });

    // ноздри: хром, чёрные ламели
    const kid = [[2.0, 0.592], [2.2, 0.752], [6, 0.775], [15.5, 0.772], [18.8, 0.742], [17.2, 0.64], [13.5, 0.592], [7, 0.578]];
    patch(scene, F, kid, M.black, { step: [1.5, 0.02] });
    for (let i = 0; i < 8; i++) { const a = 3.6 + i * 1.75; line(scene, F, [[a, i > 6 ? 0.64 : 0.60], [a + 0.25, 0.763]], 0.0042, M.dark, { lift: 0.007, n: 4 }); }
    line(scene, F, kid, 0.0115, M.chrome, { closed: true, lift: 0.006 });
    // фара рестайлинга: сужается к ноздре, уходит на крыло
    const lamp = [[21, 0.655], [21.6, 0.725], [27, 0.752], [38, 0.772], [50, 0.800], [60, 0.822], [67, 0.832], [65, 0.775], [58, 0.705], [48, 0.655], [38, 0.632], [28, 0.632]];
    patch(scene, F, lamp, M.lamp, { step: [2, 0.02] });
    line(scene, F, lamp, 0.0042, M.edge, { closed: true });
    // LED: светящаяся бровь и два кольца с плоским низом
    line(scene, F, [[23.5, 0.728], [30, 0.742], [40, 0.760], [50, 0.783], [60, 0.808]], 0.0085, M.led, { lift: 0.010 });
    for (const [a, y, r] of [[30.5, 0.684, 0.040], [44.5, 0.706, 0.046]]) {
      const kx = r * 54, u = [[-0.55, -0.84], [0, -0.86], [0.55, -0.84], [0.9, -0.55], [1.0, 0], [0.86, 0.6], [0.5, 0.92], [0, 1.0], [-0.5, 0.92], [-0.86, 0.6], [-1.0, 0], [-0.9, -0.55]].map(([p, q]) => [a + p * kx, y + q * r]);
      line(scene, F, u, 0.0085, M.led, { closed: true, lift: 0.011, n: 4 });
      if (s > 0) { glow(scene, off(F(a, y), 0.05), 0.32, 0.6); glow(scene, off(F(a, y), 0.05), 0.8, 0.16); }
      patch(scene, F, u.map(([p, q]) => [a + (p - a) * .55, y + (q - y) * .55]), M.chrome, { step: [1, 0.01], lift: 0.008, soft: false, order: 5 });
    }
    // М-бампер: крупные боковые воздухозаборники, ребро над ними, ПТФ
    const duct = [[25.5, 0.255], [29, 0.40], [36, 0.455], [49, 0.475], [54, 0.44], [50, 0.325], [44, 0.262], [34, 0.244]];
    patch(scene, F, duct, M.black, { step: [2, 0.02] });
    line(scene, F, duct, 0.006, M.edge, { closed: true });
    line(scene, F, [[28.5, 0.33], [38, 0.345], [51, 0.36]], 0.005, M.dark, { lift: 0.007 });
    line(scene, F, [[20, 0.50], [32, 0.512], [48, 0.532], [62, 0.57]], 0.004, M.edge, { lift: 0.002 });
    line(scene, F, [[41, 0.408], [47, 0.418]], 0.010, M.led, { lift: 0.008 });
    line(scene, F, [[0, 0.196], [18, 0.196], [34, 0.202], [52, 0.215], [64, 0.235]], 0.006, M.edge, { lift: 0.004 });
    // зеркало
    const mm = new THREE.MeshPhysicalMaterial({ color: 0x15181b, metalness: .4, roughness: .25, clearcoat: 1 }), mg = new THREE.Group(); scene.add(mg);
    mg.position.set(1.83, 1.115, s * 0.955);
    const mir = new THREE.Mesh(new THREE.SphereGeometry(1, 32, 20), mm), P = mir.geometry.attributes.position;
    for (let i = 0; i < P.count; i++) { const q = v => Math.sign(v) * Math.abs(v) ** 0.72; P.setXYZ(i, Math.min(q(P.getX(i)) * 0.085, 0.045), q(P.getY(i)) * 0.062, q(P.getZ(i)) * 0.112); }
    mir.geometry.computeVertexNormals(); mir.rotation.y = -s * 0.18; mir.renderOrder = 8; mg.add(mir);
    const arm = new THREE.Mesh(new THREE.BoxGeometry(0.06, 0.028, 0.16), mm); arm.position.set(0.0, -0.055, -s * 0.10); arm.rotation.x = s * 0.25; arm.renderOrder = 8; mg.add(arm);
    const turn = new THREE.Mesh(new THREE.BoxGeometry(0.006, 0.007, 0.15), M.trim); turn.position.set(-0.086, -0.008, s * 0.01); turn.rotation.y = -s * 0.18; turn.renderOrder = 9; mg.add(turn);
    // задний фонарь, кромка бампера
    const tail = [[4.40, 0.985], [4.52, 1.0], [4.66, 0.985], [4.64, 0.86], [4.52, 0.83], [4.42, 0.90]];
    patch(scene, D, tail, M.red, { step: [0.03, 0.03] }); line(scene, D, tail, 0.004, M.edge, { closed: true });
    line(scene, D, [[4.18, 0.70], [4.4, 0.71], [4.66, 0.70]], 0.0035, M.seam, { lift: 0.001 });
    line(scene, D, [[3.78, 0.93], [3.97, 0.94], [3.97, 0.80], [3.78, 0.79]], 0.003, M.seam, { closed: true, lift: 0.001 });
  }
  // центральный воздухозаборник М-бампера
  const F = front(1), mid = [[-22, 0.245], [-20, 0.375], [-10, 0.40], [10, 0.40], [20, 0.375], [22, 0.245], [10, 0.228], [-10, 0.228]];
  patch(scene, F, mid, M.black, { step: [2, 0.02] }); line(scene, F, mid, 0.006, M.edge, { closed: true });
  for (const y of [0.275, 0.315, 0.355]) line(scene, F, [[-20, y], [0, y], [20, y]], 0.0035, M.dark, { lift: 0.007 });
  // стёкла
  const U = (x, z) => hit(body, [x, 2, z], [0, -1, 0]);
  const ws = [[1.60, -0.655], [1.50, -0.52], [1.415, -0.27], [1.395, 0], [1.415, 0.27], [1.50, 0.52], [1.60, 0.655], [1.74, 0.665], [2.02, 0.585], [2.05, 0.3], [2.06, 0], [2.05, -0.3], [2.02, -0.585], [1.74, -0.665]];
  pane(U, ws, [0.03, 0.05]); line(scene, U, ws, 0.004, M.edge, { closed: true, lift: 0.011 });
  const rw = [[3.62, -0.53], [3.60, 0], [3.62, 0.53], [3.95, 0.57], [4.18, 0.50], [4.23, 0], [4.18, -0.50], [3.95, -0.57]];
  pane(U, rw, [0.03, 0.05]);
  // люк, крышка багажника, эмблема-кружок без товарного знака
  line(scene, U, [[2.22, -0.38], [2.22, 0.38], [2.85, 0.40], [2.85, -0.40]], 0.003, M.seam, { closed: true, lift: 0.001, soft: false });
  line(scene, U, [[4.30, -0.62], [4.36, 0], [4.30, 0.62]], 0.0035, M.seam, { lift: 0.001 });
  line(scene, U, [[4.66, -0.66], [4.74, -0.3], [4.75, 0], [4.74, 0.3], [4.66, 0.66]], 0.007, M.edge, { lift: 0.006 });
  const fin = new THREE.Mesh(new THREE.ConeGeometry(0.06, 0.085, 20), std(0x1b1e21, .4, .25)); fin.position.set(3.42, 1.44, 0); fin.scale.set(1.5, 1, 0.42); fin.rotation.z = -0.45; fin.renderOrder = 8; scene.add(fin);
  const badge = Array.from({ length: 14 }, (_, i) => [0.155 + 0.034 * Math.cos(i * Math.PI / 7), 0.040 * Math.sin(i * Math.PI / 7)]);
  patch(scene, U, badge, M.metal, { step: [0.02, 0.02], lift: 0.006 });

  // ---- Внутренности: рядная шестёрка, АКПП, раздатка, валы, редукторы, подвеска, выпуск ----
  const inner = new THREE.Group(); scene.add(inner);
  const oilC = new THREE.Color(o.engine ?? 0xc9cdd0), atfC = new THREE.Color(o.gearbox ?? 0xc0c4c8), hot = c => std(c, 0.35, 0.42, { emissive: c, emissiveIntensity: o.engine ? 0.35 : 0.06 });
  const EM = hot(oilC), GM = std(atfC, 0.35, 0.42, { emissive: atfC, emissiveIntensity: o.gearbox ? 0.3 : 0.05 });
  const add = (geo, mat, x, y, z, r = [0, 0, 0], par = inner) => { const m = new THREE.Mesh(geo, mat); m.position.set(x, y, z); m.rotation.set(...r); m.renderOrder = 1; par.add(m); return m; };
  const box = (a, b, c) => new THREE.BoxGeometry(a, b, c), cyl = (r1, r2, h, n = 28) => new THREE.CylinderGeometry(r1, r2, h, n), Z = Math.PI / 2;
  const eng = new THREE.Group(); eng.position.set(0.93, 0.50, 0); eng.rotation.x = 0.35; inner.add(eng);   // мотор наклонён вправо
  add(box(0.86, 0.26, 0.24), EM, 0, 0, 0, [0, 0, 0], eng); add(box(0.84, 0.10, 0.30), EM, 0, -0.18, 0, [0, 0, 0], eng);
  add(box(0.88, 0.09, 0.30), EM, 0, 0.18, 0, [0, 0, 0], eng); add(box(0.80, 0.07, 0.20), EM, 0, 0.25, 0, [0, 0, 0], eng);
  for (let i = 0; i < 6; i++) {
    const x = -0.34 + i * 0.136;
    add(cyl(0.036, 0.040, 0.05), M.dark, x, 0.30, 0, [0, 0, 0], eng);
    add(new THREE.TubeGeometry(new THREE.CatmullRomCurve3([V(x, 0.15, 0.14), V(x, 0.19, 0.24), V(x, 0.08, 0.33), V(x, -0.02, 0.34)]), 14, 0.024, 10), M.metal, 0, 0, 0, [0, 0, 0], eng);   // впуск
    add(box(0.02, 0.24, 0.26), M.dark, x + 0.068, 0, 0, [0, 0, 0], eng);
  }
  add(cyl(0.06, 0.06, 0.80), M.metal, 0, -0.02, 0.36, [0, 0, Z], eng);
  add(new THREE.TorusGeometry(0.085, 0.045, 12, 28), M.metal, 0.08, 0.0, -0.27, [0, 0, 0], eng); add(cyl(0.07, 0.07, 0.12), M.dark, 0.08, 0, -0.27, [Z, 0, 0], eng);   // турбина
  for (const [y, z, r] of [[-0.10, 0, 0.09], [0.05, 0.13, 0.05], [0.02, -0.12, 0.06], [0.19, 0, 0.055]]) add(cyl(r, r, 0.045), M.metal, -0.46, y, z, [0, 0, Z], eng);
  add(box(0.05, 0.42, 1.0), M.dark, 0.34, 0.48, 0);   // радиатор
  add(cyl(0.17, 0.20, 0.20), GM, 1.47, 0.44, 0, [0, 0, Z]); add(cyl(0.12, 0.17, 0.52), GM, 1.82, 0.42, 0, [0, 0, Z]); add(cyl(0.10, 0.12, 0.22), GM, 2.18, 0.42, 0, [0, 0, Z]);
  for (const x of [1.62, 1.74, 1.86, 1.98]) add(cyl(0.172 - (x - 1.6) * .1, 0.174 - (x - 1.6) * .1, 0.014), M.metal, x, 0.42, 0, [0, 0, Z]);
  add(cyl(0.10, 0.10, 0.14), M.metal, 2.24, 0.38, -0.12, [0, 0, Z]);
  const rod = (a, b, r, m = M.metal) => { const p = V(...a), q = V(...b), d = q.clone().sub(p), c = add(cyl(r, r, d.length(), 16), m, ...p.clone().add(q).multiplyScalar(.5)); c.quaternion.setFromUnitVectors(V(0, 1, 0), d.normalize()); };
  rod([2.3, 0.42, 0], [3.68, 0.36, 0], 0.032); rod([2.2, 0.36, -0.13], [0.95, 0.31, -0.16], 0.022);   // задний и передний карданы
  add(new THREE.SphereGeometry(0.135, 24, 16), M.metal, AX[1], 0.35, 0).scale.set(1.25, 0.95, 1); add(new THREE.SphereGeometry(0.09, 20, 14), M.metal, AX[0], 0.30, -0.15);
  add(box(0.12, 0.06, 1.0), M.dark, AX[0] + 0.1, 0.22, 0); add(box(0.10, 0.06, 1.1), M.dark, AX[1] - 0.24, 0.27, 0); add(box(0.10, 0.06, 1.1), M.dark, AX[1] + 0.24, 0.27, 0);
  for (const s of [1, -1]) for (const [i, a] of AX.entries()) {
    rod([a, i ? 0.35 : 0.31, s * 0.1], [a, WR, s * 0.68], 0.022);
    rod([a + (i ? .05 : 0), 0.40, s * 0.60], [a + (i ? .12 : .06), i ? 0.92 : 0.90, s * 0.52], 0.028);
    const pts = Array.from({ length: 120 }, (_, k) => { const t = k / 119, w = t * Math.PI * 12; return V(a + .06 + (i ? .03 : 0) + 0.062 * Math.cos(w), 0.55 + t * 0.30, s * 0.56 + 0.062 * Math.sin(w)); });
    add(new THREE.TubeGeometry(new THREE.CatmullRomCurve3(pts), 240, 0.0095, 6), M.metal, 0, 0, 0);
    rod([a - .22, 0.24, s * 0.35], [a, 0.23, s * 0.68], 0.02); rod([a + .22, 0.24, s * 0.35], [a, 0.23, s * 0.68], 0.02); rod([a + .16, 0.48, s * 0.38], [a, 0.50, s * 0.66], 0.017);
  }
  for (const s of [1, -1]) add(new THREE.TubeGeometry(new THREE.CatmullRomCurve3([V(1.2, .3, -.2), V(1.7, .24, -.14 + s * .04), V(2.8, .23, s * .1), V(3.4, .24, s * .2), V(4.1, .30, s * .45), V(4.75, .30, s * .5)]), 60, 0.03, 10), M.dark, 0, 0, 0);
  add(cyl(0.12, 0.12, 1.0), M.metal, 4.45, 0.33, 0, [Z, 0, 0]).scale.set(1.3, 1, 0.8);

  // ---- Колёса: 19", сдвоенные спицы; шина красится по состоянию ----
  const hexes = { ok: 0x23262a, warn: 0xff8a1e, bad: 0xff3b26, none: 0x6c7175 };
  AX.forEach((a, i) => [1, -1].forEach((s, j) => {
    const w = new THREE.Group(); w.position.set(a, WR, s * TRACK); if (s < 0) w.rotation.y = Math.PI; if (!i) w.rotation.y += -0.0; scene.add(w);
    const st = (o.tyres || [])[i * 2 + j] || 'ok', tc = hexes[st], lit = st === 'warn' || st === 'bad';
    const tm = std(tc, 0.0, lit ? 0.5 : 0.75, { emissive: tc, emissiveIntensity: lit ? 0.38 : 0.05 });
    const A = (geo, mat, x, y, z, r = [0, 0, 0]) => { const m = add(geo, mat, x, y, z, r, w); m.renderOrder = s > 0 ? 7 : 1; if (s < 0) { mat.stencilWrite = true; mat.stencilRef = 1; mat.stencilZPass = THREE.ReplaceStencilOp; } return m; };
    const RM = M.rim.clone(), DM = M.dark.clone(), BM = M.black.clone();
    const prof = [[0.246, -0.115], [0.30, -0.122], [0.327, -0.105], [WR, -0.07], [WR, 0.07], [0.327, 0.105], [0.30, 0.122], [0.246, 0.115]].map(p => new THREE.Vector2(...p));
    A(new THREE.LatheGeometry(prof, 72), tm, 0, 0, 0, [Z, 0, 0]);
    A(new THREE.LatheGeometry([[0.252, 0.115], [0.244, 0.121], [0.232, 0.112], [0.222, 0.06], [0.215, -0.10]].map(p => new THREE.Vector2(...p)), 72), RM, 0, 0, 0, [Z, 0, 0]);
    A(cyl(0.165, 0.165, 0.025, 48), DM, 0, 0, 0.0, [Z, 0, 0]); A(cyl(0.205, 0.205, 0.004, 48), std(0x0b0c0d, .2, .8), 0, 0, -0.03, [Z, 0, 0]);
    for (let k = 0; k < 5; k++) for (const e of [-1, 1]) {
      const sh = new THREE.Shape(); sh.moveTo(e * 0.006, 0.03); sh.lineTo(e * 0.030, 0.045); sh.lineTo(e * 0.072, 0.236); sh.lineTo(e * 0.040, 0.238); sh.closePath();
      const m = A(new THREE.ExtrudeGeometry(sh, { depth: 0.022, bevelEnabled: true, bevelSize: 0.004, bevelThickness: 0.005, bevelSegments: 2 }), RM, 0, 0, 0.072); m.rotation.z = k * Math.PI * 0.4 + 0.2;
    }
    A(cyl(0.055, 0.06, 0.05, 32), RM, 0, 0, 0.078, [Z, 0, 0]); A(cyl(0.03, 0.03, 0.006, 24), BM, 0, 0, 0.107, [Z, 0, 0]);
    A(box(0.07, 0.15, 0.05), std(0x54595e, .5, .4), 0.155, 0, 0.03);   // суппорт
  }));
  // ---- Световые полосы на дороге, как в штатной графике ----
  if (o.road !== false) for (const [z, w, k, a, b] of [[1.32, 0.035, .85, 0.35, 5.3], [1.50, 0.016, .4, 0.9, 5.0], [-1.30, 0.02, .6, 0.3, 3.0], [-1.46, 0.018, .5, 0.4, 2.8], [-1.62, 0.016, .42, 0.5, 2.6], [-1.78, 0.014, .34, 0.6, 2.4], [-1.94, 0.012, .26, 0.7, 2.2]]) {
    const pg = new THREE.PlaneGeometry(b - a, w, 40, 1), al = pg.attributes.position, c = [];
    for (let i = 0; i < al.count; i++) { const t = al.getX(i) / (b - a) + .5; c.push(.82, .88, .94, k * Math.sin(Math.PI * t) ** .8); }
    pg.setAttribute('color', new THREE.Float32BufferAttribute(c, 4));
    const m = new THREE.Mesh(pg, new THREE.MeshBasicMaterial({ vertexColors: true, transparent: true, depthWrite: false, side: THREE.DoubleSide })); m.rotation.x = -Math.PI / 2; m.position.set((a + b) / 2, 0, z); m.renderOrder = 0; scene.add(m);
  }
  return scene;
}

export function render(o) {
  const r = new THREE.WebGLRenderer({ antialias: true, alpha: true, stencil: true, preserveDrawingBuffer: true });
  r.setPixelRatio(1); r.setSize(o.w * 2, o.h2 * 2); r.toneMapping = THREE.ACESFilmicToneMapping; r.toneMappingExposure = 1.05; r.setClearColor(0, 0);
  document.body.appendChild(r.domElement);
  const scene = build(o), pm = new THREE.PMREMGenerator(r);
  // студия: тёмная комната с длинными лампами, дают вытянутые блики на бортах
  const st = new THREE.Scene(); st.background = new THREE.Color(0x030405);
  const lamp = (x, y, z, a, b, k) => { const m = new THREE.Mesh(new THREE.PlaneGeometry(a, b), new THREE.MeshBasicMaterial({ color: new THREE.Color(k, k, k * 1.05), side: THREE.DoubleSide })); m.position.set(x, y, z); m.lookAt(0, 0, 0); st.add(m); };
  lamp(0, 9, -4, 16, 1.6, 7); lamp(-3, 7, 7, 14, 0.9, 5); lamp(-10, 3.4, 2, 8, 0.8, 5); lamp(2, 4.6, 9, 13, 0.55, 6); lamp(1, 0.35, 10, 12, 0.25, 2.2);
  scene.environment = pm.fromScene(st, 0.01).texture;
  const key = new THREE.DirectionalLight(0xffffff, 1.3); key.position.set(-3, 6, 5); scene.add(key); scene.add(new THREE.AmbientLight(0xffffff, 0.22));
  const cam = new THREE.PerspectiveCamera(o.fov || 17, o.w / o.h2, 0.1, 60), az = (o.az ?? 47) * Math.PI / 180, el = (o.el ?? 24) * Math.PI / 180, R = o.dist || 11.0, T = V(...(o.target || [2.46, 0.60, 0]));
  cam.position.set(T.x - R * Math.cos(el) * Math.cos(az), T.y + R * Math.sin(el), T.z + R * Math.cos(el) * Math.sin(az)); cam.lookAt(T);
  r.render(scene, cam);
  // где на картинке колёса: к ним привязываются подписи
  return AX.flatMap(a => [1, -1].map(s => { const p = V(a, WR, s * TRACK).project(cam); return [(p.x + 1) / 2 * o.w, (1 - p.y) / 2 * o.h2].map(v => Math.round(v)); }));
}
