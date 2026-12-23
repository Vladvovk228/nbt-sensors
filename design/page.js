// Общее для render.js и pack.js: страница с нашим шрифтом
const fs = require('fs'), path = require('path');
const font = r => `data:font/woff2;base64,${fs.readFileSync(path.join(__dirname, 'fonts', `sofia-sans-condensed-${r}-wght-normal.woff2`), 'base64')}`;
const css = `@font-face{font-family:S;src:url(${font('latin')});font-weight:1 1000}
@font-face{font-family:S;src:url(${font('cyrillic')});font-weight:1 1000;unicode-range:U+0301,U+0400-045F,U+0490-0491,U+04B0-04B1,U+2116}
body{margin:0;background:#000}svg{display:block;font-family:S;font-variant-numeric:tabular-nums;font-kerning:none}`;
exports.svg = async (p, body, w, h) => { await p.setContent(`<html lang="ru"><style>${css}</style><svg viewBox="0 0 ${w} ${h}" width="${w}" height="${h}">${body}</svg>`); await p.evaluate(() => document.fonts.ready); };
