// node design/render.js   (сначала make build/replay build/synthetic.log)
const { chromium } = require('playwright'), { execFileSync } = require('child_process'), fs = require('fs'), path = require('path');
const { W, H, screens } = require('./screens.js');
const font = r => `data:font/woff2;base64,${fs.readFileSync(path.join(__dirname, 'fonts', `sofia-sans-condensed-${r}-wght-normal.woff2`), 'base64')}`;
const css = `@font-face{font-family:S;src:url(${font('latin')});font-weight:1 1000}
@font-face{font-family:S;src:url(${font('cyrillic')});font-weight:1 1000;unicode-range:U+0301,U+0400-045F,U+0490-0491,U+04B0-04B1,U+2116}
body{margin:0;background:#08090A}svg{display:block;font-family:S;font-variant-numeric:tabular-nums}`;
const root = path.join(__dirname, '..');
const data = s => JSON.parse(execFileSync(path.join(root, 'build/replay'), [path.join(root, 'build/synthetic.log'), '--json', String(s)]));
(async () => {
  const b = await chromium.launch(), p = await b.newPage({ viewport: { width: W, height: H }, deviceScaleFactor: 2 });
  const low = d => { Object.assign(d.tyres[0], { bar: 1.4, state: 3 }); Object.assign(d.tyres[3], { bar: 2.6, state: 1 }); return d; };   // пример: спущено колесо
  for (const [file, scr, sec, fix = d => d] of [['3d-cold', 'overview3d', 180], ['3d-ready', 'overview3d', 735], ['3d-low', 'overview3d', 735, low], ['2d-low', 'overview2d', 735, low], ['2d-cold', 'overview2d', 180], ['2d-ready', 'overview2d', 735], ['temps', 'temps', 800], ['sprint', 'sprint', 725]]) {
    if (file.startsWith('3d') && !fs.existsSync(path.join(root, 'local/layers/car.png'))) { console.log(file, 'skipped: no photo layers in local/layers'); continue; }
    await p.setContent(`<html lang="ru"><style>${css}</style><svg viewBox="0 0 ${W} ${H}" width="${W}" height="${H}">${screens[scr](fix(data(sec)))}</svg>`);
    await p.evaluate(() => document.fonts.ready);
    const out = await p.evaluate(w => [...document.querySelectorAll('text')].filter(t => { const r = t.getBoundingClientRect(); return r.left < 20 || r.right > w - 20 || r.bottom > 478; }).map(t => t.textContent), W);
    if (out.length) console.log(file, 'text near the edge:', out);
    await p.screenshot({ path: path.join(__dirname, file.startsWith('3d') ? '../local' : 'screens', file + '.png') });
  }
  await b.close();
})();
