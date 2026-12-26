# DT71 ESR mode (experimental)

An unofficial patch that adds an **ESR measurement mode** to the Miniware DT71 tweezers, firmware APP 1.15.

This is not affiliated with Miniware. The repository contains **no Miniware firmware**: you build the image from your own copy of the stock `DT71APP115.hex`.

> **Use at your own risk.** Tested on a single device. A failed flash may leave the tweezers without a working application. The original firmware has not been restored through this route, so recovery is unproven.

## What it adds

Short-press through the Measure modes: `Vx > Rx > Dx > Cx > Lx > Fx > ESR > waveform`.

```text
ESR  0.80  105uF
GOOD IF <= 100uF
```

| Second line | Meaning |
|---|---|
| `GOOD IF <= 100uF` | This ESR is acceptable for a part whose **printed** value is 100 uF or less |
| `BAD IF >= 10uF` | ESR is too high for any part of 10 uF or more |
| `SHORT OR >2000uF` | Short, resistor or a very large capacitor; no verdict |

Compare the verdict with the value printed on the case, not with the measured capacitance: a dried-out 1000 uF part looks like a healthy 100 uF one. The limit is a rule of thumb, ESR x C <= 100 Ohm*uF, about twice a typical new general-purpose electrolytic. Low-ESR series need a much lower value, so check their datasheet.

**Discharge capacitors before measuring.**

## Accuracy so far

One device, compared with an ATmega328 transistor tester (which is not a reference instrument either):

| Part | Tester | DT71 |
|---|---|---|
| Tips shorted | - | 0.03 Ohm |
| 2 x 1.8 Ohm (nominal) in series | - | 3.6 Ohm |
| 2200 uF | 0.01 Ohm, 2052 uF | -0.01 Ohm, no C reading |
| 100 uF class | 0.2 Ohm, 108 uF | 0.10 Ohm, 131 uF |
| 47 uF | 0.66 Ohm, 43.9 uF | 1.0 Ohm, 45 uF |
| 3.9 uF 400 V | 2.2 Ohm, 4.29 uF | 4.58 Ohm, 4 uF (before the 0.23 Ohm correction) |

Expect roughly +/-0.1 Ohm from 100 uF up. Below that the reading can be up to about twice the tester's; losses inside the electrolytic are the suspected reason, not a proven one. The shorted-tips and resistor rows were taken with an earlier build that has the same resistor calculation.

### Set the correction for your device

`BIAS_OHM` in `esr.c` (0.23) was fitted to **one capacitor on one device**. It most likely compensates the op-amp input offset, so yours will probably differ. Measure a good capacitor of about 1000-2000 uF with very low ESR, then set `BIAS_OHM` to `0.23 + (reading - real ESR)` and rebuild.

## Build

Needs `arm-none-eabi-gcc` and Python 3.

```bash
make STOCK=/path/to/DT71APP115.hex
```

`build.py` accepts only the exact stock file listed in `original.sha256` and writes `DT71E4.HEX`. `make test` runs the measurement code against a model of the circuit on your computer.

## Flash (macOS)

On the test device (macOS 15), plain copying ended with `.RDY` while the old firmware kept running. `raw_flash.py` writes to the DFU disk directly, without letting macOS mount it:

```bash
make nomount
sudo python3 raw_flash.py DT71E4.HEX
```

Connect the controller in DFU mode only **after** the prompt. The script writes only to a newly attached disk that is under 2 MB, is FAT12, contains `CAL.INI` and has no firmware file on it yet. The start-up screen shows `DT71 ESR-4` when the new firmware is running.

Other systems have not been tested.

## What is changed in the firmware

- One extra pair of Measure submodes and a hook in the main loop.
- The ESR code replaces the factory calibration-station routine, which is disabled. User calibration data is not touched.
- The image keeps its original size, because the bootloader is reported to reject longer ones.

How it measures: 200 pulses, one per millisecond, about 34 us each, through the built-in 1 kOhm source. The op-amp output is sampled every 1.56 us; the voltage step gives ESR and the remaining charge gives capacitance.

## Credits

DFU size limit, 32-byte HEX records and other bootloader findings: [omercanga/DT71_Firmware_guncelleme](https://github.com/omercanga/DT71_Firmware_guncelleme).

## License

MIT, see [LICENSE](LICENSE). It covers only the code in this repository, not the Miniware firmware.
