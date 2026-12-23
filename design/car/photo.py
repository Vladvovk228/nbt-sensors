"""Слои из фотографии: python photo.py crop.png mask.npy папка. Убирает номер и наклейку, правит маску, готовит подсветку шин."""
import json, os, sys
import cv2
import numpy as np

src, mask, out = sys.argv[1:4]
here = os.path.dirname(os.path.abspath(__file__))
im = cv2.imread(src).astype("f4")
m = np.load(mask).astype("f4")
H, W = m.shape
cam = json.load(open(os.path.join(here, "cam.json")))
R, t, f, pp = np.array(cam["R"]), np.array(cam["t"]), cam["f"], cam["pp"]


def proj(p):
    c = np.asarray(p) @ R.T + t
    return np.stack([pp[0] + f * c[:, 0] / -c[:, 2], pp[1] - f * c[:, 1] / -c[:, 2]], 1)


def poly(pts, blur=1.2):
    k = np.zeros((H * 4, W * 4), "u1")
    cv2.fillPoly(k, [np.round(np.array(pts) * 4).astype("i4")], 255, cv2.LINE_AA)
    return cv2.GaussianBlur(cv2.resize(k, (W, H), interpolation=cv2.INTER_AREA).astype("f4") / 255, (0, 0), blur)


# номер: чёрная пустая рамка; наклейка на стекле: закрасить соседним тоном
plate = [(120, 365), (260, 377), (261, 428), (121, 414)]
k = poly(plate, 0.8)[..., None]
im = im * (1 - k) + k * np.linspace(30, 19, H)[:, None, None]
edge = np.zeros((H, W), "u1"); cv2.polylines(edge, [np.array(plate, "i4")], True, 255, 1, cv2.LINE_AA)
im += (edge / 255.0 * 34)[..., None]
st = np.zeros((H, W), "u1"); cv2.rectangle(st, (1110, 159), (1133, 175), 255, -1)
im = cv2.inpaint(im.clip(0, 255).astype("u1"), st, 5, cv2.INPAINT_TELEA).astype("f4")

limit = [[(660, 312), (632, 336), (606, 380), (588, 430), (578, 480), (572, 530), (560, 610), (790, 610), (790, 400), (772, 350), (742, 314), (700, 306)],
         [(1172, 282), (1158, 330), (1148, 380), (1146, 405), (1108, 430), (1108, 475), (1255, 475), (1255, 360), (1240, 300), (1215, 274), (1190, 272)]]
lum = cv2.cvtColor(im.clip(0, 255).astype("u1"), cv2.COLOR_BGR2GRAY).astype("f4")
near = []
for (cx, cy), (ax, ay), (rx, ry), back, l in (((691, 452), (87, 134), (68, 111), (-34, -2), limit[0]), ((1199, 372), (43, 92), (33, 73), (-44, 0), limit[1])):
    e = lambda a, b, dx=0, dy=0: np.stack([cx + dx + a * np.cos(q := np.linspace(0, 2 * np.pi, 160)), cy + dy + b * np.sin(q)], 1)
    ro = np.array([5, 1]) if cx > 1000 else np.array([2, 0])   # диск чуть правее центра шины
    hull = cv2.convexHull(np.vstack([e(ax, ay), e(ax * .97, ay * .97, *back)]).astype("f4"))[:, 0]
    near.append((poly(hull) * poly(l), poly(e(ax, ay)), poly(e(rx, ry, *ro))))

# маска: чёткий край, низ шин из геометрии
m = np.clip((m - .35) / .4, 0, 1)
m = m * m * (3 - 2 * m)
for h, _, _ in near:
    m = np.maximum(m, h)
m[:44] = 0
m[150:173, 392:414] = 0   # веточка на фоне
m[610:] = 0
# тон: чуть контрастнее, холодный отблеск по верхней кромке
x = im / 255
x = np.clip((x - .03) * 1.35, 0, 1) ** .84
rim = np.clip(cv2.GaussianBlur(m, (0, 0), 2.2) - np.roll(cv2.GaussianBlur(m, (0, 0), 2.2), 4, 0), 0, 1) * m
x = np.clip(x + rim[..., None] * np.array([.20, .18, .16]), 0, 1)
cv2.imwrite(f"{out}/car.png", np.dstack([x * 255, m * 255]).astype("u1"))
for i, (h, face, rimc) in enumerate(near):
    tex = np.clip((lum - 8) / 45, 0, 1)
    side = face * (1 - rimc)
    a = h * (1 - rimc) * (.90 * side + .0 * (1 - side))
    shade = np.where(side > .5, .82 + .35 * tex, .45 + .45 * tex)
    for n, c in dict(warn=(30, 138, 255), bad=(38, 59, 255)).items():
        cv2.imwrite(f"{out}/near{i}-{n}.png", np.dstack([np.clip(np.array(c) * shade[..., None], 0, 255), a * 255]).astype("u1"))
ring = lambda a, z: [np.round(proj([(a + .30 * np.cos(q), .338 + .30 * np.sin(q), z)])[0], 1).tolist() for q in np.linspace(0, 2 * np.pi, 49)[:-1]]
json.dump(dict(far=[ring(.845, -.80), ring(3.813, -.80)], FL=[691, 452], RL=[1202, 373], FR=proj([(.845, .338, -.8)])[0].tolist(), RR=proj([(3.813, .338, -.8)])[0].tolist()), open(os.path.join(here, "points.json"), "w"))
