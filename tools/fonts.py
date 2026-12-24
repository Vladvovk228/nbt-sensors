"""Добавляет шрифты к ресурсам: python fonts.py art.bin шрифт.ttf assets.bin

Шрифт любой TTF с кириллицей. Настоящий шрифт iDrive (Frutiger) платный и в репозитории не лежит: tools/emulator.py
достаёт его из прошивки на месте. Размер каждого стиля уменьшается, пока образцы не влезут в отведённую ширину, поэтому
раскладка не зависит от шрифта. Формат ресурсов: core/pack.hpp. Нужен Pillow.
"""
import io
import math
import struct
import sys

NUM = "0123456789-−,.° "
FULL = NUM + "АБВГДЕЖЗИЙКЛМНОПРСТУФХЦЧШЩЪЫЬЭЮЯабвгдежзийклмнопрстуфхцчшщъыьэюяЁё%/:+()–"
# Если буквы в шрифте нет, рисуется другая
ALIAS = {"−": "-", "–": "-"}
# стиль: (желаемый размер, буквы, [(образец, наибольшая ширина)]); имена стилей использует core/screen.hpp
ROLES = {
    "title": (40, FULL, [("Двигатель холодный", 354), ("Масло перегрето", 354)]),
    "sub": (27, FULL, [("Не нагружать: ещё 88 мин", 354), ("Пока без полной нагрузки", 354), ("Можно полную нагрузку", 354)]),
    "press": (44, NUM, [("2,2", 68)]),
    "unit": (22, FULL, [("бар", 44)]),
    "temp": (30, NUM, [("105°", 66)]),
    "note": (24, FULL, [("ниже пары", 150)]),
    "oil": (58, NUM, [("106°", 140)]),
    "name": (28, FULL, [("Антифриз", 150), ("Масло", 120)]),
    "cell": (32, NUM, [("1299", 108)]),
    "label": (22, FULL, [("Запас, км", 108), ("На улице", 108), ("Пик масла", 108)]),
    "scheme": (32, NUM, [("106°", 67)]),
    "small": (20, FULL, [("антифриз", 80), ("АКПП", 56)]),
    "batt": (23, NUM + "%", [("100%", 56)]),
    "cap": (21, FULL, [("пик на 998-й мин", 172), ("120°", 46)]),
    "now": (31, NUM, [("101°", 66)]),
    "max": (44, NUM, [("108°", 100)]),
    "speed": (190, "0123456789-", [("199", 292)]),
    "run": (34, FULL, [("100–200 км/ч", 232)]),
    "last": (64, NUM, [("14,4", 136)]),
    "best": (44, NUM, [("14,4", 100)]),
    "head": (23, FULL, [("последний", 130)]),
    "box": (28, FULL, [("Масло 107°, можно", 272)]),
}


def characters(ttf):
    """Коды букв, которые есть в шрифте (таблица cmap, форматы 4 и 12)."""
    found = set()
    tables = {ttf[i:i + 4]: struct.unpack_from(">I", ttf, i + 8)[0] for i in range(12, 12 + 16 * struct.unpack_from(">H", ttf, 4)[0], 16)}
    base = tables.get(b"cmap")
    if base is None:
        return found
    for i in range(struct.unpack_from(">H", ttf, base + 2)[0]):
        at = base + struct.unpack_from(">HHI", ttf, base + 4 + i * 8)[2]
        kind = struct.unpack_from(">H", ttf, at)[0]
        if kind == 12:
            for k in range(struct.unpack_from(">I", ttf, at + 12)[0]):
                a, b, _ = struct.unpack_from(">3I", ttf, at + 16 + k * 12)
                found.update(range(a, min(b, 0x10FFFF) + 1))
        elif kind == 4:
            n = struct.unpack_from(">H", ttf, at + 6)[0] // 2
            row = lambda k: struct.unpack_from(">%dH" % n, ttf, at + 14 + k * n * 2 + (2 if k else 0))
            ends, starts, deltas, offsets = (row(k) for k in range(4))
            for k in range(n):
                for c in range(starts[k], ends[k] + 1):
                    glyph = c
                    if offsets[k]:
                        glyph = struct.unpack_from(">H", ttf, at + 16 + n * 6 + k * 2 + offsets[k] + (c - starts[k]) * 2)[0]
                        if not glyph:
                            continue
                    if (glyph + deltas[k]) & 0xFFFF and c != 0xFFFF:
                        found.add(c)
    return found


def entries(pack):
    if pack[:4] != b"NBTS":
        raise ValueError("не файл ресурсов")
    out = []
    for i in range(struct.unpack_from("<I", pack, 4)[0]):
        name, kind, w, h, at, size = struct.unpack_from("<16s5I", pack, 8 + i * 36)
        out.append((name.rstrip(b"\0").decode(), kind, w, h, pack[at:at + size]))
    return out


def style(ttf, size, letters, samples, have):
    from PIL import Image, ImageDraw, ImageFont
    pick = lambda c: c if ord(c) in have else ALIAS.get(c, c)
    while True:
        font = ImageFont.truetype(io.BytesIO(ttf), size, layout_engine=ImageFont.Layout.BASIC)
        width = {c: font.getlength(pick(c)) for c in set(letters).union(*(t for t, _ in samples))}
        digit = max(width[c] for c in "0123456789")   # цифры одной ширины, чтобы числа не прыгали
        width.update({c: digit for c in "0123456789"})
        if all(sum(width[c] for c in t) <= limit for t, limit in samples):
            break
        size -= 1
        if size < 10:
            raise ValueError("шрифт слишком широкий")
    records, bits, pad = [], b"", size
    for c in dict.fromkeys(letters):
        image = Image.new("L", (math.ceil(width[c]) + 2 * pad, 3 * size))
        shift = round((width[c] - font.getlength(pick(c))) / 2)
        ImageDraw.Draw(image).text((pad + shift, 2 * size), pick(c), font=font, fill=255, anchor="ls")
        box = image.getbbox() or (pad, 2 * size, pad, 2 * size)
        glyph = image.crop(box).tobytes() if box[2] > box[0] else b""
        records.append(struct.pack("<I6hI", ord(c), round(width[c] * 64), box[0] - pad, box[1] - 2 * size, box[2] - box[0], box[3] - box[1], 0, len(bits)))
        bits += glyph
    return struct.pack("<I", len(records)) + b"".join(records) + bits


def build(art, ttf):
    try:
        have = characters(ttf)
    except struct.error:
        raise ValueError("файл шрифта повреждён") from None
    missing = {c for c in FULL if c != " " and ord(c) not in have and ord(ALIAS.get(c, c)) not in have}
    if missing:
        raise ValueError("в шрифте нет букв: " + "".join(sorted(missing)))
    out = entries(art) + [(name, 3, 0, 0, style(ttf, *role, have)) for name, role in ROLES.items()]
    at, head, body = 8 + 36 * len(out), b"", b""
    for name, kind, w, h, data in out:
        head += struct.pack("<16s5I", name.encode(), kind, w, h, at + len(body), len(data))
        body += data
    return b"NBTS" + struct.pack("<I", len(out)) + head + body


if __name__ == "__main__":
    a = sys.argv
    with open(a[1], "rb") as f, open(a[2], "rb") as g:
        data = build(f.read(), g.read())
    with open(a[3], "wb") as f:
        f.write(data)
    print("%s: %.1f MB" % (a[3], len(data) / 1048576))
