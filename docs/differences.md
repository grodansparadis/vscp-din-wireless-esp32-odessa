# Differences from the CAN4VSCP Odessa

The ESP32 module has the same register map (page 0 and page 1), events and decision matrix (eight Level I rows on page 1, actions SET, CLR, SETALL and CLRALL) as the [CAN4VSCP Odessa](https://github.com/grodansparadis/can4vscp-odessa) (firmware 1.0.3, MDF `odessa001.xml`). On a CAN4VSCP bus it works as the CAN4VSCP Odessa. These are the differences.

## New

| | |
| - | - |
| Wi-Fi | VSCP Level II over the link protocol, UDP, multicast and MQTT, as an alternative to CAN. See [Transports](./transports.md). |
| Register 23 (page 0) | Transport (0 = CAN, 1 = Wi-Fi). Register 23 was not used on the CAN4VSCP Odessa. |
| Init button held 10 s | Changes the transport and restarts. |
| Polarity | The outputs can be set to be active low in menuconfig, for relay boards that pull in on a low input. |
| GPIO per pin | Each output pin can be put on any GPIO, or on none (-1): the register bit then works but drives nothing. |
| MDF | `odessa_esp32.xml` in the [mdf](https://github.com/grodansparadis/vscp-din-wireless-esp32-odessa/tree/main/mdf) folder, with the new register, the decision matrix registers by name, the events, and the errors below corrected. |

## Fixed

These are things the CAN4VSCP Odessa firmware 1.0.3, its manual or its MDF did not do as documented. The ESP32 firmware does it the documented way.

| CAN4VSCP Odessa 1.0.3 | ESP32 |
| --------------------- | ----- |
| The subzone flag (bit 3) of a decision matrix row compared byte 2 of the event with the module **zone**. | It is compared with the module subzone (register 1), as the specification says. |
| SET and CLR with bit 7 of the parameter read the "subzone" of the pin before checking that the pin was 3-20, so parameter 128-130 compared with the zone and control registers. | The pin is checked first; parameters that are not 3-20 or 131-148 do nothing. |
| SETALL and CLRALL wrote all I/O ports of the processor, so they also switched the status LED and RB7 (PGD), which is not an output. | Only the outputs are changed. |
| Register reads and writes on page 1 accepted register 64, one past the decision matrix, and wrote it to EEPROM after the matrix. | Page 1 registers 64-127 are reserved and read 0. |
| The zone and subzone checks used bytes 1 and 2 of the event also when the event had fewer data bytes, so they compared with what was left in the buffer. | An event with too few data bytes does not match a row that checks the zone or subzone, or a SET/CLR with bit 7. |
| *Restore defaults* set the saved control registers to 0 but left the outputs as they were, so they did not match the registers until the next restart. | The outputs are turned off with the registers. |
| The manual said the module sends no events. | It sends On/Off for SET, CLR, SETALL and CLRALL, as the firmware always did. The MDF lists them. |
| The manual said the five lowest bits of the SET/CLR parameter are the pin. | The seven lowest bits, as in the firmware (131-148 = pin 3-20 with the subzone check). |
| The MDF had register 15 twice (pin 14 subzone at 15, nothing at 16), and named the bits of control register 2 pin 11 and 12. | Pin 14 subzone at 16; control register 2 bits are pin 19 and 20. |

## Not the same

- **255 in the pin subzone check.** A SET/CLR with bit 7 of the parameter also acts on an event with subzone 255 (all subzones), as the zone checks of the decision matrix do. The CAN4VSCP Odessa needed the exact subzone.
- **No events before the module has a nickname.** On CAN the module does not send events until nickname discovery is done.
- **Pages over Wi-Fi.** On Wi-Fi the module is a Level II node with its standard registers at 0xFFFFFF80 and up, so page 1 is reached with the extended page read/write events or at the Level II addresses 0x100-0x17F (see [Transports](./transports.md)). On CAN the page select registers 0x92/0x93 work as on the CAN4VSCP Odessa.
- **Buffer size and pages used** standard registers read 0 (deprecated); the CAN4VSCP Odessa read 8 and 1.
- **No VSCP bootloader.** The firmware is updated over USB or serial (`idf.py flash`). The bootloader algorithm register reads 0xFF.
- **GUID** is made from the Wi-Fi MAC address instead of being programmed.
- **The Zeus expansion connector** is not on the ESP32 module as it is: the outputs are on ESP32 GPIOs (see [Hardware](./hardware.md)), and the analog, serial and SPI functions of the connector pins are not used by this firmware, as on the CAN4VSCP Odessa sample firmware.

[filename](./bottom-copyright.md ':include')
