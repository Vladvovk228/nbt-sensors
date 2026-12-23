// node design/pack.js build/assets.bin   Ресурсы для NBT из утверждённого макета. Формат: core/pack.hpp
const { chromium } = require('playwright'), fs = require('fs'), { W, H, screens, background, plain, empty } = require('./screens.js'), { svg } = require('./page.js');

// Какие буквы нужны каждому шрифту. Если чего-то не хватит, упадёт test_assets.
const N = '0123456789-−', FONTS = {
  '46b': N + ',Нет данныхДвигатель холодныйПочти прогретМасло перегрето', '30m': N + 'Можно полную нагрузкуНе нагружать ещё ≈ минПока без полной нагрузкиСнизить с',
  '24m': N + 'барпик на -й мин', '26m': 'с', '26s': 'низкое ниже пары', '32s': N + '°Масло , можно рано', '34s': N + '°', '38b': N + '° км', '27b': N + '%',
  '50b': N + '°', '50s': N + ',', '60b': N + '°', '74b': N + ',', '200b': N
};
const WEIGHT = { m: 500, s: 600, b: 700 };
const pill = (x, y, w, h, r, o) => `<rect x="${x}" y="${y}" width="${w}" height="${h}" rx="${r}" ${o}/>`, on = (w, f = 1) => `fill="#fff" fill-opacity="${f}" stroke="#fff" stroke-width="${w}"`;
const MASKS = {   // белым по чёрному; место на экране задаёт core/screen.hpp
  wheel: [96, 38, pill(4, 4, 88, 30, 8, on(2))],
  engine: [140, 40, `<g transform="translate(-42 20)">${pill(46, -15, 132, 30, 7, on(2.4, .22))}<g fill="none" stroke="#fff" stroke-width="2.2">${[0, 1, 2, 3, 4, 5].map(i => `<circle cx="${62 + i * 20}" cy="0" r="7"/>`).join('')}</g></g>`],
  gearbox: [114, 44, `<path transform="translate(-174 22)" d="M178 -13L206 -17H232L284 -7V7L232 17H206L178 13Z" stroke-linejoin="round" ${on(2.2, .22)}/>`],
  box: [388, 68, pill(4, 4, 380, 60, 8, 'fill="none" stroke="#fff" stroke-width="2"')]
};

(async () => {
  const b = await chromium.launch(), p = await b.newPage({ viewport: { width: W, height: H } });
  // точки берём из снимка через canvas, чтобы не тянуть декодер PNG
  const pixels = async (w, h) => {
    const png = (await p.screenshot({ clip: { x: 0, y: 0, width: w, height: h } })).toString('base64');
    return Buffer.from(await p.evaluate(async ([s, w, h]) => {
      const i = new Image(); i.src = 'data:image/png;base64,' + s; await i.decode();
      const c = new OffscreenCanvas(w, h), g = c.getContext('2d'); g.drawImage(i, 0, 0);
      const d = g.getImageData(0, 0, w, h).data; let o = ''; for (let k = 0; k < d.length; k += 4) o += String.fromCharCode(d[k], d[k + 1], d[k + 2]); return btoa(o);
    }, [png, w, h]), 'base64');
  };
  // Фон: снимок в 4 раза крупнее, усреднённый. Браузер подмешивает в градиенты шум, из-за него кадр не сжимается.
  const K = 4, big = await b.newPage({ viewport: { width: W, height: H }, deviceScaleFactor: K });
  const smooth = async () => {
    const png = (await big.screenshot()).toString('base64');
    return Buffer.from(await big.evaluate(async ([s, w, h, k]) => {
      const i = new Image(); i.src = 'data:image/png;base64,' + s; await i.decode();
      const c = new OffscreenCanvas(w * k, k), g = c.getContext('2d', { willReadFrequently: true }); let o = '';
      for (let y = 0; y < h; y++) {
        g.drawImage(i, 0, -y * k); const d = g.getImageData(0, 0, w * k, k).data;
        for (let x = 0; x < w; x++) for (let n = 0; n < 3; n++) { let v = 0; for (let j = 0; j < k; j++) for (let m = 0; m < k; m++) v += d[((j * w + x) * k + m) * 4 + n]; o += String.fromCharCode(Math.round(v / k / k)); }
      }
      return btoa(o);
    }, [png, W, H, K]), 'base64');
  };
  // Сжатие фона, см. core/pack.hpp: разности с точкой слева, затем пробеги нулей
  const pack = (rgb, w) => {
    const d = Buffer.from(rgb.map((v, i) => i % (w * 3) < 3 ? v : v - rgb[i - 3] & 255)), o = [];
    for (let i = 0; i < d.length;) {
      let n = 1; const z = d[i] === 0;
      while (n < 128 && i + n < d.length && (d[i + n] === 0) === z) n++;
      if (z) o.push(n - 1); else o.push(n + 127, ...d.subarray(i, i + n));
      i += n;
    }
    return Buffer.from(o);
  };
  const grey = rgb => Buffer.from(Array.from({ length: rgb.length / 3 }, (_, i) => rgb[i * 3]));
  const out = [];
  plain(true); background(true);
  for (const [i, s] of ['overview', 'temps', 'sprint'].entries()) { await svg(big, screens[s](empty), W, H); out.push([`bg${i}`, 1, W, H, pack(await smooth(), W)]); }
  background(false);
  for (const [n, [w, h, s]] of Object.entries(MASKS)) { await svg(p, s, w, h); const m = grey(await pixels(w, h)); for (const k of n === 'wheel' ? [0, 1, 2, 3] : ['']) out.push([n + k, 2, w, h, m]); }
  // Значки боковой панели: белые на прозрачном, готовые PNG. Лежат и в ресурсах, и отдельно для native/resources.py
  const icon = s => `<g fill="none" stroke="#fff" stroke-width="3" stroke-linecap="round" stroke-linejoin="round">${s}</g>`;
  for (const [i, s] of [
    '<path d="M8 34V27L13 25L18 15H38L43 25L48 27V34H43M35 34H21M13 34H8"/><circle cx="17" cy="35" r="4.5"/><circle cx="39" cy="35" r="4.5"/><path d="M15 25H41"/>',
    '<path d="M23 32V12a5 5 0 0 1 10 0V32a9 9 0 1 1 -10 0Z"/><path d="M28 20V38" stroke-width="5"/><path d="M39 14H45M39 21H45M39 28H45"/>',
    '<circle cx="28" cy="32" r="15"/><path d="M28 32L35 24M24 9H32M28 9V17M40 18L43 15"/>',
    '<path d="M10 12H46V44H10ZM10 28H46M22 12V44M34 12V44"/>'].entries()) {
    await svg(p, icon(s), 56, 56); await p.addStyleTag({ content: 'body{background:none!important}' });
    out.push([`icon${i}`, 4, 0, 0, await p.screenshot({ clip: { x: 0, y: 0, width: 56, height: 56 }, omitBackground: true })]);
  }
  for (const [n, set] of Object.entries(FONTS)) {
    const size = parseInt(n), w = WEIGHT[n.at(-1)], chars = [...new Set(set)], g = [], bits = []; let off = 0;
    const cw = Math.ceil(size * 1.3), ch = Math.ceil(size * 1.5), base = Math.ceil(size * 1.1), pad = Math.ceil(size * .15);
    for (const c of chars) {
      await svg(p, `<rect width="${cw}" height="${ch}" fill="#000"/><text x="${pad}" y="${base}" font-size="${size}" font-weight="${w}" fill="#fff" xml:space="preserve">${c}</text>`, cw, ch);
      const adv = await p.evaluate(() => document.querySelector('text').getComputedTextLength()), a = grey(await pixels(cw, ch));
      let l = cw, r = -1, t = ch, d = -1;
      for (let y = 0; y < ch; y++) for (let x = 0; x < cw; x++) if (a[y * cw + x]) { l = Math.min(l, x); r = Math.max(r, x); t = Math.min(t, y); d = Math.max(d, y); }
      const gw = Math.max(0, r - l + 1), gh = Math.max(0, d - t + 1), e = Buffer.alloc(20);
      if (gw && (l === 0 || r === cw - 1 || t === 0 || d === ch - 1)) throw new Error(`буква ${c} не поместилась в клетку, шрифт ${n}`);
      e.writeUInt32LE(c.codePointAt(0), 0); e.writeInt16LE(Math.round(adv * 64), 4); e.writeInt16LE(gw ? l - pad : 0, 6); e.writeInt16LE(gh ? t - base : 0, 8); e.writeInt16LE(gw, 10); e.writeInt16LE(gh, 12); e.writeUInt32LE(off, 16);
      g.push(e); for (let y = 0; y < gh; y++) bits.push(a.subarray((t + y) * cw + l, (t + y) * cw + l + gw)); off += gw * gh;
    }
    const k = Buffer.alloc(4); k.writeUInt32LE(chars.length); out.push([n, 3, 0, 0, Buffer.concat([k, ...g, ...bits])]);
  }
  await b.close();
  let off = 8 + out.length * 36; const head = Buffer.alloc(off); head.write('NBTS'); head.writeUInt32LE(out.length, 4);
  out.forEach(([n, t, w, h, d], i) => { const q = 8 + i * 36; head.write(n, q); [t, w, h, off, d.length].forEach((v, k) => head.writeUInt32LE(v, q + 16 + k * 4)); off += d.length; });
  fs.writeFileSync(process.argv[2], Buffer.concat([head, ...out.map(o => o[4])]));
  console.log(`${process.argv[2]}: ${out.length} entries, ${(off / 1048576).toFixed(1)} MB`);
})();
