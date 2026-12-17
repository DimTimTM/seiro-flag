# Third-party notices

The SEIRO FLAG firmware binary (`release/*.hex`) contains code from:

## FastLED 3.6.0 — MIT License
Copyright (c) 2013 FastLED. https://github.com/FastLED/FastLED

Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated
documentation files (the "Software"), to deal in the Software without restriction, including without limitation
the rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of the Software, and to
permit persons to whom the Software is furnished to do so, subject to the following conditions:
The above copyright notice and this permission notice shall be included in all copies or substantial portions of
the Software.
THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED.

## Arduino AVR core 1.8.6 — GNU LGPL 2.1
Copyright (c) Arduino LLC and contributors. https://github.com/arduino/ArduinoCore-avr
Statically linked. The complete source of the SEIRO FLAG firmware and the build scripts are in this repository,
so the firmware can be rebuilt and relinked against a modified core (LGPL 2.1, section 6).
`build_env/sketchbook/hardware/seiro/avr/variants/flag/pins_arduino.h` is a modified copy of the core's
Leonardo variant (only the RX/TX LED macros were changed) and stays under LGPL 2.1.

## Tools (not distributed in this repository)
* avrdude (GNU GPL 2.0) — used by `tools/flash_seiro_flag.ps1`, taken from the local Arduino installation.
* SimHub is a separate proprietary product (https://www.simhubdash.com). SEIRO FLAG implements its documented
  "Standard Serial" device protocol for interoperability and contains no SimHub code. The SimHub profile includes
  SimHub's default flag animation patterns so that it looks familiar in SimHub.
