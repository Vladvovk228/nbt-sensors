"""Подойдёт ли плагин к вашему NBT. ТОЛЬКО ЧТЕНИЕ: одна команда по SSH читает файлы, в машине ничего не меняется.

  py -3 tools\\car.py check [--port 31] [--ip 169.254.199.99]
  py -3 tools\\car.py report      разобрать ещё раз уже прочитанное, без машины

Пароль спросит сам ssh, вводите его вы; программа его не видит. Ответ машины остаётся в local/car (в git не попадает).
"""
import argparse
import hashlib
import pathlib
import re
import struct
import subprocess
import sys
import zipfile

ROOT = pathlib.Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT / "tools"))
from elf import symbols

ID = 223
FOLDER = ROOT / "local" / "car"
RW = "/var/opt/hmi/data/rw"
FONT = "/opt/hmi/data/ro/common/font/Frutiger.ttf"
LOADER = "/usr/lib/ldqnx.so.2"
# имя: где искать, берётся первый найденный
WANTED = {
    "libAppFramework.A.so": ["/opt/hmi/lib"], "libCoreFramework.A.so": ["/opt/hmi/lib"],
    "libc.so.3": ["/lib", "/usr/lib", "/boot/lib", "/proc/boot", "/opt/sys/lib"],
    "Frutiger.ttf": [FONT.rsplit("/", 1)[0]], "HmiMain3D": ["/opt/hmi/bin/zipped", "/boot/bin", "/opt/hmi/bin", "/*/bin", "/opt/*/bin", "/opt/*/*/bin", "/fs/sda?/bin", "/fs/sda?/*/bin", "/fs/sda?/*/*/bin", "/proc/boot"],
}
OPTIONS = ["-oHostKeyAlgorithms=+ssh-rsa", "-oPubkeyAcceptedAlgorithms=+ssh-rsa", "-oMACs=+hmac-sha1",
           "-oPreferredAuthentications=password,keyboard-interactive", "-oPubkeyAuthentication=no"]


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


def check(ip, port):
    print("Читаю файлы NBT, в машине ничего не меняется. Пароль введите сами:", flush=True)
    try:
        r = subprocess.run(["ssh", "-p", str(port), *OPTIONS, "root@" + ip, script()], stdout=subprocess.PIPE)
    except FileNotFoundError:
        raise SystemExit("Нет программы ssh: включите «Клиент OpenSSH» в дополнительных компонентах Windows")
    try:
        text, files = parse(r.stdout)
    except ValueError as error:
        raise SystemExit(f"Не получилось: {error}. Проверьте кабель ENET, зажигание, порт (22 или 31) и пароль")
    FOLDER.mkdir(parents=True, exist_ok=True)
    for path, body in files.items():
        (FOLDER / path.rsplit("/", 1)[1]).write_bytes(body)
    (FOLDER / "answer.txt").write_text(text, encoding="utf-8")
    report(text)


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


if __name__ == "__main__":
    p = argparse.ArgumentParser(description="Проверка NBT, только чтение")
    p.add_argument("command", choices=["check", "report"], help="check: прочитать машину; report: разобрать уже прочитанное")
    p.add_argument("--ip", default="169.254.199.99")
    p.add_argument("--port", type=int, default=22)
    a = p.parse_args()
    check(a.ip, a.port) if a.command == "check" else again()
