"""Проверка машины: сценарий только читает, разбор ответа и выводы. python3 tests/test_car.py"""
import pathlib
import re
import struct
import subprocess
import sys
import tempfile
import zipfile

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent.parent / "tools"))
import car

# ничего не пишет, не удаляет и не останавливает: ни перенаправлений, ни таких команд
script = car.script()
assert not re.search(r">(?!/dev/null)", script.replace("2>/dev/null", "")), script
assert not set(re.findall(r"[a-z0-9_]+", script)) & {"rm", "mv", "cp", "ln", "mkdir", "touch", "chmod", "slay", "kill", "mount", "umount", "tee", "sed", "shutdown", "on"}

assert "of=" not in script + car.READ and "dd if=" in car.READ and not re.search(r">(?!/dev/null)", car.READ)   # dd только читает

with tempfile.TemporaryDirectory() as t:   # тот же сценарий на папке, похожей на машину
    root = pathlib.Path(t)
    files = {"opt/hmi/lib/libAppFramework.A.so": b"\x7fELF" + bytes(range(256)) * 9, "opt/hmi/data/ro/common/font/Frutiger.ttf": b"@@FILE \n\0\r\n",
             "usr/lib/ldqnx.so.2": b"", "opt/hmi/bin/zipped/HmiMain3D": b"HMI toolbarHmiState", "fs/ram3/nbt-aa-trip": b'engine.temperature {"temperature":{"engine":80,"oil":73}}\n',
             "var/opt/hmi/data/rw/Plugins/NbtAndroidAuto/NbtAndroidAuto.manifest": b"<plugin>\n <type>Etch</type>\n <id>211</id>\n</plugin>\n"}
    for name, body in files.items():
        (root / name).parent.mkdir(parents=True, exist_ok=True)
        (root / name).write_bytes(body)
    out = subprocess.run(["sh", "-c", car.script(t)], stdout=subprocess.PIPE).stdout
    text, got = car.parse(out)
    got = {k[len(t):]: v for k, v in got.items()}
    assert got["/opt/hmi/lib/libAppFramework.A.so"] == files["opt/hmi/lib/libAppFramework.A.so"]
    assert got["/opt/hmi/data/ro/common/font/Frutiger.ttf"] == files["opt/hmi/data/ro/common/font/Frutiger.ttf"]
    assert got["/opt/hmi/bin/zipped/HmiMain3D"] == b"HMI toolbarHmiState"      # так лежит в машине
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
# df в машине: у ссылки показан настоящий раздел, строка для нашей папки первая
real = "Dec 24 x\n@@DF\n/dev/sda0t178  507888  59564  448324  12%  /fs/sda1/       \n@@DFEND\n/dev/hd0t180  1355760  51811  1303949  4%  /mnt/quota/sys/ \n"
assert car.free_kb(real) == 448324
assert car.free_kb(real.replace("@@DF\n", "").replace("@@DFEND\n", "")) == 448324      # отчёты прежней версии
assert car.free_kb("@@DF\n@@DFEND\n/dev/hd0t180 1 1 9999999 4% /mnt/\n") is None         # для папки ответа нет: чужой раздел не берём
line = car.verdict(**{**good, "hmi": None})
assert [t for ok, t in line if not ok] == ["вид страницы со значками: HmiMain3D не прочитан, проверить нечем"]
assert car.readable(b"iwlyfmbp...") is None and car.readable(None) is None and car.readable(b"\x7fELF...") == b"\x7fELF..."   # сжатый файл: это не "нет"

# в образе прошивки у библиотек нет таблицы разделов: имена те же самые, а не ноль
with zipfile.ZipFile(car.ROOT / "dist/nbt-sensors-emulator.zip") as z:
    for name in ("plugin/libNbtSensors.so", "slot/libNbtSensorsMain.so", "slot/nbt_sensors"):
        data = bytearray(z.read(name))
        full = car.symbols(bytes(data))
        struct.pack_into("<I", data, 32, 0)
        struct.pack_into("<HH", data, 48, 0, 0)
        assert full[0] and car.symbols(bytes(data))[:2] == full[:2], name
        data[52:52 + 32 * struct.unpack_from("<H", data, 44)[0]] = bytes(32 * struct.unpack_from("<H", data, 44)[0])
        try:
            car.symbols(bytes(data))
            raise AssertionError("пустой список имён вместо ошибки")
        except ValueError:
            pass
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))
import test_tyres
assert car.tyre_line(test_tyres.program()) == (True, "шины: место в памяти iDrive найдено (9900d30)")
assert car.tyre_line(b"\x7fELF") [0] and "--" in car.tyre_line(None)[1] and "--" in car.tyre_line(test_tyres.program(bar=0x60))[1]   # не помеха установке

# iDrive из памяти процесса и живые шины: вместо машины обычная sh, поддельные pidin и /proc/<pid>/as
with tempfile.TemporaryDirectory() as t:
    root = pathlib.Path(t)
    (root / "bin").mkdir()
    (root / "bin/pidin").write_text("#!/bin/sh\necho '     pid Arguments'\necho '  4242 /opt/hmi/bin/zipped/HmiMain3D -c'\n")
    (root / "bin/pidin").chmod(0o755)
    (root / "proc/4242").mkdir(parents=True)
    hmi = bytearray(test_tyres.program(pointer=0x8048F00))
    whole = bytes(hmi)
    struct.pack_into("<I", hmi, 0xF00, 0x9005FD0)          # объект есть и лежит на границе страниц
    struct.pack_into("<I", hmi, 56, 0x5000)                 # в файле кусок лежал в другом месте
    kind = test_tyres.tyres.find(whole)["type"]
    thing = bytearray(struct.pack("<I", kind) + bytes(0x5C))
    struct.pack_into("<8H", thing, 0x4E, 60, 61, 62, 63, 24, 23, 25, 0xFFFE)
    def memory(thing):
        with open(root / "proc/4242/as", "wb") as f:
            f.seek(0x8048000); f.write(hmi)
            f.seek(0x9005FD0); f.write(thing)
            f.truncate(0x9010000)
    memory(thing)
    car.FOLDER = root / "local"
    link = car.Car(["env", "PATH=%s/bin:/usr/bin:/bin" % t, "sh"], t)
    pid = link.hmi_pid()
    assert pid == 4242 and link.run("echo one; echo two") == b"one\ntwo\n"
    program = link.program(pid)
    assert test_tyres.tyres.find(program) == {**test_tyres.tyres.find(whole)}
    assert car.wheels(link, pid, program) == [(2.4, 20), (2.3, 21), (2.5, 22), (None, 23)]
    memory(bytes(0x60)); assert car.wheels(link, pid, program) == "не то, что ожидалось"
    struct.pack_into("<I", hmi, 0xF00, 0); memory(thing)
    assert car.wheels(link, pid, program) == "iDrive их ещё не открывал: зайдите в «Состояние а/м»"
    link.close()
    dead = car.Car(["false"], t)
    try:
        dead.run("echo x")
        raise SystemExit("оборванная связь не замечена")
    except ValueError:
        pass
print("car: all passed")
