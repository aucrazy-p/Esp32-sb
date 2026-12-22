@echo off
setlocal
cd /d "%~dp0"

set "BIN=termtank_v1.1.0_lcd_1.54_merged.bin"
set "ESPFLASH=espflash.exe"

if not exist "%BIN%" (
  echo [ERROR] Firmware file not found: %BIN%
  pause
  exit /b 1
)
if not exist "%ESPFLASH%" (
  echo [ERROR] espflash.exe not found in this folder.
  pause
  exit /b 1
)

set "PORT_ARG="
if not "%~1"=="" set "PORT_ARG=--port %~1"

echo ==================================================
echo  TermTank + Holo Christmas Tree  -  Flash Kit
echo  Board : ESP32-S3-Touch-LCD-1.54  (16MB flash)
echo  Image : %BIN%
echo  Offset: 0x0
echo ==================================================
echo.
echo  1. Connect the board to this PC with a USB-C cable.
echo  2. If no port is found: hold BOOT, plug USB, then retry.
echo  3. Optional: specify port, e.g.  flash.bat COM5
echo.
echo Flashing...
echo.

"%ESPFLASH%" write-bin %PORT_ARG% -S --chip esp32s3 --non-interactive 0x0 "%BIN%"
if not errorlevel 1 goto ok

echo.
echo First attempt failed. Retrying with USB-JTAG reset sequence...
echo.
"%ESPFLASH%" write-bin %PORT_ARG% -S --chip esp32s3 --non-interactive --before usb-reset 0x0 "%BIN%"
if not errorlevel 1 goto ok

echo.
echo [FAILED] Could not flash the board.
echo.
echo Things to try:
echo  - Hold BOOT, plug the USB-C cable, keep holding 1s, then run flash.bat again.
echo  - Try the other USB-C port / another cable.
echo  - Specify the COM port:  flash.bat COM5   (check Device Manager -^> Ports)
echo  - On Windows 10/11 native USB needs no driver; if you see a yellow mark
echo    in Device Manager, install the CH343 driver from Waveshare wiki.
echo.
pause
exit /b 1

:ok
echo.
echo [OK] Flash completed. The board reboots automatically.
echo.
echo  Default mode : Aquarium (TermTank)
echo  Long-press BOOT for 1 second : Aquarium ^<-^> Holo Christmas Tree
echo  Short-press BOOT : feed fish / drop a gift
echo  Tap the screen : aquarium ripple / gift + snow burst
echo  Tilt the board : prism mode / sleigh control
echo.
pause
exit /b 0
