# Arduino Mixer (.NET)

Windows per-app volume mixer with Arduino Nano hardware panel.

**Version: 0.4.1**

## What’s here

| Path | Description |
|------|-------------|
| [`src/ArduinoMixer`](src/ArduinoMixer) | .NET 8 WPF app (single-file publish) |
| [`../firmware`](../firmware) | Arduino firmware + wiring guide |

## Requirements

- Windows 10/11 x64
- .NET 8 SDK (to build)
- Arduino Nano + CD74HC4067 + WS2812 (see [GUIDE.md](../firmware/GUIDE.md))

## Build / publish (one EXE)

```bat
cd app
publish.bat
```

Output: `app/publish/ArduinoMixer.exe` (self-contained, single file).

## Serial

- Baud: **115200** (firmware default). App also probes **250000** for older builds.
- Prefers COM ports described as Arduino / CH340 / CP210x / USB-Serial.
- Protocol: `HELLO`/`READY`, `V`/`M`/`A`/`LS` (device→PC), `S`/`B`/`ASSIGN`/`STEP` (PC→device).

Physical sliders map to logical channels via **Assign** (defaults: slider1=Master, 2=CH1, 3=CH2).

## USB drivers (bundled install)

On first launch the app offers to install **CH340 / CP210x** via elevated `pnputil` if no device is found.

1. Download vendor packages (see [`Resources/Drivers/README.md`](src/ArduinoMixer/Resources/Drivers/README.md)).
2. Copy `*.inf` / `*.sys` / `*.cat` into:
   - `src/ArduinoMixer/Resources/Drivers/CH340/`
   - `src/ArduinoMixer/Resources/Drivers/CP210x/`
3. Rebuild / republish so files are embedded.

Alternatively place the same folders next to the EXE as `Drivers\CH340` and `Drivers\CP210x`.

Or run `fetch-drivers.bat` (best-effort download; vendors change URLs often).

## Features

- Qt-style console UI (master + 6 channels, segmented VU, Assign)
- Per-app binding (WASAPI via NAudio), duplicate-app swap
- Binding presets (save/restore, icons, animated delete; optional volume storage)
- Settings: slider step 1–10%
- Hardware mute / monitoring gestures (firmware)
- Arduino COM autodetect (dual baud)

## License

App source: MIT (see repository root). NAudio and other NuGet packages keep their own licenses.
Vendor USB drivers are not redistributed in git — add them locally before embedding.

