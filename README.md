# Arduino Mixer

Physical 6-channel volume mixer for Windows with Arduino Nano, CD74HC4067 multiplexers, and WS2812 indicators.

## Components

- **PC app** (`mixer/`) — Win32 GUI, WASAPI per-app volume control, Serial link to Arduino
- **Firmware** (`mixer/arduino/`) — sliders, buttons, WS2812, mute/monitoring modes
- **Guide** — [mixer/arduino/GUIDE.md](mixer/arduino/GUIDE.md) (wiring, Russian)

## Build (Windows)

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

1. Run `arduino_mixer.exe`
2. Bind an app (.exe) to each channel in the picker
3. Move sliders on the physical panel to control volume

## Protocol (Serial 115200)

| Direction | Format |
|-----------|--------|
| Arduino → PC | `V<ch>:<vol>`, `M<ch>:<mute>`, `READY` |
| PC → Arduino | `S,<ch>,<vol>,<mute>`, `HELLO` |

Channels: 0–5 (= CH 1–6 in UI). Volume: 0–100%.
