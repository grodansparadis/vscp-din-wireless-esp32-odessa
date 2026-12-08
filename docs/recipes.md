# Recipes

## Light on and off from a wall switch

A wall switch module sends CLASS1.CONTROL, TurnOn (30, 5) and TurnOff (30, 6) with zone 1, subzone 7 in bytes 1 and 2. A relay driver on pin 7 runs the light. Pin 7 has subzone 7 by default.

| Page | Register | Value | |
| ---- | -------- | ----- | - |
| 0 | 0 | 1 | Module zone |
| 1 | 0-7 | 0, 0x90, 0xFF, 30, 0xFF, 5, 0x01, 0x87 | Row 1: TurnOn to zone 1 → SET pin 7 if the subzone is 7 |
| 1 | 8-15 | 0, 0x90, 0xFF, 30, 0xFF, 6, 0x02, 0x87 | Row 2: TurnOff to zone 1 → CLR pin 7 if the subzone is 7 |

Flags 0x90 = enabled and check the zone. The module confirms each command with On or Off for pin 7 (index 4), so a panel or the switch module can show the real state.

## Everything off when you leave

A *leaving home* button on a node with nickname 0x30 sends CLASS1.CONTROL, TurnOff (30, 6). Any TurnOff from that node clears all outputs:

| Page | Register | Value | |
| ---- | -------- | ----- | - |
| 1 | 16-23 | 0x30, 0xC0, 0xFF, 30, 0xFF, 6, 0x04, 0 | Row 3: TurnOff from node 0x30 → CLRALL |

Flags 0xC0 = enabled and check the originating address. On Wi-Fi the originating address is the last byte of the sender GUID.

## Outputs that stay as they are after a power failure

Outputs set with the control registers are saved; outputs set by the decision matrix are not. For outputs that should come back on after a power failure (a circulation pump, say), set them with a register write, for example from a VSCP daemon script or VSCP Works:

| Page | Register | Value | |
| ---- | -------- | ----- | - |
| 0 | 2 | 0x01 | Pin 3 active, saved |

## A test panel

Write 0xFF, 0xF3 and 0x03 to registers 2, 3 and 4 (page 0) to activate all outputs, and 0 to turn them off again. Connect LEDs with resistors to the outputs to see them, or read the registers back.

[filename](./bottom-copyright.md ':include')
