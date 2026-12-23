// F10 сверху, перед слева. 600 x 228 (габарит 4,91 x 1,86 м), ось y = 0. Детали по фотографиям машины владельца:
// матовый серый кузов, чёрные ноздри и зеркала, накладка бампера, LED-фары, люк, тонировка.
const cr = (p, close) => {   // гладкая кривая через точки
  const n = p.length, g = i => close ? p[(i + n) % n] : p[Math.max(0, Math.min(n - 1, i))]; let s = `M${p[0]}`;
  for (let i = 0; i < (close ? n : n - 1); i++) { const [a, b, c, d] = [g(i - 1), g(i), g(i + 1), g(i + 2)]; s += `C${[0, 1].map(k => (b[k] + (c[k] - a[k]) / 6).toFixed(1))} ${[0, 1].map(k => (c[k] - (d[k] - b[k]) / 6).toFixed(1))} ${c}`; }
  return s + (close ? 'Z' : '');
};
const mir = h => [...h, ...h.slice().reverse().filter(p => p[1]).map(([x, y]) => [x, -y])];
const both = f => f + `<g transform="scale(1 -1)">${f}</g>`;
const OUT = mir([[2, 0], [2, 24], [6, 48], [14, 68], [28, 86], [48, 98], [74, 106], [103, 110], [150, 111.5], [240, 113], [350, 114], [430, 113.5], [470, 112], [515, 107], [552, 98], [576, 84], [590, 62], [597, 34], [598, 0]]);
const ROOF = mir([[250, 0], [251, 34], [256, 60], [266, 72], [300, 75.5], [350, 76], [396, 74], [418, 68], [424, 40], [426, 0]]);
const WS = mir([[172, 0], [175, 34], [184, 62], [199, 86], [207, 88], [232, 80], [256, 69], [252, 34], [250, 0]]);
const RW = mir([[428, 0], [426, 40], [422, 65], [446, 72], [480, 79], [503, 78], [511, 62], [516, 30], [517, 0]]);
const SIDE = [[213, 93], [238, 84], [268, 76.5], [330, 79.5], [396, 78], [430, 76], [462, 83], [478, 90], [458, 95.5], [400, 98], [330, 99], [260, 98]];
const LAMP = [[13, 50], [21, 55], [33, 66], [48, 80], [66, 92], [88, 102], [72, 103.5], [50, 97], [31, 86], [18, 71]];

module.exports = function top(wheel, engine) {
  const wh = (x, y, c) => `<rect x="${x - 42}" y="${y - 15}" width="84" height="28" rx="7" fill="${c || '#0B0C0D'}" stroke="${c ? '#FFE2BD' : '#55595D'}" stroke-width="1.5"/>` +
    [-28, -14, 0, 14, 28].map(d => `<path d="M${x + d} ${y - 12}V${y + 12}" stroke="${c ? '#7A3A00' : '#2C2F32'}" stroke-width="2"/>`).join('');
  return `<defs>
    <linearGradient id="tb" x1="0" y1="-114" x2="0" y2="114" gradientUnits="userSpaceOnUse">${[[0, '#17191B'], [.04, '#3A3D40'], [.10, '#6B7074'], [.17, '#4C5053'], [.32, '#54585C'], [.5, '#62676B'], [.68, '#54585C'], [.83, '#4C5053'], [.90, '#6B7074'], [.96, '#3A3D40'], [1, '#17191B']].map(([o, c]) => `<stop offset="${o}" stop-color="${c}"/>`).join('')}</linearGradient>
    <linearGradient id="tl" x1="0" x2="600" y1="0" y2="0" gradientUnits="userSpaceOnUse"><stop offset="0" stop-color="#000" stop-opacity=".62"/><stop offset=".07" stop-color="#000" stop-opacity=".18"/><stop offset=".2" stop-color="#fff" stop-opacity=".07"/><stop offset=".6" stop-color="#000" stop-opacity="0"/><stop offset=".93" stop-color="#000" stop-opacity=".12"/><stop offset="1" stop-color="#000" stop-opacity=".6"/></linearGradient>
    <linearGradient id="tr" x1="0" y1="-76" x2="0" y2="76" gradientUnits="userSpaceOnUse"><stop offset="0" stop-color="#3B3E41"/><stop offset=".2" stop-color="#5A5E62"/><stop offset=".5" stop-color="#6A6F73"/><stop offset=".8" stop-color="#5A5E62"/><stop offset="1" stop-color="#3B3E41"/></linearGradient>
    <linearGradient id="tg" x1="0" y1="-90" x2="60" y2="90" gradientUnits="userSpaceOnUse"><stop offset="0" stop-color="#2B3136"/><stop offset=".45" stop-color="#0C0E10"/><stop offset="1" stop-color="#050607"/></linearGradient>
    <filter id="b2" x="-20%" y="-20%" width="140%" height="140%"><feGaussianBlur stdDeviation="2.2"/></filter><filter id="b9" x="-30%" y="-60%" width="160%" height="220%"><feGaussianBlur stdDeviation="11"/></filter>
    <clipPath id="tc"><path d="${cr(OUT, 1)}"/></clipPath></defs>
  <path d="${cr(OUT, 1)}" fill="#000" opacity=".8" filter="url(#b9)" transform="translate(4 7)"/>
  <path d="${cr(mir([[-3, 0], [-3, 26], [1, 50], [9.5, 70.5], [24, 88.5], [45, 101], [60, 101], [30, 80], [12, 40], [10, 0]]), 1)}" fill="#0C0D0E" stroke="#4B4F53" stroke-width="1"/>
  ${both(`<path d="${cr([[212, 108], [206, 118], [208, 129], [218, 132], [226, 126], [228, 112]], 1)}" fill="#0D0E10" stroke="#5B6065" stroke-width="1.3"/>`)}
  <path d="${cr(OUT, 1)}" fill="url(#tb)"/><path d="${cr(OUT, 1)}" fill="url(#tl)" stroke="#8B9196" stroke-width="1.4"/>
  <g clip-path="url(#tc)">
    ${engine ? `<ellipse cx="105" cy="0" rx="74" ry="56" fill="${engine}" opacity=".42" filter="url(#b9)"/>` : ''}
    ${both(`<path d="${cr([[14, 26], [50, 36], [100, 50], [150, 64], [184, 74]])}" fill="none" stroke="#A9AFB4" stroke-width="3" opacity=".55" filter="url(#b2)"/>
      <path d="${cr([[14, 30], [50, 40.5], [100, 54.5], [150, 68], [184, 78]])}" fill="none" stroke="#1C1E20" stroke-width="3" opacity=".6" filter="url(#b2)"/>
      <path d="${cr([[18, 44], [30, 60], [48, 76], [74, 88], [120, 95], [172, 96], [203, 94]])}" fill="none" stroke="#111314" stroke-width="1.6"/>
      <path d="${cr([[110, 105], [240, 107.5], [360, 108.5], [500, 104], [560, 90]])}" fill="none" stroke="#B4BABF" stroke-width="2.4" opacity=".45" filter="url(#b2)"/>`)}
    <path d="${cr([[17, -44], [13.5, -22], [13, 0], [13.5, 22], [17, 44]])}" fill="none" stroke="#111314" stroke-width="1.6"/>
    ${both(`<path d="${cr([[2, 3], [1, 14], [3, 29], [8, 30], [10, 16], [10, 4]], 1)}" fill="#060707" stroke="#2C2F31" stroke-width="1"/>`)}
    ${both(`<path d="${cr(LAMP, 1)}" fill="#15191C" stroke="#9AA2A8" stroke-width="1.2"/><path d="${cr([[21, 58], [34, 70], [50, 83], [70, 94]])}" fill="none" stroke="#fff" stroke-width="2.6"/><path d="${cr([[21, 58], [34, 70], [50, 83], [70, 94]])}" fill="none" stroke="#CFE6FF" stroke-width="8" opacity=".5" filter="url(#b2)"/>
      <circle cx="27" cy="73" r="4.6" fill="none" stroke="#fff" stroke-width="2"/><circle cx="42" cy="86" r="4.9" fill="none" stroke="#fff" stroke-width="2"/>`)}
    ${both(`<path d="${cr([[558, 97], [577, 84], [590, 63], [583, 58], [570, 74], [552, 90]], 1)}" fill="#B3191B" stroke="#F0615C" stroke-width="1"/>`)}
    <path d="${cr([[524, -80], [530, -40], [531, 0], [530, 40], [524, 80]])}" fill="none" stroke="#141618" stroke-width="1.5"/>
    ${both(`<path d="M524 80C540 84 556 80 566 70" fill="none" stroke="#141618" stroke-width="1.5"/>`)}
    <path d="${cr([[580, -58], [586, -30], [587, 0], [586, 30], [580, 58]])}" fill="none" stroke="#A7ADB2" stroke-width="2" opacity=".6"/>
    ${both(`<path d="${cr(SIDE, 1)}" fill="url(#tg)" stroke="#08090A" stroke-width="2"/><path d="M331 79V99M437 77L441 97" stroke="#2B2E31" stroke-width="3.5"/><path d="M203 97C201 103 202 109 203 113M331 99V114M446 96C450 103 446 109 440 113.5" fill="none" stroke="#121415" stroke-width="1.6"/><path d="M296 103.5H318M405 103.5H427" stroke="#8E9499" stroke-width="3" stroke-linecap="round"/>`)}
  </g>
  <path d="${cr(WS, 1)}" fill="url(#tg)" stroke="#0A0B0C" stroke-width="2"/><path d="M182 40L236 -66L250 -60L205 62Z" fill="#fff" opacity=".07"/>
  <path d="${cr(RW, 1)}" fill="url(#tg)" stroke="#0A0B0C" stroke-width="2"/>
  <path d="${cr(ROOF, 1)}" fill="url(#tr)" stroke="#202224" stroke-width="1.2"/>
  <rect x="266" y="-46" width="70" height="92" rx="9" fill="url(#tg)" stroke="#1B1D1F" stroke-width="1.5"/>
  <path d="M400 -3.5C408 -4 418 -2 420 0C418 2 408 4 400 3.5Z" fill="#17191B" stroke="#7C8287" stroke-width=".8"/>
  <circle cx="20" cy="0" r="4.6" fill="#D7DCE0" stroke="#111" stroke-width="1"/>
  ${wh(103, 110, wheel[0])}${wh(103, -108, wheel[1])}${wh(466, 110, wheel[2])}${wh(466, -108, wheel[3])}`;
};
