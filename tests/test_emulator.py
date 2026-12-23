"""Правка сценария запуска эмулятора: python3 tests/test_emulator.py. Сам образ прошивки здесь не нужен."""
import pathlib
import struct
import sys
import tempfile

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent.parent / "tools"))
import emulator as e


def record(body):
    body += b"\0" * (-(len(body) + 4) % 4)
    return struct.pack("<HH", len(body) + 4, 7) + body


def fails(data):
    try:
        e.patch_startup(data)
    except SystemExit:
        return True
    return False


a, b, c = record(b"slogger\0"), record(b"/boot/bin/sh\0-c\0" + e.ANCHOR + b" run HmiMain3D\0"), record(b"tail\0")
data = a + b + c + b"\0\0\0\0rest"
out = e.patch_startup(data)
assert out.startswith(a) and out.endswith(c + b"\0\0\0\0rest")          # соседние записи не тронуты
size = struct.unpack_from("<H", out, len(a))[0]
new = out[len(a):len(a) + size]
assert size % 4 == 0 and len(out) == len(data) - len(b) + size
assert new[2:4] == b[2:4] and new.index(b"NbtSensors") < new.index(e.ANCHOR)   # плагин на месте до старта iDrive
assert new.count(e.ANCHOR) == 1 and b" run HmiMain3D\0" in new
for name in e.FILES:
    assert name.encode() in new, name
assert fails(out)                       # второй раз не вставляется
assert fails(a + c)                     # записи запуска iDrive нет
assert fails(a + b + b + c)             # или она не одна
assert fails(a + struct.pack("<HH", 2, 0) + b)                          # испорченный сценарий
assert fails(a + b[:-8])

with tempfile.TemporaryDirectory() as t:   # папка эмулятора: нет, неполная, заглушка Git LFS
    t = pathlib.Path(t)
    for step in range(3):
        try:
            e.check(t)
            raise AssertionError("принята неполная папка")
        except SystemExit:
            pass
        if step == 0:
            for p in (e.IMAGE, "tools/repack_nbt_ifs.py", e.RUNNER + "/viewer.py"):
                (t / p).parent.mkdir(parents=True, exist_ok=True)
                (t / p).write_text("version https://git-lfs")
    (t / e.IMAGE).write_bytes(b"\0" * 2_000_000)
    e.check(t)
    run = t / e.RUNNER / "runs/run-2"
    run.mkdir(parents=True)
    (run / "serial_com1.log").write_bytes(b"boot\r\nNBT_SENSORS 1 create 0\r\nother\r\nNBT_SENSORS_INSTALL\r\n\xff\xfe\r\n")
    assert e.our_lines(t) == ["NBT_SENSORS 1 create 0", "NBT_SENSORS_INSTALL"]
print("emulator: all passed")
