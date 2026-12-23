@echo off
rem Installs the BMW NBT emulator for desk tests of nbt-sensors. Nothing touches the car.
rem   tools\setup-emulator.cmd [folder]      default: C:\NBT\BMW-NBT-Emulator
rem Downloads 3 of the 45 large files (0.7 GB, not 11 GB): the other ones are caches the emulator makes itself.
rem Safe to run again: it continues where it stopped.
setlocal
set "DIR=%~1"
if "%DIR%"=="" set "DIR=C:\NBT\BMW-NBT-Emulator"
set "URL=https://github.com/DAviS0d/BMW-NBT-Emulator.git"
set "IFS1=work/bridge-v2/ifs/walthread_keyboard_dma_v2_prio.ifs"
set "IFS2=work/bridge-v2/ifs/walthread_keyboard_dma_v2_native.ifs"
set "ZIG=work/graphics-port/toolchain/zig-x86_64-windows-0.15.2/zig.exe"

git --version >nul 2>nul || (echo Git is missing. Install it: winget install Git.Git& goto fail)
git lfs version >nul 2>nul || (echo Git LFS is missing. Install it: winget install GitHub.GitLFS& goto fail)
py -3 -c "import tkinter, hashlib; hashlib.file_digest" >nul 2>nul || (echo Python 3.11 or newer with Tkinter is missing. Install it: winget install Python.Python.3.12& goto fail)

set GIT_LFS_SKIP_SMUDGE=1
if not exist "%DIR%\.git" (
    echo Step 1 of 2: cloning into %DIR%
    git clone --depth 1 "%URL%" "%DIR%" || goto fail
)
cd /d "%DIR%" || goto fail
git remote get-url origin | findstr /i /c:"BMW-NBT-Emulator" >nul || (echo %DIR% holds another repository.& goto fail)
echo Step 2 of 2: downloading the firmware image and the compiler, about 0.7 GB
git lfs install --local --skip-smudge >nul || goto fail
git lfs pull --include="%IFS1%,%IFS2%,%ZIG%" || goto fail

rem A file that was not downloaded is a text stub of about 130 bytes
for %%F in ("%IFS1:/=\%" "%IFS2:/=\%" "%ZIG:/=\%") do if %%~zF LSS 1000000 (echo Not downloaded: %%~F& goto fail)
echo.
echo Done. Start it: %DIR%\RUN_NBT.cmd
echo For speed, turn on "Windows Hypervisor Platform" in Windows Features and restart Windows.
exit /b 0

:fail
echo.
echo Not finished. Fix the problem above and run this file again.
exit /b 1
