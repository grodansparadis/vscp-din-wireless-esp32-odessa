/*
  odessa.h - VSCP Odessa module for the ESP32

  Eighteen digital outputs, numbered 3-20 after the pins of the Zeus
  expansion connector of the CAN4VSCP Odessa (pin 13 and 14 have no
  output). An output is set by writing the three control registers and by
  other nodes' events through the decision matrix (SET, CLR, SETALL,
  CLRALL). Register map, events and decision matrix are the same as on the
  CAN4VSCP Odessa (https://github.com/grodansparadis/can4vscp-odessa), so
  the same tools and setups work.

  The node talks VSCP over one of two transports, selected in register 23
  (page 0), with the init button or in menuconfig:

    CAN   - Level I node on a CAN4VSCP bus (125 kbit/s, nickname discovery)
    Wi-Fi - Level II node: VSCP link protocol, UDP, multicast and MQTT

  This file is part of the VSCP (https://www.vscp.org)

  The MIT License (MIT)
  Copyright (C) 2015-2026 Ake Hedman, the VSCP project <info@vscp.org>
*/

#ifndef _ODESSA_H_
#define _ODESSA_H_

#include <stdint.h>

#include <vscp.h>
#include <vscp-firmware-helper.h>

// Outputs are numbered by connector pin, 3-20. Index = pin - 3 (0-17).
#define ODESSA_FIRST_PIN 3
#define ODESSA_LAST_PIN  20
#define ODESSA_PINS      18 // Pin 3-20
#define ODESSA_PIN_NC    13 // Pin 13: not connected on the CAN4VSCP Odessa, no output
#define ODESSA_PIN_RESET 14 // Pin 14: RESET on the CAN4VSCP Odessa, no output

// ---------------------------------------------------------------------------
//                           Registers, page 0
// ---------------------------------------------------------------------------
// Same as on the CAN4VSCP Odessa. [P] = saved in flash.

#define REG_ZONE          0  // Module zone [P]
#define REG_SUBZONE       1  // Module subzone [P]
#define REG_CONTROL0      2  // Outputs pin 3-10 (bit 0 = pin 3) [P]
#define REG_CONTROL1      3  // Outputs pin 11-18 (bit 0 = pin 11, bit 2/3 = pin 13/14 not used) [P]
#define REG_CONTROL2      4  // Outputs pin 19-20 (bit 0 = pin 19, bit 2-7 not used) [P]
#define REG_PIN3_SUBZONE  5  // Subzone for pin 3 ... [P]
#define REG_PIN20_SUBZONE 22 // ... subzone for pin 20 [P]
#define REG_PAGE0_END     23 // First register after the CAN4VSCP Odessa map
// ESP32 extension (register 23 is not used on the CAN4VSCP Odessa)
#define REG_TRANSPORT     23 // 0 = CAN, 1 = Wi-Fi. Used after a restart [P]
#define REG_PAGE0_COUNT   24 // 24-127 reserved, read 0

// ---------------------------------------------------------------------------
//                           Registers, page 1
// ---------------------------------------------------------------------------

#define ODESSA_DM_PAGE     1  // Decision matrix page
#define REG_DM             0  // Decision matrix (page 1, 0-63) [P]
#define ODESSA_DM_ROWS     8
#define ODESSA_DM_ROW_SIZE 8 // Level I rows: oaddr, flags, class mask, class filter,
                             // type mask, type filter, action, action parameter
#define REG_DM_COUNT       (ODESSA_DM_ROWS * ODESSA_DM_ROW_SIZE) // 64-127 reserved, read 0

// Level II nodes can also use a flat register address: page * 256 + register,
// so the decision matrix is at 0x100-0x13F.
#define ODESSA_DM_FLAT_ADDR (ODESSA_DM_PAGE * 256 + REG_DM)

// Bits of the control registers that are outputs: control 1 has no pin 13/14,
// control 2 has only pin 19 and 20
#define CONTROL0_MASK 0xff
#define CONTROL1_MASK 0xf3
#define CONTROL2_MASK 0x03

// Transports (register 23)
#define ODESSA_TRANSPORT_CAN  0
#define ODESSA_TRANSPORT_WIFI 1

// Decision matrix actions
#define ODESSA_ACTION_NOOP   0 // No operation
#define ODESSA_ACTION_SET    1 // Set an output (parameter: pin 3-20, + 0x80 = check its subzone)
#define ODESSA_ACTION_CLR    2 // Clear an output (parameter as SET)
#define ODESSA_ACTION_SETALL 3 // Set all outputs
#define ODESSA_ACTION_CLRALL 4 // Clear all outputs

#define ODESSA_PARAM_CHECK_SUBZONE 0x80 // SET/CLR: the event subzone must be the subzone of the pin
#define ODESSA_PARAM_PIN_MASK      0x7f

// Init button
#define ODESSA_BUTTON_NICKNAME_MS  2500  // Hold this long: new nickname (CAN)
#define ODESSA_BUTTON_TRANSPORT_MS 10000 // Hold this long: change transport and restart

// Registers are saved this long after the last change
#define ODESSA_SAVE_DELAY_MS 1000u

// ---------------------------------------------------------------------------
//                                VSCP core
// ---------------------------------------------------------------------------

/*!
  Load the saved registers. Must be called first.
  @return The transport to use (ODESSA_TRANSPORT_CAN or ODESSA_TRANSPORT_WIFI)
*/
int
vscp_core_init(void);

/*!
  Start the VSCP node: set up the outputs, LED and button and start the task
  that runs the VSCP firmware. All VSCP work (protocol, decision matrix,
  register access, outputs) is done in that task; the transports give it the
  events they receive with vscp_core_post().

  @param guid GUID of the node
*/
void
vscp_core_start(const uint8_t *guid);

/*!
  Give an event received by a transport to the node.

  @param pev Event (allocated with vscp_fwhlp_newEvent). On success the node
             owns it and deletes it; on an error the caller still owns it.
  @return VSCP_ERROR_SUCCESS or VSCP_ERROR_FIFO_FULL
*/
int
vscp_core_post(vscp_event_t *pev);

/*!
  @return The GUID of the node (16 bytes)
*/
const uint8_t *
vscp_core_guid(void);

/*!
  Set the IPv4 address of the node (Wi-Fi). Zero when there is no address.

  @param addr IPv4 address in network byte order (esp_ip4_addr_t.addr)
*/
void
vscp_core_set_ip(uint32_t addr);

/*!
  Save pending register changes and restart the node (from the core task).
*/
void
vscp_core_request_restart(void);

/*!
  @return The time as a VSCP timestamp: nanoseconds since 1970 when the time
          is set (SNTP), else nanoseconds since the start.
*/
uint64_t
vscp_core_timestamp_ns(void);

// ---------------------------------------------------------------------------
//                     Transports (events from the node)
// ---------------------------------------------------------------------------

// Wi-Fi. Each one copies the event if it wants it; the caller keeps ownership.
void
link_server_send_event(const vscp_event_t *pev);
void
udp_transport_send_event(const vscp_event_t *pev);
void
mqtt_transport_send_event(const vscp_event_t *pev);

void
link_server_start(void);
void
udp_transport_start(void);
void
mqtt_transport_start(void);

// CAN (CAN4VSCP, Level I)

/*!
  Start the TWAI (CAN) controller at 125 kbit/s and the receive task.
  Received VSCP frames are given to the node with vscp_core_post().
  @return 0 on success
*/
int
can_transport_start(void);

/*!
  Send a Level I event as a CAN4VSCP frame.
  @param pev Event (class < 512, at most 8 data bytes). The nickname is taken
             from GUID[15].
  @return VSCP_ERROR_SUCCESS, VSCP_ERROR_PARAMETER for an event that can not
          be sent on CAN or VSCP_ERROR_TIMEOUT when the send queue is full.
*/
int
can_transport_send_event(const vscp_event_t *pev);

#endif // _ODESSA_H_
