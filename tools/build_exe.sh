#!/bin/sh
# Собирает установщик для Windows одним файлом: build/exe/nbt-sensors-setup.exe
#   sh tools/build_exe.sh <папка с Python для Windows>      в Linux запускается через wine
# Среда: micromamba create --platform win-64 -p <папка> -c conda-forge python=3.12 tk "paramiko>=3.4,<4" pillow pyinstaller pefile pywin32-ctypes
# micromamba из Linux портит DLLs/_tkinter.pyd (вписывает путь среды): вернуть оригинал из кеша пакетов; пакеты noarch кладёт в
# lib/python3.12/site-packages: перенести в Lib/site-packages.
# Из среды убрать api-ms-win-*.dll и ucrtbase.dll: в Windows 10 и 11 они свои, а под wine мешают окну.
set -e
cd "$(dirname "$0")/.."
PY="$1/python.exe"; command -v wine >/dev/null && PY="wine $PY"
export WINEDEBUG=-all WINEPATH="$(winepath -w "$1/Library/bin" 2>/dev/null)"
$PY -m PyInstaller --noconfirm --clean --onefile --windowed --log-level WARN --name nbt-sensors-setup \
  --distpath build/exe --workpath build/exe/work --specpath build/exe --paths tools --hidden-import fonts --hidden-import tyres --hidden-import elf \
  --icon ../../design/setup.ico --add-data "../../dist/nbt-sensors-emulator.zip;dist" --add-data "../../design/fonts/OpenSans-NBT.ttf;design/fonts" tools/window.py
ls -l build/exe/nbt-sensors-setup.exe
# Проверка: nbt-sensors-setup.exe --selftest ok.txt; полный путь: tests/fake_nbt.py и окно
