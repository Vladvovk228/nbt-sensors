// node design/render.js   (сначала make build/replay build/synthetic.log)
const { chromium } = require('playwright'), { execFileSync } = require('child_process'), fs = require('fs'), path = require('path');
const { W, H, screens, plain } = require('./screens.js'), { svg } = require('./page.js'), one = process.argv[2];   // папка: снимки 1:1 для make compare
const root = path.join(__dirname, '..');
const data = s => JSON.parse(execFileSync(path.join(root, 'build/replay'), [path.join(root, 'build/synthetic.log'), '--json', String(s)]));
(async () => {
  plain(!!one);
  const b = await chromium.launch(), p = await b.newPage({ viewport: { width: W, height: H }, deviceScaleFactor: one ? 1 : 2 });
  for (const [file, scr, sec] of [['1-cold', 'overview', 180], ['2-ready', 'overview', 735], ['3-temps', 'temps', 800], ['4-sprint', 'sprint', 725]]) {
    await svg(p, screens[scr](data(sec)), W, H);
    const out = await p.evaluate(w => [...document.querySelectorAll('text')].filter(t => { const r = t.getBoundingClientRect(); return r.left < 20 || r.right > w - 20 || r.bottom > 478; }).map(t => t.textContent), W);
    if (out.length) console.log(file, 'text near the edge:', out);
    await p.screenshot({ path: path.join(one || path.join(__dirname, 'screens'), file + '.png') });
  }
  await b.close();
})();
