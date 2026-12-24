"""Запускает эмулятор NBT с нашим плагином. Прошивку эмулятора не меняет: собирает её копию в build/emulator.

  py -3 tools\\emulator.py [папка эмулятора]           по умолчанию BMW-NBT-Emulator рядом с nbt-sensors
  py -3 tools\\emulator.py [папка эмулятора] --log     журналы последнего запуска

Образ прошивки собирает и запускает сам эмулятор (tools/repack_nbt_ifs.py и viewer.py); его лицензия запрещает
распространять изменения, поэтому полученный образ никуда не выкладывать. Как вставить плагин в сценарий запуска,
известно из nbt-aacp (scripts/emulator.py).
"""
import hashlib
import json
import pathlib
import struct
import subprocess
import sys
import zipfile

ROOT = pathlib.Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT / "tools"))   # fonts.py
IMAGE = "work/bridge-v2/ifs/walthread_keyboard_dma_v2_native.ifs"
RUNNER = "work/graphics-port/hmi-runner"
DIST = ROOT / "dist/nbt-sensors-emulator.zip"
FILES = ("libNbtSensors.so", "NbtSensors.manifest", "NbtSensors.xml", "NbtSensors_Texts.zip", "NbtSensors_Images.zip")
BIG = {"assets.bin": "/var/opt/hmi/data/rw/Plugins/NbtSensors/assets.bin", "demo.log": "/fs/ram3/nbt-sensors-demo.log"}
INSIDE = "/boot/nbts"
FONT = "opt/hmi/data/ro/common/font/Frutiger.ttf"   # шрифт iDrive; платный, берём из прошивки на месте и никуда не выкладываем
ANCHOR = b"echo HMI_ORIGINAL_RUN_TEST;"   # в записи сценария, которая запускает iDrive


def stop(text):
    raise SystemExit("emulator: " + text)


def install_commands():
    folder = "/var/opt/hmi/data/rw/Plugins/NbtSensors"
    return ("echo NBT_SENSORS_INSTALL; /boot/bin/mkdir -p %s /fs/sda1/ram3; /boot/bin/ln -sP /fs/sda1/ram3 /fs/ram3; "
            # журнал плагина сразу в журнал эмулятора
            "/boot/bin/ln -sP /dev/ser1 /fs/ram3/nbt-sensors.log; /boot/bin/cp %s %s/; %s /boot/bin/ls -l %s; "
            % (folder, " ".join(INSIDE + "/" + f for f in FILES), folder,
               " ".join("/boot/bin/ln -sP %s/%s %s;" % (INSIDE, f, to) for f, to in BIG.items()), folder)).encode("ascii")


def patch_startup(data):
    """Сценарий запуска: записи (длина u16, ...). В ту, что запускает iDrive, добавляет установку плагина."""
    out, at, done = bytearray(), 0, 0
    while at + 4 <= len(data):
        size = struct.unpack_from("<H", data, at)[0]
        if not size:
            break
        if size < 4 or at + size > len(data):
            stop("сценарий запуска прошивки не читается")
        record = data[at:at + size]
        at += size
        if ANCHOR in record:
            if record.count(ANCHOR) != 1 or b"NBT_SENSORS_INSTALL" in record:
                stop("в прошивке уже есть плагин или она другая")
            record = bytearray(record.replace(ANCHOR, install_commands() + ANCHOR))
            record += b"\0" * (-len(record) % 4)
            if len(record) > 0xffff:
                stop("запись запуска слишком длинная")
            struct.pack_into("<H", record, 0, len(record))
            done += 1
        out += record
    if done != 1:
        stop("не нашёл, где в прошивке запускается iDrive")
    return bytes(out + data[at:])


def check(emulator):
    for path in (IMAGE, "tools/repack_nbt_ifs.py", RUNNER + "/viewer.py"):
        if not (emulator / path).is_file():
            stop("в папке %s нет %s. Это папка BMW-NBT-Emulator?" % (emulator, path))
    if (emulator / IMAGE).stat().st_size < 1_000_000:
        stop("образ прошивки не скачан, запустите tools\\setup-emulator.cmd с этой папкой")


def fits(size):
    # ELF эмулятора кладёт прошивку с адреса 2 МБ. Если она пересечёт 256 МБ, ядро QNX падает сразу при запуске
    # (проверено 24.12.2026: 257.8 МБ). Запас: эмулятор сам дописывает до 0.2 МБ кодировки.
    return 0x200000 + size + 300_000 < 0x10000000


def original_font(folder, firmware, entries):
    """Пересобирает assets.bin шрифтом самого iDrive. False: не вышло, остался открытый шрифт из dist."""
    found = [e for e in entries if e["path"] == FONT]
    if not found:
        print("В прошивке нет шрифта iDrive, оставляю похожий открытый")
        return False
    at = found[0]["absolute_offset"]
    try:
        import fonts
        data = fonts.build((folder / "art.bin").read_bytes(), firmware[at:at + found[0]["size"]])
    except (ImportError, ValueError, OSError) as error:
        print("Шрифт iDrive не подошёл (%s), оставляю похожий открытый" % error)
        return False
    (folder / "assets.bin").write_bytes(data)
    print("Надписи: шрифт iDrive из прошивки")
    return True


def build(emulator, folder):
    sys.path.insert(0, str(emulator / "tools"))
    from inspect_nbt_ifs import find_imagefs
    from repack_nbt_ifs import repack
    folder.mkdir(parents=True, exist_ok=True)
    with zipfile.ZipFile(DIST) as z:
        z.extractall(folder)
    source = emulator / IMAGE
    data = source.read_bytes()
    entries = find_imagefs(data)["entries"]
    original_font(folder, data, entries)
    entry = next(e for e in entries if e["path"] == "proc/boot/.startupscript")
    at = entry["absolute_offset"]
    script = folder / "startupscript.bin"
    script.write_bytes(patch_startup(data[at:at + entry["size"]]))
    image = folder / "nbt-sensors.ifs"
    image.unlink(missing_ok=True)
    repack(source, image, {"proc/boot/.startupscript": script},
           {INSIDE.lstrip("/") + "/" + f: folder / f for f in (*FILES, *BIG)}, add_mode=0o755)
    if not fits(image.stat().st_size):
        stop("прошивка с плагином получилась слишком большой: %.1f МБ" % (image.stat().st_size / 1048576))
    return image


def clean(emulator):
    """Убирает копии прошлых версий с нашим плагином: эмулятор хранит по две на каждую, по 250 МБ."""
    ours = list((emulator / "outputs/coding-build").glob("nbt-sensors_coding_*.ifs"))
    hashes = {hashlib.sha256(f.read_bytes()).hexdigest() for f in ours}
    for info in (emulator / RUNNER / "boot-cache").glob("*.json"):
        try:
            source = json.loads(info.read_text(encoding="utf-8"))["identity"]["source"]
        except (ValueError, KeyError, TypeError):
            continue
        if source in hashes:
            info.with_suffix(".elf").unlink(missing_ok=True)
            info.unlink()
    for f in ours:
        f.with_suffix(".manifest.json").unlink(missing_ok=True)
        f.unlink()


# просмотрщик эмулятора с нашим образом вместо его собственного
VIEWER = """
import pathlib, sys
runner, image = sys.argv[1:3]
sys.path[:0] = [runner, str(pathlib.Path(runner).parent / "native-controls")]
import viewer
viewer.NATIVE_IFS = pathlib.Path(image)
sys.argv = [viewer.__file__, "--native"]
viewer.main()
"""


def start(emulator, image):
    runner = emulator / RUNNER
    with open(image.parent / "viewer.log", "w") as log:
        p = subprocess.Popen([sys.executable, "-c", VIEWER, str(runner), str(image)], cwd=emulator, stdin=subprocess.DEVNULL,
                             stdout=log, stderr=log, creationflags=getattr(subprocess, "CREATE_NO_WINDOW", 0))
    try:
        p.wait(6)
    except subprocess.TimeoutExpired:
        return
    stop("эмулятор сразу закрылся:\n" + (image.parent / "viewer.log").read_text(errors="replace")[-2000:])


def last_run(emulator):
    """Последний запуск именно с нашим образом."""
    for run in sorted((emulator / RUNNER / "runs").glob("run-*"), reverse=True):
        info = run / "run-info.json"
        if info.is_file() and "nbt-sensors" in json.loads(info.read_text(encoding="utf-8")).get("source_ifs", ""):
            return run
    stop("эмулятор с плагином ещё не запускался")


def report(emulator, target):
    """Журналы последнего запуска в zip (без прошивки); возвращает, что показать на экране."""
    run = last_run(emulator)
    viewers = sorted((emulator / RUNNER / "viewer-runs").glob("viewer-*"))
    with zipfile.ZipFile(target, "w", zipfile.ZIP_DEFLATED) as z:
        for folder in (run, *viewers[-1:]):
            for f in sorted(folder.rglob("*")):
                if f.is_file() and f.suffix != ".elf" and f.stat().st_size < 5_000_000:
                    z.write(f, folder.name + "/" + f.relative_to(folder).as_posix())
    serial = run / "serial_com1.log"
    lines = [l.rstrip() for l in serial.read_text(encoding="utf-8", errors="replace").splitlines() if l.strip()] if serial.is_file() else []
    ours = [l for l in lines if "NBT_SENSORS" in l]
    return "Плагин написал:\n%s\n\nКонец журнала загрузки (всего строк: %d):\n%s" % (
        "\n".join(ours) or "  ничего", len(lines), "\n".join(lines[-45:]))


def main():
    names = [a for a in sys.argv[1:] if a != "--log"]
    emulator = pathlib.Path(names[0] if names else ROOT.parent / "BMW-NBT-Emulator").resolve()
    check(emulator)
    if "--log" in sys.argv:
        target = ROOT / "build" / "emulator" / "report.zip"
        target.parent.mkdir(parents=True, exist_ok=True)
        print(report(emulator, target))
        print("\nВсе журналы: %s" % target)
        return
    sys.path.insert(0, str(emulator / RUNNER))
    from webui import current
    if current()[0]:
        stop("эмулятор уже работает: закройте его окно и запустите ещё раз")
    print("Собираю копию прошивки с плагином, около минуты...", flush=True)
    clean(emulator)
    image = build(emulator, ROOT / "build" / "emulator")
    start(emulator, image)
    print("Эмулятор запущен. Плагин появится в iDrive примерно через 2 минуты после старта:")
    print("  Информация об а/м (Vehicle information) > Датчики (Sensors)")
    print("Если его там нет:  py -3 tools\\emulator.py --log")


if __name__ == "__main__":
    main()
