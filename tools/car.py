"""Плагин и ваш NBT. Команды check, tyres, report и status ТОЛЬКО ЧИТАЮТ, в машине ничего не меняется.

  py -3 tools\\car.py check [--port 31] [--ip 169.254.199.99]
  py -3 tools\\car.py tyres [--port 31]           давление и температура шин вживую
  py -3 tools\\car.py report      разобрать ещё раз уже прочитанное, без машины

  py -3 tools\\car.py install --dry-run    показать, что будет сделано, ничего не записывая
  py -3 tools\\car.py install      проверить и поставить; перед записью спросит (tools/installer.py)
  py -3 tools\\car.py status       что стоит, что работает, журналы
  py -3 tools\\car.py off | on     выключить или включить, не удаляя
  py -3 tools\\car.py uninstall    удалить полностью; перед удалением спросит

Пароль спросит сам ssh, вводите его вы; программа его не видит. Ответ машины остаётся в local/car (в git не попадает).
"""
import argparse
import hashlib
import os
import pathlib
import re
import struct
import subprocess
import sys
import threading
import time
import zipfile

PACKED = getattr(sys, "_MEIPASS", None)   # установщик одним файлом: ресурсы внутри него, результаты в папке пользователя
ROOT = pathlib.Path(PACKED) if PACKED else pathlib.Path(__file__).resolve().parent.parent
LOCAL = pathlib.Path(os.environ.get("LOCALAPPDATA", ROOT), "nbt-sensors") if PACKED else ROOT / "local"
sys.path.insert(0, str(ROOT / "tools"))
from elf import symbols

ID = 223
FOLDER = LOCAL / "car"
RW = "/var/opt/hmi/data/rw"
FONT = "/opt/hmi/data/ro/common/font/Frutiger.ttf"
LOADER = "/usr/lib/ldqnx.so.2"
# имя: где искать, берётся первый найденный
WANTED = {
    "libAppFramework.A.so": ["/opt/hmi/lib"], "libCoreFramework.A.so": ["/opt/hmi/lib"],
    "libc.so.3": ["/lib", "/usr/lib", "/boot/lib", "/proc/boot", "/opt/sys/lib"],
    "libsocket.so.3": ["/lib", "/usr/lib", "/opt/sys/lib", "/boot/lib", "/proc/boot"],
    "Frutiger.ttf": [FONT.rsplit("/", 1)[0]], "HmiMain3D": ["/opt/hmi/bin/zipped", "/boot/bin", "/opt/hmi/bin", "/*/bin", "/opt/*/bin", "/opt/*/*/bin", "/fs/sda?/bin", "/fs/sda?/*/bin", "/fs/sda?/*/*/bin", "/proc/boot"],
}
OPTIONS = ["-oHostKeyAlgorithms=+ssh-rsa", "-oPubkeyAcceptedAlgorithms=+ssh-rsa", "-oMACs=+hmac-sha1",
           "-oPreferredAuthentications=password,keyboard-interactive", "-oPubkeyAuthentication=no", "-oServerAliveInterval=15", "-oServerAliveCountMax=8"]


# Читает память процесса с целой страницы; пишет только в ответ
READ = "dd if=%s/proc/%d/as bs=4096 skip=%d count=%d 2>/dev/null"
# Команды для записи принимает этот цикл, а не сама оболочка: read берёт из связи ровно одну строку, а оболочка может
# прочитать с запасом и принять начало файла за команды
LOOP = 'while read -r l; do eval "$l"; done'
PART, SLOW = 65536, 90   # байт за раз; секунд на одну часть, дольше: связь считаем оборванной
BASE = 0x8048000   # с этого адреса лежит HmiMain3D


class Car:
    """Одна связь на всё: пароль спрашивается один раз, команды идут по очереди."""

    def __init__(self, command, root=""):
        self.root, self.n = root, 0
        self.p = command if hasattr(command, "stdin") else subprocess.Popen(command, stdin=subprocess.PIPE, stdout=subprocess.PIPE)   # или готовая связь: remote.py

    def talk(self, line, payload=b""):
        """Команда и, если есть, байты для неё. Одним куском: оболочка, которая читает с запасом, выдаст себя сразу."""
        self.n += 1
        end = b"\n@@DONE%d\n" % self.n
        try:
            self.p.stdin.write(("%s; echo; echo @@DONE%d\n" % (line, self.n)).encode() + payload)
            self.p.stdin.flush()
        except OSError:
            raise ValueError("связь прервалась") from None
        out = bytearray()
        while not out.endswith(end):
            part = self.p.stdout.read1(1 << 16)
            if not part:
                raise ValueError("связь прервалась")
            out += part
        return bytes(out[:-len(end)])

    def run(self, command):
        return self.talk(command)

    def send(self, path, data):
        """Файл в машину, частями. dd берёт из этой же связи ровно столько байт, сколько сказано; остальное читает оболочка."""
        for at in range(0, max(len(data), 1), PART):
            part = data[at:at + PART]
            watch = self.limit(SLOW)
            try:
                self.talk("dd ibs=1 obs=4096 count=%d 2>/dev/null %s %s" % (len(part), ">>" if at else ">", path), part)
            finally:
                watch.cancel()

    def limit(self, seconds):
        """Оборвать связь, если не уложились; cancel() отменяет."""
        t = threading.Timer(seconds, self.p.kill)
        t.daemon = True
        t.start()
        return t

    def close(self):
        try:
            self.p.stdin.close()
        except OSError:
            pass
        self.p.wait(10)

    def hmi_pid(self):
        m = re.search(rb"(\d+)\s+\S*HmiMain3D", self.run("pidin -p HmiMain3D ar 2>/dev/null"))
        if not m:
            raise ValueError("iDrive (HmiMain3D) не запущен")
        return int(m[1])

    def read(self, pid, address, size):
        page = address // 4096
        data = self.run(READ % (self.root, pid, page, (address + size - 1) // 4096 - page + 1))
        return data[address - page * 4096:][:size]

    def program(self, pid):
        """HmiMain3D из памяти: в машине сам файл после запуска не виден."""
        data = self.read(pid, BASE, 0x2000000)
        return from_memory(data) if data[:4] == b"\x7fELF" else None


def from_memory(data):
    """Снимок памяти как файл ELF: каждый кусок программы лежит там же, где в памяти."""
    d = bytearray(data)
    at, size, count = struct.unpack_from("<I", d, 28)[0], *struct.unpack_from("<HH", d, 42)
    for i in range(count):
        p = at + i * size
        start, length = struct.unpack_from("<I", d, p + 8)[0], struct.unpack_from("<I", d, p + 16)[0]
        if BASE <= start < BASE + len(d):
            struct.pack_into("<I", d, p + 4, start - BASE)
            struct.pack_into("<I", d, p + 16, min(length, BASE + len(d) - start))
    struct.pack_into("<I", d, 32, 0)          # таблицы разделов в памяти нет
    struct.pack_into("<HH", d, 48, 0, 0)
    return bytes(d)


def wheels(link, pid, program):
    """[(бар, градусы)] в порядке iDrive или пояснение, почему нет."""
    import tyres
    f = tyres.find(program)
    word = link.read(pid, f["pointer"], 4)
    if len(word) < 4:
        return "память iDrive не читается"
    address = struct.unpack("<I", word)[0]
    if not address:
        return "iDrive их ещё не открывал: зайдите в «Состояние а/м»"
    thing = link.read(pid, address, 0x60)
    if len(thing) < 0x60 or struct.unpack_from("<I", thing)[0] != f["type"]:
        return "не то, что ожидалось"
    temp, bar = (struct.unpack_from("<4H", thing, f[k]) for k in ("temp", "bar"))
    return [(b / 10 if b < 0xFFFE else None, t - 40 if t < 0xFFFE else None) for b, t in zip(bar, temp)]


def script(root=""):
    """Что выполняется в машине. В её оболочке нет head, printf и which."""
    text = ["uname -a", f"ls -l {root}{LOADER} {root}/fs {root}/opt/hmi/lib {root}{RW} {root}{RW}/Plugins 2>/dev/null",
            "echo @@DF", f"df -k {root}{RW} 2>/dev/null", "echo @@DFEND", "df -k 2>/dev/null", f"ls -l {root}/boot/bin {root}/boot/lib 2>/dev/null", f"cat {root}{RW}/Plugins/*/*.manifest 2>/dev/null",
            f"cat {root}/fs/ram3/nbt-aa-trip 2>/dev/null", "pidin info 2>/dev/null", "pidin -p HmiMain3D ar 2>/dev/null"]
    files = []
    for name, folders in WANTED.items():
        files.append(f"for f in {' '.join(root + d + '/' + name for d in folders)}; do if test -f $f; then "
                     "set -- $(ls -lL $f); echo; echo \"@@FILE $f $5\"; cat $f; break; fi; done")
    return "; ".join(["echo @@TEXT", *text, *files, "echo", "echo @@END"])


def parse(out):
    """(текст, {путь: содержимое}). ValueError, если ответ оборван."""
    out = out[max(out.find(b"@@TEXT"), 0):]
    if not out.startswith(b"@@TEXT") or not out.rstrip().endswith(b"@@END"):
        raise ValueError("ответ машины неполный")
    mark = re.compile(rb"\n@@FILE (\S+) (\d+)\n")
    m = mark.search(out)
    text, files = out[6:m.start() if m else len(out)], {}
    while m:
        size = int(m[2])
        body = out[m.end():m.end() + size]
        if len(body) != size:
            raise ValueError("файл %s пришёл не целиком" % m[1].decode())
        files[m[1].decode()] = body
        end = m.end() + size
        m = mark.match(out, end)
        if not m and not out.startswith(b"\n@@END", end):
            raise ValueError("ответ машины испорчен")
    return text.decode("utf-8", "replace"), files


def free_kb(text):
    """Свободное место раздела с нашей папкой: первая строка df, путь в ней другой, потому что папка это ссылка."""
    if "@@DF\n" in text:
        text = text.split("@@DF\n", 1)[1].split("@@DFEND", 1)[0]
    row = re.search(r"^/\S*\s+\d+\s+\d+\s+(\d+)\s+\d+%", text, re.M)
    return int(row[1]) if row else None


def verdict(libraries, need, manifests, hmi, loader, font, free_kb):
    """[(годится, пояснение)]"""
    have = set().union(*libraries.values()) if libraries else set()
    lines = []
    for part, names in need.items():
        missing = sorted(names - have)
        lines.append((not missing, f"{part}: " + ("все функции в прошивке есть" if not missing else "в прошивке нет " + ", ".join(missing))))
    lines.append((loader, "запуск отдельных программ (ldqnx.so.2): " + ("есть" if loader else "ldqnx.so.2 не найден")))
    wide = b"toolbarHmiState" in (hmi or b"")
    lines.append((wide, "вид страницы со значками: " + ("поддерживается" if wide else "HmiMain3D не прочитан, проверить нечем" if hmi is None else "страниц такого вида нет")))
    manifests = re.sub(r"<plugin>\s*<name>NbtSensors</name>.*?</plugin>", "", manifests, flags=re.S)   # это мы сами
    taken = ID in {int(i) for i in re.findall(r"<id>\s*(\d+)\s*</id>", manifests)}
    lines.append((not taken, f"номер плагина {ID}: " + ("уже занят другим плагином" if taken else "свободен")))
    lines.append((True, "шрифт iDrive: " + ("подходит" if not font else "шрифт не подходит (%s), будет похожий открытый" % font)))
    enough = free_kb is not None and free_kb >= 8192
    lines.append((enough, "свободное место: " + ("%d МБ" % (free_kb // 1024) if free_kb is not None else "не удалось узнать, сколько места") + ("" if enough or free_kb is None else ", мало места")))
    return lines


def needs():
    """Что просят у прошивки части плагина из dist."""
    with zipfile.ZipFile(ROOT / "dist/nbt-sensors-emulator.zip") as z:
        return {n: symbols(z.read(p))[0] for n, p in (("загрузчик", "plugin/libNbtSensors.so"), ("плагин", "slot/libNbtSensorsMain.so"), ("программа рисования", "slot/nbt_sensors"))}


def font_problem(ttf):
    if ttf is None:
        return "файл не найден"
    try:
        import fonts
        with zipfile.ZipFile(ROOT / "dist/nbt-sensors-emulator.zip") as z:
            fonts.build(z.read("art.bin"), ttf)
    except (ImportError, ValueError, OSError) as error:
        return str(error)
    return None


def connect(ip, port, shell="sh"):
    print("Сначала только читаю NBT. Пароль введите сами:", flush=True)
    try:
        return Car(["ssh", "-T", "-p", str(port), *OPTIONS, "root@" + ip, shell])
    except FileNotFoundError:
        raise SystemExit("Нет программы ssh: включите «Клиент OpenSSH» в дополнительных компонентах Windows")


def fetch(link):
    """Всё нужное из машины в local/car."""
    text, files = parse(link.run(script()))
    FOLDER.mkdir(parents=True, exist_ok=True)
    for name in WANTED:
        (FOLDER / name).unlink(missing_ok=True)   # могли остаться от другой машины или прошивки
    if not any(path.endswith("/HmiMain3D") for path in files):
        print("Читаю программу iDrive из памяти, 32 МБ...", flush=True)
        program = link.program(link.hmi_pid())
        if program:
            files["memory/HmiMain3D"] = program
        else:
            text += "\n@@NOPROGRAM\n" + link.run("ls -l /opt/hmi/bin /opt/hmi/bin/zipped /*/bin/dd /opt/*/bin/dd /usr/bin/dd /proc/%d 2>&1; type dd" % link.hmi_pid()).decode("utf-8", "replace")
    for path, body in files.items():
        (FOLDER / path.rsplit("/", 1)[1]).write_bytes(body)
    (FOLDER / "answer.txt").write_text(text, encoding="utf-8")
    return text


def check(ip, port):
    link = connect(ip, port)
    try:
        text = fetch(link)
    except ValueError as error:
        raise SystemExit(f"Не получилось: {error}. Проверьте кабель ENET, зажигание, порт (22 или 31) и пароль")
    finally:
        link.close()
    report(text)


def watch(ip, port):
    """Живые шины, пока не нажмут Ctrl+C. Для сверки со штатной страницей."""
    link = connect(ip, port)
    try:
        pid = link.hmi_pid()
        program = readable((FOLDER / "HmiMain3D").read_bytes()) if (FOLDER / "HmiMain3D").is_file() else None
        if not program:
            print("Читаю программу iDrive из памяти, 32 МБ...", flush=True)
            program = link.program(pid)
            if not program:
                raise ValueError("программа iDrive не читается, пришлите отчёт  py -3 tools\\car.py check")
            FOLDER.mkdir(parents=True, exist_ok=True)
            (FOLDER / "HmiMain3D").write_bytes(program)
        print("\nСверьте со штатной «Состояние а/м». Остановка: Ctrl+C\n   число 1        число 2        число 3        число 4")
        last = None
        with open(FOLDER / "tyres.txt", "a", encoding="utf-8") as log:
            while True:
                now = wheels(link, pid, program)
                if now != last:
                    last = now
                    line = now if isinstance(now, str) else "  ".join("%4s бар %3s°" % ("--" if b is None else "%.1f" % b, "--" if c is None else c) for b, c in now)
                    line = time.strftime("%H:%M:%S  ") + line
                    print(line, flush=True)
                    log.write(line + "\n")
                    log.flush()
                time.sleep(2)
    except ValueError as error:
        raise SystemExit(f"Не получилось: {error}")
    except KeyboardInterrupt:
        print("Записано в", FOLDER / "tyres.txt")
    finally:
        link.close()


def again():
    """Тот же разбор по уже скачанным файлам, без машины."""
    for name in ("answer.txt", "report.txt"):   # report.txt: у первой версии ответ машины лежал только в нём
        if (FOLDER / name).is_file():
            return report((FOLDER / name).read_text(encoding="utf-8").split("\n\n", 1)[-1] if name == "report.txt" else (FOLDER / name).read_text(encoding="utf-8"))
    raise SystemExit("Данных машины ещё нет: сначала  py -3 tools\\car.py check")


def tyre_line(hmi):
    import tyres
    try:
        return True, "шины: место в памяти iDrive найдено (%x)" % tyres.find(hmi or b"")["pointer"]
    except (ValueError, struct.error, IndexError) as error:
        return True, "шины: в этой прошивке пока не найдены (%s), вместо них будет --" % error


def readable(program):
    """В прошивке часть программ сжата: по таким байтам нельзя сказать, что чего-то нет."""
    return program if program and program[:4] == b"\x7fELF" else None


def report(text):
    files = {n: (FOLDER / n).read_bytes() for n in WANTED if (FOLDER / n).is_file()}
    libraries, found = {}, []
    for name in WANTED:
        if name not in files:
            found.append("%s: не найден" % name)
            continue
        note = ""
        if name != "Frutiger.ttf":
            try:
                libraries[name] = symbols(files[name])[1]
                note = ", имён %d" % len(libraries[name])
            except (ValueError, struct.error, IndexError) as error:
                note = ", не читается: %s" % error
        found.append("%s: %d байт, %s%s" % (name, len(files[name]), hashlib.sha256(files[name]).hexdigest()[:16], note))
    lines = verdict(libraries, needs(), text, readable(files.get("HmiMain3D")), LOADER.rsplit("/", 1)[1] in text, font_problem(files.get("Frutiger.ttf")), free_kb(text))
    lines.append(tyre_line(readable(files.get("HmiMain3D"))))
    out = "\n".join(("  да   " if ok else "  НЕТ  ") + line for ok, line in lines)
    print("\n" + out + "\n\n" + ("Всё подходит." if all(ok for ok, _ in lines) else "Есть расхождения, ставить пока нельзя."))
    (FOLDER / "report.txt").write_text(out + "\n" + "\n".join("  " + f for f in found) + "\n\n" + text, encoding="utf-8")
    print("Пришлите файл", FOLDER / "report.txt")
    return all(ok for ok, _ in lines)


if __name__ == "__main__":
    sys.modules["car"] = sys.modules["__main__"]   # installer.py берёт отсюда же, второй копии не нужно
    p = argparse.ArgumentParser(description="Плагин и ваш NBT")
    p.add_argument("command", choices=["check", "report", "tyres", "install", "uninstall", "status", "off", "on"], help="check: прочитать машину; report: разобрать уже прочитанное; tyres: шины вживую; install, uninstall, status, off, on: плагин")
    p.add_argument("--dry-run", action="store_true", help="install: только показать, что будет сделано")
    p.add_argument("--ip", default="169.254.199.99")
    p.add_argument("--port", type=int, default=22)
    a = p.parse_args()
    if a.command in ("check", "tyres", "report"):
        {"check": check, "tyres": watch, "report": lambda *_: again()}[a.command](a.ip, a.port)
    else:
        import installer
        installer.command(a.command, a.ip, a.port, a.dry_run)
