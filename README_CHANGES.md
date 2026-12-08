# Changes in vscp-din-wireless-esp32-odessa

Every change that goes into a release is listed here, newest release first.
Add each change under **Unreleased** when it is made. When a release is
tagged, rename **Unreleased** to the version and date, and start a new
**Unreleased** section above it.

## Unreleased

- Added a GitHub Actions build (firmware and host test) and its badge in the README.
- ESP32 firmware for the Odessa module, with selectable CAN (CAN4VSCP,
  Level I) or Wi-Fi (Level II: link protocol, UDP, multicast, MQTT) transport.
  Same register map (page 0 and 1), events and decision matrix as the
  CAN4VSCP Odessa 1.0.3; new transport register (page 0, register 23).
  Targets the ESP32-S3, with GPIO defaults also for the ESP32 and ESP32-C3.
- Fixes from the PIC firmware: decision matrix subzone flag compared with the
  zone, SET/CLR parameter checked after use, SETALL/CLRALL wrote all ports,
  page 1 register 64 written past the decision matrix, zone checks on short
  events, restore defaults left the outputs on. MDF errors corrected.
- MDF `mdf/odessa_esp32.xml` and a docsify user manual in `docs`.
- Host test of the output, register and decision matrix code
  (`firmware/test/host`, CMake/CTest, runs on a PC).
- Initial commit (1b35d46)

No release has been tagged yet.
