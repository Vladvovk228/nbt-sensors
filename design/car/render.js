// Рисует машину: node design/car/render.js [файл.png] ['{"tyres":["ok","ok","ok","warn"],"engine":"#5DB7FF"}']
const { chromium } = require('playwright'), fs = require('fs'), path = require('path');
module.exports = async (jobs) => {
  const b = await chromium.launch({ args: ['--use-gl=angle', '--use-angle=swiftshader', '--enable-unsafe-swiftshader'] });
  try {
    return await Promise.all(jobs.map(async ({ file, ...o }) => {
      o = { w: 640, h2: 350, ...o };
      const p = await b.newPage({ viewport: { width: o.w * 2, height: o.h2 * 2 } });
      p.on('pageerror', e => console.error(e.message)); p.on('console', m => m.type() === 'error' && console.error(m.text()));
      await p.route('http://car/**', r => {
        const u = new URL(r.request().url()).pathname;
        if (u === '/') return r.fulfill({ contentType: 'text/html', body: `<style>body{margin:0}canvas{display:block}</style><script type="importmap">{"imports":{"three":"/node_modules/three/build/three.module.js","three/addons/":"/node_modules/three/examples/jsm/"}}</script>` });
        const f = path.join(__dirname, u); return fs.existsSync(f) ? r.fulfill({ contentType: 'text/javascript', body: fs.readFileSync(f) }) : r.fulfill({ status: 404, body: '' });
      });
      await p.goto('http://car/');
      const wheels = await p.evaluate(async o => (await import('/car.js')).render(o), o);
      if (file) await p.screenshot({ path: file, omitBackground: true });
      return wheels;
    }));
  } finally { await b.close(); }
};
if (require.main === module) module.exports([{ file: process.argv[2] || 'car.png', ...JSON.parse(process.argv[3] || '{}') }]).then(w => console.log(JSON.stringify(w)));
