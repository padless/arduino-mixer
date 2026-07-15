# Arduino Mixer

**Version 0.3.2**

Physical 6-channel volume mixer for Windows with Arduino Nano, CD74HC4067 multiplexers, and WS2812 indicators.

## Components

- **PC app (Qt Quick GPU UI)** — `mixer/qt-ui/` — recommended, Skia GPU rendering, custom QML controls
- **PC app (legacy)** — `mixer/` — Win32 + GDI fallback (`arduino_mixer.exe`)
- **Firmware** (`mixer/arduino/`) — sliders, buttons, WS2812, mute/monitoring modes
- **Guide** — [mixer/arduino/GUIDE.md](mixer/arduino/GUIDE.md) (wiring, Russian)

## Build — Qt UI (recommended)

Requires Python 3.10+:

```bat
cd mixer\qt-ui
pip install -r requirements.txt
run.bat
```

Or:

```bat
python main.py
```

Uses **Qt 6 Quick (PySide6)** — GPU scene graph, anti-aliased vector UI, blurred shadows, no WinForms/native controls.

## Build — Legacy C UI (Windows)

Requires MinGW GCC at `E:\gcc\bin\gcc.exe` (or edit `mixer/build.bat`):

```bat
cd mixer
build.bat
```

Output: `mixer/build/arduino_mixer.exe`

Or with CMake:

```bat
cd mixer
cmake -B build -G "MinGW Makefiles"
cmake --build build
```

## Arduino

1. Install **Adafruit NeoPixel** library in Arduino IDE
2. Open `mixer/arduino/mixer_controller/mixer_controller.ino`
3. Adjust `ACTIVE_SLIDERS`, `ACTIVE_BUTTONS`, `WS2812_COUNT` for your hardware
4. Upload to Arduino Nano @ 115200 baud

## Usage

1. Run the Qt UI (`python main.py`) or legacy `arduino_mixer.exe`
2. Bind an app to each channel in the picker (icons + friendly names)
3. Assign physical sliders via **Assign** button
4. Move sliders on the physical panel to control volume and master

## Protocol (Serial 115200)

| Direction | Format |
|-----------|--------|
| Arduino → PC | `V<phys>:<vol>`, `M<phys>:<mute>`, `A:<phys>`, `LS,s0,s1,s2`, `READY` |
| PC → Arduino | `S,<phys>,<vol>,<mute>`, `B,<phys>,<logical>`, `ASSIGN`, `HELLO` |

Physical sliders: 0 = Master (default), 1 = CH1, 2 = CH2. Logical master = 6. Volume: 0–100%.
