// node design/art.js build/art.bin   Рисунки для NBT: неподвижная часть экранов, маски деталей, значки. Без единой буквы:
// надписи рисует плагин (core/screen.hpp), шрифт добавляет tools/fonts.py. Формат файла: core/pack.hpp.
// Фон чёрный, заголовок и линии по краям рисует сам iDrive.
const { chromium } = require('playwright'), fs = require('fs');
const W = 1280, H = 480, CAR = 0.84;
const DEFS = '<defs><linearGradient id="ru"><stop offset="0" stop-color="#C6D0D8"/><stop offset=".5" stop-color="#6D7882"/><stop offset="1" stop-color="#6D7882" stop-opacity=".12"/></linearGradient></defs>';
const rule = (x, y, w) => `<rect x="${x}" y="${y - .75}" width="${w}" height="1.8" fill="url(#ru)"/>`;
const bar = (y, c) => `<rect x="596" y="${y - 27}" width="7" height="60" rx="3.5" fill="${c}"/>`;

// BMW F10 сверху, перед слева: левый борт внизу. 640 x 240 в масштабе CAR, ось симметрии y = 0, 1 точка = 7.65 мм.
// По размерам F10: база 2968, передний свес 832, ширина 1860 мм; четыре двери, стойки, ноздри, фары с кольцами
const half = `
  <path d="M2 0C2 28 4 49 9 65C16 86 33 100 62 107C88 113 110 114 140 114C190 115 220 115 260 115H440C490 116 540 117 574 111C607 105 627 92 634 70C638 52 639 24 639 0"/>
  <path d="M196 0C197 36 204 66 221 92M284 0C284 30 287 52 295 71M221 92L295 71M295 71C340 77 412 78 463 72C468 50 470 28 470 0M463 72L535 82C543 58 547 30 547 0"/>
  <path d="M238 97L300 80C350 85 410 86 462 81L508 89C494 95 478 98 462 99C400 102 320 102 238 97Z" stroke-width="1.8"/>
  <path d="M350 84V101M357 84V101M455 82L461 99" stroke-width="1.8"/>
  <path d="M233 114C227 108 228 102 238 97M354 115V101M455 116C474 113 480 106 474 98" stroke-width="1.8"/>
  <path d="M318 108H341M424 108H447" stroke-width="3"/>
  <path d="M243 114C238 123 240 133 249 137L265 134C266 126 261 118 255 114"/>
  <path d="M3 3C2 15 4 27 8 33C13 37 20 35 21 28C22 19 22 10 21 3Z" stroke-width="2"/>
  <path d="M7 45C11 66 28 88 63 101C62 86 46 66 21 44Z" stroke-width="1.8"/>
  <circle cx="27" cy="66" r="5.5" stroke-width="1.6"/><circle cx="43" cy="83" r="5.5" stroke-width="1.6"/>
  <path d="M25 42C44 58 66 72 92 79C130 87 175 91 214 92M27 25C52 28 76 32 97 37" stroke-width="1.6" opacity=".7"/>
  <path d="M636 52C632 80 616 98 585 108L581 99C602 91 613 75 616 54Z" stroke-width="1.8"/>
  <path d="M540 82C566 82 596 76 610 58M618 48C620 32 621 16 621 0" stroke-width="1.6" opacity=".75"/>
  <path d="M306 0V37C306 44 310 48 317 48H366C373 48 377 44 377 37V0" stroke-width="1.5" opacity=".55"/>`;
const wheel = (x, y) => `<rect x="${x - 44}" y="${y - 15}" width="88" height="30" rx="8" fill="#17181A" stroke="#C9C6C0" stroke-width="2"/>`;
const car = `<g transform="translate(72 272) scale(${CAR})" fill="none" stroke-linejoin="round" stroke-linecap="round">
  <g stroke="#8C8A86" stroke-width="2.4">${half}<g transform="scale(1 -1)">${half}</g></g>
  ${wheel(108, 100)}${wheel(108, -100)}${wheel(495, 100)}${wheel(495, -100)}
  <g stroke="#6B6966" stroke-width="3"><path d="M284 0H495M495 -78V78M108 -78V-20M108 20V78"/><circle cx="495" cy="0" r="11" fill="#000"/></g></g>
  <rect x="528" y="242" width="64" height="58" rx="6" fill="#000" stroke="#8C8A86" stroke-width="2"/>`;
const Y = v => 420 - v / 130 * 316;   // шкала графика, как graphY в core/screen.hpp
const BACK = [
  car + `<rect x="636" y="272" width="356" height="18" rx="9" fill="#2A2B2D"/>` + rule(636, 360, 356),
  [0, 40, 80, 120].map(v => `<path d="M126 ${Y(v)}H560" stroke="${v === 80 ? '#77746F' : '#2C2D2F'}" stroke-width="1.5" ${v === 80 ? 'stroke-dasharray="8 7"' : ''}/>`).join('') + bar(158, '#FFB23E') + bar(258, '#8E9AA6') + bar(358, '#6E6B67'),
  rule(410, 242, 582) + rule(410, 352, 582)
];
const pill = (x, y, w, h, r, o) => `<rect x="${x}" y="${y}" width="${w}" height="${h}" rx="${r}" ${o}/>`, on = (w, f = 1) => `fill="#fff" fill-opacity="${f}" stroke="#fff" stroke-width="${w}"`;
const MASKS = {   // белым по чёрному; место на экране задаёт core/screen.hpp
  wheel: [82, 32, `<g transform="translate(40.8 16) scale(${CAR})">${pill(-44, -15, 88, 30, 8, on(2))}</g>`],
  engine: [120, 36, `<g transform="translate(-34 18) scale(${CAR})">${pill(46, -15, 132, 30, 7, on(2.4, .22))}<g fill="none" stroke="#fff" stroke-width="2.2">${[0, 1, 2, 3, 4, 5].map(i => `<circle cx="${62 + i * 20}" cy="0" r="7"/>`).join('')}</g></g>`],
  gearbox: [98, 40, `<path transform="translate(-145 20) scale(${CAR})" d="M178 -13L206 -17H232L284 -7V7L232 17H206L178 13Z" stroke-linejoin="round" ${on(2.2, .22)}/>`],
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
    for (const k of n === 'wheel' ? [0, 1, 2, 3] : ['']) out.push([n + k, 2, w, h, m]);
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
