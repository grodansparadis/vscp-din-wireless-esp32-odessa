# Decision matrix

The decision matrix lets other nodes' events set and clear the outputs. The full description of the decision matrix is [in the specification](https://grodansparadis.github.io/vscp-doc-spec/#/./vscp_decision_matrix).

The Odessa has a Level I decision matrix with **eight rows** on **register page 1**, registers 0-63 (row 1 at 0-7, row 2 at 8-15 ... row 8 at 56-63). On Wi-Fi it is also at the Level II addresses 0x100-0x13F. Each row is eight bytes:

| Byte | Name | Description |
| ---- | ---- | ----------- |
| 0 | Oaddr | Originating address: the nickname of the node that may trigger the row, if bit 6 of the flags is set. On Wi-Fi the last byte of the sender GUID. |
| 1 | Flags | See below. |
| 2 | Class mask | Low eight bits of the class mask. Bit 8 is bit 1 of the flags. |
| 3 | Class filter | Low eight bits of the class filter. Bit 8 is bit 0 of the flags. |
| 4 | Type mask | |
| 5 | Type filter | |
| 6 | Action | What to do, see the table below. |
| 7 | Action parameter | The pin the action is for, see below. |

## Flags

| Bit | Description |
| --- | ----------- |
| 7 | Enable the row. Clear it while you edit a row. |
| 6 | Check the originating address. |
| 5 | Hardcoded. Not used. |
| 4 | Check the zone: byte 1 of the event must be the module zone (register 0) or 255. |
| 3 | Check the subzone: byte 2 of the event must be the module subzone (register 1) or 255. |
| 2 | Reserved. |
| 1 | Bit 8 of the class mask. |
| 0 | Bit 8 of the class filter. |

An event with fewer data bytes than the zone or subzone check needs does not match.

## Masks and filters

An event matches a row when, for each bit where the mask is one, the event has the same value as the filter:

| Mask bit | Filter bit | Event bit | Result |
| -------- | ---------- | --------- | ------ |
| 0 | x | x | Accept |
| 1 | 0 | 0 | Accept |
| 1 | 0 | 1 | Reject |
| 1 | 1 | 0 | Reject |
| 1 | 1 | 1 | Accept |

- To match one class, set all class mask bits to one (255, and bit 1 of the flags) and put the class in the filter.
- To match all classes, set the class mask to 0. The same goes for the type.

## Actions

| Code | Action | Parameter | Description |
| ---- | ------ | --------- | ----------- |
| 0 | **NOOP** | Not used | No operation. Will do absolutely nothing. |
| 1 | **SET** | 3-20 / 131-148 | Set the output of the pin to its active state, and send CLASS1.INFORMATION, On for it. |
| 2 | **CLR** | 3-20 / 131-148 | Set the output of the pin to its inactive state, and send CLASS1.INFORMATION, Off for it. |
| 3 | **SETALL** | Not used | Set all outputs to their active state, and send On for each pin 3-20. |
| 4 | **CLRALL** | Not used | Set all outputs to their inactive state, and send Off for each pin 3-20. |

Other action codes do nothing.

### The SET and CLR parameter

- **3-20**: the pin. The action is done for every event that matches the row.
- **131-148** (the pin + 128, bit 7 set): the action is done only when **byte 2 of the event is the subzone of the pin** (page 0, registers 5-22), or 255. An event with fewer than three data bytes does not trigger it.
- Other values do nothing. Pin 13 and 14 have no output; SET and CLR for them only send the event, as on the CAN4VSCP Odessa.

The On/Off event is sent each time the action is done, also when the output already was in that state. An output changed by the decision matrix is not saved; see [Outputs](./outputs.md).

Protocol events (CLASS1.PROTOCOL) never trigger a row. All rows are checked for each event, so several rows can act on the same event.

## Example

You want to activate the output on pin 3 when a [CLASS1.CONTROL, TurnOn (30, 5)](https://grodansparadis.github.io/vscp-doc-spec/#/./class1.control?id=type5) for subzone 3 is received. Populate row 1 (page 1, registers 0-7) with:

| Byte | Value | Description |
| ---- | ----- | ----------- |
| 0 | **0x00** | Oaddr, not used. |
| 1 | **0x80** | Flags: enable the row. Set bit 4 (0x90) to also check the zone. |
| 2 | **0xff** | Class mask: just one class. |
| 3 | **0x1e** | Class filter: CLASS1.CONTROL (30). |
| 4 | **0xff** | Type mask: just one type. |
| 5 | **0x05** | Type filter: TurnOn. |
| 6 | **0x01** | Action: SET. |
| 7 | **0x83** | Parameter: pin 3 (3), with bit 7 set to check the subzone of pin 3. |

Now a TurnOn with data `x, x, 3` activates pin 3, and the module sends CLASS1.INFORMATION, On with data `0, zone, 3`. Add a second row with type filter 0x06 (TurnOff) and action 0x02 (CLR) to turn it off again.

### One pair of rows per output

With the default subzones (the subzone of each pin is its pin number), set two rows for each output you want to control: TurnOn → SET 128 + pin and TurnOff → CLR 128 + pin. The subzone in the TurnOn/TurnOff then chooses the output. Eight rows give four outputs controlled this way; use SETALL/CLRALL or the control registers for the rest.

### All outputs off on an alarm

| Oaddr | Flags | Class mask/filter | Type mask/filter | Action | Parameter |
| ----- | ----- | ----------------- | ---------------- | ------ | --------- |
| 0 | 0x80 | 0xFF / 1 (CLASS1.ALARM) | 0xFF / 2 (Alarm occurred) | 0x04 CLRALL | 0 |

[filename](./bottom-copyright.md ':include')
