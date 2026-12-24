"""Проверка машины: сценарий только читает, разбор ответа и выводы. python3 tests/test_car.py"""
import pathlib
import re
import struct
import subprocess
import sys
import tempfile

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent.parent / "tools"))
import car

# ничего не пишет, не удаляет и не останавливает: ни перенаправлений, ни таких команд
script = car.script()
assert not re.search(r">(?!/dev/null)", script.replace("2>/dev/null", "")), script
assert not set(re.findall(r"[a-z0-9_]+", script)) & {"rm", "mv", "cp", "ln", "mkdir", "touch", "chmod", "slay", "kill", "mount", "umount", "tee", "dd", "sed", "shutdown", "on"}

with tempfile.TemporaryDirectory() as t:   # тот же сценарий на папке, похожей на машину
    root = pathlib.Path(t)
    files = {"opt/hmi/lib/libAppFramework.A.so": b"\x7fELF" + bytes(range(256)) * 9, "opt/hmi/data/ro/common/font/Frutiger.ttf": b"@@FILE \n\0\r\n",
             "usr/lib/ldqnx.so.2": b"", "fs/ram3/nbt-aa-trip": b'engine.temperature {"temperature":{"engine":80,"oil":73}}\n',
             "var/opt/hmi/data/rw/Plugins/NbtAndroidAuto/NbtAndroidAuto.manifest": b"<plugin>\n <type>Etch</type>\n <id>211</id>\n</plugin>\n"}
    for name, body in files.items():
        (root / name).parent.mkdir(parents=True, exist_ok=True)
        (root / name).write_bytes(body)
    out = subprocess.run(["sh", "-c", car.script(t)], stdout=subprocess.PIPE).stdout
    text, got = car.parse(out)
    got = {k[len(t):]: v for k, v in got.items()}
    assert got["/opt/hmi/lib/libAppFramework.A.so"] == files["opt/hmi/lib/libAppFramework.A.so"]
    assert got["/opt/hmi/data/ro/common/font/Frutiger.ttf"] == files["opt/hmi/data/ro/common/font/Frutiger.ttf"]
    assert "/opt/hmi/lib/libCoreFramework.A.so" not in got and "<id>211</id>" in text and '"oil":73' in text
    for broken in (out[:-40], b"", out.replace(b"@@END", b"")):
        try:
            car.parse(broken)
            raise AssertionError("принят оборванный ответ")
        except ValueError:
            pass

need = {"plugin": {"open", "_ZN3bmw9PluginApp5startEv"}, "nbt_sensors": {"spawn"}}
good = dict(libraries={"libc.so.3": {"open", "spawn"}, "libAppFramework.A.so": {"_ZN3bmw9PluginApp5startEv"}}, need=need, manifests="<id>211</id>",
            hmi=b"..toolbarHmiState\0..", loader=True, font=None, free_kb=90000)
assert all(ok for ok, _ in car.verdict(**good))
for change, word in ((dict(libraries={"libc.so.3": {"open"}, "libAppFramework.A.so": {"_ZN3bmw9PluginApp5startEv"}}), "spawn"), (dict(manifests="<id>223</id>"), "223"),
                     (dict(hmi=b""), "страниц"), (dict(loader=False), "ldqnx"), (dict(free_kb=3000), "мест"), (dict(free_kb=None), "мест")):
    bad = [line for ok, line in car.verdict(**{**good, **change}) if not ok]
    assert len(bad) == 1 and word in bad[0], (change, bad)
lines = car.verdict(**{**good, "font": "нет букв"})      # не помеха: есть запасной шрифт
assert all(ok for ok, _ in lines) and any("похожий открытый" in line for _, line in lines)
assert car.free_kb("Filesystem ...\n/dev/x  1000  200  81234  30%  /fs/sda0\n/dev/y 9 9 9 9% /var/opt/hmi/data/rw\n", "/var/opt/hmi/data/rw/") == 9
print("car: all passed")
