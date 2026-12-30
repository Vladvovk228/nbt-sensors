"""Установка плагина в машину и полное удаление. Запускается через tools/car.py: install, uninstall, status, off, on.

Что меняется в машине: только две наши папки, NbtSensorsRT (версии) и Plugins/NbtSensors (загрузчик). Прошивка, кодировки,
CarPlay и файлы BMW не трогаются, процессы не останавливаются. Каждый файл пишется рядом как .tmp, читается обратно,
сверяется и только потом переименовывается. Версия ложится в неработающий слот под отметкой incomplete; выбор слота
и манифест пишутся последними. Поэтому обрыв связи в любой момент оставляет прежнюю версию или чистый iDrive.
"""
import hashlib
import re
import struct
import threading
import time
import zipfile

import car
from car import ROOT, connect, fetch, report

RT, PLUGIN = car.RW + "/NbtSensorsRT", car.RW + "/Plugins/NbtSensors"
RAM = "/fs/ram3/nbt-sensors"
PROBE = RAM + "-probe"
PATIENCE = 20
PAUSE = 15   # секунд: столько fs-qnx6 может держать записанное в памяти
SLOT = {"libNbtSensorsMain.so": 0o755, "nbt_sensors": 0o755, "NbtSensors.xml": 0o644, "NbtSensors_Texts.zip": 0o644, "NbtSensors_Images.zip": 0o644,
        "assets.bin": 0o644}
OPTIONAL = ("tyres.cfg", "gearbox.cfg")              # нет в новой версии: убираем и из слота
MARKS = ("incomplete", "proven", "tries", "version")
LOADER = {"libNbtSensors.so": 0o755, "NbtSensors.manifest": 0o644}   # манифест последним: без него iDrive плагина не видит
# что плагин просит у iDrive (native/shared.hpp)
DATA = {"driving.speedActual": "скорость", "driving.gear": "передача", "engine.temperature": "масло и антифриз", "sensors.temperatureExterior": "температура на улице",
        "sensors.fuel": "запас хода", "sensors.battery": "заряд АКБ", "sensors.temperatureInterior": "температура салона", "engine.RPMSpeed": "обороты"}
STEP = 10                          # секунд между попытками, пока ждём перезапуска
cancel = threading.Event()         # перестать ждать
ask = input
unfinished = ""   # что сказать, если прервут прямо сейчас
HALF = "Незаконченная версия помечена и не запустится. Повторите установку."
WHOLE = "Версия уже записана целиком и запустится после перезапуска NBT. Не нужна: «Удалить» (uninstall)."
GONE = "Удаление не закончено, повторите его."
STATUS = "py -3 tools\\car.py status"


class Problem(Exception):
    pass


class Writer:
    """Единственное место, откуда в машине что-то меняется."""

    def __init__(self, link):
        self.link = link

    @staticmethod
    def own(path):
        inside = any(path == d or path.startswith(d + "/") for d in (RT, PLUGIN)) or path == PROBE
        if not inside or not re.fullmatch(r"[A-Za-z0-9_./-]+", path) or ".." in path:
            raise AssertionError("не наша папка: " + path)
        return path

    def do(self, command):
        if b"@@OK" not in self.link.run(command + " && echo @@OK"):
            raise Problem("команда не выполнилась: " + command)

    def folder(self, path):
        self.do("mkdir -p %s%s" % (self.link.root, self.own(path)))

    def remove(self, path):
        self.do("rm -f %s%s" % (self.link.root, self.own(path)))

    def drop_folder(self, path):
        """Только пустую. Возвращает, что в ней осталось чужого. Команды rmdir в машине нет."""
        full = self.link.root + self.own(path)
        left = self.link.run("ls -A %s" % full).decode("utf-8", "replace").split()
        if not left:
            self.do("rm -r %s" % full)
        return [path + "/" + n for n in left]

    def put(self, path, data, mode):
        """False: точно такой файл там уже есть."""
        full = self.link.root + self.own(path)
        if self.link.run("cat %s 2>/dev/null" % full) == data and data:
            self.do("chmod %o %s" % (mode, full))
            return False
        self.link.send(full + ".tmp", data)
        if self.link.run("cat %s.tmp 2>/dev/null" % full) != data:
            self.remove(path + ".tmp")
            raise Problem("файл %s после записи не совпал" % path.rsplit("/", 1)[1])
        self.do("chmod %o %s.tmp && mv %s.tmp %s" % (mode, full, full, full))
        return True


def package(program, font, gearbox):
    """Файлы версии. program: HmiMain3D машины, font: её шрифт, gearbox: строка настройки; чего нет, то заменяется запасным."""
    with zipfile.ZipFile(ROOT / "dist/nbt-sensors-emulator.zip") as z:
        slot = {n: (z.read("slot/" + n), mode) for n, mode in SLOT.items()}
        plugin = {n: (z.read("plugin/" + n), mode) for n, mode in LOADER.items()}
        art = z.read("art.bin")
    if font:
        try:
            import fonts
            slot["assets.bin"] = (fonts.build(art, font), 0o644)
        except (ImportError, ValueError, OSError):
            pass   # похожий открытый шрифт, о нём сказано в проверке
    try:
        import tyres
        slot["tyres.cfg"] = (tyres.config(program or b"").encode(), 0o644)
    except (ValueError, struct.error, IndexError):
        pass
    if gearbox:
        slot["gearbox.cfg"] = (gearbox.encode(), 0o644)
    whole = hashlib.sha256(b"".join(n.encode() + slot[n][0] for n in sorted(slot))).hexdigest()
    return {"slot": slot, "plugin": plugin, "version": time.strftime("%Y-%m-%d ") + whole[:8]}


def look(link):
    """Что сейчас стоит в машине. Только чтение."""
    def text(path):
        return link.run("cat %s%s 2>/dev/null" % (link.root, path)).decode("utf-8", "replace").strip()

    def there(path):
        return b"@@YES" in link.run("if test -f %s%s; then echo @@YES; fi" % (link.root, path))

    info = dict(re.findall(r"(\w+)=(\S+)", text(RAM + "-info")))
    slots = {}
    for s in "ab":
        d = RT + "/slot-" + s
        slots[s] = {"there": there(d + "/libNbtSensorsMain.so"), "incomplete": there(d + "/incomplete"), "proven": there(d + "/proven"),
                    "tries": text(d + "/tries") or "0", "version": text(d + "/version") or "?"}
    return {"installed": there(PLUGIN + "/NbtSensors.manifest"), "disabled": there(RT + "/disabled"), "selected": "b" if text(RT + "/slot")[:1] == "b" else "a",
            "running": info.get("running"), "started": info.get("selected"), "carplay": there(car.RW + "/Plugins/NbtAndroidAuto/NbtAndroidAuto.manifest"), "slots": slots, "best": text(RT + "/best")}


def check_up(s, plugin, service, processes, memory):
    """Самопроверка: [(True работает, False сломано, None судить рано; пояснение)]. Входные данные: look, два журнала, pidin."""
    if not s["installed"]:
        return []
    out = []
    add = lambda ok, text: out.append((ok, text))
    if s["running"] in ("disabled", "none", "unsafe", "restarts"):
        add(False, {"disabled": "плагин выключен флешкой или кнопкой «Выключить»", "none": "загрузчик отказался: обе версии непригодны",
                    "unsafe": "загрузчик отказался: не смог надёжно записать счётчик запусков", "restarts": "загрузчик отказался: iDrive несколько раз перезапускался подряд"}[s["running"]])
        return out
    if not s["running"] or s["started"] != s["selected"]:
        add(None, "NBT после установки ещё не перезапускали: до перезапуска проверять нечего")
        return out
    x = s["slots"][s["running"]]
    if s["running"] != s["selected"]:
        add(False, "работает запасная версия (слот %s): новая не доработала до отметки" % s["running"])
    else:
        add(True, "загрузчик запустил версию %s, слот %s" % (x["version"], s["running"]))
    marked = x["proven"] and x["tries"] == "0"
    add(True if marked else None, "проработала две минуты без сбоя" if marked else "отметки «работает» ещё нет: она ставится через две минуты после запуска")
    alive, broken = "nbt_sensors" in processes, [w for w in ("drawing program ended", "cannot start", "giving up", "hangs") if w in plugin]
    broken += [w for w in ("missing", "damaged", "does not fit") if w in service]
    add(alive and not broken, "программа рисования работает" if alive and not broken else "программа рисования: " + ("были сбои (%s)" % ", ".join(broken) if broken else "не запущена"))
    got = [n for n in DATA if "car data: " + n in plugin]
    lost = [n for n in DATA if n not in got]
    add(True if not lost else None, "данные машины: пришли все %d" % len(DATA) if not lost else "данные машины: пришло %d из %d, пока нет: %s" % (len(got), len(DATA), ", ".join(DATA[n] for n in lost)))
    raw = re.findall(r"tyres, raw: ([\d ]+) / ([\d ]+)", service)
    if "tyres: cannot read" in service or "tyres: not what" in service or "tyres: this iDrive" in service:
        add(False, "шины: память iDrive не читается, на экране будет --")
    else:
        moving = bool(raw) and any(int(n) < 65534 for n in " ".join(raw[-1]).split()[:8])
        add(True if moving else None, "шины: данные есть" if moving else "шины: датчики начнут передавать на ходу")
    box = re.findall(r"gearbox: ([a-z ,]+)", service)
    if not box:
        add(None, "коробка: спросим, когда двигатель работает и открыта страница «Датчики»")
    elif "answer" in box[-1] and "nobody" not in box[-1]:
        add(True, "коробка отвечает")
    else:
        add(None, "коробка: " + ("связь есть, но она молчит или отказывает" if any(w in box[-1] for w in ("silent", "refused", "closed")) else "нет связи со шлюзом машины"))
    page = "frame, KB" in service
    add(True if page else None, "страница открывалась и рисуется" if page else "страницу «Датчики» ещё не открывали")
    m = re.search(r"FreeMem:(\d+)", memory)
    if m:
        add(int(m[1]) >= 100, "свободная память NBT: %s МБ" % m[1])
    if s["carplay"]:
        add(True, "файлы CarPlay на месте")
    return out


def wait_restart(dial, say=print, limit=900):
    """Ждёт, пока NBT перезапустят и версия получит отметку. dial: новая связь. False: не дождались или попросили не ждать."""
    end, seen = time.monotonic() + limit, None
    while time.monotonic() < end and not cancel.wait(STEP):
        try:
            link = dial()
        except SystemExit:
            continue                      # перезапускается
        try:
            s = look(link)
        except ValueError:
            continue
        finally:
            link.close()
        if not s["running"] or s["started"] != s["selected"]:
            continue                      # ещё не перезапускали
        if seen is None:
            seen = time.monotonic()
            say("Дождался: NBT перезапущен. Ещё две минуты, чтобы версия показала себя. Откройте пока страницу «Датчики».")
        x = s["slots"].get(s["running"])
        if x is None or (x["proven"] and x["tries"] == "0") or time.monotonic() - seen > 240:
            return True
    return False


def target(s):
    """Куда ставить: в слот, который не работает. Иначе берём тот, где нет проверенной версии."""
    if s["running"] in ("a", "b"):
        return "b" if s["running"] == "a" else "a"
    return "b" if s["slots"]["a"]["proven"] and not s["slots"]["a"]["incomplete"] else "a"


def describe(s):
    lines = []
    for name, x in s["slots"].items():
        if x["there"] or x["incomplete"]:
            limit = 9 if x["proven"] else 1
            what = "установка не закончена, запускаться не будет" if x["incomplete"] else \
                "запущена, отметки «работает» ещё нет (она ставится через две минуты)" if s["running"] == name and not x["proven"] and x["tries"] == "1" else \
                "много коротких включений подряд, поэтому не запускается: «Включить» (on) вернёт" if x["proven"] and (not x["tries"].isdigit() or int(x["tries"]) >= limit) else \
                "не доработала до отметки, больше не запускается: поставьте заново" if not x["tries"].isdigit() or int(x["tries"]) >= limit else \
                "проверена: работала дольше двух минут" if x["proven"] else "ещё не запускалась"
            lines.append("Слот %s: версия %s, %s%s" % (name, x["version"], what, ", выбран" if name == s["selected"] else ""))
    if not s["installed"]:
        lines.append("Плагин не установлен")
    now = {"a": "слот a", "b": "слот b", "none": "ничего, обе версии непригодны", "disabled": "ничего, плагин выключен",
           "unsafe": "ничего: не удалось надёжно записать счётчик запусков, без него плагин не включается",
           "restarts": "ничего: iDrive перезапускался несколько раз подряд, до перезагрузки NBT плагин отдыхает"}
    if s["running"]:
        lines.append("С последнего включения работает: " + now.get(s["running"], s["running"]))
    if s["disabled"]:
        lines.append("Плагин выключен, файлы на месте")
    if s["best"]:
        lines.append("Рекорды 0-100 и 100-200: " + s["best"])
    return lines


def probe(link):
    """Доходят ли до машины файлы байт в байт. Пробуем в RAM и безобидным текстом: если оболочка примет его за команды,
    ничего не случится (двоеточие в ней ничего не делает)."""
    data = b": nbt-sensors probe\n" * 300
    watch = link.limit(PATIENCE)
    try:
        link.send(link.root + PROBE, data)
        good = link.run("cat %s%s 2>/dev/null" % (link.root, PROBE)) == data
    except ValueError:
        good = False
    finally:
        watch.cancel()
    if good:
        Writer(link).remove(PROBE)
    else:
        raise Problem("файлы не передаются как надо")


def install(link, p, say=print, pause=None):
    global unfinished
    unfinished = ""
    probe(link)
    s = look(link)
    slot = target(s)
    w, d = Writer(link), RT + "/slot-" + slot
    say("Пишу в слот %s" % slot)
    unfinished = HALF + (" Прежняя версия цела." if s["slots"]["b" if slot == "a" else "a"]["there"] else "")
    w.folder(d)
    w.put(d + "/incomplete", b"x\n", 0o644)
    for name in ("proven", "tries", *(n for n in OPTIONAL if n not in p["slot"])):
        w.remove(d + "/" + name)
    for name, (data, mode) in p["slot"].items():
        new = w.put(d + "/" + name, data, mode)
        say("  %-24s %7d байт, %s" % (name, len(data), "записан и сверен" if new else "уже такой"))
    w.put(d + "/version", (p["version"] + "\n").encode(), 0o644)
    w.folder(PLUGIN)
    w.put(PLUGIN + "/libNbtSensors.so", *p["plugin"]["libNbtSensors.so"])
    w.remove(d + "/incomplete")
    if s["installed"]:
        unfinished = WHOLE       # манифест уже есть: новую версию включает эта запись
    w.put(RT + "/slot", (slot + "\n").encode(), 0o644)
    w.put(PLUGIN + "/NbtSensors.manifest", *p["plugin"]["NbtSensors.manifest"])
    unfinished = WHOLE
    settle(link, say, pause)
    unfinished = ""
    return slot


def uninstall(link, say=print, pause=None):
    """Список оставшихся чужих файлов; None: плагина и не было."""
    global unfinished
    unfinished = ""
    folders = [d for d in (PLUGIN, RT + "/slot-a", RT + "/slot-b", RT) if b"@@YES" in link.run("if test -d %s%s; then echo @@YES; fi" % (link.root, d))]
    if not folders:
        return None
    w, left = Writer(link), []
    unfinished = GONE
    names = {PLUGIN: ("NbtSensors.manifest", "libNbtSensors.so"), RT: ("slot", "disabled", "best")}   # манифест первым
    for d in folders:
        for n in names.get(d, (*SLOT, *OPTIONAL, *MARKS)):
            w.remove(d + "/" + n)
            w.remove(d + "/" + n + ".tmp")
        say("  удаляю " + d)
        left += [f for f in w.drop_folder(d) if f not in folders]
    settle(link, say, pause)
    unfinished = ""
    return left


def switch(link, on):
    if on:
        Writer(link).remove(RT + "/disabled")
        for name, x in look(link)["slots"].items():      # проверенной версии прощаем накопленные короткие включения
            if x["proven"] and not x["incomplete"]:
                Writer(link).remove(RT + "/slot-%s/tries" % name)
    else:
        Writer(link).put(RT + "/disabled", b"x\n", 0o644)


def settle(link, say, pause):
    link.run("sync 2>/dev/null")
    pause = PAUSE if pause is None else pause
    if pause:
        say("Жду %d секунд, чтобы всё точно легло в память. Зажигание не выключайте." % pause)
        time.sleep(pause)


def local(name):
    f = car.FOLDER / name
    return f.read_bytes() if f.is_file() else None


def gearbox_setting(link, s):
    """(строка настройки или None, пояснение). Коробку спрашивает сам ноутбук через шлюз, только чтение."""
    import gearbox
    f = car.LOCAL / "gearbox.cfg"
    if f.is_file():
        return f.read_text(), "да, настройка из gearbox.py"
    try:
        return gearbox.known()
    except (OSError, SystemExit) as error:
        old = link.run("cat %s%s/slot-%s/gearbox.cfg 2>/dev/null" % (link.root, RT, s["selected"])).decode("ascii", "replace")
        return (old, "да, настройка прежней версии") if old.strip() else (None, "будет -- (%s)" % str(error).split(":")[0])


def command(what, ip, port, dry):
    link = connect(ip, port, car.LOOP)
    global unfinished
    unfinished = ""
    try:
        if what == "install":
            if not report(fetch(link)):
                raise SystemExit("Плагин к этой прошивке не подходит, ставить нельзя. В машине ничего не изменено.")
            s = look(link)
            setting, note = gearbox_setting(link, s)
            p = package(car.readable(local("HmiMain3D")), local("Frutiger.ttf"), setting)
            print("\nСейчас в машине:\n  " + "\n  ".join(describe(s)))
            print("\nБудет сделано:\n  версия %s, %d файлов, %d КБ, в слот %s: %s/slot-%s" % (p["version"], len(p["slot"]), sum(len(b) for b, _ in p["slot"].values()) // 1024, target(s), RT, target(s)))
            print("  загрузчик в %s\n  шины: %s, коробка: %s" % (PLUGIN, "да" if "tyres.cfg" in p["slot"] else "будет --", note))
            print("  прошивка, кодировки, CarPlay и файлы BMW не меняются")
            if dry:
                print("\nЭто был только просмотр, в машине ничего не изменено.")
                return
            if ask("\nНапишите УСТАНОВИТЬ, чтобы продолжить, или просто Enter для отмены: ").strip().casefold() not in ("установить", "install"):
                print("Отменено, в машине ничего не изменено.")
                return
            install(link, p, print)
            print("\nГотово. Плагин появится после перезапуска NBT, машина при этом стоит.\nПерезапустить: держать кнопку громкости около 30 секунд. Через три минуты после этого:  %s" % STATUS)
            return True
        elif what == "uninstall":
            print("Сейчас в машине:\n  " + "\n  ".join(describe(look(link))))
            if ask("\nБудут удалены обе версии, настройки и рекорды. Напишите УДАЛИТЬ или просто Enter для отмены: ").strip().casefold() not in ("удалить", "uninstall"):
                print("Отменено, в машине ничего не изменено.")
                return
            left = uninstall(link, print)
            print("Плагина в машине и не было." if left is None else "Удалено. Из меню пропадёт после перезапуска NBT." + ("\nНе наши файлы оставил: " + ", ".join(left) if left else ""))
        elif what == "status":
            s = look(link)
            lines = describe(s)
            memory, processes, plugin, service = (link.run(c + " 2>/dev/null").decode("utf-8", "replace") for c in (
                "pidin info", "pidin -p nbt_sensors ar", "cat %s%s.log" % (link.root, RAM), "cat %s%s-svc.log" % (link.root, RAM)))
            found = check_up(s, plugin, service, processes, memory)
            # сеть глазами NBT: по ней видно, где шлюз и почему до него не достучаться. Последней: если зависнет, остальное уже есть
            watch = link.limit(PATIENCE)
            try:
                lib = "LD_LIBRARY_PATH=/lib:/usr/lib:/opt/sys/lib:/boot/lib:/proc/boot"   # сетевые утилиты QNX без него не грузят libsocket
                net = link.run("; ".join("echo '# %s'; %s %s 2>&1" % (c, lib, c) for c in ("ifconfig", "netstat -rn", "netstat -in", "pfctl -s rules", "pfctl -s nat"))).decode("utf-8", "replace")
            except ValueError:
                net = "сеть: не ответила"
            finally:
                watch.cancel()
            if found:
                lines += ["", *({True: "  да   ", False: "  НЕТ  ", None: "  --   "}[ok] + text for ok, text in found), "",
                          "Есть неполадки: пришлите файл журналов." if any(ok is False for ok, _ in found) else "Всё работает." if all(ok for ok, _ in found) else "Ошибок нет. Строки с -- пока проверить нельзя."]
            print("\n".join(lines))
            car.FOLDER.mkdir(parents=True, exist_ok=True)
            (car.FOLDER / "status.txt").write_text("\n".join(lines) + "\n\n" + "\n".join((memory, processes, plugin, service, net)), encoding="utf-8")
            print("Журналы:", car.FOLDER / "status.txt")
        else:
            if not look(link)["installed"]:
                raise SystemExit("Плагин не установлен")
            unfinished = "Повторите то же самое."
            switch(link, what == "on")
            settle(link, print, None)
            unfinished = ""
            print("Плагин %s со следующего перезапуска NBT." % ("включится" if what == "on" else "выключится"))
    except (Problem, ValueError) as error:
        raise SystemExit("Не получилось: %s. %s" % (error, unfinished or "В машине ничего не изменено.")) from None
    except KeyboardInterrupt:
        raise SystemExit("\nОстановлено. " + (unfinished or "В машине ничего не изменено.")) from None
    finally:
        link.close()
