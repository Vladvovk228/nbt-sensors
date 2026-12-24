"""Собирает плагин для NBT и проверяет его на ПК. Нужен только zig 0.15.2: pip install ziglang==0.15.2, или путь к zig
из папки эмулятора (work/graphics-port/toolchain/zig-x86_64-windows-0.15.2/zig.exe).

  python native/build.py [--zig путь] [--test]     результат: build/plugin/
  --test: ещё и прогнать с поддельным iDrive (только Linux; нужны build/assets.bin и build/synthetic.log)
"""
import argparse
import pathlib
import shutil
import struct
import subprocess
import sys
import zipfile

HERE = pathlib.Path(__file__).resolve().parent
ROOT = HERE.parent
OUT = ROOT / "build" / "plugin"
NAME = "NbtSensors"
COMMON = ["-mcpu=pentium4", "-mstackrealign", "-O2", "-Wall", "-Wextra", "-fno-stack-protector", "-fno-math-errno", "-Wno-unused-private-field"]
CXX = ["-std=gnu++11", "-fno-exceptions", "-fno-rtti", "-fno-threadsafe-statics"]
NATIVE = ["-target", "x86-linux-gnu", *COMMON, *CXX, "-ffreestanding", "-nostdlibinc", "-nostdinc++", "-I" + str(HERE / "include"),
          "-fvisibility=hidden", "-fPIC", "-fno-asynchronous-unwind-tables", "-fno-unwind-tables"]
# Всё, что плагин вправе просить у прошивки. Новое имя: сначала убедиться, что оно там есть.
LIBC = set("""ClockTime fclose fgets fopen fprintf fread free fseek ftell malloc memcmp memcpy memmove memset pthread_create
pthread_join pthread_mutex_init pthread_mutex_lock pthread_mutex_unlock snprintf strcat strchr strcmp strcspn strlen strncmp
strstr usleep""".split())


def symbols(path):
    """Имена из таблицы динамических символов ELF32: (импорт, экспорт), и запрещённые разделы."""
    d = path.read_bytes()
    assert d[:7] == b"\x7fELF\1\1\1" and struct.unpack_from("<HH", d, 16) == (3, 3), "не 32-битная библиотека x86"
    off, size, count, names = struct.unpack_from("<I", d, 32)[0], *struct.unpack_from("<HHH", d, 46)
    sec = [struct.unpack_from("<10I", d, off + i * size) for i in range(count)]
    text = lambda base, i: d[base + i:d.index(b"\0", base + i)].decode()
    imports, exports = set(), set()
    for s in sec:
        if s[1] == 11:   # SHT_DYNSYM
            strings = sec[s[6]][4]
            for i in range(s[4] + 16, s[4] + s[5], 16):
                n, _, _, info, _, shndx = struct.unpack_from("<IIIBBH", d, i)
                (exports if shndx else imports).add(text(strings, n))
    return imports, exports, {text(sec[names][4], s[0]) for s in sec}


def main():
    p = argparse.ArgumentParser()
    p.add_argument("--zig")
    p.add_argument("--test", action="store_true")
    a = p.parse_args()
    zig = [a.zig] if a.zig else [sys.executable, "-m", "ziglang"]
    run = lambda *c: subprocess.run([*zig, *map(str, c)], check=True)
    OUT.mkdir(parents=True, exist_ok=True)
    # пустышки с именами библиотек BMW: в плагине остаётся запись, что они нужны, сами библиотеки берутся в машине
    needed = []
    for lib in ("libAppFramework.A.so", "libCoreFramework.A.so", "libc.so.3"):
        stub = ROOT / "build" / lib
        run("cc", "-target", "x86-linux-gnu", "-shared", "-nostdlib", "-Wl,-soname," + lib, "-x", "c", HERE / "empty.c", "-o", stub)
        needed.append(stub)
    so = OUT / f"lib{NAME}.so"
    run("c++", *NATIVE, "-shared", "-nostdlib", "-Wl,--hash-style=sysv", "-Wl,-z,norelro", "-Wl,-z,now", "-Wl,--no-as-needed", "-s", f"-Wl,--version-script={HERE / 'exports.map'}",
        f"-Wl,-soname,{so.name}", HERE / "plugin.cpp", *needed, "-o", so)
    imports, exports, sections = symbols(so)
    extra = {i for i in imports if i not in LIBC and not i.startswith("_ZN3bmw") and not i.startswith("_ZNK3bmw")}
    assert not extra, f"плагин просит лишнее: {sorted(extra)}"
    assert exports == {"pluginAppInfo"}, f"наружу видно лишнее: {sorted(exports)}"
    assert not sections & {".init_array", ".ctors", ".tdata", ".tbss", ".gnu.version_r"}, sections
    for f in (NAME + ".manifest", NAME + ".xml"):
        shutil.copy2(HERE / f, OUT / f)
    subprocess.run([sys.executable, HERE / "resources.py", OUT], check=True)
    print(f"{so}: {so.stat().st_size} bytes, {len(imports)} imports")
    # всё, что нужно эмулятору на Windows, одним файлом: собирать там ничего не надо
    dist = ROOT / "dist" / "nbt-sensors-emulator.zip"
    dist.parent.mkdir(exist_ok=True)
    with zipfile.ZipFile(dist, "w", zipfile.ZIP_DEFLATED, compresslevel=9) as z:
        for path, name in [(f, f.name) for f in sorted(OUT.iterdir())] + [(ROOT / "build/assets.bin", "assets.bin"), (ROOT / "build/art.bin", "art.bin"), (ROOT / "build/synthetic.log", "demo.log")]:
            z.writestr(zipfile.ZipInfo(name), path.read_bytes(), zipfile.ZIP_DEFLATED)
    if a.test:
        t = ROOT / "build" / "fake"
        shutil.rmtree(t, ignore_errors=True)
        (t / "plugin").mkdir(parents=True)
        for f in ("assets.bin", "synthetic.log"):
            shutil.copy2(ROOT / "build" / f, t / f)
        run("c++", *NATIVE, f'-DNBTS_RAM="{t}"', f'-DNBTS_DIR="{t}/plugin"', "-c", HERE / "plugin.cpp", "-o", t / "plugin.o")
        run("c++", "-target", "x86-linux-musl", "-static", "-mstackrealign", "-O1", "-Wall", "-Wno-unused-private-field", "-c", HERE / "fake_idrive.cpp", "-o", t / "fake.o")
        run("c++", "-target", "x86-linux-musl", "-static", t / "fake.o", t / "plugin.o", "-o", t / "fake_idrive")
        sys.exit(subprocess.run([t / "fake_idrive", t]).returncode)


main()
