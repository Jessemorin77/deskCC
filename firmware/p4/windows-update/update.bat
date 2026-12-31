@echo off
setlocal
title DeskCC board update
cd /d "%~dp0"
echo.
echo   DeskCC board update
echo   -------------------
echo   Keep the board plugged in until this says DONE.
echo.
if not exist files\esptool.exe (
  echo   Unzip the whole folder first: right-click the zip, choose Extract All, then run this again.
  if not defined DESKCC_NO_PAUSE pause
  exit /b 1
)
rem The PC app holds the board's port, so it has to be closed first.
taskkill /f /im deskcc-app.exe >nul 2>&1
taskkill /f /im DeskCC.exe >nul 2>&1
taskkill /f /im deskcc-headless.exe >nul 2>&1
ping -n 3 127.0.0.1 >nul
files\esptool.exe --chip esp32p4 -b 460800 --before default_reset --after hard_reset write_flash --flash_mode dio --flash_freq 40m --flash_size 16MB 0x2000 files\bootloader.bin 0x8000 files\partition-table.bin 0x10000 files\deskcc.bin
if errorlevel 1 goto failed
echo.
echo   DONE. The board restarts by itself. Now open the DeskCC app again.
echo.
if not defined DESKCC_NO_PAUSE pause
exit /b 0
:failed
echo.
echo   The update did not finish. The board is not damaged. Try this:
echo     1. Check that the USB cable is plugged in, then run this again.
echo     2. Make sure the DeskCC app is closed and its driver is installed.
echo     3. Still stuck? Send a screenshot of this window.
echo.
if not defined DESKCC_NO_PAUSE pause
exit /b 1
