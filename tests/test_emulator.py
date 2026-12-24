"""Правка сценария запуска эмулятора: python3 tests/test_emulator.py. Сам образ прошивки здесь не нужен."""
import hashlib
import json
import pathlib
import struct
import sys
import tempfile
import zipfile

sys.path[:0] = [str(pathlib.Path(__file__).resolve().parent.parent / "tools"), str(pathlib.Path(__file__).resolve().parent)]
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
for name in e.PLUGIN + e.SLOT + tuple(e.BIG):
    assert name.encode() in new, name
assert b"NbtSensorsRT/slot-a" in new and b"slot-b/" not in new and new.count(b"NBT_SENSORS loader:") == 2 and b"crash" not in new and b"usb0" not in new
texts = {t: e.patch_startup(data, t) for t in e.TESTS}      # испытания защиты
assert b"echo x > /fs/ram3/nbt-sensors-crash" in texts["crash"]
assert b"echo 1 > /var/opt/hmi/data/rw/NbtSensorsRT/slot-a/tries" in texts["fallback"] and b"slot-b/;" in texts["fallback"]
assert b"echo x > /fs/usb0/disable_sensors.txt" in texts["stick"]
# адреса шин для этой прошивки; не нашлись: плагин работает без шин
import test_tyres
with tempfile.TemporaryDirectory() as t:
    t = pathlib.Path(t)
    (t / "slot").mkdir()
    hmi = test_tyres.program()
    assert e.tyre_config(t, b"xx" + hmi, [{"path": e.HMI, "absolute_offset": 2, "size": len(hmi)}]) is True
    assert (t / "slot/tyres.cfg").read_text() == test_tyres.tyres.config(hmi)
    assert e.tyre_config(t, b"", []) is False and (t / "slot/tyres.cfg").read_text() == ""
with zipfile.ZipFile(e.DIST) as z:                          # в dist есть всё, что кладём в прошивку
    assert set(z.namelist()) == {"plugin/" + f for f in e.PLUGIN} | {"slot/" + f for f in e.SLOT if f != "tyres.cfg"} | {"slot/assets.bin", "demo.log", "art.bin"}
assert fails(out)                       # второй раз не вставляется
assert fails(a + c)                     # записи запуска iDrive нет
assert fails(a + b + b + c)             # или она не одна
assert fails(a + struct.pack("<HH", 2, 0) + b)                          # испорченный сценарий
assert fails(a + b[:-8])

# образ в памяти начинается с 2 МБ и обязан кончиться до 256 МБ, иначе ядро QNX падает при запуске
LIMIT = 254 * 1048576
assert e.fits(LIMIT - 1_000_000) and not e.fits(LIMIT) and not e.fits(268203112) and e.fits(262169372)

# шрифт iDrive из прошивки; без него или с негодным остаются готовые ресурсы с открытым шрифтом
import fonts

art = b"NBTS" + struct.pack("<I", 0)
ttf = (e.ROOT / "design/fonts/OpenSans-NBT.ttf").read_bytes()
firmware = b"head" + ttf + b"tail"
entry = {"path": e.FONT, "absolute_offset": 4, "size": len(ttf)}
with tempfile.TemporaryDirectory() as t:
    t = pathlib.Path(t)
    (t / "art.bin").write_bytes(art)
    (t / "slot").mkdir()
    for found, body in (([], firmware), ([entry], b"head" + b"x" * len(ttf))):
        (t / "slot/assets.bin").write_bytes(b"ready")
        assert e.original_font(t, body, found) is False and (t / "slot/assets.bin").read_bytes() == b"ready"
    assert e.original_font(t, firmware, [entry]) is True
    assert (t / "slot/assets.bin").read_bytes() == fonts.build(art, ttf)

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
    (run / "serial_com1.log").write_bytes(b"boot\r\n\r\nNBT_SENSORS 1 create 0\r\nNBT_VFAST_PERF_QUEUE frame=1\r\nNBT_SPORTS_TICK_STATE x\r\nNBT_KEYBOARD_EVENT_POSTED n\r\nother\r\n\xff\xfe last\r\n")
    (run / "run-info.json").write_text('{"source_ifs": "D:\\\\x\\\\nbt-sensors_coding_12.ifs"}')
    (run / "original_qnx_hmi.elf").write_bytes(b"x" * 100)
    (run / "relay").mkdir()
    (run / "relay/renderer-stderr.log").write_text("gl")
    (t / e.RUNNER / "viewer-runs/viewer-5").mkdir(parents=True)
    (t / e.RUNNER / "viewer-runs/viewer-5/verification.json").write_text("{}")
    other = t / e.RUNNER / "runs/run-3"            # обычный запуск позже нашего: не он нужен
    other.mkdir()
    (other / "serial_com1.log").write_text("plain")
    (other / "run-info.json").write_text('{"source_ifs": "D:/walthread.ifs"}')
    assert e.last_run(t) == run
    text = e.report(t, t / "report.zip")
    assert "NBT_SENSORS 1 create 0" in text and text.rstrip().endswith("last") and "\n\n\n" not in text
    assert "VFAST" not in text and "SPORTS" not in text and "KEYBOARD" not in text   # служебный шум эмулятора только в архиве
    with zipfile.ZipFile(t / "report.zip") as z:   # прошивку (.elf) в отчёт не кладём
        assert sorted(z.namelist()) == ["run-2/relay/renderer-stderr.log", "run-2/run-info.json", "run-2/serial_com1.log", "viewer-5/verification.json"]
    # уборка: только копии с нашим плагином, чужое не трогаем
    coding, cache = t / "outputs/coding-build", t / e.RUNNER / "boot-cache"
    coding.mkdir(parents=True)
    cache.mkdir(parents=True)
    keep = []
    for name, body, ours in (("nbt-sensors_coding_1", b"our", True), ("walthread_native_coding_2", b"their", False)):
        files = [coding / (name + ".ifs"), coding / (name + ".manifest.json"), cache / (name[-1] + ".elf"), cache / (name[-1] + ".json")]
        for f in files:
            f.write_bytes(body)
        files[3].write_text(json.dumps({"identity": {"source": hashlib.sha256(body).hexdigest()}}))
        keep += [] if ours else files
    (cache / "broken.json").write_text("{")
    e.clean(t)
    assert sorted(p for d in (coding, cache) for p in d.iterdir()) == sorted(keep + [cache / "broken.json"])
print("emulator: all passed")
