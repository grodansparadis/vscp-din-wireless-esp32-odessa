# vscp-din-wireless-esp32-odessa

[![Build](https://github.com/grodansparadis/vscp-din-wireless-esp32-odessa/actions/workflows/build.yml/badge.svg)](https://github.com/grodansparadis/vscp-din-wireless-esp32-odessa/actions/workflows/build.yml)

Version 2 of the Odessa module: the [CAN4VSCP Odessa](https://github.com/grodansparadis/can4vscp-odessa) on an ESP32-S3, with CAN **or** Wi-Fi.

Odessa has eighteen digital outputs, numbered 3-20 after the pins of its expansion connector (pin 13 and 14 have no output), for relays, LEDs or other actuators. The outputs are set with three control registers, which are saved and restored at start, and by other nodes' events through the decision matrix (SET, CLR, SETALL, CLRALL), which sends On/Off events. Each pin has its own subzone. It has the same registers, events and decision matrix as the CAN4VSCP Odessa.

The transport is selectable (register, init button or menuconfig):

- **CAN** - a VSCP Level I node on a CAN4VSCP bus (125 kbit/s, nickname discovery)
- **Wi-Fi** - a VSCP Level II node: VSCP link protocol (TCP/IP), UDP, multicast and MQTT

## Documentation

* [User manual](https://grodansparadis.github.io/vscp-din-wireless-esp32-odessa/) (the `docs` folder, made with [docsify](https://docsify.js.org))

## Project files

| Folder | |
| ------ | - |
| `firmware` | ESP-IDF (6.0 or later) firmware. See [Building and flashing](docs/firmware.md) |
| `mdf` | Module Description File, `odessa_esp32.xml` |
| `docs` | User manual (docsify) |

## Quick start

```bash
cd firmware
cp sdkconfig.defaults.local.example sdkconfig.defaults.local   # Wi-Fi: set SSID and password
idf.py set-target esp32s3
idf.py build flash monitor
```

To view the manual locally: `npx docsify-cli serve docs`.

Part of the [VSCP Project](https://www.vscp.org).

Copyright 2015-2026 (C) Åke Hedman, [Grodans Paradis AB](https://www.grodansparadis.com).
Licensed under the MIT License. See the LICENSE file.

## Manual as PDF

The whole manual is available as a PDF:
[vscp-din-wireless-esp32-odessa.pdf](https://github.com/grodansparadis/vscp-din-wireless-esp32-odessa/releases/download/docs-latest/vscp-din-wireless-esp32-odessa.pdf) (latest, made from the docs on main).
Every release includes the PDF manual of its own version, made by the
**PDF manual** workflow; see [docs/tools/README.md](docs/tools/README.md).
