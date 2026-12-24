// Макет экранов 1280x480. Вход: JSON от build/replay --json. Выход: одна строка SVG на экран.
const W = 1280, H = 480;
const C = { ink: '#F3F1EC', dim: '#A09C95', line: '#4A4A4C', cold: '#5DB7FF', warm: '#FFB23E', hot: '#FF5340', ready: '#8FDC9A', cool: '#8E9AA6' };
const num = (v, d = 0) => v == null ? '--' : v.toFixed(d).replace(/^-(0,?0*)$/, '$1').replace('.', ',').replace('-', '−');
let PLAIN = false;   // без своих линий: в машине их рисует сам iDrive, а фон у него почти чёрный
let BG = false;   // только неподвижная часть экрана, для ресурсов NBT
const D = (...a) => BG ? '' : T(...a), dyn = s => BG ? '' : s;
const deg = v => num(v) + (v == null ? '' : '°');
const T = (x, y, s, size, o = {}) =>
  `<text x="${x}" y="${y}" font-size="${size}" font-weight="${o.w || 500}" fill="${o.c || C.ink}" text-anchor="${o.a || 'start'}">${s}</text>`;
const oilColor = v => v == null ? C.dim : v < 60 ? C.cold : v < 80 ? C.warm : v > 130 ? C.hot : C.ink;

// Линии в духе NBT: блик под заголовком, скошенная вкладка справа, дуги по краям, лучи в нижних углах
const rays = m => `<g transform="${m ? `translate(${W} 0) scale(-1 1)` : ''}">
  ${[[-2, 352], [-2, 374], [-2, 398], [-2, 424], [-2, 453], [2, 482], [16, 482], [29, 482]].map(([x, y], i) => `<path d="M${x} ${y}L${x + (62 - x) * .62} ${y + (296 - y) * .62}" stroke="url(#ry)" stroke-width="2.2"/>`).join('')}
  <path d="M-4 66C26 150 34 330 6 480" fill="none" stroke="#C6D0D8" stroke-width="7" opacity=".16" filter="url(#gl)"/>
  <path d="M-4 66C26 150 34 330 6 480" fill="none" stroke="url(#ar)" stroke-width="2.4"/></g>`;
const rule = (x, y, w) => `<rect x="${x}" y="${y - .75}" width="${w}" height="1.8" fill="url(#ru)"/>`;
const RU = `<linearGradient id="ru"><stop offset="0" stop-color="#C6D0D8"/><stop offset=".5" stop-color="#6D7882"/><stop offset="1" stop-color="#6D7882" stop-opacity=".12"/></linearGradient>`;
const header = (title, page) => PLAIN ? `<defs>${RU}</defs><rect width="${W}" height="${H}" fill="#000"/>` : `<defs>
    <radialGradient id="bg" gradientUnits="userSpaceOnUse" cx="420" cy="250" r="900"><stop offset="0" stop-color="#1B2026"/><stop offset=".45" stop-color="#0E1114"/><stop offset="1" stop-color="#050607"/></radialGradient>
    <linearGradient id="hl"><stop offset="0" stop-color="#E9EFF4" stop-opacity=".15"/><stop offset=".10" stop-color="#F4F8FB"/><stop offset=".36" stop-color="#9AA6B0"/><stop offset=".8" stop-color="#5C6770"/><stop offset="1" stop-color="#5C6770" stop-opacity="0"/></linearGradient>
    <linearGradient id="hs" x1="0" x2="0" y1="0" y2="1"><stop offset="0" stop-color="#AEBBC6" stop-opacity="0"/><stop offset="1" stop-color="#AEBBC6" stop-opacity=".20"/></linearGradient>
    <linearGradient id="hf"><stop offset="0" stop-color="#fff"/><stop offset="1" stop-color="#000"/></linearGradient><mask id="hm"><rect x="0" y="0" width="620" height="70" fill="url(#hf)"/></mask>
    <linearGradient id="tb" gradientUnits="userSpaceOnUse" x1="1030" x2="1280" y1="0" y2="0"><stop offset="0" stop-color="#F4F8FB"/><stop offset=".45" stop-color="#9AA6B0"/><stop offset="1" stop-color="#5C6770" stop-opacity=".2"/></linearGradient>
    <linearGradient id="tf" x1="0" x2="0" y1="0" y2="1"><stop offset="0" stop-color="#2A3138"/><stop offset="1" stop-color="#0C0F12"/></linearGradient>
    <linearGradient id="ar" gradientUnits="userSpaceOnUse" x1="0" x2="0" y1="66" y2="480"><stop offset="0" stop-color="#DCE5EC" stop-opacity="0"/><stop offset=".45" stop-color="#EEF4F8"/><stop offset="1" stop-color="#8794A0" stop-opacity=".15"/></linearGradient>
    <radialGradient id="ry" gradientUnits="userSpaceOnUse" cx="62" cy="296" r="190"><stop offset=".28" stop-color="#C6D0D8" stop-opacity="0"/><stop offset=".7" stop-color="#C6D0D8" stop-opacity=".55"/><stop offset="1" stop-color="#C6D0D8" stop-opacity=".25"/></radialGradient>
    ${RU}
    <filter id="gl" filterUnits="userSpaceOnUse" x="-60" y="0" width="1400" height="480"><feGaussianBlur stdDeviation="4"/></filter></defs>
  <rect width="${W}" height="${H}" fill="url(#bg)"/>${rays(0)}${rays(1)}
  <rect x="0" y="12" width="620" height="51" fill="url(#hs)" mask="url(#hm)"/>
  <rect x="0" y="62" width="1010" height="5" fill="url(#hl)" opacity=".5" filter="url(#gl)"/><rect x="0" y="63" width="1010" height="2.4" fill="url(#hl)"/>
  <path d="M1040 -2C1052 -2 1058 6 1064 20L1072 38C1078 51 1086 55 1100 55H1284V-2Z" fill="url(#tf)"/>
  <path d="M1040 -2C1052 -2 1058 6 1064 20L1072 38C1078 51 1086 55 1100 55H1284" fill="none" stroke="url(#tb)" stroke-width="2.4"/>
  ${T(48, 46, title, 34, { w: 600 })}
  ${[0, 1, 2].map(i => `<rect x="${1132 + i * 36}" y="25" width="26" height="6" rx="3" fill="${i === page ? '#E8261C' : '#56616B'}"/>` + (i === page ? `<rect x="${1132 + i * 36}" y="25" width="26" height="6" rx="3" fill="#FF3B2A" opacity=".8" filter="url(#gl)"/>` : '')).join('')}`;

// Седан сверху, перед слева: левый борт внизу. 640 x 240 в масштабе CAR, ось симметрии y = 0.
const CAR = 0.84;
function car(d, x, y) {
  const ready = d.warm === 3 && !(d.oil > 130), oc = ready ? C.ready : oilColor(d.oil);
  const gc = d.atf > 120 ? C.hot : ready ? C.ready : d.atf == null ? C.dim : d.atf < 40 ? C.cold : C.ink;
  const half = `
    <path d="M3 0C3 44 7 70 24 90C42 108 78 113 118 114C190 115 220 117 300 118H470C548 118 596 112 620 92C634 76 638 44 638 0"/>
    <path d="M206 0C206 42 212 76 238 99M292 0C292 34 295 60 303 77M238 99L303 77M303 77C350 82 410 82 452 77C458 52 459 26 459 0M452 77L522 83C530 58 532 28 532 0"/>
    <path d="M250 105L306 89C350 93 400 93 444 90L438 106C380 109 320 109 250 105ZM376 92V108" stroke-width="1.6" opacity=".75"/>
    <path d="M30 58C90 74 150 82 214 86M10 14V40H22V14Z" stroke-width="1.6" opacity=".75"/>
    <path d="M12 56C22 78 40 94 66 100C60 84 44 66 24 54Z" stroke-width="1.8"/>
    <path d="M630 48C626 74 612 92 590 100C592 82 602 64 618 46Z" stroke-width="1.8"/>
    <path d="M258 112C254 124 256 134 266 139L282 137C282 126 278 118 272 113" />
    <path d="M320 26H352C362 26 366 32 366 40V54C366 62 362 66 352 66H320C312 66 310 60 310 46C310 32 312 26 320 26ZM366 28C376 30 378 64 366 66" stroke-width="1.5" opacity=".5"/>
    <path d="M420 8V68H440C450 68 452 60 452 40V8" stroke-width="1.5" opacity=".5"/>`;
  const wheel = (cx, cy, st) => {
    const c = st === 3 ? C.hot : st === 2 ? C.warm : '#C9C6C0';
    return `<rect x="${cx - 44}" y="${cy - 15}" width="88" height="30" rx="8" fill="${st >= 2 ? c : '#17181A'}" stroke="${c}" stroke-width="2"/>`;
  };
  const cyl = [0, 1, 2, 3, 4, 5].map(i => `<circle cx="${62 + i * 20}" cy="0" r="7"/>`).join('');
  return `<g transform="translate(${x} ${y}) scale(${CAR})" fill="none" stroke-linejoin="round" stroke-linecap="round">
    ${wheel(108, 100, d.tyres[0].state)}${wheel(108, -100, d.tyres[1].state)}${wheel(495, 100, d.tyres[2].state)}${wheel(495, -100, d.tyres[3].state)}
    <g stroke="#8C8A86" stroke-width="2.4">${half}<g transform="scale(1 -1)">${half}</g></g>
    <g stroke="#6B6966" stroke-width="3"><path d="M284 0H495M495 -78V78M108 -78V-20M108 20V78"/><circle cx="495" cy="0" r="11" fill="${PLAIN ? '#000' : '#0E1114'}"/></g>
    ${dyn(`<rect x="46" y="-15" width="132" height="30" rx="7" fill="${oc}" fill-opacity=".22" stroke="${oc}" stroke-width="2.4"/>
    <g stroke="${oc}" stroke-width="2.2">${cyl}</g>
    <path d="M178 -13L206 -17H232L284 -7V7L232 17H206L178 13Z" fill="${gc}" fill-opacity=".22" stroke="${gc}" stroke-width="2.2"/>`)}
  </g>
  ${T(174, y - 50, 'масло', 22, { c: C.dim })}${D(174, y - 21, deg(d.oil), 34, { w: 700, c: oc })}
  ${D(174, y + 41, deg(d.coolant), 34, { w: 700 })}${T(174, y + 64, 'антифриз', 22, { c: C.dim })}
  ${D(283, y - 21, deg(d.atf), 34, { w: 700, c: gc, a: 'middle' })}${T(283, y + 38, 'АКПП', 22, { c: C.dim, a: 'middle' })}
  <rect x="528" y="${y - 30}" width="64" height="58" rx="6" fill="${PLAIN ? '#000' : '#0E1114'}" stroke="#8C8A86" stroke-width="2"/>
  ${D(560, y - 3, d.battery == null ? '--' : num(d.battery) + '%', 25, { w: 700, a: 'middle' })}${T(560, y + 19, 'АКБ', 20, { c: C.dim, a: 'middle' })}`;
}

function tyre(t, x, y, noteY) {
  if (BG) return '';
  const c = t.state === 3 ? C.hot : t.state === 2 ? C.warm : C.ink;
  const note = t.state === 3 ? 'низкое' : t.state === 2 ? 'ниже пары' : '';
  return `<text x="${x}" y="${y}" font-weight="700" font-size="46" fill="${c}">${num(t.bar, 1)}<tspan font-size="24" font-weight="500" fill="${C.dim}" dx="7">бар</tspan>` +
    `<tspan font-size="32" font-weight="600" fill="${C.ink}" dx="18">${deg(t.temp)}</tspan>` +
    '</text>' + (note ? T(x, noteY, note, 26, { w: 600, c }) : '');
}

function overview(d) {
  const ready = d.warm === 3, x = 636, w = 356;
  const over = d.oil > 130, st = over ? ['Масло перегрето', C.hot] : { 0: ['Нет данных', C.dim], 1: ['Двигатель холодный', C.cold], 2: ['Почти прогрет', C.warm], 3: ['Двигатель прогрет', C.ready] }[d.warm];
  const min = d.warmLeft == null ? null : Math.max(1, Math.ceil(d.warmLeft / 60));
  const sub = d.warm === 0 ? '' : over ? 'Снизить нагрузку' : ready ? 'Можно полную нагрузку' : min ? `Не нагружать ещё ≈ ${min} мин` : 'Пока без полной нагрузки';
  const px = v => x + Math.max(0, Math.min(1, (v == null ? 0 : v) / 140)) * w;
  const oc = ready && d.oil <= 130 ? C.ready : oilColor(d.oil), mark = (v, t) =>
    dyn(`<path d="M${px(v)} 270V296" stroke="${C.ink}" stroke-width="3"/>`) + T(px(v), 322, t, 24, { c: C.dim, a: 'middle' });
  return header('Машина', 0) + car(d, 72, 272) +
    tyre(d.tyres[1], 78, 134, 92) + tyre(d.tyres[3], 401, 134, 92) + tyre(d.tyres[0], 78, 430, 460) + tyre(d.tyres[2], 401, 430, 460) +
    D(x, 130, st[0], 46, { w: 700, c: st[1] }) + D(x, 168, sub, 30) +
    T(x, 248, 'Масло', 30, { c: C.dim }) + D(x + w, 250, deg(d.oil), 60, { w: 700, a: 'end', c: oc }) +
    `<rect x="${x}" y="272" width="${w}" height="18" rx="9" fill="#2A2B2D"/>` +
    (BG || d.oil == null ? '' : `<rect x="${x}" y="272" width="${Math.max(18, px(d.oil) - x)}" height="18" rx="9" fill="${oc}"/>`) +
    mark(80, '80° готов') + mark(130, '130°') +
    rule(x, 360, w) +
    [['На улице', deg(d.outside)], ['Запас хода', num(d.range) + (d.range == null ? '' : ' км')], ['Пик масла', deg(d.peakOil.v)]].map(([k, v], i) =>
      T(x + i * 119, 402, k, 24, { c: C.dim }) + D(x + i * 119, 444, v, 34, { w: 700 })).join('');
}

function temps(d) {
  const x0 = 126, x1 = 560, y0 = 420, y1 = 104, lo = 0, hi = 130, n = 121;
  const X = i => x1 - (d.hist.length - 1 - i) * (x1 - x0) / (n - 1), Y = v => y0 - (v - lo) / (hi - lo) * (y0 - y1);
  const path = k => d.hist.map((p, i) => `${i ? 'L' : 'M'}${X(i).toFixed(1)} ${Y(p[k]).toFixed(1)}`).join('');
  const oc = d.oil > 130 ? C.hot : C.warm;
  const peak = (y, name, now, p, c) => `
    <rect x="596" y="${y - 27}" width="7" height="60" rx="3.5" fill="${c}"/>
    ${T(618, y, name, 30, { w: 600 })}${D(618, y + 31, p.v == null ? '' : `пик на ${Math.floor(p.at / 60) + 1}-й мин`, 24, { c: C.dim })}
    ${D(860, y + 18, deg(now), 34, { a: 'end', c: C.dim, w: 600 })}${D(992, y + 20, deg(p.v), 50, { a: 'end', w: 700 })}`;
  return header('Температуры', 1) +
    [0, 40, 80, 120].map(v => `<path d="M${x0} ${Y(v)}H${x1}" stroke="${v === 80 ? '#77746F' : '#2C2D2F'}" stroke-width="1.5" ${v === 80 ? 'stroke-dasharray="8 7"' : ''}/>` + T(x0 - 12, Y(v) + 8, v + '°', 24, { c: C.dim, a: 'end' })).join('') +
    T(x0 + 8, Y(80) - 9, 'масло прогрето', 23, { c: C.dim }) +
    dyn(`<path d="${path(1)}" fill="none" stroke="${C.cool}" stroke-width="4"/><path d="${path(0)}" fill="none" stroke="${oc}" stroke-width="5"/>`) +
    T(x0, 456, '10 мин назад', 24, { c: C.dim }) + T(x1, 456, 'сейчас', 24, { c: C.dim, a: 'end' }) +
    T(860, 104, 'сейчас', 24, { c: C.dim, a: 'end' }) + T(992, 104, 'пик', 24, { c: C.dim, a: 'end' }) +
    peak(158, 'Масло', d.oil, d.peakOil, C.warm) + peak(258, 'Антифриз', d.coolant, d.peakCoolant, C.cool) + peak(358, 'АКПП', d.atf, d.peakAtf, '#6E6B67') +
    T(596, 456, 'Пики за эту поездку', 24, { c: C.dim });
}

function sprint(d) {
  const ready = d.warm === 3 && !(d.oil > 130);
  const run = (y, name, last, best) => `
    ${rule(410, y + 40, 582)}
    ${T(410, y + 6, name, 40, { w: 600 })}
    ${D(800, y + 10, num(last, 1), 74, { a: 'end', w: 700 })}${D(808, y + 10, last == null ? '' : 'с', 30, { c: C.dim })}
    ${D(955, y + 6, num(best, 1), 50, { a: 'end', w: 600, c: C.ready })}${D(963, y + 6, best == null ? '' : 'с', 26, { c: C.dim })}`;
  return header('Разгон', 2) +
    D(225, 292, num(d.speed), 200, { w: 700, a: 'middle' }) + T(225, 338, 'км/ч', 32, { c: C.dim, a: 'middle' }) +
    dyn(`<rect x="80" y="384" width="290" height="60" rx="8" fill="none" stroke="${ready ? C.ready : C.warm}" stroke-width="2"/>`) +
    D(225, 424, ready ? `Масло ${deg(d.oil)}, можно` : `Масло ${deg(d.oil)}, рано`, 32, { w: 600, a: 'middle', c: ready ? C.ready : C.warm }) +
    T(820, 118, 'последний', 26, { c: C.dim, a: 'end' }) + T(975, 118, 'лучший', 26, { c: C.dim, a: 'end' }) +
    run(202, '0–100 км/ч', d.s100, d.s100best) + run(312, '100–200 км/ч', d.s200, d.s200best) +
    T(410, 422, 'Замеры начинаются сами', 27, { c: C.dim });
}

module.exports = { W, H, CAR, background: v => { BG = v; }, plain: v => { PLAIN = v; }, empty: { warm: 0, tyres: [0, 0, 0, 0].map(() => ({ state: 0 })), hist: [], peakOil: {}, peakCoolant: {}, peakAtf: {} }, screens: { overview, temps, sprint } };
