# Bundled USB-serial drivers

Place official vendor driver files here so they are embedded into the single-file exe:

```
Resources/Drivers/CH340/*.inf *.sys *.cat
Resources/Drivers/CP210x/*.inf *.sys *.cat
```

## Where to get them

- **CH340 / CH341**: WCH (WinChipHead) — https://www.wch-ic.com/downloads/CH341SER_EXE.html
  Extract the package and copy `CH341SER.INF` / `.SYS` / `.CAT` into `CH340/`.
- **CP210x**: Silicon Labs — https://www.silabs.com/developers/usb-to-uart-bridge-vcp-drivers
  Copy the Windows INF/SYS/CAT set into `CP210x/`.

Then rebuild. At first launch the app can run `pnputil /add-driver ... /install` (UAC).

If no files are embedded, you can also drop the same folders next to `ArduinoMixer.exe` under `Drivers\`.

## License

Driver binaries remain property of their vendors. Redistribute only under their license terms.
