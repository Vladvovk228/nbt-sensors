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
  for (const [file, scr, sec] of [['1-cold', 'overview', 180], ['2-ready', 'overview', 735], ['3-temps', 'temps', 800], ['4-sprint', 'sprint', 725]]) {
    await p.setContent(`<html lang="ru"><style>${css}</style><svg viewBox="0 0 ${W} ${H}" width="${W}" height="${H}">${screens[scr](data(sec))}</svg>`);
    await p.evaluate(() => document.fonts.ready);
    const out = await p.evaluate(w => [...document.querySelectorAll('text')].filter(t => { const r = t.getBoundingClientRect(); return r.left < 20 || r.right > w - 20 || r.bottom > 478; }).map(t => t.textContent), W);
    if (out.length) console.log(file, 'text near the edge:', out);
    await p.screenshot({ path: path.join(__dirname, 'screens', file + '.png') });
  }
  await b.close();
})();
