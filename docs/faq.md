# FAQ - Frequently Asked Questions

**The LED keeps blinking fast on CAN.**
The module is looking for a nickname and gets no answer. Check that there is at least one more node on the bus, that the bus is terminated at both ends, and CANH/CANL.

**The LED blinks slowly.**
The transport is Wi-Fi and the module can not connect. Check the SSID and password in the firmware. To go back to CAN, hold the init button for more than ten seconds.

**Bit 2 or 3 of control register 1 does not stay set.**
They are pin 13 and pin 14, which have no output, as on the CAN4VSCP Odessa. They always read 0. The same goes for bit 2-7 of control register 2.

**I write a control register but get no On/Off event.**
Register writes send no events, as on the CAN4VSCP Odessa. Only the decision matrix actions do. The Read/Write response to the write has the new value.

**An output set by the decision matrix is off again after a restart.**
The outputs are set from the saved control registers at start, and the decision matrix does not change those. Write the control register for a state that should be kept. See [Outputs](./outputs.md).

**I can not read the decision matrix over Wi-Fi with register reads.**
It is on page 1. Over Wi-Fi use extended page read/write, or the Level II addresses 0x100-0x13F. See [Transports](./transports.md).

**The output does not change, but the register says it is active.**
The outputs are 3.3 V logic and need a driver for relays. Check the driver, its supply and the polarity setting in menuconfig (*Outputs are high when they are active*). Check that the pin has a GPIO (on the ESP32-C3 only pin 3-10 have one by default).

**My decision matrix row does nothing.**
Check that bit 7 of the flags is set, the class and type masks and filters, and the parameter (3-20, or 131-148 to check the pin subzone). With the zone/subzone flags set, the event must have the module zone and subzone (or 255) in bytes 1 and 2. With bit 7 of the parameter set, byte 2 must be the subzone of the pin (or 255).

**Can I use the MDF of the CAN4VSCP Odessa?**
Yes, the registers are the same. The ESP32 MDF adds register 23 and has the events and the errors of the old MDF corrected.

**Can I use both CAN and Wi-Fi at the same time?**
No, one transport at a time. To bridge a CAN4VSCP bus to Wi-Fi use a gateway such as the [Frankfurt Wi-Fi](https://github.com/grodansparadis/can4vscp-frankfurt-wifi).

**How do I update the firmware?**
Over USB or serial with `idf.py flash`. See [Building and flashing](./firmware.md).

[filename](./bottom-copyright.md ':include')
