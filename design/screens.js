// Макет экранов 1280x480. Вход: JSON от build/replay --json. Выход: одна строка SVG на экран.
const W = 1280, H = 480;
const C = { ink: '#F3F1EC', dim: '#A5ABB0', sub: '#B9C0C5', line: '#4A4A4C', cold: '#5DB7FF', warm: '#FFB23E', hot: '#FF5340', ready: '#8FDC9A', cool: '#8E9AA6' };
const num = (v, d = 0) => v == null ? '--' : v.toFixed(d).replace('.', ',').replace('-', '−');
const deg = v => num(v) + (v == null ? '' : '°');
const T = (x, y, s, size, o = {}) =>
  `<text x="${x}" y="${y}" font-size="${size}" font-weight="${o.w || 500}" fill="${o.c || C.ink}" text-anchor="${o.a || 'start'}">${s}</text>`;
const oilColor = v => v == null ? C.dim : v < 60 ? C.cold : v < 80 ? C.warm : v > 130 ? C.hot : C.ink;

const fs = require('fs'), path = require('path'), top = require('./car/top.js');

const header = (title, page) => `<defs>
    <radialGradient id="bg" cx=".34" cy=".55" r=".8"><stop offset="0" stop-color="#23282D"/><stop offset=".5" stop-color="#101316"/><stop offset="1" stop-color="#060708"/></radialGradient>
    <linearGradient id="hl"><stop offset="0" stop-color="#C9D0D6" stop-opacity="0"/><stop offset=".12" stop-color="#C9D0D6"/><stop offset=".55" stop-color="#7B848B"/><stop offset="1" stop-color="#7B848B" stop-opacity=".1"/></linearGradient>
    <linearGradient id="bn" x1="0" x2="0" y1="0" y2="1"><stop offset="0" stop-color="#6F8288"/><stop offset=".5" stop-color="#4A5B61"/><stop offset="1" stop-color="#36454A"/></linearGradient></defs>
  <rect width="${W}" height="${H}" fill="url(#bg)"/>
  ${T(48, 42, title, 34, { w: 600 })}
  <rect x="30" y="55" width="1220" height="2.5" fill="url(#hl)"/>
  ${[0, 1, 2].map(i => `<rect x="${1140 + i * 34}" y="30" width="24" height="5" rx="2.5" fill="${i === page ? '#E8432E' : '#555B60'}"/>`).join('')}`;

const WN = ['Передняя левая', 'Передняя правая', 'Задняя левая', 'Задняя правая'];
// Плашка снизу, как у штатной: одно самое важное сообщение
function banner(d) {
  const low = d.tyres.findIndex(t => t.state === 3), un = d.tyres.findIndex(t => t.state === 2), min = d.warmLeft == null ? null : Math.max(1, Math.ceil(d.warmLeft / 60));
  const [msg, c] = low >= 0 ? [`${WN[low]} шина: низкое давление. Подкачать`, C.hot]
    : d.warm === 1 || d.warm === 2 ? [`${d.warm === 1 ? 'Двигатель холодный' : 'Двигатель почти прогрет'}. ${min ? `Не нагружать ещё ≈ ${min} мин` : 'Пока не нагружать'}`, d.warm === 1 ? C.cold : C.warm]
    : un >= 0 ? [`${WN[un]} шина слабее соседней. Проверить давление`, C.warm]
    : d.warm === 3 ? ['Двигатель прогрет. Всё в норме', C.ready] : ['Нет данных от машины', C.dim];
  return `<rect x="40" y="428" width="1200" height="42" rx="3" fill="url(#bn)" stroke="#93A5AB" stroke-width="1"/><rect x="40" y="428" width="10" height="42" fill="${c}"/>` + T(68, 459, msg, 31, { w: 600, c: '#fff' });
}

function tyre(t, x, y) {
  const c = t.state === 3 ? C.hot : t.state === 2 ? C.warm : '#fff';
  return `<text x="${x}" y="${y}" font-weight="700" font-size="54" fill="${c}">${num(t.bar, 1)}<tspan font-size="27" font-weight="500" fill="${C.sub}" dx="6">bar</tspan><tspan font-size="38" font-weight="600" fill="${C.ink}" dx="16">${deg(t.temp)}</tspan></text>`;
}

// Правая колонка: масло крупно, остальное сеткой
function panel(d) {
  const x = 862, w = 378, oc = d.warm === 3 && d.oil <= 130 ? C.ready : oilColor(d.oil), px = v => x + Math.max(0, Math.min(1, v / 140)) * w;
  const cell = (i, k, v, c) => T(x + (i % 3) * 132, 268 + (i / 3 | 0) * 80, k, 25, { c: C.sub }) + T(x + (i % 3) * 132, 307 + (i / 3 | 0) * 80, v, 42, { w: 700, c });
  return T(x, 122, 'Масло', 34, { w: 600 }) + T(x + w, 142, deg(d.oil), 88, { w: 700, a: 'end', c: oc }) +
    `<rect x="${x}" y="160" width="${w}" height="18" rx="9" fill="#2B3035"/>` + (d.oil == null ? '' : `<rect x="${x}" y="160" width="${Math.max(18, px(d.oil) - x)}" height="18" rx="9" fill="${oc}"/>`) +
    [[80, '80° прогрет'], [130, '130°']].map(([v, t]) => `<path d="M${px(v)} 156V184" stroke="#fff" stroke-width="3"/>` + T(px(v), 208, t, 24, { c: C.sub, a: 'middle' })).join('') +
    `<path d="M${x} 228H${x + w}" stroke="#4A5157" stroke-width="1.5"/>` +
    cell(0, 'Антифриз', deg(d.coolant), d.coolant > 115 ? C.hot : C.ink) + cell(1, 'АКПП', deg(d.atf), C.ink) + cell(2, 'Пик масла', deg(d.peakOil.v), d.peakOil.v > 130 ? C.hot : C.ink) +
    cell(3, 'На улице', deg(d.outside), C.ink) + cell(4, 'АКБ', d.battery == null ? '--' : num(d.battery) + '%', C.ink) + cell(5, 'Запас хода', num(d.range) + ' км', C.ink);
}

const stateColor = s => s === 3 ? 'bad' : s === 2 ? 'warn' : null;
function overview3d(d) {
  // слои из фотографии лежат в local/, в репозиторий не попадают
  const L = n => `data:image/png;base64,${fs.readFileSync(path.join(__dirname, '../local/layers', n + '.png'), 'base64')}`, P = require('./car/points.json');
  const k = 0.565, ox = 30, oy = 62, img = n => `<image href="${L(n)}" x="${ox}" y="${oy}" width="${1320 * k}" height="${640 * k}"/>`, at = ([x, y]) => [ox + x * k, oy + y * k];
  const s = d.tyres.map(t => stateColor(t.state)), hue = i => s[i] === 'bad' ? C.hot : s[i] ? C.warm : '#DDE3E8';
  const far = i => { const q = P.far[i].map(at), c = hue(i * 2 + 1), on = s[i * 2 + 1]; return `<path d="M${q.map(p => p.map(v => v.toFixed(1))).join('L')}Z" fill="none" stroke="${c}" stroke-width="${on ? 11 : 1.5}" stroke-opacity="${on ? .62 : .35}"/>` + (on ? `<path d="M${q.map(p => p.map(v => v.toFixed(1))).join('L')}Z" fill="none" stroke="${c}" stroke-width="14" opacity=".45" filter="url(#sh)"/>` : ''); };
  const lead = (i, a, b) => `<path d="M${a}L${b}" stroke="${hue(i)}" stroke-width="2" opacity=".85"/><circle cx="${b[0]}" cy="${b[1]}" r="5" fill="${hue(i)}"/>`;
  const top1 = [P.far[0], P.far[1]].map(r => at(r.reduce((a, b) => b[1] < a[1] ? b : a)));
  return header('Машина', 0) + `<ellipse cx="410" cy="368" rx="370" ry="34" fill="#000" opacity=".55" filter="url(#sh)"/><defs><filter id="sh" filterUnits="userSpaceOnUse" x="0" y="60" width="860" height="420"><feGaussianBlur stdDeviation="14"/></filter></defs>` + img('car') +
    far(0) + far(1) + (s[0] ? img('near0-' + s[0]) : '') + (s[2] ? img('near1-' + s[2]) : '') +
    lead(1, [top1[0][0], 146], top1[0]) + lead(3, [656, 130], [top1[1][0] + 8, top1[1][1] + 4]) + T(48, 84, 'передняя правая', 23, { c: C.sub }) + T(650, 78, 'задняя правая', 23, { c: C.sub }) +
    tyre(d.tyres[1], 48, 134) + tyre(d.tyres[3], 650, 124) + tyre(d.tyres[0], 472, 412) + tyre(d.tyres[2], 654, 376) + panel(d) + banner(d);
}
function overview2d(d) {
  const eng = d.warm === 1 ? C.cold : d.warm === 2 ? C.warm : d.oil > 130 ? C.hot : null, x = 96, y = 243;
  return header('Машина', 0) + `<g transform="translate(${x} ${y})">${top(d.tyres.map(t => t.state === 3 ? C.hot : t.state === 2 ? C.warm : null), eng)}</g>` +
    tyre(d.tyres[1], x + 8, 106) + tyre(d.tyres[3], x + 372, 106) + tyre(d.tyres[0], x + 8, 415) + tyre(d.tyres[2], x + 372, 415) + panel(d) + banner(d);
}

function temps(d) {
  const x0 = 96, x1 = 800, y0 = 420, y1 = 104, lo = 0, hi = 130, n = 121;
  const X = i => x1 - (d.hist.length - 1 - i) * (x1 - x0) / (n - 1), Y = v => y0 - (v - lo) / (hi - lo) * (y0 - y1);
  const path = k => d.hist.map((p, i) => `${i ? 'L' : 'M'}${X(i).toFixed(1)} ${Y(p[k]).toFixed(1)}`).join('');
  const oc = d.oil > 130 ? C.hot : C.warm;
  const peak = (y, name, now, p, c) => `
    <rect x="880" y="${y - 27}" width="7" height="60" rx="3.5" fill="${c}"/>
    ${T(904, y, name, 30, { w: 600 })}${T(904, y + 31, p.v == null ? '' : `пик на ${Math.floor(p.at / 60) + 1}-й мин`, 24, { c: C.dim })}
    ${T(1128, y + 18, deg(now), 34, { a: 'end', c: C.dim, w: 600 })}${T(1232, y + 20, deg(p.v), 50, { a: 'end', w: 700 })}`;
  return header('Температуры', 1) +
    [0, 40, 80, 120].map(v => `<path d="M${x0} ${Y(v)}H${x1}" stroke="${v === 80 ? '#77746F' : '#2C2D2F'}" stroke-width="1.5" ${v === 80 ? 'stroke-dasharray="8 7"' : ''}/>` + T(x0 - 12, Y(v) + 8, v + '°', 24, { c: C.dim, a: 'end' })).join('') +
    T(x0 + 8, Y(80) - 9, 'масло прогрето', 23, { c: C.dim }) +
    `<path d="${path(1)}" fill="none" stroke="${C.cool}" stroke-width="4"/><path d="${path(0)}" fill="none" stroke="${oc}" stroke-width="5"/>` +
    T(x0, 456, '10 мин назад', 24, { c: C.dim }) + T(x1, 456, 'сейчас', 24, { c: C.dim, a: 'end' }) +
    T(1128, 104, 'сейчас', 24, { c: C.dim, a: 'end' }) + T(1232, 104, 'пик', 24, { c: C.dim, a: 'end' }) +
    peak(158, 'Масло', d.oil, d.peakOil, oc) + peak(258, 'Антифриз', d.coolant, d.peakCoolant, C.cool) + peak(358, 'АКПП', d.atf, d.peakAtf, '#6E6B67') +
    T(880, 456, 'Пики за эту поездку', 24, { c: C.dim });
}

function sprint(d) {
  const ready = d.warm === 3;
  const run = (y, name, last, best) => `
    <path d="M590 ${y + 40}H1232" stroke="${C.line}" stroke-width="1.5"/>
    ${T(590, y + 6, name, 40, { w: 600 })}
    ${T(1010, y + 10, num(last, 1), 74, { a: 'end', w: 700 })}${T(1020, y + 10, last == null ? '' : 'с', 30, { c: C.dim })}
    ${T(1200, y + 6, num(best, 1), 50, { a: 'end', w: 600, c: C.ready })}${T(1208, y + 6, best == null ? '' : 'с', 26, { c: C.dim })}`;
  return header('Разгон', 2) +
    T(270, 292, num(d.speed), 200, { w: 700, a: 'middle' }) + T(270, 338, 'км/ч', 32, { c: C.dim, a: 'middle' }) +
    `<rect x="70" y="384" width="400" height="60" rx="8" fill="none" stroke="${ready ? C.ready : C.warm}" stroke-width="2"/>` +
    T(270, 424, ready ? `Масло ${deg(d.oil)}, можно` : `Масло ${deg(d.oil)}, рано`, 32, { w: 600, a: 'middle', c: ready ? C.ready : C.warm }) +
    T(1030, 118, 'последний', 26, { c: C.dim, a: 'end' }) + T(1222, 118, 'лучший', 26, { c: C.dim, a: 'end' }) +
    run(202, '0–100 км/ч', d.s100, d.s100best) + run(312, '80–120 км/ч', d.s80, d.s80best) +
    T(590, 422, 'Замер начинается сам, когда машина трогается', 27, { c: C.dim });
}

module.exports = { W, H, screens: { overview3d, overview2d, temps, sprint } };
