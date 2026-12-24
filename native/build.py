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
OUT = ROOT / "build"        # plugin/: то, что грузит iDrive; slot/: одна версия плагина
NAME = "NbtSensors"
COMMON = ["-target", "x86-linux-gnu", "-mcpu=pentium4", "-mstackrealign", "-O2", "-Wall", "-Wextra", "-fno-stack-protector", "-fno-math-errno",
          "-Wno-unused-private-field", "-ffreestanding", "-nostdlibinc", "-I" + str(HERE / "include"), "-fvisibility=hidden",
          "-fno-asynchronous-unwind-tables", "-fno-unwind-tables"]
CXX = [*COMMON, "-std=gnu++11", "-fno-exceptions", "-fno-rtti", "-fno-threadsafe-statics", "-nostdinc++"]
LINK = ["-nostdlib", "-Wl,--hash-style=sysv", "-Wl,-z,norelro", "-Wl,-z,now", "-s"]
SHARED = [*LINK, "-shared", "-fPIC", f"-Wl,--version-script={HERE / 'exports.map'}"]
# Всё, что мы вправе просить у libc прошивки. Новое имя: сначала убедиться, что оно там есть.
LIBC = set("""ClockTime _init_libc access close dlopen dlsym exit fclose fgets fopen fprintf fread free fseek ftell ftruncate kill
malloc memcmp memcpy memmove memset mmap munmap open pathmgr_symlink pathmgr_unlink read rename snprintf spawn strcat strchr strcmp
strcspn strlen strncmp strstr unlink usleep waitpid write""".split())


def symbols(path):
    """Имена из таблицы динамических символов ELF32: (импорт, экспорт), и запрещённые разделы."""
    d = path.read_bytes()
    assert d[:7] == b"\x7fELF\1\1\1" and struct.unpack_from("<HH", d, 16) in ((3, 3), (2, 3)), "не 32-битный файл x86"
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


def check(path, exports, hmi=False):
    imports, found, sections = symbols(path)
    extra = {i for i in imports if i not in LIBC and not (hmi and i.startswith(("_ZN3bmw", "_ZNK3bmw")))}
    assert not extra, f"{path.name} просит лишнее: {sorted(extra)}"
    assert found == exports, f"{path.name}: наружу видно не то: {sorted(found)}"
    assert not sections & {".init_array", ".ctors", ".tdata", ".tbss", ".gnu.version_r"}, sections
    print(f"{path.name}: {path.stat().st_size} bytes, {len(imports)} imports")


def main():
    p = argparse.ArgumentParser()
    p.add_argument("--zig")
    p.add_argument("--test", action="store_true")
    a = p.parse_args()
    zig = [a.zig] if a.zig else [sys.executable, "-m", "ziglang"]
    run = lambda *c: subprocess.run([*zig, *map(str, c)], check=True)
    plugin, slot = OUT / "plugin", OUT / "slot"
    for d in (plugin, slot):
        shutil.rmtree(d, ignore_errors=True)
        d.mkdir(parents=True)
    # пустышки с именами библиотек прошивки: остаётся запись, что они нужны, сами библиотеки берутся в машине
    needed = {}
    for lib in ("libAppFramework.A.so", "libCoreFramework.A.so", "libc.so.3"):
        source = OUT / (lib + ".c")
        source.write_text("".join(f"void {n}(void) {{}}\n" for n in sorted(LIBC)) if lib == "libc.so.3" else "")
        needed[lib] = OUT / lib
        run("cc", "-target", "x86-linux-gnu", "-shared", "-nostdlib", "-ffreestanding", "-w", "-Wl,-soname," + lib, source, "-o", needed[lib])
    loader, main_so, service = plugin / f"lib{NAME}.so", slot / f"lib{NAME}Main.so", slot / "nbt_sensors"
    run("cc", *COMMON, "-std=gnu99", *SHARED, f"-Wl,-soname,{loader.name}", HERE / "loader.c", "-o", loader)
    run("c++", *CXX, *SHARED, "-Wl,--no-as-needed", f"-Wl,-soname,{main_so.name}", HERE / "plugin.cpp", *needed.values(), "-o", main_so)
    run("c++", *CXX, *LINK, "-no-pie", "-fPIC", "-Wl,-e,_start", "-Wl,--image-base=0x08048000", "-Wl,-z,stack-size=524288", "-Wl,-dynamic-linker,/usr/lib/ldqnx.so.2", HERE / "service.cpp", needed["libc.so.3"], "-o", service)
    check(loader, {"pluginAppInfo"})
    check(main_so, {"pluginAppInfo"}, hmi=True)
    check(service, set())
    shutil.copy2(HERE / (NAME + ".manifest"), plugin)
    shutil.copy2(HERE / (NAME + ".xml"), slot)
    subprocess.run([sys.executable, HERE / "resources.py", slot], check=True)
    shutil.copy2(OUT / "assets.bin", slot)
    # всё, что нужно эмулятору на Windows, одним файлом: собирать там ничего не надо
    dist = ROOT / "dist" / "nbt-sensors-emulator.zip"
    dist.parent.mkdir(exist_ok=True)
    with zipfile.ZipFile(dist, "w", zipfile.ZIP_DEFLATED, compresslevel=9) as z:
        for path, name in [(f, f"{f.parent.name}/{f.name}") for d in (plugin, slot) for f in sorted(d.iterdir())] + [(OUT / "art.bin", "art.bin"), (OUT / "synthetic.log", "demo.log")]:
            z.writestr(zipfile.ZipInfo(name), path.read_bytes(), zipfile.ZIP_DEFLATED)
    if a.test:
        t = OUT / "fake"
        shutil.rmtree(t, ignore_errors=True)
        parts = [t / str(i) for i in (1, 2, 3)]
        for d in parts:
            (d / "plugin").mkdir(parents=True)
        fake = [*CXX, "-DNBTS_FAKE", '-DNBTS_RAM="."', '-DNBTS_SLOT="plugin"', '-DNBTS_SHARED="shared"', "-DNBTS_PROVEN_MS=4000",
                "-DNBTS_STALE_MS=2000", "-DNBTS_ORPHAN_MS=2000", "-c"]
        musl = ["-target", "x86-linux-musl", "-static", "-mstackrealign", "-O1", "-Wall", "-Wno-unused-private-field"]
        run("c++", *fake, HERE / "plugin.cpp", "-o", t / "plugin.o")
        run("c++", *fake, HERE / "service.cpp", "-o", t / "service.o")
        run("c++", *musl, HERE / "fake_idrive.cpp", t / "plugin.o", "-o", t / "fake_idrive")
        run("c++", *musl, "-x", "c++", HERE / "fake_qnx.h", "-x", "none", t / "service.o", "-o", t / "nbt_sensors")
        for d in parts:
            for f in (OUT / "assets.bin", OUT / "synthetic.log", t / "nbt_sensors"):
                shutil.copy2(f, d)
        jobs = [subprocess.Popen([t / "fake_idrive", d.name], cwd=d) for d in parts]
        sys.exit(any([j.wait() for j in jobs]))


main()
