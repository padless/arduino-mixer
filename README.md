# Arduino Mixer

Physical multi-channel volume mixer for Windows: Arduino Nano hardware panel + .NET 8 WPF app (WASAPI per-app volumes).

**Version: 0.4.1** · License: [MIT](LICENSE)

## Repository layout

| Path | Description |
|------|-------------|
| [`app/`](app/) | .NET 8 WPF desktop app (single-file EXE) |
| [`firmware/`](firmware/) | Arduino sketch + wiring guide |
| [`CHANGELOG.md`](CHANGELOG.md) | Release notes |
| [`VERSION`](VERSION) | Current version string |

Legacy Win32 C (`mixer/`) was removed in 0.4.1.

## Requirements

- Windows 10/11 x64
- [.NET 8 SDK](https://dotnet.microsoft.com/download/dotnet/8.0) (to build)
- Arduino Nano (or Uno/Mega) + CD74HC4067 multiplexers + WS2812 (optional)
- Adafruit NeoPixel library (Arduino IDE Library Manager)

## Quick start

### App

```bat
cd app
publish.bat
```

Run `app\publish\ArduinoMixer.exe`.

Details: [`app/README.md`](app/README.md).

### Firmware

1. Open `firmware/mixer_controller/mixer_controller.ino` in Arduino IDE.
2. Set `ACTIVE_SLIDERS` / `ACTIVE_BUTTONS` / `WS2812_COUNT` to match your wiring.
3. Flash at **115200** baud (the app also probes **250000** for older builds).

Wiring guide (RU): [`firmware/GUIDE.md`](firmware/GUIDE.md).

## Features

- Console UI: master + channels, segmented VU meters, Assign mapping
- Per-app WASAPI binding; binding presets with exe icons
- Settings: hardware volume step 1–10%; optional volume storage in presets
- Hardware mute / monitoring gestures (firmware)
- Dual-baud COM autodetect; optional bundled CH340/CP210x driver install

## Serial protocol (115200)

| Direction | Format |
|-----------|--------|
| Arduino → PC | `V<ch>:<vol>`, `M<ch>:<mute>`, `A:<phys>`, `LS,<s0>,…`, `READY` |
| PC → Arduino | `S,<ch>,<vol>,<mute>`, `B,<phys>,<logical>`, `ASSIGN`, `STEP,<n>`, `HELLO` |

Channels **0–5**. Volume **0–100%**. Physical sliders map to logical channels via **Assign**.

## USB drivers

Vendor INF/SYS/CAT files are **not** stored in this repository (license restrictions).  
Place them under `app/src/ArduinoMixer/Resources/Drivers/` before publish — see [`app/README.md`](app/README.md).

## CI (GitLab)

[`.gitlab-ci.yml`](.gitlab-ci.yml) publishes a self-contained `ArduinoMixer.exe` on `main` and on tags.  
Requires a **Windows** runner with the .NET 8 SDK (adjust or remove `tags:` to match your runners).

## Contributing

1. Keep `VERSION`, `CHANGELOG.md`, and `<Version>` in `ArduinoMixer.csproj` in sync.
2. Do not commit `bin/`, `obj/`, `app/publish/`, or vendor driver binaries.
3. Prefer small, focused commits; describe *why* in the message.
