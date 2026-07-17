# Changelog

All notable changes to this project are documented here.

## 0.4.1

### App (.NET WPF)

- Project layout: `app/` (desktop) + `firmware/` (Arduino); legacy Win32 C removed
- Binding presets: save/restore channel↔app maps, dropdown with exe icons
- Preset dirty/highlight UX; overwrite confirm on save when dirty
- Settings: volume step 1–10%; optional “save volumes in presets” (independent of dirty state)
- Smooth fader updates from hardware; dual-baud COM probe (115200 / 250000)
- Bundled CH340/CP210x driver install prompt (vendor files not in git)
- Guard against spurious hardware mute while dragging UI faders; throttle serial volume spam

### Firmware

- Assign protocol (`ASSIGN`, `A:`, `B,phys,logical`)
- Configurable volume step (`STEP,<n>`)
- Monitoring gestures; LED states (`LS`)
- Dead-zone fix aligned to one volume step
- Lighter handling of PC `S,` volume updates (less LED/button interference)

## 0.3.2

- Earlier firmware baseline (see git history; Win32 C app removed in 0.4.1)
