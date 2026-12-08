# Events

## Events sent by the module

The module sends CLASS1.INFORMATION On and Off when the [decision matrix](./decisionmatrix.md) sets or clears an output. The events have three data bytes:

| Byte | Content |
| ---- | ------- |
| 0 | Index: the pin number - 3 (0 = pin 3 ... 17 = pin 20) |
| 1 | Zone of the module (register 0) |
| 2 | Subzone of the pin (registers 5-22) |

| Event | When | Priority |
| ----- | ---- | -------- |
| [CLASS1.INFORMATION (20), Type=3, On](https://grodansparadis.github.io/vscp-doc-spec/#/./class1.information?id=type3) | A SET action set the output of a pin, or SETALL set all of them (one event for each pin 3-20). | 3 |
| [CLASS1.INFORMATION (20), Type=4, Off](https://grodansparadis.github.io/vscp-doc-spec/#/./class1.information?id=type4) | A CLR action cleared the output of a pin, or CLRALL cleared all of them (one event for each pin 3-20). | 3 |

The events are sent each time an action is done, also when the output already was in that state. Writing the control registers sends no events, as on the CAN4VSCP Odessa.

On Wi-Fi the events have the GUID of the module and, with SNTP, the time. On CAN they are CAN4VSCP frames from the nickname of the module.

The module also sends the standard VSCP protocol events: replies to register reads and writes, the new node online event at nickname discovery, and a heartbeat every minute ([Transports](./transports.md)).

## Events the module acts on

- **CLASS1.PROTOCOL** (0): register read/write, page read/write, extended page read/write, *who is there*, decision matrix info, set/drop nickname, GUID reset sequence, reset device. On Wi-Fi also **CLASS2.PROTOCOL** (1024) register read/write.
- **Any other event** that matches a row of the [decision matrix](./decisionmatrix.md), for example [CLASS1.CONTROL, TurnOn (30, 5)](https://grodansparadis.github.io/vscp-doc-spec/#/./class1.control?id=type5) and TurnOff (30, 6).

[filename](./bottom-copyright.md ':include')
