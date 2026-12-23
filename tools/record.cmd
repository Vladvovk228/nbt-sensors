@echo off
rem Records live car data from a head unit that already runs nbt-aacp. READ ONLY: one "cat" a second, nothing is
rem written to the car. You type the SSH password yourself. Stop with Ctrl+C.
rem   tools\record.cmd [port] [ip]      default: 22 169.254.199.99
setlocal
set PORT=%1
if "%PORT%"=="" set PORT=22
set IP=%2
if "%IP%"=="" set IP=169.254.199.99
if not exist local mkdir local
set OUT=local\trip-%RANDOM%.log
echo Recording to %OUT%, Ctrl+C to stop
ssh -p %PORT% -oHostKeyAlgorithms=+ssh-rsa -oPubkeyAcceptedAlgorithms=+ssh-rsa -oMACs=+hmac-sha1 -oPreferredAuthentications=password,keyboard-interactive -oPubkeyAuthentication=no root@%IP% "n=0; while :; do echo @ $n; cat /fs/ram3/nbt-aa-trip; n=$((n+1)); sleep 1; done" > %OUT%
