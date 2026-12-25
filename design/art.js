// node design/art.js build/art.bin   Рисунки для NBT: неподвижная часть экранов, маски деталей, значки. Без единой буквы:
// надписи рисует плагин (core/screen.hpp), шрифт добавляет tools/fonts.py. Формат файла: core/pack.hpp.
// Фон чёрный, заголовок и линии по краям рисует сам iDrive.
const { chromium } = require('playwright'), fs = require('fs');
const W = 1280, H = 480;
const DEFS = '<defs><linearGradient id="ru"><stop offset="0" stop-color="#C6D0D8"/><stop offset=".5" stop-color="#6D7882"/><stop offset="1" stop-color="#6D7882" stop-opacity=".12"/></linearGradient><radialGradient id="lamp"><stop stop-color="#DDEEFF"/><stop offset="1" stop-color="#DDEEFF" stop-opacity="0"/></radialGradient><radialGradient id="stop"><stop stop-color="#FF4030"/><stop offset="1" stop-color="#FF4030" stop-opacity="0"/></radialGradient><filter id="soft" x="-50%" y="-50%" width="200%" height="200%"><feGaussianBlur stdDeviation="7"/></filter></defs>';
const rule = (x, y, w) => `<rect x="${x}" y="${y - .75}" width="${w}" height="1.8" fill="url(#ru)"/>`;
const bar = (y, c) => `<rect x="596" y="${y - 27}" width="7" height="60" rx="3.5" fill="${c}"/>`;

const CALM = [[118, 208, 122, 34, .85], [120, 284, 160, 26, .95], [250, 208, 92, 32, .85], [540, 222, 56, 54]];
// BMW F10 каркасом, сверху слева: линии в метрах и камера в design/f10.js
const F = require('./f10.js'), at = F.view();
const d = p => 'M' + p.map(q => at(q).map(v => v.toFixed(1)).join(' ')).join('L');
const line = (p, w, o, c = '#C9D3D6') => `<path d="${d(p)}" stroke="${c}" stroke-width="${w}" opacity="${o}"/>`;
const LOOK = { nose: [2.4, 1, '#EAF6FF'], bars: [1.3, .8], body: [1.7, .92], soft: [1.2, .45], light: [1.6, 1, '#EAF6FF'], tail: [1.8, 1, '#FF5A4E'] };
const wheels = [[F.xs.front, 1], [F.xs.front, -1], [F.xs.rear, 1], [F.xs.rear, -1]];   // порядок как в core/tyres.hpp
const disc = (x, z, r, n = 48) => F.arc(x, r, z, 0, 360, F.R, n);
const hull = p => {   // контур шины: выпуклая оболочка двух её боковин
  const q = p.map(at).sort((a, b) => a[0] - b[0] || a[1] - b[1]), turn = (o, a, b) => (a[0] - o[0]) * (b[1] - o[1]) - (a[1] - o[1]) * (b[0] - o[0]);
  const side = l => l.reduce((h, v) => { while (h.length > 1 && turn(h[h.length - 2], h[h.length - 1], v) <= 0) h.pop(); h.push(v); return h; }, []);
  return 'M' + [...side(q).slice(0, -1), ...side(q.reverse()).slice(0, -1)].map(v => v.map(n => n.toFixed(1)).join(' ')).join('L') + 'Z';
};
const tyre = ([x, s], look) => `<path d="${hull([...disc(x, s * F.SIDE, F.R), ...disc(x, s * F.IN, F.R)])}" ${look}/>`;
const spokes = (x, z) => Array.from({ length: 10 }, (_, i) => { const t = (i * 36 + (i % 2 ? -9 : 9)) * Math.PI / 180, c = Math.cos(t), n = Math.sin(t); return [[x + .05 * c, F.R + .05 * n, z - .02], [x + F.RIM * c, F.R + F.RIM * n, z]]; });
const wheel = ([x, s]) => { const z = s * F.SIDE, o = s > 0 ? 1 : .5;
  return tyre([x, s], `fill="#0B0C0D" stroke="#C9D3D6" stroke-width="1.6" opacity="${s > 0 ? 1 : .6}"`) + (s > 0 ? line(disc(x, z, F.R), 1.2, .6) : '') + line(disc(x, z, F.RIM), 1.4, o) + spokes(x, z).map(p => line(p, 1.4, o * .85)).join(''); };
// Что закрыто кузовом, рисуем бледно: дальний борт, корму (камера смотрит чуть спереди)
const mid = (p, k) => p.reduce((s, q) => s + q[k], 0) / p.length;
const hidden = (p, far) => (mid(p, 0) > 4.2 && mid(p, 1) < .9) || (far && mid(p, 1) < .92 && (p.every(q => Math.abs(q[2]) > .76) || (mid(p, 0) > .6 && mid(p, 1) < .6)));
const body = F.half.map(([k, p]) => { const [w, o, c] = LOOK[k], own = k === 'light' || k === 'tail', f = F.mirror(p);
  return line(p, w, hidden(p, 0) && !own ? o * .35 : o, c) + line(f, w, hidden(f, 1) && !own ? o * .28 : o, c); }).join('');
const beam = (p, w, h, c, o) => { const [x, y] = at(p); return `<ellipse cx="${x}" cy="${y}" rx="${w}" ry="${h}" fill="url(#${c})" opacity="${o}"/>`; };
const calm = (x, y, w, h, o = .8) => `<rect x="${x}" y="${y}" width="${w}" height="${h}" rx="12" fill="#000" opacity="${o}" filter="url(#soft)"/>`;   // приглушить линии под числом
const car = `<g fill="none" stroke-linejoin="round" stroke-linecap="round">
  ${beam([.0, .68, .62], 25, 11, 'lamp', .8)}${beam([.0, .68, -.62], 25, 11, 'lamp', .8)}${beam([4.86, .84, .66], 14, 11, 'stop', .7)}${beam([4.86, .84, -.66], 14, 11, 'stop', .7)}
  ${wheel(wheels[1])}${wheel(wheels[3])}${F.cabin.map(p => line(p, 1.1, .34)).join('')}
  ${line([[2.02, .42, 0], [3.813, .36, 0]], 2.2, .4)}${line([[3.813, .34, -.66], [3.813, .34, .66]], 2.2, .4)}
  ${body}${wheel(wheels[0])}${wheel(wheels[2])}</g>${CALM.map(r => calm(...r)).join('')}`;
// Двигатель и коробка: цвет задаёт температура, поэтому это маски
const E = F.engine, round = (r, x) => Array.from({ length: 33 }, (_, i) => [x, .46 + r * Math.sin(i * Math.PI / 16), r * Math.cos(i * Math.PI / 16)]);
const rect = y => F.loop([[E.from, y, -E.wide], [E.to, y, -E.wide], [E.to, y, E.wide], [E.from, y, E.wide]]);
const white = (p, w) => `<path d="${d(p)}" fill="none" stroke="#fff" stroke-width="${w}" stroke-linejoin="round" stroke-linecap="round"/>`;
const solid = p => `<path d="${hull(p)}" fill="#fff" fill-opacity=".22" stroke="#fff" stroke-width="2" stroke-linejoin="round"/>`;
const engine = solid([...rect(E.low), ...rect(E.y)]) + white([[E.from, E.y, E.wide], [E.to, E.y, E.wide], [E.to, E.y, -E.wide]], 1.4) + E.bores.map(x => white(Array.from({ length: 25 }, (_, i) => [x + .042 * Math.cos(i * Math.PI / 12), E.y, .075 * Math.sin(i * Math.PI / 12)]), 1.6)).join('');
const gearbox = `<path d="${hull(F.gearbox.flatMap(([x, r]) => round(r, x)))}" fill="#fff" fill-opacity=".22" stroke="#fff" stroke-width="2" stroke-linejoin="round"/>` + white(round(F.gearbox[1][1], F.gearbox[1][0]).slice(0, 17), 1.2) + white(round(F.gearbox[2][1], F.gearbox[2][0]).slice(0, 17), 1.2);
const Y = v => 420 - v / 130 * 316;   // шкала графика, как graphY в core/screen.hpp
const BACK = [
  car + `<rect x="636" y="272" width="356" height="18" rx="9" fill="#2A2B2D"/>` + rule(636, 360, 356),
  [0, 40, 80, 120].map(v => `<path d="M126 ${Y(v)}H560" stroke="${v === 80 ? '#77746F' : '#2C2D2F'}" stroke-width="1.5" ${v === 80 ? 'stroke-dasharray="8 7"' : ''}/>`).join('') + bar(158, '#FFB23E') + bar(258, '#8E9AA6') + bar(358, '#6E6B67'),
  rule(410, 242, 582) + rule(410, 352, 582)
];
// Маски сняты с того же рисунка: окно x, y, ширина, высота. Те же x и y стоят в core/screen.hpp
const PLACE = { wheel0: [144, 302, 100, 88], wheel1: [132, 168, 100, 84], wheel2: [452, 300, 100, 84], wheel3: [424, 168, 96, 86], engine: [142, 234, 104, 62], gearbox: [222, 234, 100, 62] };
const cut = (n, s) => { const [x, y, w, h] = PLACE[n]; return [w, h, `<g transform="translate(${-x} ${-y})">${s}</g>`]; };
const lit = (w, o) => tyre(w, `fill="#fff" fill-opacity="${o}" stroke="#fff" stroke-width="2"`) + `<g fill="none" stroke-linecap="round" opacity="${o * 2}">${line(disc(w[0], w[1] * F.SIDE, F.RIM), 1.6, 1, '#fff')}</g>`;
const pill = (x, y, w, h, r, o) => `<rect x="${x}" y="${y}" width="${w}" height="${h}" rx="${r}" ${o}/>`;
const MASKS = {   // белым по чёрному; место на экране задаёт core/screen.hpp
  ...Object.fromEntries(wheels.map((w, i) => ['wheel' + i, cut('wheel' + i, lit(w, .42))])),
  engine: cut('engine', engine), gearbox: cut('gearbox', gearbox),
  box: [298, 68, pill(4, 4, 290, 60, 8, 'fill="none" stroke="#fff" stroke-width="2"')]
};
// Значки в духе штатных "Состояние а/м": клетка 64 x 50, белая линия 2 точки, без заливки, тонкая тень
// Сдвиг ставит значок в середину клетки, где её видит iDrive: tests/test_fonts.py
const SHIFT = [[6, 0], [5, 2], [8, 2]];
const ICONS = [
  // седан сбоку, перед слева
  '<path d="M9.5 33H6.5C5.3 33 4.5 32 4.5 30.7V28C4.5 26 6 24.8 8.5 24.2L17.5 22.3L25.5 17.3C27.2 16.3 28.8 16 31 16H37C39 16 40.6 16.4 42.3 17.3L48.5 21L52.3 21.8C53.7 22.1 54.5 23 54.5 24.5V30.5C54.5 32 53.6 33 52.2 33H49.5M39.5 33H19.5"/><circle cx="14.5" cy="32.5" r="4.3"/><circle cx="44.5" cy="32.5" r="4.3"/>',
  // термометр в жидкости
  '<path d="M27 26.5V12.5A3 3 0 0 1 33 12.5V26.5A6 6 0 1 1 27 26.5Z"/><path d="M30 19V29"/><circle cx="30" cy="31.5" r="1.8" fill="#fff"/><path d="M37 13H42M37 18H42M37 23H42"/><path d="M8 35.5C11 32.5 13.5 32.5 16.5 35.5S19.5 37 21 36.5M39 36.5C40.5 37 42 36.5 43.5 35.5S49.5 32.5 52.5 35.5"/>',
  // секундомер со штрихами скорости
  '<circle cx="35" cy="27" r="12.5"/><path d="M35 27L41 20.5M31 8.5H39M35 8.5V14.5M45.5 14L48 16.5"/><path d="M11 20.5H18.5M8 27H16.5M11 33.5H18.5"/>'
];

(async () => {
  const b = await chromium.launch(), K = 4;
  const small = await b.newPage({ viewport: { width: 400, height: 100 } }), big = await b.newPage({ viewport: { width: W, height: H }, deviceScaleFactor: K });
  const show = (p, body, w, h, bg = '#000') => p.setContent(`<style>body{margin:0;background:${bg}}svg{display:block}</style><svg viewBox="0 0 ${w} ${h}" width="${w}" height="${h}">${DEFS}${body}</svg>`);
  // Точки снимка, усреднённые по k x k: браузер подмешивает в плавные переходы шум, без усреднения фон плохо сжимается
  const pixels = async (p, w, h, k) => {
    const png = (await p.screenshot({ clip: { x: 0, y: 0, width: w, height: h } })).toString('base64');
    return Buffer.from(await p.evaluate(async ([s, w, h, k]) => {
      const i = new Image(); i.src = 'data:image/png;base64,' + s; await i.decode();
      const g = new OffscreenCanvas(w * k, k).getContext('2d', { willReadFrequently: true }); let o = '';
      for (let y = 0; y < h; y++) {
        g.drawImage(i, 0, -y * k); const d = g.getImageData(0, 0, w * k, k).data;
        for (let x = 0; x < w; x++) for (let n = 0; n < 3; n++) { let v = 0; for (let j = 0; j < k; j++) for (let m = 0; m < k; m++) v += d[((j * w + x) * k + m) * 4 + n]; o += String.fromCharCode(Math.round(v / k / k)); }
      }
      return btoa(o);
    }, [png, w, h, k]), 'base64');
  };
  const pack = (rgb, w) => {   // разности с точкой слева, затем пробеги нулей: core/pack.hpp
    const d = Buffer.from(rgb.map((v, i) => i % (w * 3) < 3 ? v : v - rgb[i - 3] & 255)), o = [];
    for (let i = 0; i < d.length;) {
      let n = 1; const z = d[i] === 0;
      while (n < 128 && i + n < d.length && (d[i + n] === 0) === z) n++;
      if (z) o.push(n - 1); else o.push(n + 127, ...d.subarray(i, i + n));
      i += n;
    }
    return Buffer.from(o);
  };
  const out = [];
  for (const [i, s] of BACK.entries()) { await show(big, s, W, H); out.push([`bg${i}`, 1, W, H, pack(await pixels(big, W, H, K), W)]); }
  for (const [n, [w, h, s]] of Object.entries(MASKS)) {
    await show(small, s, w, h); const rgb = await pixels(small, w, h, 1), m = Buffer.from(Array.from({ length: w * h }, (_, i) => rgb[i * 3]));
    for (let i = 0; i < w * h; i++) if (m[i] && (i < w || i >= w * (h - 1) || i % w === 0 || i % w === w - 1)) throw Error(`маска ${n} не помещается в своё окно`);
    out.push([n, 2, w, h, m]);
  }
  for (const [i, s] of ICONS.entries()) {
    const line = c => `<g transform="translate(${SHIFT[i]})" fill="none" stroke-linecap="butt" stroke-linejoin="round" ${c}>${s}</g>`;
    await show(small, `<g opacity=".55">${line('stroke="#000" stroke-width="4.5"')}</g>` + line('stroke="#fff" stroke-width="2.1"'), 64, 50, 'transparent');
    out.push([`icon${i}`, 4, 0, 0, await small.screenshot({ clip: { x: 0, y: 0, width: 64, height: 50 }, omitBackground: true })]);
  }
  await b.close();
  let off = 8 + out.length * 36; const head = Buffer.alloc(off); head.write('NBTS'); head.writeUInt32LE(out.length, 4);
  out.forEach(([n, t, w, h, d], i) => { const q = 8 + i * 36; head.write(n, q); [t, w, h, off, d.length].forEach((v, k) => head.writeUInt32LE(v, q + 16 + k * 4)); off += d.length; });
  fs.writeFileSync(process.argv[2], Buffer.concat([head, ...out.map(o => o[4])]));
  console.log(`${process.argv[2]}: ${out.length} entries, ${Math.round(off / 1024)} KB`);
})();
