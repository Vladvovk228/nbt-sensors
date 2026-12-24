"""Подойдёт ли плагин к вашему NBT. ТОЛЬКО ЧТЕНИЕ: одна команда по SSH читает файлы, в машине ничего не меняется.

  py -3 tools\\car.py check [--port 31] [--ip 169.254.199.99]

Пароль спросит сам ssh, вводите его вы; программа его не видит. Ответ машины остаётся в local/car (в git не попадает).
"""
import argparse
import pathlib
import re
import subprocess
import sys
import zipfile

ROOT = pathlib.Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT / "tools"))
from elf import symbols

ID = 223
RW = "/var/opt/hmi/data/rw"
FONT = "/opt/hmi/data/ro/common/font/Frutiger.ttf"
LOADER = "/usr/lib/ldqnx.so.2"
# имя: где искать, берётся первый найденный
WANTED = {
    "libAppFramework.A.so": ["/opt/hmi/lib"], "libCoreFramework.A.so": ["/opt/hmi/lib"],
    "libc.so.3": ["/lib", "/usr/lib", "/boot/lib", "/proc/boot", "/opt/sys/lib"],
    "Frutiger.ttf": [FONT.rsplit("/", 1)[0]], "HmiMain3D": ["/opt/hmi/bin", "/boot/bin", "/opt/sys/bin", "/usr/bin", "/proc/boot"],
}
OPTIONS = ["-oHostKeyAlgorithms=+ssh-rsa", "-oPubkeyAcceptedAlgorithms=+ssh-rsa", "-oMACs=+hmac-sha1",
           "-oPreferredAuthentications=password,keyboard-interactive", "-oPubkeyAuthentication=no"]


def script(root=""):
    """Что выполняется в машине. В её оболочке нет head, printf и which."""
    text = ["uname -a", f"ls -l {root}{LOADER} {root}/fs {root}/opt/hmi/lib {root}{RW} {root}{RW}/Plugins 2>/dev/null",
            f"df -k {root}{RW} 2>/dev/null", "df -k 2>/dev/null", f"cat {root}{RW}/Plugins/*/*.manifest 2>/dev/null",
            f"cat {root}/fs/ram3/nbt-aa-trip 2>/dev/null", "pidin info 2>/dev/null"]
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


def free_kb(text, folder):
    """Свободное место раздела, где лежит папка (вывод df -k)."""
    best = (-1, None)
    for line in text.splitlines():
        c = line.split()
        if len(c) >= 5 and c[-1].startswith("/") and c[-3].isdigit() and (folder.rstrip("/") + "/").startswith(c[-1].rstrip("/") + "/"):
            best = max(best, (len(c[-1].rstrip("/")), int(c[-3])), key=lambda b: b[0])
    return best[1]


def verdict(libraries, need, manifests, hmi, loader, font, free_kb):
    """[(годится, пояснение)]"""
    have = set().union(*libraries.values()) if libraries else set()
    lines = []
    for part, names in need.items():
        missing = sorted(names - have)
        lines.append((not missing, f"{part}: " + ("все функции в прошивке есть" if not missing else "в прошивке нет " + ", ".join(missing))))
    lines.append((loader, "запуск отдельных программ (ldqnx.so.2): " + ("есть" if loader else "ldqnx.so.2 не найден")))
    wide = b"toolbarHmiState" in hmi
    lines.append((wide, "вид страницы со значками: " + ("поддерживается" if wide else "не найден, страниц такого вида нет")))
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
    by_name = {path.rsplit("/", 1)[1]: body for path, body in files.items()}
    folder = ROOT / "local" / "car"
    folder.mkdir(parents=True, exist_ok=True)
    for name, body in by_name.items():
        (folder / name).write_bytes(body)
    libraries = {}
    for name, body in by_name.items():
        if ".so" in name or name == "HmiMain3D":
            libraries[name] = symbols(body)[1]
    lines = verdict(libraries, needs(), text, by_name.get("HmiMain3D", b""), LOADER.rsplit("/", 1)[1] in text, font_problem(by_name.get("Frutiger.ttf")), free_kb(text, RW))
    report = "\n".join(("  да   " if ok else "  НЕТ  ") + line for ok, line in lines)
    print("\n" + report + "\n\n" + ("Всё подходит." if all(ok for ok, _ in lines) else "Есть расхождения, ставить пока нельзя."))
    (folder / "report.txt").write_text(report + "\n\n" + text, encoding="utf-8")
    print("Пришлите файл", folder / "report.txt")


if __name__ == "__main__":
    p = argparse.ArgumentParser(description="Проверка NBT, только чтение")
    p.add_argument("command", choices=["check"])
    p.add_argument("--ip", default="169.254.199.99")
    p.add_argument("--port", type=int, default=22)
    a = p.parse_args()
    check(a.ip, a.port)
