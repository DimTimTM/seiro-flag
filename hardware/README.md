# SEIRO FLAG — hardware / аппаратная часть

Licensed under **CERN-OHL-P-2.0** (see [LICENSE](LICENSE)). Firmware: MIT (see [../LICENSE](../LICENSE)).

![wiring](wiring.svg)

## Bill of materials / Перечень компонентов

| # | Part / Компонент | Qty | Notes / Примечание |
|---|---|---|---|
| 1 | ATmega32U4 module, 5 V / 16 MHz, "Pro Micro" form factor, Caterina bootloader | 1 | USB-C or micro-USB variant |
| 2 | WS2812B RGB LED matrix 8×8 (64 LEDs) | 1 | Chained as a **vertical serpentine** in the reference build (column 0 top→bottom, column 1 bottom→top, …) seen from the front |
| 3 | Smoked (tinted) front glass/acrylic | 1 | |
| 4 | White diffuser sheet | 1 | between matrix and glass |
| 5 | Enclosure | 1 | |
| 6 | USB cable | 1 | |
| 7 | *Recommended:* 330 Ω resistor in series with DIN | 1 | protects the first LED's data input |
| 8 | *Recommended:* 470–1000 µF / 10 V capacitor across matrix 5 V / GND | 1 | absorbs the inrush when LEDs switch |

## Wiring / Подключение

| Pro Micro | Matrix | Note |
|---|---|---|
| D6 (PD7) | DIN | data, 800 kHz WS2812 protocol |
| GND | GND | |
| RAW / USB 5 V (VBUS) | 5V | the matrix is powered from the USB line directly, not from the module's regulator |

Power budget: USB 2.0 port = 500 mA. The firmware limits the **estimated** current of the whole device to
450 mA on every frame (`firmware/SEIRO_FLAG/display.h`), calibrated per unit with a USB meter
(`tools/seiro_tool.py calibrate`).

Orientation: the firmware maps SimHub's 8×8 frame onto the physical chain with rotation / mirror / serpentine
settings (`config.h` defaults, per-unit override in EEPROM). Verify each assembly with `tools/seiro_tool.py arrow`.

## USB identity

| | |
|---|---|
| Application | `VID 0x1209` / `PID` from pid.codes, product string `SHd,SEIRO FLAG` (the `SHd,` prefix is required by SimHub auto-detection), manufacturer `SEIRO`, unique serial number derived from the ATmega32U4 factory ID |
| Bootloader | unchanged Caterina (`2341:0036` on the reference module), avr109, 57600 Bd |
