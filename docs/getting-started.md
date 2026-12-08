# Getting started

## You need

- The Odessa board, or an ESP32-S3 (or ESP32) DevKit with a relay board or LEDs, and a CAN transceiver (CAN) or not (Wi-Fi only).
- A +9 to +28 V DC power source. On a CAN4VSCP bus the module is powered over the bus.
- For CAN: at least one more CAN4VSCP node or a CAN interface on the bus, for example a [Frankfurt](https://github.com/grodansparadis/can4vscp-frankfurt-wifi) gateway or a USB CAN adapter. A single node can not talk by itself on a CAN bus.
- For Wi-Fi: a 2.4 GHz Wi-Fi network.
- A computer with [VSCP Works](https://github.com/grodansparadis/vscp-works-qt), the VSCP daemon or just `telnet`/`nc` (Wi-Fi).

## First start

1. [Build and flash the firmware](./firmware.md). Set the Wi-Fi network if you want to use Wi-Fi.
2. Power the module. The status LED shows what it does:

   | LED | CAN | Wi-Fi |
   | --- | --- | ----- |
   | Fast blink (100 ms) | Looking for a nickname | |
   | Slow blink (500 ms) | | Connecting to the Wi-Fi network |
   | On | Running | Connected |
   | Very fast blink (50 ms) | Init button held more than 10 s: release to change transport | same |

3. On **CAN** the module starts with nickname discovery the first time, as all CAN4VSCP modules. It keeps the nickname it gets.
4. On **Wi-Fi** the serial monitor shows the IP address, and the module answers on port 9598 (VSCP link protocol).

After the first start all outputs are off, the zone and subzone are zero, the subzone of each pin is the pin number (pin 3 has subzone 3 ...) and the decision matrix is empty.

## Try it over Wi-Fi

```
$ telnet 192.168.1.50 9598
Welcome to the VSCP Odessa module (ESP32)
...
+OK
user vscp
+OK - User name accepted, password please
pass secret
+OK - Ready to work.
```

Set the output on pin 3 by writing 0x01 to control register 0 (register 2) on node 0x10, the default nickname on Wi-Fi:

```
send 0,0,11,0,,0,-,0x10,2,1
+OK - Success.
retr
```

The module answers with CLASS1.PROTOCOL, Read/Write response (0, 10). Clear it again with `send 0,0,11,0,,0,-,0x10,2,0`. Register writes send no other events, as on the CAN4VSCP Odessa.

Now let the decision matrix do it. The decision matrix is on register page 1. Over Wi-Fi the easiest way to write it is the [extended page write](https://grodansparadis.github.io/vscp-doc-spec/#/./class1.protocol?id=type38) (CLASS1.PROTOCOL, type 38: nickname, page MSB, page LSB, register, up to four values). Row 1 is registers 0-7 on page 1. This row sets pin 3 for a CLASS1.CONTROL, TurnOn (30, 5) to subzone 3, the subzone of pin 3:

```
send 0,0,38,0,,0,-,0x10,0,1,0,0x00,0x80,0xff,0x1e
send 0,0,38,0,,0,-,0x10,0,1,4,0xff,0x05,0x01,0x83
```

Flags 0x80 = row enabled. Action 1 is SET, and the parameter 0x83 is pin 3 (3) with bit 7 set: check that the subzone in the event is the subzone of the pin. Send the TurnOn, with subzone 3 in byte 2:

```
send 0,30,5,0,,0,-,0,0,3
```

The output on pin 3 is set, and the module sends CLASS1.INFORMATION, On (20, 3) with 0 (pin 3), the zone and the subzone 3. See [Decision matrix](./decisionmatrix.md) for all actions.

## Try it on CAN

Use VSCP Works with a CAN interface (or a Frankfurt gateway). *Scan* finds the module and loads the [MDF](https://github.com/grodansparadis/vscp-din-wireless-esp32-odessa/tree/main/mdf), so registers can be read and set by name, and the decision matrix rows can be edited in the decision matrix editor. The node is a normal CAN4VSCP Level I node and can be set up as a CAN4VSCP Odessa.

## Change the transport

Hold the init button for more than ten seconds (the LED blinks very fast) and release it. The module saves the other transport and restarts. Or write 0 (CAN) or 1 (Wi-Fi) to register 23 on page 0 and restart the module. See [Transports](./transports.md).

[filename](./bottom-copyright.md ':include')
