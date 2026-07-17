@echo off
setlocal
set ROOT=%~dp0
set DEST=%ROOT%src\ArduinoMixer\Resources\Drivers
set TMP=%TEMP%\arduino-mixer-drv

echo Downloading CH340 (WCH CH341SER) if possible...
mkdir "%TMP%" 2>nul
mkdir "%DEST%\CH340" 2>nul
mkdir "%DEST%\CP210x" 2>nul

REM Official packages change URLs often — try common mirrors; fail soft.
curl -L --fail -o "%TMP%\CH341SER.ZIP" "https://www.wch-ic.com/downloads/file/65.html" 2>nul
if exist "%TMP%\CH341SER.ZIP" (
  powershell -NoProfile -Command "Expand-Archive -Force '%TMP%\CH341SER.ZIP' '%TMP%\ch340'"
  for /r "%TMP%\ch340" %%F in (*.inf *.sys *.cat) do copy /Y "%%F" "%DEST%\CH340\" >nul
  echo CH340 files copied to Resources\Drivers\CH340
) else (
  echo Could not auto-download CH340. Place INF/SYS/CAT manually into:
  echo   %DEST%\CH340
)

echo.
echo CP210x: download Silicon Labs VCP drivers manually into:
echo   %DEST%\CP210x
echo.
echo Then rebuild the project.
endlocal
