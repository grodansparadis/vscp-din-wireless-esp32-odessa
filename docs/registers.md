# Registers

All VSCP modules have a set of 8-bit registers. Registers 128-255 are the standard registers; their content is the same for all VSCP modules (GUID, MDF URL, nickname, alarm status, page select, ...). See the [VSCP specification](https://grodansparadis.github.io/vscp-doc-spec/#/./vscp_register_abstraction_model).

The lower 128 registers are for the module. The Odessa has **two pages**: page 0 for the zones and outputs and page 1 for the decision matrix. Select the page with the page select standard registers (0x92 MSB, 0x93 LSB) or use the extended page read/write events, which carry the page. The register map is the same as on the [CAN4VSCP Odessa](https://github.com/grodansparadis/can4vscp-odessa); register 23 on page 0 is new.

Registers marked *saved* are kept in flash and used after a restart. On Wi-Fi (Level II) the registers also have a flat address, page × 256 + register; see [Transports](./transports.md).

## Overview

| Page | Register | Description | Saved |
| ---- | -------- | ----------- | ----- |
| 0 | 0 | Module zone | yes |
| 0 | 1 | Module subzone | yes |
| 0 | 2 | Control register 0: outputs pin 3-10 | yes |
| 0 | 3 | Control register 1: outputs pin 11-18 | yes |
| 0 | 4 | Control register 2: outputs pin 19-20 | yes |
| 0 | 5-22 | Subzone for pin 3-20 | yes |
| 0 | 23 | Transport (ESP32) | yes |
| 0 | 24-127 | Reserved, read 0 | |
| 1 | 0-63 | Decision matrix, 8 rows | yes |
| 1 | 64-127 | Reserved, read 0 | |

Writing a reserved register gives an error (the Read/Write response has the value read back, 0, instead of the one written).

## Zone (page 0, 0-1)

| Register | Description | Default |
| -------- | ----------- | ------- |
| 0 | Zone of the module. Sent in byte 1 of the On/Off events. Checked by decision matrix rows with the zone flag. | 0 |
| 1 | Subzone of the module. Checked by decision matrix rows with the subzone flag. | 0 |

## Control registers (page 0, 2-4)

Writing a value activates (1) or deactivates (0) the outputs. Reading gives the outputs as they are, also when the decision matrix has set or cleared them. The value written is saved and the outputs are set from it at start. See [Outputs](./outputs.md).

### Register 2: control register 0

| Bit | Description |
| --- | ----------- |
| 0 | Output on pin 3. |
| 1 | Output on pin 4. |
| 2 | Output on pin 5. |
| 3 | Output on pin 6. |
| 4 | Output on pin 7. |
| 5 | Output on pin 8. |
| 6 | Output on pin 9. |
| 7 | Output on pin 10. |

### Register 3: control register 1

| Bit | Description |
| --- | ----------- |
| 0 | Output on pin 11. |
| 1 | Output on pin 12. |
| 2 | Pin 13, not connected. **Not used**, reads 0. |
| 3 | Pin 14, RESET. **Not used**, reads 0. |
| 4 | Output on pin 15. |
| 5 | Output on pin 16. |
| 6 | Output on pin 17. |
| 7 | Output on pin 18. |

### Register 4: control register 2

| Bit | Description |
| --- | ----------- |
| 0 | Output on pin 19. |
| 1 | Output on pin 20. |
| 2-7 | Reserved, read 0. |

Default for all three: 0 (all outputs inactive).

## Pin subzones (page 0, 5-22)

| Register | Description | Default |
| -------- | ----------- | ------- |
| 5 | Subzone for pin 3 | 3 |
| 6 | Subzone for pin 4 | 4 |
| 7 | Subzone for pin 5 | 5 |
| 8 | Subzone for pin 6 | 6 |
| 9 | Subzone for pin 7 | 7 |
| 10 | Subzone for pin 8 | 8 |
| 11 | Subzone for pin 9 | 9 |
| 12 | Subzone for pin 10 | 10 |
| 13 | Subzone for pin 11 | 11 |
| 14 | Subzone for pin 12 | 12 |
| 15 | Subzone for pin 13 (no output) | 13 |
| 16 | Subzone for pin 14 (no output) | 14 |
| 17 | Subzone for pin 15 | 15 |
| 18 | Subzone for pin 16 | 16 |
| 19 | Subzone for pin 17 | 17 |
| 20 | Subzone for pin 18 | 18 |
| 21 | Subzone for pin 19 | 19 |
| 22 | Subzone for pin 20 | 20 |

The subzone of a pin is sent in byte 2 of its On/Off events, and checked by the SET and CLR actions when bit 7 of their parameter is set. See [Decision matrix](./decisionmatrix.md).

## Transport (page 0, 23)

| Value | Transport |
| ----- | --------- |
| 0 | CAN (CAN4VSCP, Level I) |
| 1 | Wi-Fi (Level II: link protocol, UDP, multicast, MQTT) |

Used after the next restart. Other values are refused. The default is set in menuconfig (*Transport on first start*, CAN). Register 23 was not used on the CAN4VSCP Odessa. See [Transports](./transports.md).

## Decision matrix (page 1, 0-63)

Eight rows of eight bytes: row 1 at 0-7, row 2 at 8-15 ... row 8 at 56-63. See [Decision matrix](./decisionmatrix.md).

## Standard registers

| Register | Value on this module |
| -------- | -------------------- |
| 0x80 Alarm status | Always 0, the module has no alarms. |
| 0x81, 0x82 Firmware code version | 2.0 (the version of the vscp-firmware Level II code) |
| 0x92, 0x93 Page select | 0 or 1 |
| 0x94-0x96 Firmware version | 1.1.0 |
| 0x97 Bootloader algorithm | 0xFF, no VSCP bootloader |
| 0x98 Buffer size, 0x99 Pages used | 0 (deprecated registers) |
| 0xD0-0xFF GUID, MDF URL | GUID from the Wi-Fi MAC address. MDF URL `eurosource.se/odessa_esp32.xml` |

[filename](./bottom-copyright.md ':include')
