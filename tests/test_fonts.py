"""Шрифт любой, надписи помещаются: python3 tests/test_fonts.py [шрифт.ttf]"""
import pathlib
import struct
import sys

ROOT = pathlib.Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT / "tools"))
import fonts

data = (ROOT / "design/fonts/OpenSans-NBT.ttf").read_bytes()
have = fonts.characters(data)
assert ord("Ж") in have and ord("°") in have and 0x4E00 not in have

art = b"NBTS" + struct.pack("<I", 1) + struct.pack("<16s5I", b"wheel0", 2, 2, 1, 44, 2) + b"\7\x09"
out = fonts.build(art, data)
entries = fonts.entries(out)
assert entries[0] == ("wheel0", 2, 2, 1, b"\7\x09")                      # остальное не тронуто
assert {e[0] for e in entries[1:]} == set(fonts.ROLES) and all(e[1] == 3 for e in entries[1:])
assert out == fonts.build(art, data)
glyphs = {}
for name, _, _, _, body in entries[1:]:
    n = struct.unpack_from("<I", body)[0]
    glyphs[name] = {chr(c): (adv / 64, w, h) for c, adv, _, _, w, h, _, _ in struct.iter_unpack("<I6hI", body[4:4 + n * 20])}
    for text, limit in fonts.ROLES[name][2]:                              # размер подобран под место
        assert sum(glyphs[name][c][0] for c in text) <= limit, (name, text)
assert len({glyphs["press"][c][0] for c in "0123456789"}) == 1           # цифры одной ширины, числа не прыгают
# шины не спорят за внимание с температурами на схеме и с маслом (просьба владельца), но читаются
assert 18 <= glyphs["press"]["2"][2] < glyphs["scheme"]["2"][2] and glyphs["temp"]["2"][2] <= glyphs["press"]["2"][2]
assert glyphs["press"][" "][1:] == (0, 0)

poor = data.replace(b"cmap", b"cmqp", 1)                                  # шрифт без нужных букв не годится
try:
    fonts.build(art, poor)
    raise AssertionError("принят негодный шрифт")
except ValueError:
    pass
real = fonts.characters
fonts.characters = lambda d: real(d) - {0x2212, 0x2013}                   # нет минуса и тире: рисуем дефис
g = {e[0]: e[4] for e in fonts.entries(fonts.build(art, data))}["run"]
codes = [struct.unpack_from("<I", g, 4 + i * 20)[0] for i in range(struct.unpack_from("<I", g)[0])]
assert 0x2212 in codes and 0x2013 in codes
# Значки по центру клетки. iDrive рисует картинку на 3 точки левее клетки 66x50, поэтому её середина у нас x = 35.5
# (измерено по снимку эмулятора 24.12.2026, одинаково для обычной и выбранной клетки)
import io
from PIL import Image

art = ROOT / "build/art.bin"
if art.exists():
    icons = [e for e in fonts.entries(art.read_bytes()) if e[1] == 4]
    assert len(icons) == 3
    for name, _, _, _, png in icons:
        image = Image.open(io.BytesIO(png)).convert("RGBA")
        x0, y0, x1, y1 = image.split()[0].point(lambda v: 255 * (v > 200)).getbbox()
        assert image.size == (64, 50) and abs((x0 + x1 - 1) / 2 - 35.5) <= 1 and abs((y0 + y1 - 1) / 2 - 26) <= 1, (name, x0, x1, y0, y1)
print("fonts: all passed")
