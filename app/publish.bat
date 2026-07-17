@echo off
setlocal
cd /d "%~dp0"
dotnet publish src\ArduinoMixer\ArduinoMixer.csproj -c Release -r win-x64 --self-contained true ^
  -p:PublishSingleFile=true ^
  -p:IncludeNativeLibrariesForSelfExtract=true ^
  -p:EnableCompressionInSingleFile=true ^
  -o publish

if errorlevel 1 (
  echo Publish failed.
  exit /b 1
)

echo.
echo Published: %CD%\publish\ArduinoMixer.exe
endlocal
