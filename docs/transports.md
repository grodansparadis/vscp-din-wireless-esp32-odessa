# Transports: CAN and Wi-Fi

The module uses one transport at a time. The outputs, registers, events and decision matrix are the same on both.

| | CAN | Wi-Fi |
| - | --- | ----- |
| VSCP level | Level I | Level II |
| Addressing | 8-bit nickname, found by nickname discovery | GUID. CLASS1.PROTOCOL register access also works with a nickname (default 0x10) |
| Events | CAN4VSCP frames, 125 kbit/s, 29-bit id | Link protocol, UDP, multicast and MQTT at the same time |
| Heartbeat | CLASS1.INFORMATION, Node heartbeat (20, 9) every minute | CLASS2.INFORMATION, Heartbeat (1026, 2) and CLASS2.PROTOCOL, Capabilities (1024, 20) every minute |
| Status LED | Blinks during nickname discovery, on when the module has a nickname | Blinks while connecting, on when connected |


## Choosing the transport

The transport is saved in **register 23 on page 0** (0 = CAN, 1 = Wi-Fi). It is used from the next start.

- **Init button**: hold it more than ten seconds. The LED blinks very fast when the time has passed. Release it, and the module saves the other transport and restarts.
- **Register**: write 0 or 1 to register 23 on page 0, then restart the module (CLASS1.PROTOCOL, Reset device, or power off/on). You can do this over the transport in use, for example change a module on the CAN bus to Wi-Fi.
- **menuconfig**: *Transport on first start* sets the transport used the first time (and after the flash is erased).

> Wi-Fi needs an SSID and password in the firmware (see [Building](./firmware.md)). A module set to Wi-Fi without them still sets its outputs from the saved control registers but can not be reached, and the LED blinks slowly. Change it back to CAN with the init button.

## CAN (CAN4VSCP)

The module is a normal CAN4VSCP Level I node:

- 125 kbit/s, extended (29-bit) identifiers. The id holds priority, class, type and the nickname of the sender ([VSCP over CAN](https://grodansparadis.github.io/vscp-doc-spec/#/./vscp_over_can)).
- On first start it has no nickname and does nickname discovery: it first asks for a segment controller, then probes for a free nickname. The nickname is saved and used from then on.
- **Init button** held 2.5 to 10 seconds and released: the module drops its nickname and does nickname discovery again, as the init button on the other CAN4VSCP modules.
- Register read/write, page read/write, extended page read/write, *who is there*, decision matrix info, *drop nickname*, *set nickname* and the GUID reset sequence are handled.

See [Connecting to a CAN4VSCP bus](./connecting.md) for cabling.

## Wi-Fi

The module joins the Wi-Fi network set in the firmware and is a Level II node, reachable in four ways at the same time:

| Transport | Default | VSCP |
| --------- | ------- | ---- |
| VSCP link protocol (TCP/IP) | Port 9598, user `vscp`, password `secret`, up to 3 clients | [Text protocol](https://grodansparadis.github.io/vscp-doc-spec/#/./vscp_tcpiplink): login, `send`, `retr`, `rcvloop`, filters, ... |
| UDP | Port 33333, events sent to 255.255.255.255 (broadcast) | [VSCP frames](https://grodansparadis.github.io/vscp-doc-spec/#/./vscp_over_udp), one per datagram, not encrypted |
| Multicast | Group 224.0.23.158, port 44444 | [VSCP frames](https://grodansparadis.github.io/vscp-doc-spec/#/./vscp_multicast) on the VSCP multicast group |
| MQTT | Off; broker set in the firmware | [VSCP JSON events](https://grodansparadis.github.io/vscp-doc-spec/#/./vscp_over_mqtt), published on `vscp/{guid}/{class}/{type}`, received on `vscp/{guid}/in` |

UDP and multicast frames are not encrypted and need no login, so any host on the local network can set the outputs over them; turn them off on a network you do not trust (see [Building](./firmware.md)). Events received over any of them are handled by the module (register read/write and the other protocol events) and run through the decision matrix. Events from the module are sent over all of them.

### GUID

The GUID is made from the Wi-Fi MAC address: `FF:FF:FF:FF:FF:FF:FF:FE:<MAC>:00:00` ([Ethernet/MAC address based GUID](https://grodansparadis.github.io/vscp-doc-spec/#/./vscp_globally_unique_identifiers)). The same GUID is used on CAN, where *who is there* reports it.

### Register access over Wi-Fi

The Odessa has two register pages: page 0 (zone, control and subzone registers) and page 1 (the decision matrix).

- **CLASS1.PROTOCOL** (0) read/write register events to the module nickname (0x10 by default; change it in menuconfig or with CLASS1.PROTOCOL, Set nickname) reach the registers on the selected page, page 0 after a start.
- **CLASS1.PROTOCOL** extended page read/write (types 37 and 38) carry the page in the event and work for both pages. This is the easy way to read and write the decision matrix over Wi-Fi.
- **CLASS2.PROTOCOL** (1024) Level II register read/write with 32-bit addresses. Page 0 registers are at the same address as the register number (control register 0 at 0x02). Page 1 is at 0x100-0x17F, so the decision matrix is at **0x100-0x13F**. The standard registers are at 0xFFFFFF80-0xFFFFFFFF; the page select register is 0xFFFFFF92/0xFFFFFF93.

> On Wi-Fi the module is a Level II node, so its standard registers are at 0xFFFFFF80 and up, not at 0x80. A CLASS1.PROTOCOL write to register 0x93 does therefore not select a page over Wi-Fi; use the extended page events or the Level II addresses above. On CAN the page select register is at 0x92/0x93 as on all Level I nodes.

The decision matrix info (CLASS1.PROTOCOL, Get decision matrix info) says eight rows at register 0 on page 1 on CAN, and eight rows at address 0x100 on Wi-Fi.

### Decision matrix over Wi-Fi

Level I events (class 0-511) and CLASS2.LEVEL1 events (class 512-1023, a Level I event with the GUID of the receiver in the first 16 data bytes) are run through the decision matrix as on CAN. The originating address of a row is checked against the last byte of the sender GUID. Other Level II events do not match any row.

### Time

With SNTP on (default) the events carry the time in nanoseconds since 1970. On CAN, and before the time is set, the timestamp is the time since the start.

[filename](./bottom-copyright.md ':include')
