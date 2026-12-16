@echo off
rem RetroDesk - flash the firmware over USB-C.
rem   flash_firmware.bat       Waveshare ESP32-C6-Touch-AMOLED-2.16 (default)
rem   flash_firmware.bat s3    Waveshare ESP32-S3-Touch-AMOLED-2.41 V1
rem Wgrywa RetroDesk na plytke przez USB-C (domyslnie ESP32-C6 2.16, parametr s3 = plytka S3 2.41).
setlocal
cd /d "%~dp0"
set "REL=%~dp0..\release"
set "CHIP=esp32c6"
if /i "%~1"=="s3" (
  set "REL=%~dp0..\release\esp32s3_amoled241"
  set "CHIP=esp32s3"
)
set "VENV=%~dp0.venv"

if exist "%VENV%\Scripts\python.exe" goto :have_venv
set "PY="
where py >nul 2>nul && set "PY=py -3"
if not defined PY where python >nul 2>nul && set "PY=python"
if not defined PY goto :nopy
echo Creating Python environment / Tworze srodowisko Pythona...
%PY% -m venv "%VENV%" || goto :fail
:have_venv
"%VENV%\Scripts\python.exe" -m esptool version >nul 2>nul || "%VENV%\Scripts\python.exe" -m pip install --quiet esptool || goto :fail

echo.
echo Flashing RetroDesk / Wgrywam RetroDesk...
echo If it fails: hold BOOT, press PWR/RESET, release BOOT and run this again.
echo Jesli sie nie uda: przytrzymaj BOOT, nacisnij PWR/RESET, pusc BOOT i uruchom ponownie.
"%VENV%\Scripts\python.exe" -m esptool --chip %CHIP% -b 921600 write-flash ^
  0x0 "%REL%\bootloader.bin" ^
  0x8000 "%REL%\partitions.bin" ^
  0xe000 "%REL%\boot_app0.bin" ^
  0x10000 "%REL%\RetroDesk.bin"
if errorlevel 1 goto :fail
echo.
echo Done - the board restarts now. / Gotowe - plytka uruchomi sie ponownie.
pause
exit /b 0
:nopy
echo [!] Python 3.10+ not found - install it from https://www.python.org
:fail
echo [!] Flashing failed / Wgrywanie nie powiodlo sie.
pause
exit /b 1
