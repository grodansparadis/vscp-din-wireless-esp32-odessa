/*
  odessa.c - VSCP Odessa module for the ESP32: the node

  The VSCP firmware (vscp-firmware, vscp-firmware-level2.c) runs in one task,
  the VSCP core task. It runs as a Level I node when the transport is CAN
  (nickname discovery, CAN4VSCP frames) and as a Level II node when the
  transport is Wi-Fi. It handles the VSCP protocol (register read/write, page
  select, ...) and this file does the Odessa work:

   - eighteen outputs, pin 3-20 (13 and 14 have no output), set by the
     control registers (page 0, 2-4) and by the decision matrix
   - the control registers are saved and the outputs are set from them at
     start, as on the CAN4VSCP Odessa
   - CLASS1.INFORMATION On/Off when the decision matrix sets or clears an
     output, with the module zone and the subzone of the pin (page 0, 5-22)
   - the decision matrix: eight Level I rows on page 1, actions SET, CLR,
     SETALL and CLRALL

  The decision matrix is run here and not by the vscp-firmware code, because
  SET and CLR can check the subzone of the pin they are for.

  Events from the transports come in through a queue (vscp_core_post) and
  events from the node are given to the active transport(s).

  This file is part of the VSCP (https://www.vscp.org)

  The MIT License (MIT)
  Copyright (C) 2015-2026 Ake Hedman, the VSCP project <info@vscp.org>
*/

#include <stdint.h>
#include <string.h>
#include <sys/time.h>

#include <freertos/FreeRTOS.h>
#include <freertos/queue.h>
#include <freertos/task.h>

#include <driver/gpio.h>
#include <esp_log.h>
#include <esp_system.h>
#include <esp_timer.h>
#include <nvs.h>
#include <sdkconfig.h>

#include "vscp-compiler.h"
#include "vscp-projdefs.h"

#include <vscp-class.h>
#include <vscp-crc.h>
#include <vscp-firmware-helper.h>
#include <vscp-firmware-level2.h>
#include <vscp-type.h>
#include <vscp.h>

#include "odessa.h"

static const char *TAG = "odessa";

#define CORE_QUEUE_SIZE    32
#define CORE_TASK_STACK    8192
#define CORE_TASK_PRIORITY 5
#define CORE_LOOP_MS       5 // Longest wait for an event; also the button poll interval

#define NVS_NAMESPACE "odessa"
#define NVS_KEY_REGS  "regs"
#define REGS_VERSION  1

#define NICKNAME_FREE 0xffff // No nickname (Level I nickname discovery)

#define GPIO_NONE -1 // Output with no GPIO

#ifdef CONFIG_ODESSA_OUTPUT_ACTIVE_HIGH
#define OUTPUT_LEVEL(on) ((on) ? 1 : 0)
#else
#define OUTPUT_LEVEL(on) ((on) ? 0 : 1)
#endif

// Saved registers, as they are read and written. The control registers
// (page 0, 2-4) hold the value last written; reads give the outputs.
typedef struct {
  uint8_t version; // REGS_VERSION
  uint8_t page0[REG_PAGE0_COUNT];
  uint8_t dm[REG_DM_COUNT]; // Page 1
  uint8_t user_id[5];
  uint16_t nickname;
} odessa_regs_t;

static odessa_regs_t s_regs;

// Outputs: bit n = pin n + 3. Only used by the core task.
static uint32_t s_out;

// GPIO of pin 3-20 (pin 13 and 14 have none)
static const int s_gpio[ODESSA_PINS] = {
  CONFIG_ODESSA_PIN3_GPIO,  CONFIG_ODESSA_PIN4_GPIO,  CONFIG_ODESSA_PIN5_GPIO,  CONFIG_ODESSA_PIN6_GPIO,
  CONFIG_ODESSA_PIN7_GPIO,  CONFIG_ODESSA_PIN8_GPIO,  CONFIG_ODESSA_PIN9_GPIO,  CONFIG_ODESSA_PIN10_GPIO,
  CONFIG_ODESSA_PIN11_GPIO, CONFIG_ODESSA_PIN12_GPIO, GPIO_NONE,                GPIO_NONE,
  CONFIG_ODESSA_PIN15_GPIO, CONFIG_ODESSA_PIN16_GPIO, CONFIG_ODESSA_PIN17_GPIO, CONFIG_ODESSA_PIN18_GPIO,
  CONFIG_ODESSA_PIN19_GPIO, CONFIG_ODESSA_PIN20_GPIO
};

static const uint8_t s_control_mask[3] = { CONTROL0_MASK, CONTROL1_MASK, CONTROL2_MASK };

static int s_transport;
static QueueHandle_t s_queue;
static vscp_frmw2_firmware_context_t s_fw;

static int s_save_pending;   // Registers changed and not saved yet
static uint32_t s_save_time; // Time of the last change
static volatile int s_restart_requested;
static volatile uint32_t s_ip_addr; // IPv4 address, network byte order (set by the Wi-Fi code)

// ****************************************************************************
//                                  Helpers
// ****************************************************************************

static uint32_t
millis(void)
{
  return (uint32_t) (esp_timer_get_time() / 1000);
}

uint64_t
vscp_core_timestamp_ns(void)
{
  struct timeval tv;
  gettimeofday(&tv, NULL);
  if (tv.tv_sec > 1600000000) { // The time is set (SNTP)
    return (uint64_t) tv.tv_sec * 1000000000ull + (uint64_t) tv.tv_usec * 1000ull;
  }
  return (uint64_t) esp_timer_get_time() * 1000ull;
}

const uint8_t *
vscp_core_guid(void)
{
  return s_fw.guid;
}

void
vscp_core_set_ip(uint32_t addr)
{
  s_ip_addr = addr; // Copied to the firmware context by the core task
}

void
vscp_core_request_restart(void)
{
  s_restart_requested = 1;
}

int
vscp_core_post(vscp_event_t *pev)
{
  if (NULL == pev) {
    return VSCP_ERROR_INVALID_POINTER;
  }
  if ((NULL == s_queue) || (pdTRUE != xQueueSend(s_queue, &pev, 0))) {
    return VSCP_ERROR_FIFO_FULL; // The caller still owns the event
  }
  return VSCP_ERROR_SUCCESS;
}

// Subzone of a pin (3-20)
static uint8_t
pin_subzone(int pin)
{
  return s_regs.page0[REG_PIN3_SUBZONE + (pin - ODESSA_FIRST_PIN)];
}

// ****************************************************************************
//                              Saved registers
// ****************************************************************************

static void
regs_defaults(void)
{
  uint16_t nickname = s_regs.nickname;
  uint8_t transport = s_regs.page0[REG_TRANSPORT];
  int keep          = (REGS_VERSION == s_regs.version); // Restore defaults keeps nickname and transport

  // As on the CAN4VSCP Odessa: zone and subzone zero, all outputs off, the
  // subzone of each pin is the pin number, decision matrix empty
  memset(&s_regs, 0, sizeof(s_regs));
  s_regs.version = REGS_VERSION;
  for (int pin = ODESSA_FIRST_PIN; pin <= ODESSA_LAST_PIN; pin++) {
    s_regs.page0[REG_PIN3_SUBZONE + (pin - ODESSA_FIRST_PIN)] = (uint8_t) pin;
  }

  if (keep) {
    s_regs.nickname              = nickname;
    s_regs.page0[REG_TRANSPORT] = transport;
  }
  else {
    s_regs.nickname = NICKNAME_FREE;
#ifdef CONFIG_ODESSA_TRANSPORT_DEFAULT_WIFI
    s_regs.page0[REG_TRANSPORT] = ODESSA_TRANSPORT_WIFI;
#else
    s_regs.page0[REG_TRANSPORT] = ODESSA_TRANSPORT_CAN;
#endif
  }
}

static void
regs_load(void)
{
  nvs_handle_t h;
  size_t size = sizeof(s_regs);
  if ((ESP_OK == nvs_open(NVS_NAMESPACE, NVS_READONLY, &h))) {
    esp_err_t rv = nvs_get_blob(h, NVS_KEY_REGS, &s_regs, &size);
    nvs_close(h);
    if ((ESP_OK == rv) && (sizeof(s_regs) == size) && (REGS_VERSION == s_regs.version)) {
      return;
    }
  }
  ESP_LOGI(TAG, "No saved registers, using the defaults");
  memset(&s_regs, 0, sizeof(s_regs));
  regs_defaults();
}

static void
regs_save(void)
{
  nvs_handle_t h;
  s_save_pending = 0;
  if (ESP_OK != nvs_open(NVS_NAMESPACE, NVS_READWRITE, &h)) {
    ESP_LOGE(TAG, "Failed to open NVS");
    return;
  }
  if ((ESP_OK != nvs_set_blob(h, NVS_KEY_REGS, &s_regs, sizeof(s_regs))) || (ESP_OK != nvs_commit(h))) {
    ESP_LOGE(TAG, "Failed to save the registers");
  }
  nvs_close(h);
}

// Saved a little later, so a burst of register writes is one save
static void
regs_changed(void)
{
  s_save_pending = 1;
  s_save_time    = millis();
}

// Copy the saved values the firmware keeps in its context
static void
regs_to_context(void)
{
  s_fw.zone    = s_regs.page0[REG_ZONE];
  s_fw.subzone = s_regs.page0[REG_SUBZONE];
  memcpy(s_fw.userId, s_regs.user_id, sizeof(s_fw.userId));
  s_fw.nickname = s_regs.nickname;
  if ((ODESSA_TRANSPORT_WIFI == s_transport) && (NICKNAME_FREE == s_fw.nickname)) {
    // Level II has no nickname discovery; CLASS1.PROTOCOL register access uses this one
    s_fw.nickname = CONFIG_ODESSA_WIFI_NICKNAME;
  }
}

// ****************************************************************************
//                                  Outputs
// ****************************************************************************

static int
pin_has_output(int pin)
{
  return (pin >= ODESSA_FIRST_PIN) && (pin <= ODESSA_LAST_PIN) && (ODESSA_PIN_NC != pin) &&
         (ODESSA_PIN_RESET != pin);
}

// Set the output of a pin (3-20). Pin 13 and 14 have no output.
static void
output_set(int pin, int on)
{
  if (!pin_has_output(pin)) {
    return;
  }
  int i = pin - ODESSA_FIRST_PIN;
  if (on) {
    s_out |= (1ul << i);
  }
  else {
    s_out &= ~(1ul << i);
  }
  if (s_gpio[i] >= 0) {
    gpio_set_level(s_gpio[i], OUTPUT_LEVEL(on));
  }
}

// Control register 0-2: the outputs of its pins (control n bit b = pin 3 + 8n + b)
static uint8_t
control_read(int n)
{
  return (uint8_t) ((s_out >> (8 * n)) & s_control_mask[n]);
}

static void
control_write(int n, uint8_t val)
{
  for (int b = 0; b < 8; b++) {
    if (s_control_mask[n] & (1u << b)) {
      output_set(ODESSA_FIRST_PIN + 8 * n + b, (val >> b) & 1);
    }
  }
}

// Set up the GPIOs and set the outputs from the saved control registers, as
// the CAN4VSCP Odessa does at start
static void
outputs_init(void)
{
  s_out = 0;
  for (int i = 0; i < ODESSA_PINS; i++) {
    if (s_gpio[i] < 0) {
      continue;
    }
    gpio_set_level(s_gpio[i], OUTPUT_LEVEL(0)); // Off before it is driven
    gpio_config_t io_conf = {
      .pin_bit_mask = 1ULL << s_gpio[i],
      .mode         = GPIO_MODE_INPUT_OUTPUT,
      .pull_up_en   = GPIO_PULLUP_DISABLE,
      .pull_down_en = GPIO_PULLDOWN_DISABLE,
      .intr_type    = GPIO_INTR_DISABLE,
    };
    gpio_config(&io_conf);
    gpio_set_level(s_gpio[i], OUTPUT_LEVEL(0));
  }
  for (int n = 0; n < 3; n++) {
    control_write(n, s_regs.page0[REG_CONTROL0 + n]);
  }
}

// ****************************************************************************
//                                  Events
// ****************************************************************************

static int
send_event(uint16_t vscp_class, uint16_t vscp_type, uint8_t priority, const uint8_t *pdata, uint8_t size)
{
  vscp_event_t ev;
  memset(&ev, 0, sizeof(ev));

  // Not before the node has a nickname (Level I)
  if (FRMW2_STATE_ACTIVE != s_fw.state) {
    return VSCP_ERROR_NOT_SUPPORTED;
  }

  if (VSCP_ERROR_SUCCESS != vscp_frmw2_setup_event(&s_fw, &ev, size)) { // Header, GUID, time, data buffer
    return VSCP_ERROR_MEMORY;
  }
  ev.head       = (ev.head & ~VSCP_HEADER_PRIORITY_MASK) | (priority & VSCP_HEADER_PRIORITY_MASK);
  ev.vscp_class = vscp_class;
  ev.vscp_type  = vscp_type;
  if (size) {
    memcpy(ev.pdata, pdata, size);
  }
  int rv = s_fw.ops->send_event(&s_fw, &ev);
  free(ev.pdata);
  return rv;
}

/*
  CLASS1.INFORMATION On or Off for a pin (3-20), as the CAN4VSCP Odessa
  sends them: index = pin - 3, module zone, subzone of the pin.
*/
static void
send_pin_event(int pin, uint8_t vscp_type)
{
  uint8_t data[3];
  data[0] = (uint8_t) (pin - ODESSA_FIRST_PIN);
  data[1] = s_regs.page0[REG_ZONE];
  data[2] = pin_subzone(pin);
  send_event(VSCP_CLASS1_INFORMATION, vscp_type, VSCP_PRIORITY_NORMAL, data, sizeof(data));
}

// ****************************************************************************
//                              Decision matrix
// ****************************************************************************

// SET (on = 1) or CLR (on = 0) action for one pin
static void
action_set_clr(int on, uint8_t param, const uint8_t *pdata, uint16_t size)
{
  int pin = param & ODESSA_PARAM_PIN_MASK;
  if ((pin < ODESSA_FIRST_PIN) || (pin > ODESSA_LAST_PIN)) {
    return;
  }

  // Bit 7: the subzone of the event (byte 2) must be the subzone of the pin (or 255)
  if (param & ODESSA_PARAM_CHECK_SUBZONE) {
    if ((size < 3) || ((255 != pdata[2]) && (pdata[2] != pin_subzone(pin)))) {
      return;
    }
  }

  ESP_LOGI(TAG, "Decision matrix: pin %d %s", pin, on ? "set" : "cleared");
  send_pin_event(pin, on ? VSCP_TYPE_INFORMATION_ON : VSCP_TYPE_INFORMATION_OFF);
  output_set(pin, on);
}

// SETALL (on = 1) or CLRALL (on = 0): all outputs, an event for each pin 3-20
static void
action_all(int on)
{
  ESP_LOGI(TAG, "Decision matrix: all pins %s", on ? "set" : "cleared");
  for (int pin = ODESSA_FIRST_PIN; pin <= ODESSA_LAST_PIN; pin++) {
    output_set(pin, on);
  }
  for (int pin = ODESSA_FIRST_PIN; pin <= ODESSA_LAST_PIN; pin++) {
    send_pin_event(pin, on ? VSCP_TYPE_INFORMATION_ON : VSCP_TYPE_INFORMATION_OFF);
  }
}

static void
dm_action(uint8_t action, uint8_t param, const uint8_t *pdata, uint16_t size)
{
  switch (action) {
    case ODESSA_ACTION_SET:
      action_set_clr(1, param, pdata, size);
      break;
    case ODESSA_ACTION_CLR:
      action_set_clr(0, param, pdata, size);
      break;
    case ODESSA_ACTION_SETALL:
      action_all(1);
      break;
    case ODESSA_ACTION_CLRALL:
      action_all(0);
      break;
    case ODESSA_ACTION_NOOP:
    default:
      break; // Unknown actions do nothing
  }
}

/*
  Run an event through the decision matrix (eight Level I rows on page 1).
  Level II events in CLASS2.LEVEL1 (512-1023, 16 bytes of GUID first in the
  data) are taken as the Level I event they carry.
*/
static void
dm_feed(const vscp_event_t *pev)
{
  if ((NULL == pev) || (FRMW2_STATE_ACTIVE != s_fw.state)) {
    return;
  }

  uint16_t vscp_class  = pev->vscp_class;
  const uint8_t *pdata = pev->pdata;
  uint16_t size        = pev->sizeData;

  if ((vscp_class >= VSCP_CLASS2_LEVEL1_PROTOCOL) && (vscp_class < VSCP_CLASS2_PROTOCOL)) {
    if ((size < 16) || (NULL == pdata)) {
      return;
    }
    vscp_class -= VSCP_CLASS2_LEVEL1_PROTOCOL;
    pdata += 16;
    size -= 16;
  }
  else if (vscp_class >= VSCP_CLASS2_LEVEL1_PROTOCOL) {
    return; // Level II classes can not be matched by Level I rows
  }

  // Protocol events are not for the decision matrix
  if (VSCP_CLASS1_PROTOCOL == vscp_class) {
    return;
  }
  if ((size > 0) && (NULL == pdata)) {
    return;
  }

  for (int row = 0; row < ODESSA_DM_ROWS; row++) {
    const uint8_t *p = &s_regs.dm[row * ODESSA_DM_ROW_SIZE];
    uint8_t flags    = p[VSCP_LEVEL1_DM_POS_FLAGS];

    if (!(flags & VSCP_LEVEL1_DM_FLAG_ENABLED)) {
      continue;
    }
    // Originating address: the nickname of the sender (GUID LSB)
    if ((flags & VSCP_LEVEL1_DM_FLAG_CHECK_OADDR) && (pev->GUID[15] != p[VSCP_LEVEL1_DM_POS_OADDR])) {
      continue;
    }
    // Zone (byte 1) and subzone (byte 2) of the event: the module zone and
    // subzone, or 255 (all)
    if (flags & VSCP_LEVEL1_DM_FLAG_CHECK_ZONE) {
      if ((size < 2) || ((255 != pdata[1]) && (pdata[1] != s_regs.page0[REG_ZONE]))) {
        continue;
      }
    }
    if (flags & VSCP_LEVEL1_DM_FLAG_CHECK_SUBZONE) {
      if ((size < 3) || ((255 != pdata[2]) && (pdata[2] != s_regs.page0[REG_SUBZONE]))) {
        continue;
      }
    }

    uint16_t class_mask =
      (uint16_t) (p[VSCP_LEVEL1_DM_POS_CLASSMASK] | ((flags & VSCP_LEVEL1_DM_FLAG_CLASS_MASK) ? 0x100 : 0));
    uint16_t class_filter =
      (uint16_t) (p[VSCP_LEVEL1_DM_POS_CLASSFILTER] | ((flags & VSCP_LEVEL1_DM_FLAG_CLASS_FILTER) ? 0x100 : 0));
    uint8_t type_mask   = p[VSCP_LEVEL1_DM_POS_TYPEMASK];
    uint8_t type_filter = p[VSCP_LEVEL1_DM_POS_TYPEFILTER];

    if (((class_filter ^ vscp_class) & class_mask) || ((type_filter ^ (pev->vscp_type & 0xff)) & type_mask)) {
      continue;
    }

    dm_action(p[VSCP_LEVEL1_DM_POS_ACTION], p[VSCP_LEVEL1_DM_POS_ACTIONPARAM], pdata, size);
  }
}

// ****************************************************************************
//                         Status LED and init button
// ****************************************************************************

static void
led_set(int on)
{
#if CONFIG_ODESSA_STATUS_LED_GPIO >= 0
#ifdef CONFIG_ODESSA_STATUS_LED_ACTIVE_HIGH
  gpio_set_level(CONFIG_ODESSA_STATUS_LED_GPIO, on ? 1 : 0);
#else
  gpio_set_level(CONFIG_ODESSA_STATUS_LED_GPIO, on ? 0 : 1);
#endif
#else
  (void) on;
#endif
}

static void
led_work(int button_long)
{
  uint32_t now = millis();
  uint32_t period;

  if (button_long) {
    period = 50; // The button has been held long enough to change transport
  }
  else if (ODESSA_TRANSPORT_CAN == s_transport) {
    if (FRMW2_STATE_ACTIVE == s_fw.state) {
      led_set(1);
      return;
    }
    if (FRMW2_STATE_ERROR == s_fw.state) {
      led_set(0);
      return;
    }
    period = 100; // Nickname discovery
  }
  else {
    if (s_ip_addr) {
      led_set(1);
      return;
    }
    period = 500; // Connecting to Wi-Fi
  }
  led_set((now / period) & 1);
}

// Restart with the other transport
static void
toggle_transport(void)
{
  s_regs.page0[REG_TRANSPORT] =
    (ODESSA_TRANSPORT_CAN == s_regs.page0[REG_TRANSPORT]) ? ODESSA_TRANSPORT_WIFI : ODESSA_TRANSPORT_CAN;
  ESP_LOGW(TAG,
           "Transport changed to %s",
           (ODESSA_TRANSPORT_CAN == s_regs.page0[REG_TRANSPORT]) ? "CAN" : "Wi-Fi");
  regs_changed();
  vscp_core_request_restart();
}

// Polled and debounced. Pressed = low.
static int
button_work(void)
{
  static int stable = 0, last = 0, count = 0;
  static uint32_t pressed_at = 0;

  int pressed = (0 == gpio_get_level(CONFIG_ODESSA_INIT_BUTTON_GPIO));
  if (pressed != last) {
    last  = pressed;
    count = 0;
  }
  else if ((pressed != stable) && (++count >= 3)) {
    stable = pressed;
    if (pressed) {
      pressed_at = millis();
    }
    else {
      uint32_t held = millis() - pressed_at;
      if (held >= ODESSA_BUTTON_TRANSPORT_MS) {
        toggle_transport();
      }
      else if (held >= ODESSA_BUTTON_NICKNAME_MS) {
        if (ODESSA_TRANSPORT_CAN == s_transport) {
          // As on the CAN4VSCP modules: drop the nickname and find a new one
          ESP_LOGI(TAG, "Init button: new nickname discovery");
          s_fw.nickname = NICKNAME_FREE;
          vscp_frmw2_init(&s_fw);
        }
        else {
          ESP_LOGI(TAG, "Init button: no nickname discovery on Wi-Fi");
        }
      }
    }
  }
  return stable && ((millis() - pressed_at) >= ODESSA_BUTTON_TRANSPORT_MS);
}

// ****************************************************************************
//                         Level II firmware callbacks
// ****************************************************************************

static uint32_t
cb_get_milliseconds(vscp_frmw2_firmware_context_t *pctx)
{
  return millis();
}

static uint64_t
cb_get_timestamp(vscp_frmw2_firmware_context_t *pctx)
{
  return (uint64_t) esp_timer_get_time(); // Microseconds (used for short delays)
}

// An event from the node: give it to the transport(s) (they copy it)
static int
cb_send_event(vscp_frmw2_firmware_context_t *pctx, vscp_event_t *pev)
{
  if (NULL == pev) {
    return VSCP_ERROR_INVALID_POINTER;
  }
  if (ODESSA_TRANSPORT_CAN == s_transport) {
    return can_transport_send_event(pev);
  }
  link_server_send_event(pev);
  udp_transport_send_event(pev);
  mqtt_transport_send_event(pev);
  return VSCP_ERROR_SUCCESS;
}

// Not used: the decision matrix is run by dm_feed (pDm is NULL in the context)
static int
cb_dm_action(vscp_frmw2_firmware_context_t *pctx, const vscp_event_t *pev, uint8_t action, const uint8_t *pparam)
{
  return VSCP_ERROR_SUCCESS;
}

static int
cb_segment_ctrl_heartbeat(vscp_frmw2_firmware_context_t *pctx, uint16_t segcrc, uint32_t time)
{
  return VSCP_ERROR_SUCCESS; // Not used on this node
}

static int
cb_report_events_of_interest(vscp_frmw2_firmware_context_t *pctx)
{
  return VSCP_ERROR_SUCCESS; // Interested in all events
}

static int
cb_set_event_time(vscp_frmw2_firmware_context_t *pctx, vscp_event_t *pev)
{
  if (NULL == pev) {
    return VSCP_ERROR_INVALID_POINTER;
  }
  pev->head |= VSCP_HEADER16_FRAME_VERSION_UNIX_NS;
  pev->timestamp_ns = vscp_core_timestamp_ns();
  return VSCP_ERROR_SUCCESS;
}

static int
cb_get_ip_addr(vscp_frmw2_firmware_context_t *pctx, uint8_t *ip, uint8_t size)
{
  if ((NULL == ip) || (size < 4)) {
    return VSCP_ERROR_INVALID_POINTER;
  }
  memset(ip, 0, size);
  uint32_t addr = s_ip_addr;
  memcpy(ip, &addr, 4); // Network byte order
  return addr ? VSCP_ERROR_SUCCESS : VSCP_ERROR_ERROR;
}

// Level II clients can also use a flat address: page * 256 + register
static void
reg_address(uint16_t *ppage, uint32_t *preg)
{
  if (*preg > 0xff) {
    *ppage = (uint16_t) (*preg >> 8);
    *preg &= 0xff;
  }
}

static int
cb_read_reg(vscp_frmw2_firmware_context_t *pctx, uint16_t page, uint32_t reg, uint8_t *pval)
{
  if (NULL == pval) {
    return VSCP_ERROR_INVALID_POINTER;
  }
  reg_address(&page, &reg);
  *pval = 0;

  if (reg >= 0x80) {
    return VSCP_ERROR_INDEX_OOB;
  }

  if (0 == page) {
    if ((reg >= REG_CONTROL0) && (reg <= REG_CONTROL2)) {
      *pval = control_read((int) (reg - REG_CONTROL0)); // The outputs
    }
    else if (reg < REG_PAGE0_COUNT) {
      *pval = s_regs.page0[reg];
    }
    // 24-127 reserved, read 0
    return VSCP_ERROR_SUCCESS;
  }

  if (ODESSA_DM_PAGE == page) {
    if (reg < REG_DM_COUNT) {
      *pval = s_regs.dm[reg];
    }
    // 64-127 reserved, read 0
    return VSCP_ERROR_SUCCESS;
  }

  return VSCP_ERROR_INDEX_OOB;
}

static int
cb_write_reg(vscp_frmw2_firmware_context_t *pctx, uint16_t page, uint32_t reg, uint8_t val)
{
  reg_address(&page, &reg);

  if (reg >= 0x80) {
    return VSCP_ERROR_INDEX_OOB;
  }

  if (ODESSA_DM_PAGE == page) {
    if (reg >= REG_DM_COUNT) {
      return VSCP_ERROR_PARAMETER; // Reserved, read only
    }
    s_regs.dm[reg] = val;
    regs_changed();
    return VSCP_ERROR_SUCCESS;
  }

  if (0 != page) {
    return VSCP_ERROR_INDEX_OOB;
  }

  if (REG_ZONE == reg) {
    s_regs.page0[reg] = pctx->zone = val;
  }
  else if (REG_SUBZONE == reg) {
    s_regs.page0[reg] = pctx->subzone = val;
  }
  else if ((reg >= REG_CONTROL0) && (reg <= REG_CONTROL2)) {
    // Set the outputs, and save the value: the outputs are set from it at start
    int n             = (int) (reg - REG_CONTROL0);
    s_regs.page0[reg] = val & s_control_mask[n];
    control_write(n, val);
  }
  else if ((reg >= REG_PIN3_SUBZONE) && (reg <= REG_PIN20_SUBZONE)) {
    s_regs.page0[reg] = val;
  }
  else if (REG_TRANSPORT == reg) {
    if (val > ODESSA_TRANSPORT_WIFI) {
      return VSCP_ERROR_PARAMETER;
    }
    s_regs.page0[reg] = val; // Used after the next restart
  }
  else {
    return VSCP_ERROR_PARAMETER; // 24-127 reserved, read only
  }
  regs_changed();
  return VSCP_ERROR_SUCCESS;
}

// The firmware keeps the user id and nickname in its context; save them
static int
cb_stdreg_change(vscp_frmw2_firmware_context_t *pctx, uint32_t stdreg)
{
  if (VSCP_STD_REGISTER_USER_ID == stdreg) {
    memcpy(s_regs.user_id, pctx->userId, sizeof(s_regs.user_id));
    regs_changed();
  }
  else if ((VSCP_STD_REGISTER_NICKNAME_ID_LSB == stdreg) || (VSCP_STD_REGISTER_NICKNAME_ID_MSB == stdreg)) {
    s_regs.nickname = pctx->nickname;
    regs_changed();
  }
  return VSCP_ERROR_SUCCESS;
}

static int
cb_restore_defaults(vscp_frmw2_firmware_context_t *pctx)
{
  ESP_LOGI(TAG, "Restoring the defaults");
  regs_defaults(); // Keeps nickname and transport
  pctx->zone    = s_regs.page0[REG_ZONE];
  pctx->subzone = s_regs.page0[REG_SUBZONE];
  memcpy(pctx->userId, s_regs.user_id, sizeof(pctx->userId));
  for (int n = 0; n < 3; n++) {
    control_write(n, 0); // All outputs off, as the saved control registers
  }
  regs_changed();
  return VSCP_ERROR_SUCCESS;
}

static void
cb_enter_bootloader(vscp_frmw2_firmware_context_t *pctx)
{
  // No VSCP bootloader. Firmware is updated over USB/serial (idf.py flash).
}

static void
cb_reset(vscp_frmw2_firmware_context_t *pctx)
{
  vscp_core_request_restart();
}

static void
cb_feed_watchdog(vscp_frmw2_firmware_context_t *pctx)
{
  vTaskDelay(1); // Long waits in the firmware (drop nickname delay) must not starve the idle task
}

static const vscp_frmw2_ops_t s_fw_ops = {
  .get_milliseconds          = cb_get_milliseconds,
  .get_timestamp             = cb_get_timestamp,
  .send_event                = cb_send_event,
  .dm_action                 = cb_dm_action,
  .segment_ctrl_heartbeat    = cb_segment_ctrl_heartbeat,
  .report_events_of_interest = cb_report_events_of_interest,
  .set_event_time            = cb_set_event_time,
  .get_ip_addr               = cb_get_ip_addr,
  .read_reg                  = cb_read_reg,
  .write_reg                 = cb_write_reg,
  .stdreg_change             = cb_stdreg_change,
  .restore_defaults          = cb_restore_defaults,
  .enter_bootloader          = cb_enter_bootloader,
  .reset                     = cb_reset,
  .feed_watchdog             = cb_feed_watchdog,
};

// ****************************************************************************
//                                 Core task
// ****************************************************************************

static void
core_task(void *arg)
{
  uint32_t ip = 0;

  for (;;) {
    // IP address for the capabilities event: IPv4 in the first four bytes,
    // MSB first, the rest zero (as the VSCP daemon does)
    if (ip != s_ip_addr) {
      ip = s_ip_addr;
      memset(s_fw.ipaddr, 0, sizeof(s_fw.ipaddr));
      memcpy(s_fw.ipaddr, (const void *) &ip, 4); // Network byte order is MSB first
    }

    vscp_event_t *pev = NULL;
    if (pdTRUE == xQueueReceive(s_queue, &pev, pdMS_TO_TICKS(CORE_LOOP_MS))) {
      // Protocol events (register read/write, ...) and nickname discovery
      vscp_frmw2_work(&s_fw, pev);
      // The Odessa decision matrix
      dm_feed(pev);
      vscp_fwhlp_deleteEvent(&pev);
    }
    else {
      vscp_frmw2_work(&s_fw, NULL); // Nickname discovery timing, heartbeat and capabilities
    }

    // The firmware can change the nickname without telling (drop nickname)
    if ((ODESSA_TRANSPORT_CAN == s_transport) && (s_fw.nickname != s_regs.nickname)) {
      s_regs.nickname = s_fw.nickname;
      regs_changed();
    }
    // On Wi-Fi a dropped nickname is never found again: take the saved or
    // configured one back, so CLASS1.PROTOCOL register access keeps working
    if ((ODESSA_TRANSPORT_WIFI == s_transport) && (NICKNAME_FREE == s_fw.nickname)) {
      regs_to_context();
    }

    led_work(button_work());

    // * * * Save changed registers * * *
    if (s_save_pending && ((millis() - s_save_time) >= ODESSA_SAVE_DELAY_MS)) {
      regs_save();
    }

    if (s_restart_requested) {
      if (s_save_pending) {
        regs_save();
      }
      ESP_LOGI(TAG, "Restarting");
      vTaskDelay(pdMS_TO_TICKS(200)); // Let replies go out
      esp_restart();
    }
  }
}

int
vscp_core_init(void)
{
  regs_load();
  s_transport =
    (ODESSA_TRANSPORT_WIFI == s_regs.page0[REG_TRANSPORT]) ? ODESSA_TRANSPORT_WIFI : ODESSA_TRANSPORT_CAN;
  return s_transport;
}

void
vscp_core_start(const uint8_t *guid)
{
  // Status LED
#if CONFIG_ODESSA_STATUS_LED_GPIO >= 0
  gpio_reset_pin(CONFIG_ODESSA_STATUS_LED_GPIO);
  gpio_set_direction(CONFIG_ODESSA_STATUS_LED_GPIO, GPIO_MODE_OUTPUT);
  led_set(0);
#endif

  // Init button (pressed = low)
  gpio_reset_pin(CONFIG_ODESSA_INIT_BUTTON_GPIO);
  gpio_set_direction(CONFIG_ODESSA_INIT_BUTTON_GPIO, GPIO_MODE_INPUT);
  gpio_set_pull_mode(CONFIG_ODESSA_INIT_BUTTON_GPIO, GPIO_PULLUP_ONLY);

  // Outputs, from the saved control registers
  outputs_init();

  // VSCP firmware: Level I on CAN, Level II on Wi-Fi
  memset(&s_fw, 0, sizeof(s_fw));
  s_fw.level                  = (ODESSA_TRANSPORT_CAN == s_transport) ? VSCP_LEVEL1 : VSCP_LEVEL2;
  s_fw.state                  = FRMW2_STATE_NONE;
  s_fw.probe_timeout          = VSCP_FRMW2_UNASSIGNED;
  s_fw.probe_timeout_count    = VSCP_FRMW2_UNASSIGNED;
  s_fw.bEnableErrorReporting  = 1;
  s_fw.bInterestedInAllEvents = 1;
  s_fw.bDmLevel1Rows          = 1; // Level I (8 byte) decision matrix rows, as in the MDF
  s_fw.interval_heartbeat     = 60000;
  s_fw.interval_caps          = 60000;
  // The decision matrix is run by dm_feed. The firmware only reports where it
  // is (GET_MATRIX_INFO): 8 rows on page 1 at register 0 (Level I), or at the
  // flat address 0x100 (Level II, which has no page in the reply).
  s_fw.pDm       = NULL;
  s_fw.nDmRows   = ODESSA_DM_ROWS;
  s_fw.sizeDmRow = ODESSA_DM_ROW_SIZE;
  if (ODESSA_TRANSPORT_CAN == s_transport) {
    s_fw.regOffsetDm = REG_DM;
    s_fw.pageDm      = ODESSA_DM_PAGE;
  }
  else {
    s_fw.regOffsetDm = ODESSA_DM_FLAT_ADDR;
    s_fw.pageDm      = 0;
  }
  s_fw.high_end_srv_port          = 9598;
  s_fw.vscp_major_version         = 1;
  s_fw.vscp_minor_version         = 6;
  s_fw.manufacturerId             = 0;
  s_fw.manufacturerSubId          = 0;
  s_fw.firmware_major_version     = THIS_FIRMWARE_MAJOR_VERSION;
  s_fw.firmware_minor_version     = THIS_FIRMWARE_MINOR_VERSION;
  s_fw.firmware_sub_minor_version = THIS_FIRMWARE_RELEASE_VERSION;
  s_fw.bootloader_algorithm       = VSCP_BOOTLOADER_NONE15; // No bootloader (0xff)
  s_fw.standard_device_family     = 0;
  s_fw.standard_device_type       = 0;
  s_fw.firmware_device_code       = 0;
  memcpy(s_fw.guid, guid, 16);
  // Up to 32 characters, zero filled (not terminated when it is 32 long)
  size_t url_len = strlen(CONFIG_ODESSA_MDF_URL);
  memcpy(s_fw.mdfurl, CONFIG_ODESSA_MDF_URL, (url_len < sizeof(s_fw.mdfurl)) ? url_len : sizeof(s_fw.mdfurl));
  strncpy((char *) s_fw.deviceName, THIS_FIRMWARE_DEVICE_NAME, sizeof(s_fw.deviceName) - 1);
  s_fw.ops = &s_fw_ops;
  regs_to_context();

  crcInit(); // Frame CRCs (UDP/multicast)

  s_queue = xQueueCreate(CORE_QUEUE_SIZE, sizeof(vscp_event_t *));
  if (VSCP_ERROR_SUCCESS != vscp_frmw2_init(&s_fw)) {
    ESP_LOGE(TAG, "Failed to start the VSCP firmware");
  }
  ESP_LOGI(TAG,
           "VSCP %s node, nickname 0x%04x",
           (ODESSA_TRANSPORT_CAN == s_transport) ? "Level I (CAN)" : "Level II (Wi-Fi)",
           s_fw.nickname);
  xTaskCreate(core_task, "vscp-core", CORE_TASK_STACK, NULL, CORE_TASK_PRIORITY, NULL);
}
