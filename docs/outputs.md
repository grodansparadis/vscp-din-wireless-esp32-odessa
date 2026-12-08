# Outputs

The Odessa has eighteen output positions, numbered **3-20** after the pins of its 24 pin expansion connector. Pin 13 (not connected) and pin 14 (RESET on the CAN4VSCP Odessa) have no output, so there are sixteen outputs. See [Hardware](./hardware.md) for the GPIO of each pin.

## Setting the outputs

There are two ways to set an output.

### Control registers

Each output is one bit in one of the three control registers on page 0:

| Register | Bit 0 | Bit 1 | Bit 2 | Bit 3 | Bit 4 | Bit 5 | Bit 6 | Bit 7 |
| -------- | ----- | ----- | ----- | ----- | ----- | ----- | ----- | ----- |
| 2 | Pin 3 | Pin 4 | Pin 5 | Pin 6 | Pin 7 | Pin 8 | Pin 9 | Pin 10 |
| 3 | Pin 11 | Pin 12 | (13) | (14) | Pin 15 | Pin 16 | Pin 17 | Pin 18 |
| 4 | Pin 19 | Pin 20 | - | - | - | - | - | - |

- **Write** a value to set all outputs of the register at once: 1 = active, 0 = inactive. The value is **saved**, and the outputs are set from it when the module starts.
- **Read** to get the outputs as they are, also when the decision matrix has changed them. The bits without an output (13, 14 and register 4 bit 2-7) read 0.
- A register write sends **no events**, as on the CAN4VSCP Odessa. The reply to the write (CLASS1.PROTOCOL, Read/Write response) has the new value.

To change one output without touching the others, read the register, change the bit and write it back.

### Decision matrix

The [decision matrix](./decisionmatrix.md) sets and clears outputs when other nodes send events:

| Action | Does |
| ------ | ---- |
| SET | Sets one output, and sends CLASS1.INFORMATION, On for it. |
| CLR | Clears one output, and sends CLASS1.INFORMATION, Off for it. |
| SETALL | Sets all outputs, and sends On for each pin 3-20. |
| CLRALL | Clears all outputs, and sends Off for each pin 3-20. |

The events are sent each time the action is done, also when the output already was in that state, so they can be used to confirm a command. See [Events](./events.md).

An output set by the decision matrix is **not saved**: after a restart the outputs are set from the control registers as they were last written. Write the control register if the new state should be kept.

## Subzones

Each pin has a subzone (page 0, registers 5-22, default: the pin number). The subzone is sent in the On/Off events for the pin, and a SET or CLR action can be made to act only when the event is for the subzone of its pin. This way a row can be set up for each output, all triggered by the same type of event, and the subzone in the event chooses the output. See [Decision matrix](./decisionmatrix.md).

## At start

1. The outputs are set to the inactive level before the GPIOs are driven.
2. They are then set from the saved control registers (2-4).
3. The decision matrix starts to work when the module has a nickname (CAN) or at once (Wi-Fi).

[filename](./bottom-copyright.md ':include')
