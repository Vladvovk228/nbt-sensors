"""Установщик на папке, похожей на машину: ставит, обновляет, удаляет, переживает обрыв в любом месте. python3 tests/test_installer.py"""
import concurrent.futures
import itertools
import os
import pathlib
import shutil
import subprocess
import sys
import tempfile

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent.parent / "tools"))
import car
import installer as ins

SHELL = shutil.which("mksh") or "sh"          # в QNX pdksh, mksh её потомок
OURS = ("var/opt/hmi/data/rw/NbtSensorsRT", "var/opt/hmi/data/rw/Plugins/NbtSensors")
RW = "var/opt/hmi/data/rw/"


def machine(t):
    root = pathlib.Path(t)
    for name, body in {RW + "Plugins/NbtAndroidAuto/NbtAndroidAuto.manifest": b"<id>211</id>", RW + "Plugins/NbtAndroidAuto/libNbtAndroidAuto.so": b"\x7fELF carplay",
                       RW + "NbtAndroidAutoRT/slot-a/boot.sh": b"#!/bin/sh", RW + "reg_hu.efs.ffs": b"registry", "fs/ram3/nbt-aa-trip": b"x", "opt/hmi/lib/a.so": b"bmw"}.items():
        (root / name).parent.mkdir(parents=True, exist_ok=True)
        (root / name).write_bytes(body)
    return root


def everything(root):
    return {p.relative_to(root).as_posix(): p.read_bytes() for p in root.rglob("*") if p.is_file()}


def foreign(root):
    return {k: v for k, v in everything(root).items() if not k.startswith(OURS) and k != "fs/ram3/nbt-sensors-probe"}


def ours(root):
    return {k[len(RW):]: v for k, v in everything(root).items() if k.startswith(OURS)}


def package(mark, extra=()):
    """Настоящие файлы из dist, помеченные номером версии."""
    p = ins.package(None, None, None)
    p["slot"]["libNbtSensorsMain.so"] = (p["slot"]["libNbtSensorsMain.so"][0] + mark, 0o755)
    if mark != b"v1":
        p["slot"]["assets.bin"] = (p["slot"]["assets.bin"][0][:9000], 0o644)   # передача побайтовая: целиком хватит одного раза
    p["slot"].update({n: (b"cfg " + mark, 0o644) for n in extra})
    p["version"] = mark.decode()
    return p


class Link(car.Car):
    """Обрывается перед командой номер stop; spoil портит один байт в пути."""
    stop, spoil, count = None, False, 0

    def _tick(self):
        self.count += 1
        if self.stop is not None and self.count > self.stop:
            raise ValueError("связь прервалась")

    def talk(self, line, payload=b""):
        self._tick()
        return super().talk(line, payload)

    def send(self, path, data):
        return super().send(path, data[:9] + b"?" + data[10:] if self.spoil and len(data) > 7000 else data)


def link(root, **how):
    k = Link([SHELL, "-c", car.LOOP], str(root))
    for name, v in how.items():
        setattr(k, name, v)
    return k


def install(root, p, **how):
    k = link(root, **how)
    try:
        ins.install(k, p, say=lambda *_: None, pause=0)
        return k.count
    finally:
        k.close()


def slot_is(root, slot, p):
    folder = root / OURS[0] / ("slot-" + slot)
    return all((folder / n).is_file() and (folder / n).read_bytes() == b for n, (b, _) in p["slot"].items())


def loader(root):
    """Что запустил бы native/loader.c: слот или None."""
    rt, plugin = root / OURS[0], root / OURS[1]
    if not (plugin / "NbtSensors.manifest").is_file():
        return None
    assert (plugin / "libNbtSensors.so").read_bytes() == ins.package(None, None, None)["plugin"]["libNbtSensors.so"][0]
    first = "b" if (rt / "slot").is_file() and (rt / "slot").read_text()[:1] == "b" else "a"
    for s in (first, "ab".replace(first, "")):
        d = rt / ("slot-" + s)
        tries = int((d / "tries").read_text()) if (d / "tries").is_file() else 0
        if (d / "libNbtSensorsMain.so").is_file() and not (d / "incomplete").exists() and tries < (9 if (d / "proven").is_file() else 1):
            return s
    return None


v1, v2, v3 = package(b"v1", ["tyres.cfg", "gearbox.cfg"]), package(b"v2", ["tyres.cfg"]), package(b"v3")

# писать можно только в свои папки
with tempfile.TemporaryDirectory() as t:
    k = link(machine(t))
    w = ins.Writer(k)
    for path in ("/etc/x", car.RW + "/NbtAndroidAutoRT/slot", car.RW + "/reg_hu.efs.ffs", car.RW, car.RW + "/NbtSensorsRT/../x", car.RW + "/NbtSensorsRT/*",
                 car.RW + "/NbtSensorsRT/a b", car.RW + "/NbtSensorsRT/$x", car.RW + "/NbtSensorsRTx/y", car.RW + "/Plugins/NbtSensors/x;y", "relative"):
        for act in (lambda: w.put(path, b"x", 0o644), lambda: w.remove(path), lambda: w.folder(path), lambda: w.drop_folder(path)):
            try:
                act()
                raise SystemExit("разрешено писать в " + path)
            except AssertionError:
                pass
    assert k.count == 0
    k.close()

# первая установка, обновление, ещё одно
with tempfile.TemporaryDirectory() as t:
    root = machine(t)
    before = foreign(root)
    commands = install(root, v1)
    assert loader(root) == "a" and slot_is(root, "a", v1) and foreign(root) == before
    assert not [n for n in ours(root) if n.endswith((".tmp", "incomplete"))]
    assert ((root / OURS[0] / "slot-a/nbt_sensors").stat().st_mode & 0o777) == 0o755 and ((root / OURS[0] / "slot-a/assets.bin").stat().st_mode & 0o777) == 0o644
    assert (root / OURS[0] / "slot-a/version").read_text().strip() == "v1"
    a = root / OURS[0] / "slot-a"
    (a / "proven").write_text("yes"); (a / "tries").write_text("0"); (root / OURS[0] / "best").write_text("5.68 0\n")
    (root / "fs/ram3/nbt-sensors-info").write_text("running=a\nselected=a\n")
    install(root, v2)
    assert loader(root) == "b" and slot_is(root, "b", v2) and slot_is(root, "a", v1) and (a / "proven").is_file()   # прежняя рядом
    install(root, v3)                                   # без перезапуска: работает всё ещё a, её не трогаем
    assert loader(root) == "b" and slot_is(root, "b", v3) and slot_is(root, "a", v1) and not (root / OURS[0] / "slot-b/tyres.cfg").exists()
    (root / OURS[0] / "slot-b/tries").write_text("1")   # новая не дожила до отметки: загрузчик взял бы прежнюю
    assert loader(root) == "a"
    k = link(root)
    s = ins.look(k)
    assert s["running"] == "a" and s["selected"] == "b" and s["slots"]["a"]["proven"] and s["slots"]["b"]["tries"] == "1" and s["slots"]["b"]["version"] == "v3"
    assert ins.target(s) == "b" and any("не доработала" in l for l in ins.describe(s))
    young = {**s, "running": "b", "selected": "b"}      # первые две минуты после запуска: это ещё не сбой
    assert any("Слот b" in l and "ещё нет" in l for l in ins.describe(young)) and not any("не доработала" in l for l in ins.describe(young))
    # выключить и включить
    ins.switch(k, False); assert (root / OURS[0] / "disabled").is_file() and ins.look(k)["disabled"]
    ins.switch(k, True); assert not (root / OURS[0] / "disabled").exists()
    # проверенная версия устала от коротких включений: «Включить» возвращает её, сорвавшуюся новую не трогает
    (a / "tries").write_text("9")
    assert loader(root) is None and any("Включить" in l for l in ins.describe(ins.look(k)))
    ins.switch(k, True); assert loader(root) == "a" and (root / OURS[0] / "slot-b/tries").read_text() == "1"
    # чужое в нашей папке не удаляем
    (root / OURS[0] / "photo.jpg").write_text("?")
    left = ins.uninstall(k, say=lambda *_: None, pause=0)
    assert left == [car.RW + "/NbtSensorsRT/photo.jpg"] and set(ours(root)) == {"NbtSensorsRT/photo.jpg"}
    (root / OURS[0] / "photo.jpg").unlink()
    assert ins.uninstall(k, say=lambda *_: None, pause=0) == [] and not (root / OURS[0]).exists() and not (root / OURS[1]).exists()
    assert ins.uninstall(k, say=lambda *_: None, pause=0) is None                            # уже удалён
    k.close()
    after = foreign(root); after.pop("fs/ram3/nbt-sensors-info")
    assert after == before

# обрыв перед каждой командой: iDrive всегда получает целую версию или ничего, чужое не тронуто, повтор доводит до конца
def broken(case):
    first, n = case
    with tempfile.TemporaryDirectory() as t:
        root = machine(t)
        if not first:
            install(root, v3)
            (root / OURS[0] / "slot-a/proven").write_text("yes")
            (root / "fs/ram3/nbt-sensors-info").write_text("running=a\nselected=a\n")
        before = foreign(root)
        try:
            install(root, v2, stop=n)
            done = True
        except (ValueError, ins.Problem):
            done = False
        s = loader(root)
        assert foreign(root) == before, (case, "тронуто чужое")
        assert (s is None and first and not done) or slot_is(root, s, v2) or (not first and slot_is(root, s, v3)), (case, s)
        if not done and n % 5 == 0:
            install(root, v2)
            assert slot_is(root, loader(root), v2), case
        return done


with concurrent.futures.ThreadPoolExecutor(4) as pool:
    for first in (True, False):
        ends = list(pool.map(broken, [(first, n) for n in range(90)]))
        assert ends[-1] and not any(ends[:30]) and ends == sorted(ends), ends      # все места обрыва перебраны

# испорченный по дороге файл не ставится
with tempfile.TemporaryDirectory() as t:
    root = machine(t)
    try:
        install(root, v1, spoil=True)
        raise SystemExit("испорченный файл принят")
    except ins.Problem as error:
        assert "не совпал" in str(error)
    assert loader(root) is None

# машина, где передача не работает: выясняется до первой записи
class Deaf(Link):
    def send(self, path, data):
        return self.run(": nothing")
with tempfile.TemporaryDirectory() as t:
    root = machine(t)
    before = everything(root)
    ins.PATIENCE = 2
    for k in (Deaf([SHELL, "-c", car.LOOP], str(root)), car.Car(["dash"], str(root)) if shutil.which("dash") else None):   # dash читает связь с запасом: dd ждал бы вечно
        try:
            if k:
                ins.install(k, v1, say=lambda *_: None, pause=0)
                raise SystemExit("не заметил, что файлы не передаются")
        except ins.Problem as error:
            assert "не передаются" in str(error) and not ins.unfinished
            k.p.stdin.close() if k.p.poll() is None else None
            k.p.wait(5)
        assert {n: b for n, b in everything(root).items() if "nbt-sensors-probe" not in n} == before
    ins.PATIENCE = 20

# оболочка, которая читает с запасом, должна быть поймана всегда, а не почти всегда
if shutil.which("dash"):
    def eager(_):
        with tempfile.TemporaryDirectory() as t:
            machine(t)
            k = car.Car(["dash"], t)
            try:
                ins.probe(k)
                return False
            except ins.Problem:
                return True
            finally:
                k.p.kill(); k.p.wait()
    ins.PATIENCE = 1
    with concurrent.futures.ThreadPoolExecutor(8) as pool:
        assert all(pool.map(eager, range(120)))
    ins.PATIENCE = 20

# что сказать, если прервали: правда зависит от того, где остановились
with tempfile.TemporaryDirectory() as t:
    root = machine(t)
    seen = []
    class Curious(Link):
        def talk(self, line, payload=b""):
            seen.append((loader(root), ins.unfinished))
            return super().talk(line, payload)
    k = Curious([SHELL, "-c", car.LOOP], str(root))
    ins.install(k, v2, say=lambda *_: None, pause=0)
    assert all(("не запустится" in text) == (slot is None) for slot, text in seen if text) and any(slot and "записана целиком" in text for slot, text in seen)
    (root / OURS[0] / "slot-a/proven").write_text("yes")
    (root / "fs/ram3/nbt-sensors-info").write_text("running=a\nselected=a\n")
    del seen[:]
    ins.install(k, v3, say=lambda *_: None, pause=0)      # обновление: новая версия выбрана раньше, чем записан последний файл
    assert loader(root) == "b" and not [text for slot, text in seen if slot == "b" and "не запустится" in text], seen
    assert any("Прежняя версия цела" in text for slot, text in seen if slot == "a")
    del seen[:]
    ins.uninstall(k, say=lambda *_: None, pause=0)
    assert all("Удаление не закончено" in text for slot, text in seen if slot is None and text) and not any("Незаконченная" in text for _, text in seen)
    k.close()

# файлы прошлой машины в новую проверку не попадают
with tempfile.TemporaryDirectory() as t:
    keep, car.FOLDER = car.FOLDER, pathlib.Path(t, "local")
    car.FOLDER.mkdir()
    for n in ("libsocket.so.3", "HmiMain3D", "Frutiger.ttf"):
        (car.FOLDER / n).write_bytes(b"other car")
    class Bare:
        root = ""
        run = staticmethod(lambda c: b"@@TEXT\nx\n@@END" if "@@TEXT" in c else b"")
        hmi_pid = staticmethod(lambda: 42)
        program = staticmethod(lambda pid: None)
    car.fetch(Bare())
    assert not [p.name for p in car.FOLDER.iterdir() if p.read_bytes() == b"other car"]
    car.FOLDER = keep

# коробка: сама ответила; молчит, но настройка есть в прежней версии; ничего нет
import gearbox
with tempfile.TemporaryDirectory() as t:
    root = machine(t)
    car.LOCAL = root / "nowhere"
    k = link(root)
    gearbox.known = lambda: ("1.2.3.4 cfg\n", "да")
    assert ins.gearbox_setting(k, ins.look(k)) == ("1.2.3.4 cfg\n", "да")
    def silent():
        raise SystemExit("Шлюз машины не нашёлся: проверьте")
    gearbox.known = silent
    assert ins.gearbox_setting(k, ins.look(k)) == (None, "будет -- (Шлюз машины не нашёлся)")
    k.close()
    install(root, v1)
    k = link(root)
    assert ins.gearbox_setting(k, ins.look(k))[0] == "cfg v1"
    k.close()

# самопроверка после перезапуска: что работает, что нет, что ещё рано
def check_up(plugin="", service="", processes="  77 nbt_sensors /dev/shmem/nbt-sensors", memory="CPU:X86 FreeMem:400Mb/1024Mb", **changes):
    s = {"installed": True, "disabled": False, "selected": "a", "started": "a", "running": "a", "best": "", "carplay": True,
         "slots": {"a": {"there": True, "incomplete": False, "proven": True, "tries": "0", "version": "v1"}, "b": {"there": False, "incomplete": False, "proven": False, "tries": "0", "version": "?"}}}
    s.update(changes)
    return ins.check_up(s, plugin, service, processes, memory)
words = lambda lines, mark: " | ".join(t for ok, t in lines if ok is mark)
assert '", "'.join(ins.DATA) == " ".join((car.ROOT / "native/shared.hpp").read_text().split('n[] = {"')[1].split('"}')[0].split()), "список данных разошёлся с native/shared.hpp"
names = "".join("NBT_SENSORS 5 car data: %s 0\n" % n for n in ins.DATA)
fine = check_up(plugin="NBT_SENSORS 1 create 0\n" + names, service="NBT_SENSORS 1 drawing program started, demo 0\nNBT_SENSORS 2 tyres, raw: 60 61 62 63 / 24 25 26 27 0\nNBT_SENSORS 3 gearbox: first answer, C 48\nNBT_SENSORS 3 frame, KB 98\n")
assert not words(fine, False) and not words(fine, None) and len(fine) >= 8, fine
young = check_up(slots={**{"a": {"there": True, "incomplete": False, "proven": False, "tries": "1", "version": "v1"}, "b": {"there": False, "incomplete": False, "proven": False, "tries": "0", "version": "?"}}})
assert not words(young, False) and "две минуты" in words(young, None)                       # рано судить: не ошибка
assert "перезапуск" in words(check_up(running=None, started=None), None) and "перезапуск" in words(check_up(selected="b"), None)
assert "запасная" in words(check_up(running="b"), False)
for state, word in (("none", "непригодны"), ("unsafe", "счётчик"), ("restarts", "перезапускался"), ("disabled", "выключен")):
    assert word in words(check_up(running=state), False), state
assert "программа рисования" in words(check_up(processes="     pid Arguments"), False)
assert "программа рисования" in words(check_up(plugin="NBT_SENSORS 9 drawing program ended, status 11\n"), False)
assert "нет: температура салона" in words(check_up(plugin=names.replace("NBT_SENSORS 5 car data: sensors.temperatureInterior 0\n", "")), None)
assert "шины" in words(check_up(service="NBT_SENSORS 2 tyres: not what was expected 0\n"), False)
assert "шины" in words(check_up(service="NBT_SENSORS 2 tyres, raw: 65534 65534 65534 65534 / 65534 65534 65534 65534 0\n"), None)
assert "нет связи со шлюзом" in words(check_up(service="NBT_SENSORS 2 gearbox: no connection to 12034\n"), None)
assert "молчит" in words(check_up(service="NBT_SENSORS 2 gearbox: first answer, C 48\nNBT_SENSORS 9 gearbox: connected, but silent 1\n"), None)      # важно последнее, а не первое
assert "коробка отвечает" in words(check_up(service="NBT_SENSORS 2 gearbox: no connection to 12034\nNBT_SENSORS 9 gearbox: answers again, C 60\n"), True)
assert "страниц" in words(check_up(), None) and "память" in words(check_up(memory="FreeMem:60Mb/1024Mb"), False)
assert "CarPlay" not in words(check_up(carplay=False), False)
assert not check_up(installed=False)                                                         # не установлен: проверять нечего

# ожидание перезапуска: NBT пропадает и возвращается, отметка появляется позже
with tempfile.TemporaryDirectory() as t:
    root = machine(t)
    install(root, v1)
    steps = iter(["still old", "down", "down", "up", "up", "marked"] + ["marked"] * 9)
    now = {"at": ""}
    def dial(*_):
        now["at"] = next(steps)
        if now["at"] == "down":
            raise SystemExit("не отвечает")
        if now["at"] in ("up", "marked"):
            (root / "fs/ram3/nbt-sensors-info").write_text("running=a\nselected=a\n")
            (root / OURS[0] / "slot-a/tries").write_text("0" if now["at"] == "marked" else "1")
            if now["at"] == "marked":
                (root / OURS[0] / "slot-a/proven").write_text("yes")
        return link(root)
    out = []
    ins.STEP = 0
    assert ins.wait_restart(dial, say=lambda *a: out.append(" ".join(map(str, a))), limit=30) is True and now["at"] == "marked"
    assert any("Дождался" in l for l in out)
    steps = itertools.repeat("down")
    assert ins.wait_restart(dial, say=out.append, limit=0.05) is False                        # не дождались: не вечно
    ins.cancel.set(); assert ins.wait_restart(dial, say=out.append, limit=30) is False; ins.cancel.clear()

# команды целиком: без проверки и без слова владельца ничего не пишется
said, answers, state = [], [], {"ok": True}
with tempfile.TemporaryDirectory() as t:
    root = machine(t)
    before = everything(root)
    ins.connect = lambda *_: link(root)
    ins.fetch = lambda k: "text"
    ins.report = lambda text: state["ok"]
    ins.package = lambda *_: v1
    ins.gearbox_setting = lambda *_: (None, "--")
    ins.PAUSE = 0
    ins.ask = lambda text: (said.append(text), answers.pop(0))[1]
    ins.print = lambda *a, **_: said.append(" ".join(map(str, a)))
    ins.command("install", "", 22, dry=True); assert everything(root) == before and not answers
    answers[:] = ["да"]; ins.command("install", "", 22, dry=False); assert everything(root) == before      # нужно слово целиком
    state["ok"] = False
    try:
        ins.command("install", "", 22, dry=False)
        raise SystemExit("поставил, хотя не подходит")
    except SystemExit as error:
        assert "не подходит" in str(error)
    assert everything(root) == before
    state["ok"] = True
    answers[:] = ["Установить "]; ins.command("install", "", 22, dry=False); assert loader(root) == "a" and slot_is(root, "a", v1)
    ins.command("status", "", 22, dry=False); assert any("v1" in l for l in said)
    answers[:] = [""]; ins.command("uninstall", "", 22, dry=False); assert loader(root) == "a"
    answers[:] = ["удалить"]; ins.command("uninstall", "", 22, dry=False); assert everything(root) == before

# проверка машины той же связью: длинная команда проходит через LOOP без потерь
with tempfile.TemporaryDirectory() as t:
    root = machine(t)
    k = link(root)
    text, files = car.parse(k.run(car.script(t)))
    assert "<id>211</id>" in text
    k.close()
    # и настоящий вызов программы, вместо ssh поддельный
    (root / "bin").mkdir()
    (root / "bin/ssh").write_text('#!/bin/sh\nfor last; do :; done\nexec %s -c "$last"\n' % SHELL)
    (root / "bin/ssh").chmod(0o755)
    out = subprocess.run([sys.executable, str(car.ROOT / "tools/car.py"), "status"], stdout=subprocess.PIPE, stderr=subprocess.STDOUT, env={**os.environ, "PATH": t + "/bin:" + os.environ["PATH"]}, timeout=30)
    assert out.returncode == 0 and "Плагин не установлен" in out.stdout.decode(), out.stdout.decode()
# сами себе не мешаем, а чужой плагин с тем же номером мешает
mine = "<plugin>\n  <name>NbtSensors</name><id>223</id>\n</plugin>"
free = lambda text: [ok for ok, line in car.verdict({}, {}, text, None, True, None, 9999) if "номер" in line] == [True]
assert free(mine) and not free(mine + mine.replace("NbtSensors", "Other")) and not free(mine.replace("NbtSensors", "Other"))
print("installer: all passed")
