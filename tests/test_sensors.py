"""Поиск наддува и тормозов: файлы BMW и блоки поддельные. python3 tests/test_sensors.py"""
import json
import pathlib
import struct
import sys
import tempfile

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent.parent / "tools"))
import sensors as s


COLUMNS = ["ARG", "ID", "RESULTNAME", "EINHEIT", "L/H", "DATENTYP", "MUL", "DIV", "ADD", "SERVICE", "RES_TABELLE"]


def prg(rows):
    """Файл описания блока с таблицей SG_FUNKTIONEN, содержимое под XOR 0xF7."""
    cells = b"".join(str(c).encode("latin1") + b"\0" for r in [COLUMNS, *rows] for c in r)
    table = b"SG_FUNKTIONEN".ljust(0x40, b"\0") + struct.pack("<4I", 0x100 + 4 + 0x50, 0, len(COLUMNS), len(rows))
    start = bytearray(0x100)
    start[:15] = b"@EDIABAS OBJECT"
    struct.pack_into("<I", start, 0x84, 0x100)
    return bytes(start) + bytes(b ^ 0xF7 for b in struct.pack("<I", 1) + table + cells)


row = lambda did, name, unit="hPa", kind="unsigned int", mul=1, add=0, service="22", low="high": ["X", "0x%04X" % did, name, unit, low, kind, mul, 1, add, service, "-"]
right = prg([row(0x4205, "STAT_LADEDRUCK_WERT", mul="0,1"), row(0x4206, "STAT_UMGEBUNGSDRUCK_WERT"), row(0x4300, "STAT_LADELUFTTEMPERATUR_WERT", "Grad C", "unsigned char", 1, -48),
             row(0x4301, "STAT_BATTERIESPANNUNG"), row(0x4302, "STAT_ABGASTEMPERATUR_WERT", "Grad C"), row(0x4999, "STEUERN_LADEDRUCK", service="2E")])
wrong = prg([row(0x4205, "STAT_OELDRUCK_WERT"), row(0x5001, "STAT_LADEDRUCK_SOLL_WERT"), row(0x5002, "STAT_ABGASTEMPERATUR_WERT", "Grad C")])
brakes = prg([row(0xD100, "STAT_BREMSSCHEIBENTEMPERATUR_VL_WERT", "Grad C"), row(0xD101, "STAT_BREMSDRUCK_WERT", "bar"), row(0xD102, "STAT_AUSSENTEMPERATUR_WERT", "Grad C")])

assert s.topic("motor", "STAT_LADEDRUCK_WERT") == "наддув" and s.topic("motor", "STAT_BATTERIESPANNUNG") is None
assert s.topic("brakes", "STAT_BREMSSCHEIBENTEMPERATUR_VL_WERT") == "температура тормозов" and s.topic("brakes", "STAT_AUSSENTEMPERATUR_WERT") is None

with tempfile.TemporaryDirectory() as t:
    t = pathlib.Path(t)
    (t / "mevd17_2_g.prg").write_bytes(right)
    (t / "MSD80.PRG").write_bytes(wrong)
    (t / "dsc_f10.prg").write_bytes(brakes)
    (t / "broken_dsc.prg").write_bytes(brakes[:300])
    (t / "readme.txt").write_text("x")
    found = s.find([t])
assert json.loads(json.dumps(found)) == found
motor = {(f["file"], f["id"]) for f in found["motor"]}
assert motor == {("mevd17_2_g", 0x4205), ("mevd17_2_g", 0x4206), ("mevd17_2_g", 0x4300), ("mevd17_2_g", 0x4302), ("MSD80", 0x4205), ("MSD80", 0x5001), ("MSD80", 0x5002)}   # 2E это запись: не берём
assert {f["id"] for f in found["brakes"]} == {0xD100, 0xD101}


class Block:
    """Блок двигателя знает только номера своего файла; остальное отклоняет."""
    answers = {(0x12, 0x4205): b"\x27\x10", (0x12, 0x4206): b"\x03\xf5", (0x12, 0x4300): b"\x50", (0x12, 0x4302): b"\x01\x90"}
    asked = []

    def read(self, ecu, did):
        self.asked.append((ecu, did))
        return self.answers.get((ecu, did))


b = Block()
file, good, share = s.choose(b, 0x12, found["motor"])
assert file == "mevd17_2_g" and share == 1 and {f["name"] for f in good} == {"STAT_LADEDRUCK_WERT", "STAT_UMGEBUNGSDRUCK_WERT", "STAT_LADELUFTTEMPERATUR_WERT", "STAT_ABGASTEMPERATUR_WERT"}
assert len(b.asked) == len(set(b.asked))                         # каждый номер спрашиваем один раз, хоть он и в двух файлах
line = s.show(good, {d: b.read(0x12, d) for d in {f["id"] for f in good}})
assert "STAT_LADEDRUCK_WERT 1000" in line and "STAT_LADELUFTTEMPERATUR_WERT 32" in line, line
assert s.choose(b, 0x29, found["brakes"]) == (None, [], 0)       # блок не ответил ни на что
# ни одна тема не теряется, даже если значений много: по два на тему, числа со словом SPANNUNG (вольты датчика) последними
many = [{**good[0], "id": 0x6000 + i, "name": "STAT_LADEDRUCK_%d_WERT" % i} for i in range(20)] + [{**good[0], "id": 0x59E7, "name": "STAT_OELDRUCK_WERT"}]
many.insert(0, {**good[0], "id": 0x4AB8, "name": "STAT_SAUGROHRDRUCK_SPANNUNG_WERT"})
few = s.main_ones("motor", many)
assert [f["name"] for f in few] == ["STAT_LADEDRUCK_0_WERT", "STAT_LADEDRUCK_1_WERT", "STAT_OELDRUCK_WERT"]
assert s.formula({**good[0], "kind": "unsigned int", "mul": 0.1, "div": 1.0, "add": -5.0, "unit": "hPa", "low": False}, b"\x27\x10") == "байты 2710, unsigned int high x0.1 /1 -5 = 995 hPa"
print("sensors: all passed")
