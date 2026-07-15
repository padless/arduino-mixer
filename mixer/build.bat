@echo off
setlocal
set GCC=D:\gcc\bin\gcc.exe
if not exist build mkdir build

"%GCC%" -O2 -Wall -Wextra -std=c11 -DWIN32 -D_WIN32_WINNT=0x0601 -mwindows ^
  -o build/arduino_mixer.exe ^
  src/main.c src/audio.c src/gui.c src/gui_icons.c src/arduino.c ^
  -lole32 -luuid -lpsapi -lgdi32 -luser32 -lkernel32 -loleaut32 -lshell32 -lversion -lmsimg32 -lm

if %ERRORLEVEL% EQU 0 (
  echo Build OK: build\arduino_mixer.exe
) else (
  echo Build failed.
  exit /b 1
)
