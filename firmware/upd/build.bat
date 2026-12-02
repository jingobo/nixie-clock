@echo off
rem NixieClock update packer
rem Needs IAR_PATH (IAR common\bin), IDF_PATH (ESP8266 RTOS SDK)
setlocal

set "UPD=%~dp0"
set "FW=%UPD%.."
set "ROMFS=%FW%\win\romfs\output\release\romfs.exe"
set "STM_BIN=%FW%\stm\main\output\update\exe\stm.bin"
set "ESP_BIN=%FW%\esp\build\nixie-clock.bin"
set "ESP_VER=%FW%\esp\source\version"
set "WEB_ROM=%FW%\esp\meta\web\dist.rom"
set "OUT_DIR=%UPD%nixie"
set "T_START=%TIME%"

echo === Build STM ===
"%IAR_PATH%\iarbuild.exe" "%FW%\stm\main\main.ewp" -build Update -log warnings || goto fail

echo === Build ESP ===
pushd "%FW%\esp" || goto fail
python "%IDF_PATH%\tools\windows\eclipse_make.py" all romfs || (popd & goto fail)
popd

set /p FWV=<"%ESP_VER%"
set "FWV=%FWV:"=%"
echo Version is %FWV%

echo === Build DFU ===
if exist "%OUT_DIR%" rd /s /q "%OUT_DIR%"
mkdir "%OUT_DIR%" || goto fail
dd if="%STM_BIN%" of="%OUT_DIR%\stm.bin" bs=16384 skip=1 >nul 2>&1 || goto fail
copy /y "%ESP_BIN%" "%OUT_DIR%\esp.bin" >nul || goto fail
copy /y "%WEB_ROM%" "%OUT_DIR%\web.rom" >nul || goto fail
"%ROMFS%" "%OUT_DIR%" || goto fail
move /y "%UPD%nixie.rom" "%UPD%releases\%FWV%.dfu" >nul || goto fail
rd /s /q "%OUT_DIR%"

set "T_END=%TIME%"
for /f "tokens=1-4 delims=:.," %%a in ("%T_START: =0%") do set /a "T0=(((1%%a-100)*60+1%%b-100)*60+1%%c-100)*100+1%%d-100"
for /f "tokens=1-4 delims=:.," %%a in ("%T_END: =0%") do set /a "T1=(((1%%a-100)*60+1%%b-100)*60+1%%c-100)*100+1%%d-100"
set /a "T=T1-T0"
if %T% lss 0 set /a "T+=8640000"
set /a "T_MIN=T/6000, T_SEC=T/100%%60, T_CS=T%%100"
if %T_SEC% lss 10 set "T_SEC=0%T_SEC%"
if %T_CS% lss 10 set "T_CS=0%T_CS%"
echo === Done: %T_MIN%:%T_SEC%.%T_CS% ===
pause
exit /b 0

:fail
if exist "%OUT_DIR%" rd /s /q "%OUT_DIR%"
echo === Failed! ===
pause
exit /b 1
