# Hardware

## Most current information

You find the most current information about the module in its repository <https://github.com/grodansparadis/vscp-din-wireless-esp32-odessa>.

> The Odessa board for the ESP32-S3 is to be designed. Until it is ready the firmware runs on an ESP32-S3 (or ESP32) DevKit with a relay board, LEDs or a [Zeus expansion board](https://github.com/grodansparadis/can4vscp-odessa) wired to the GPIOs, and a 3.3 V CAN transceiver such as the SN65HVD230/232. The schematic of the [CAN4VSCP Odessa](https://github.com/grodansparadis/can4vscp-odessa) shows the connector it will be based on.

## The board

The board is planned to have

- an ESP32-S3-WROOM-1 module (native USB for flashing and the log)
- a 3.3 V CAN transceiver with a bus protector and a 120 Ω terminator on a jumper
- a switching regulator for +9 to +28 V in, so the module can be powered over the CAN4VSCP bus
- the 24 pin expansion connector of the CAN4VSCP Odessa, with the outputs on the same pins
- a status LED, a power LED and an init button

## Outputs and GPIO use

The outputs are numbered as the pins of the 24 pin expansion connector of the CAN4VSCP Odessa. These are the defaults in the firmware (`idf.py menuconfig` → *VSCP Odessa module* → *Board*). Every pin can be changed there, and set to -1 for no GPIO (the output is then only a register bit).

| Output | Control register bit | CAN4VSCP Odessa (PIC18F26K80) | ESP32-S3 (default) | ESP32 | ESP32-C3 |
| ------ | -------------------- | ----------------------------- | ------------------ | ----- | -------- |
| Pin 3 | 2, bit 0 | RC7 | GPIO4 | GPIO4 | GPIO0 |
| Pin 4 | 2, bit 1 | RC6 | GPIO5 | GPIO5 | GPIO1 |
| Pin 5 | 2, bit 2 | RC3 | GPIO6 | GPIO13 | GPIO2 |
| Pin 6 | 2, bit 3 | RC4 | GPIO7 | GPIO14 | GPIO3 |
| Pin 7 | 2, bit 4 | RC5 | GPIO15 | GPIO16 | GPIO4 |
| Pin 8 | 2, bit 5 | RA0 | GPIO16 | GPIO17 | GPIO5 |
| Pin 9 | 2, bit 6 | RA1 | GPIO17 | GPIO18 | GPIO6 |
| Pin 10 | 2, bit 7 | RA2 | GPIO18 | GPIO19 | GPIO10 |
| Pin 11 | 3, bit 0 | RA3 | GPIO8 | GPIO23 | - |
| Pin 12 | 3, bit 1 | RA5 | GPIO9 | GPIO25 | - |
| Pin 13 | 3, bit 2 | Not connected | - | - | - |
| Pin 14 | 3, bit 3 | RESET | - | - | - |
| Pin 15 | 3, bit 4 | RB4 | GPIO12 | GPIO26 | - |
| Pin 16 | 3, bit 5 | RC2 | GPIO13 | GPIO27 | - |
| Pin 17 | 3, bit 6 | RB1 | GPIO14 | GPIO32 | - |
| Pin 18 | 3, bit 7 | RB0 | GPIO21 | GPIO33 | - |
| Pin 19 | 4, bit 0 | RB6 | GPIO38 | GPIO12 | - |
| Pin 20 | 4, bit 1 | RB5 | GPIO39 | GPIO15 | - |

| Use | ESP32-S3 (default) | ESP32 | ESP32-C3 |
| --- | ------------------ | ----- | -------- |
| Status LED (lit when high) | GPIO2 | GPIO2 | GPIO7 |
| Init button (low when pressed) | GPIO0 | GPIO0 | GPIO9 |
| CAN TX (transceiver D) | GPIO10 | GPIO21 | GPIO21 (UART0 TX) |
| CAN RX (transceiver R) | GPIO11 | GPIO22 | GPIO20 (UART0 RX) |
| USB D-/D+ (flashing, log) | GPIO19/20 | | GPIO18/19 |

### ESP32-S3

The pin choice keeps away from the strapping pins that matter (GPIO3, 45, 46), the USB pins (19, 20), UART0 (43, 44) and the pins the flash and PSRAM use (26-37). GPIO0 is the boot strapping pin: holding the init button while the module is reset starts the ROM download mode, as the BOOT button on the DevKits.

### ESP32

Only pins that can be outputs are used (GPIO34-39 are input only). GPIO16 and 17 are used by the PSRAM on WROVER modules: move pin 7 and 8 to other GPIOs (or -1) on those. GPIO5, 12 and 15 are strapping pins: what is connected to pin 4, 19 and 20 must not pull them away from their default level at reset (GPIO12 high at reset sets the flash voltage to 1.8 V). GPIO0 and GPIO2 are strapping pins too; the init button on GPIO0 is the BOOT button on most DevKits.

### ESP32-C3

- The ESP32-C3 has too few free pins for all outputs. Pin 3-10 (control register 0) have GPIOs; pin 11-20 have none by default. Their register bits still work.
- CAN uses the UART0 pins, so the log is on the USB serial/JTAG port only (`sdkconfig.defaults.esp32c3`).
- GPIO2, GPIO8 and GPIO9 are strapping pins. Pin 5 is on GPIO2; what is connected to it must not pull it low at reset. The init button is GPIO9, the BOOT button on the C3 DevKits: holding it at reset starts the ROM download mode.

## The outputs

The outputs are **3.3 V logic**, straight on the ESP32 pins. They can drive an LED with a resistor or the input of a driver, but not a relay coil. Use a driver: a ULN2803, a transistor for each relay, or a ready made relay board.

- An output is **high when it is active** (menuconfig *Outputs are high when they are active*), as on the CAN4VSCP Odessa. Clear the setting for relay boards that pull in on a low input (many opto-isolated boards).
- At start the outputs are set to the inactive level before they are driven, and then set from the saved control registers.
- Use relays and contacts rated for the load, and a flyback diode over each coil when the driver does not have one (the ULN2803 has).

## Connectors

### CAN and power

| Pin | Use |
| --- | --- |
| 1 | GND |
| 2 | CANL |
| 3 | CANH |
| 4 | +9 to +28 V DC |

See [Connecting to a CAN4VSCP bus](./connecting.md) for the bus cabling.

### USB

The ESP32-S3 and ESP32-C3 have a USB serial/JTAG port on the module. It is used to flash the firmware and to see the log.

### Terminator

Put a jumper on the terminator header to connect the 120 Ω terminator between CANH and CANL, when the module is at one end of the bus.

[filename](./bottom-copyright.md ':include')
