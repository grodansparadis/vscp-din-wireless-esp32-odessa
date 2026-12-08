// Host test of odessa.c: register map (two pages), outputs, events,
// decision matrix.
#include "odessa.c"

#include <stdio.h>
#include <stdlib.h>

// ---------------------------------------------------------------- stubs
static int g_level[64];
static int g_gpio_writes;
static int64_t g_now_us = 1000000;
int gpio_set_level(int p, int l) { g_level[p] = l; g_gpio_writes++; return 0; }
int gpio_get_level(int p) { return (p == CONFIG_ODESSA_INIT_BUTTON_GPIO) ? 1 : g_level[p]; }
int gpio_config(const gpio_config_t *c) { return 0; }
int gpio_reset_pin(int p) { return 0; }
int gpio_set_direction(int p, int m) { return 0; }
int gpio_set_pull_mode(int p, int m) { return 0; }
int64_t esp_timer_get_time(void) { return g_now_us += 50; } // Moves on: the firmware busy-waits on it
void esp_restart(void) {}
QueueHandle_t xQueueCreate(int n, int sz) { return (void *) 1; }
BaseType_t xQueueSend(QueueHandle_t q, const void *p, TickType_t t) { return pdFALSE; }
BaseType_t xQueueReceive(QueueHandle_t q, void *p, TickType_t t) { return pdFALSE; }
int xTaskCreate(void (*f)(void *), const char *n, int s, void *a, int p, void *h) { return 1; }
void vTaskDelay(TickType_t t) {}

// NVS: one saved blob, so a restart can be tested
static uint8_t g_nvs[512];
static size_t g_nvs_len;
esp_err_t nvs_open(const char *ns, int mode, nvs_handle_t *h) { return 0; }
esp_err_t nvs_get_blob(nvs_handle_t h, const char *k, void *v, size_t *len)
{
  if (!g_nvs_len) return 1;
  memcpy(v, g_nvs, g_nvs_len); *len = g_nvs_len; return 0;
}
esp_err_t nvs_set_blob(nvs_handle_t h, const char *k, const void *v, size_t len) { memcpy(g_nvs, v, len); g_nvs_len = len; return 0; }
esp_err_t nvs_commit(nvs_handle_t h) { return 0; }
void nvs_close(nvs_handle_t h) {}

typedef struct { uint16_t cls, type; uint8_t n; uint8_t d[32]; } rec_t;
static rec_t g_ev[64];
static int g_nev;
void link_server_send_event(const vscp_event_t *pev)
{
  rec_t *r = &g_ev[g_nev++ % 64];
  r->cls = pev->vscp_class; r->type = pev->vscp_type; r->n = (uint8_t) pev->sizeData;
  memcpy(r->d, pev->pdata, pev->sizeData > 32 ? 32 : pev->sizeData);
}
void udp_transport_send_event(const vscp_event_t *pev) {}
void mqtt_transport_send_event(const vscp_event_t *pev) {}
int can_transport_send_event(const vscp_event_t *pev) { link_server_send_event(pev); return 0; }

// ---------------------------------------------------------------- helpers
static int g_fail, g_pass;
#define CHECK(c, ...) do { if (c) g_pass++; else { g_fail++; printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

static void clear(void) { g_nev = 0; }
static int count(uint16_t cls, uint16_t type) { int n = 0; for (int i = 0; i < g_nev; i++) if (g_ev[i].cls == cls && g_ev[i].type == type) n++; return n; }
static const rec_t *find(uint16_t cls, uint16_t type) { for (int i = 0; i < g_nev; i++) if (g_ev[i].cls == cls && g_ev[i].type == type) return &g_ev[i]; return NULL; }
static uint8_t rdp(uint16_t page, uint32_t reg) { uint8_t v = 0xaa; cb_read_reg(&s_fw, page, reg, &v); return v; }
static int wrp(uint16_t page, uint32_t reg, uint8_t v) { return cb_write_reg(&s_fw, page, reg, v); }
static uint8_t rd(uint32_t reg) { return rdp(0, reg); }
static int wr(uint32_t reg, uint8_t v) { return wrp(0, reg, v); }
static int pin_gpio(int pin) { return g_level[s_gpio[pin - 3]]; }
static int out(int pin) { return (s_out >> (pin - 3)) & 1; }

// Event from another node, nickname 'oaddr'
static void feed(uint16_t cls, uint8_t type, uint8_t oaddr, int n, const uint8_t *d)
{
  vscp_event_t ev; memset(&ev, 0, sizeof(ev));
  uint8_t buf[64]; if (n) memcpy(buf, d, n);
  ev.vscp_class = cls; ev.vscp_type = type; ev.sizeData = (uint16_t) n; ev.pdata = n ? buf : NULL;
  ev.GUID[15] = oaddr;
  dm_feed(&ev);
}

static void dm_row(int row, uint8_t oaddr, uint8_t flags, uint8_t cmask, uint8_t cfilt, uint8_t tmask, uint8_t tfilt, uint8_t action, uint8_t param)
{
  uint8_t r[8] = { oaddr, flags, cmask, cfilt, tmask, tfilt, action, param };
  for (int i = 0; i < 8; i++) wrp(1, 8 * row + i, r[i]);
}

// CLASS1.PROTOCOL event through the vscp-firmware code and the decision matrix
static void protocol(uint8_t type, int n, const uint8_t *d)
{
  vscp_event_t *pev = vscp_fwhlp_newEvent();
  pev->vscp_class = VSCP_CLASS1_PROTOCOL; pev->vscp_type = type;
  pev->sizeData = (uint16_t) n; pev->pdata = malloc(n ? n : 1); if (n) memcpy(pev->pdata, d, n);
  vscp_frmw2_work(&s_fw, pev); dm_feed(pev);
  vscp_fwhlp_deleteEvent(&pev);
}

int main(void)
{
  uint8_t guid[16] = { 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xfe, 1, 2, 3, 4, 5, 6, 0, 0 };
  CHECK(ODESSA_TRANSPORT_WIFI == vscp_core_init(), "transport");
  vscp_core_start(guid);
  CHECK(FRMW2_STATE_ACTIVE == s_fw.state, "state %d", s_fw.state);

  printf("* Defaults and register map\n");
  CHECK(0 == rd(0) && 0 == rd(1), "zone/subzone 0");
  CHECK(0 == rd(2) && 0 == rd(3) && 0 == rd(4), "outputs off");
  for (int pin = 3; pin <= 20; pin++) CHECK(pin == rd(5 + pin - 3), "subzone pin %d = %d", pin, rd(5 + pin - 3));
  CHECK(1 == rd(23), "transport reg");
  CHECK(0 == rd(24) && 0 == rd(127), "page 0 reserved read 0");
  CHECK(VSCP_ERROR_PARAMETER == wr(24, 1) && 0 == rd(24), "reg 24 reserved");
  CHECK(VSCP_ERROR_PARAMETER == wr(23, 2), "transport range");
  for (int r = 0; r < 64; r++) CHECK(0 == rdp(1, r), "DM empty %d", r);
  CHECK(VSCP_ERROR_SUCCESS == wrp(1, 63, 0x55) && 0x55 == rdp(1, 63), "last DM reg");
  CHECK(VSCP_ERROR_PARAMETER == wrp(1, 64, 1) && 0 == rdp(1, 64), "page 1 reg 64 reserved (PIC wrote past the DM)");
  wrp(1, 63, 0);
  CHECK(VSCP_ERROR_INDEX_OOB == cb_read_reg(&s_fw, 2, 0, (uint8_t[1]){0}), "page 2 OOB");
  CHECK(VSCP_ERROR_INDEX_OOB == wrp(2, 0, 1), "page 2 write OOB");
  CHECK(8 == s_fw.nDmRows && 0x100 == s_fw.regOffsetDm && NULL == s_fw.pDm, "DM info (Level II)");

  printf("* Flat addresses (Level II)\n");
  CHECK(VSCP_ERROR_SUCCESS == wrp(0, 0x105, 0x42) && 0x42 == rdp(1, 5), "0x105 = page 1 reg 5");
  CHECK(0x42 == rdp(0, 0x105), "read 0x105");
  wrp(1, 5, 0);

  printf("* Control registers\n");
  clear();
  CHECK(VSCP_ERROR_SUCCESS == wr(2, 0x81), "write ctrl 0");
  CHECK(0x81 == rd(2) && out(3) && out(10) && !out(4), "pins 3 and 10");
  CHECK(1 == pin_gpio(3) && 1 == pin_gpio(10) && 0 == pin_gpio(4), "GPIO levels");
  CHECK(0 == g_nev, "register writes send no events (n=%d)", g_nev);
  CHECK(0x81 == s_regs.page0[2] && s_save_pending, "saved");
  wr(3, 0xff);
  CHECK(0xf3 == rd(3), "ctrl 1 bits 2/3 (pin 13/14) read 0: %02x", rd(3));
  CHECK(out(11) && out(12) && !out(13) && !out(14) && out(15) && out(18), "ctrl 1 pins");
  CHECK(1 == pin_gpio(18), "pin 18 GPIO");
  wr(4, 0xff);
  CHECK(0x03 == rd(4) && out(19) && out(20), "ctrl 2 masked: %02x", rd(4));
  wr(2, 0); wr(3, 0); wr(4, 0);
  CHECK(0 == s_out, "all off");

  printf("* Restart restores the outputs from the saved control registers\n");
  wr(2, 0x05); wr(3, 0x10);
  regs_save();
  s_out = 0; memset(g_level, 0, sizeof(g_level)); memset(&s_regs, 0, sizeof(s_regs));
  vscp_core_init(); vscp_core_start(guid);
  CHECK(0x05 == rd(2) && 0x10 == rd(3) && out(3) && out(5) && out(15) && 1 == pin_gpio(15), "restored");
  wr(2, 0); wr(3, 0);

  printf("* Decision matrix: SET/CLR\n");
  // Row 0 as in the manual example: CLASS1.CONTROL TurnOn -> SET pin 3, check subzone of the pin
  dm_row(0, 0x00, 0x80, 0xff, 0x1e, 0xff, 0x05, ODESSA_ACTION_SET, 0x83);
  clear(); feed(30, 5, 0x22, 3, (uint8_t[]){ 0, 0, 3 });
  CHECK(out(3) && 1 == pin_gpio(3), "TurnOn to subzone 3 sets pin 3");
  const rec_t *e = find(20, 3);
  CHECK(1 == g_nev && e && 3 == e->n && 0 == e->d[0] && 0 == e->d[1] && 3 == e->d[2], "On: index 0, zone, subzone");
  CHECK(0x01 == rd(2), "control register reads the output");
  CHECK(0 == s_regs.page0[2], "DM does not change the saved control register");
  clear(); feed(30, 5, 0x22, 3, (uint8_t[]){ 0, 0, 3 });
  CHECK(1 == count(20, 3), "On sent again for a pin that already is set");
  wr(2, 0);
  feed(30, 5, 0x22, 3, (uint8_t[]){ 0, 0, 4 });
  CHECK(!out(3), "other subzone: no match");
  feed(30, 5, 0x22, 3, (uint8_t[]){ 0, 0, 255 });
  CHECK(out(3), "subzone 255 matches");
  wr(2, 0);
  clear(); feed(30, 5, 0x22, 2, (uint8_t[]){ 0, 0 });
  CHECK(!out(3) && 0 == g_nev, "no subzone byte: no match");
  feed(30, 6, 0x22, 3, (uint8_t[]){ 0, 0, 3 });
  CHECK(!out(3), "other type: no match");
  feed(VSCP_CLASS1_PROTOCOL, 5, 0x22, 3, (uint8_t[]){ 0, 0, 3 });
  CHECK(!out(3), "protocol class ignored");

  // Without the subzone bit
  dm_row(0, 0, 0x80, 0xff, 30, 0xff, 5, ODESSA_ACTION_SET, 17);
  clear(); feed(30, 5, 1, 0, NULL);
  e = find(20, 3);
  CHECK(out(17) && 1 == g_nev && e && 14 == e->d[0] && 17 == e->d[2], "SET pin 17, index 14 subzone 17");
  dm_row(0, 0, 0x80, 0xff, 30, 0xff, 5, ODESSA_ACTION_CLR, 17);
  clear(); feed(30, 5, 1, 0, NULL);
  CHECK(!out(17) && 1 == count(20, 4), "CLR pin 17, Off");

  // Pin 13 and 14 have no output; the event is sent as on the CAN4VSCP Odessa
  dm_row(0, 0, 0x80, 0, 0, 0, 0, ODESSA_ACTION_SET, 13);
  clear(); feed(20, 3, 1, 0, NULL);
  CHECK(0 == s_out && 1 == count(20, 3), "pin 13: event, no output");
  // Out of range
  for (int p = 0; p < 3; p++) {
    dm_row(0, 0, 0x80, 0, 0, 0, 0, ODESSA_ACTION_SET, (uint8_t) (0x80 | p));
    clear(); feed(20, 3, 1, 3, (uint8_t[]){ 0, 0, 0 });
    CHECK(0 == s_out && 0 == g_nev, "param %d ignored", 0x80 | p);
  }
  dm_row(0, 0, 0x80, 0, 0, 0, 0, ODESSA_ACTION_SET, 21);
  clear(); feed(20, 3, 1, 0, NULL);
  CHECK(0 == s_out && 0 == g_nev, "pin 21 ignored");
  dm_row(0, 0, 0x80, 0, 0, 0, 0, ODESSA_ACTION_SET, 0xff);
  clear(); feed(20, 3, 1, 3, (uint8_t[]){ 0, 0, 0 });
  CHECK(0 == s_out && 0 == g_nev, "param 0xff ignored");

  // Pin with no GPIO keeps its state
  dm_row(0, 0, 0x80, 0, 0, 0, 0, ODESSA_ACTION_SET, 20);
  feed(20, 3, 1, 0, NULL);
  CHECK(out(20) && 0x02 == rd(4), "pin 20 without GPIO");
  wr(4, 0);

  printf("* Decision matrix: SETALL/CLRALL\n");
  dm_row(0, 0, 0x80, 0, 0, 0, 0, ODESSA_ACTION_SETALL, 0);
  clear(); feed(20, 3, 1, 0, NULL);
  CHECK(0xff == rd(2) && 0xf3 == rd(3) && 0x03 == rd(4), "all set");
  CHECK(18 == count(20, 3) && 18 == g_nev, "18 On events (n=%d)", g_nev);
  CHECK(17 == g_ev[17].d[0] && 20 == g_ev[17].d[2], "last event for pin 20");
  CHECK(1 == pin_gpio(3) && 0 == g_level[CONFIG_ODESSA_STATUS_LED_GPIO], "status LED not touched (PIC wrote all ports)");
  dm_row(0, 0, 0x80, 0, 0, 0, 0, ODESSA_ACTION_CLRALL, 0);
  clear(); feed(20, 3, 1, 0, NULL);
  CHECK(0 == s_out && 18 == count(20, 4), "all cleared, 18 Off");
  dm_row(0, 0, 0x80, 0, 0, 0, 0, ODESSA_ACTION_NOOP, 3);
  clear(); feed(20, 3, 1, 0, NULL);
  CHECK(0 == s_out && 0 == g_nev, "NOOP");
  dm_row(0, 0, 0x80, 0, 0, 0, 0, 5, 3);
  clear(); feed(20, 3, 1, 0, NULL);
  CHECK(0 == s_out && 0 == g_nev, "unknown action");

  printf("* Decision matrix: zone, subzone, origin, class bit 8\n");
  wr(0, 5); wr(1, 6);
  dm_row(0, 0, 0x80 | 0x10, 0xff, 30, 0xff, 5, ODESSA_ACTION_SET, 3);
  feed(30, 5, 1, 3, (uint8_t[]){ 0, 4, 6 });
  CHECK(!out(3), "wrong zone");
  feed(30, 5, 1, 3, (uint8_t[]){ 0, 5, 9 });
  CHECK(out(3), "right zone");
  wr(2, 0);
  feed(30, 5, 1, 1, (uint8_t[]){ 0 });
  CHECK(!out(3), "zone check without zone byte");
  feed(30, 5, 1, 2, (uint8_t[]){ 0, 255 });
  CHECK(out(3), "zone 255");
  wr(2, 0);
  // Subzone: the module subzone (the PIC compared with the zone)
  dm_row(0, 0, 0x80 | 0x08, 0xff, 30, 0xff, 5, ODESSA_ACTION_SET, 3);
  feed(30, 5, 1, 3, (uint8_t[]){ 0, 0, 5 });
  CHECK(!out(3), "subzone = module zone does not match");
  feed(30, 5, 1, 3, (uint8_t[]){ 0, 0, 6 });
  CHECK(out(3), "module subzone matches");
  wr(2, 0);
  feed(30, 5, 1, 3, (uint8_t[]){ 0, 0, 255 });
  CHECK(out(3), "subzone 255");
  wr(2, 0); wr(0, 0); wr(1, 0);
  // Event data in the zone fields: event data[1] is the zone
  {
    const rec_t *last;
    dm_row(0, 0, 0x80, 0, 0, 0, 0, ODESSA_ACTION_SET, 4);
    wr(0, 7);
    clear(); feed(20, 3, 1, 0, NULL);
    last = find(20, 3);
    CHECK(last && 7 == last->d[1] && 4 == last->d[2], "event zone = module zone");
    wr(0, 0); wr(2, 0);
  }

  dm_row(0, 0x33, 0x80 | 0x40, 0xff, 30, 0xff, 5, ODESSA_ACTION_SET, 3);
  feed(30, 5, 0x22, 0, NULL);
  CHECK(!out(3), "wrong origin");
  feed(30, 5, 0x33, 0, NULL);
  CHECK(out(3), "right origin");
  wr(2, 0);

  dm_row(0, 0, 0x80 | 0x02 | 0x01, 0xff, 0x00, 0, 0, ODESSA_ACTION_SET, 3);
  feed(256, 3, 1, 0, NULL);
  CHECK(out(3), "class 256 with filter bit 8");
  wr(2, 0);
  feed(0x14, 3, 1, 0, NULL);
  CHECK(!out(3), "class 20 does not match filter 256");

  // Row 7 (last) works, a disabled row does not
  dm_row(0, 0, 0x00, 0, 0, 0, 0, ODESSA_ACTION_SETALL, 0);
  dm_row(7, 0, 0x80, 0xff, 30, 0xff, 5, ODESSA_ACTION_SET, 9);
  feed(30, 5, 1, 0, NULL);
  CHECK(out(9) && 0x40 == rd(2), "row 7 runs, disabled row 0 does not");
  wr(2, 0);

  // Several rows on one event
  dm_row(1, 0, 0x80, 0xff, 30, 0xff, 5, ODESSA_ACTION_SET, 10);
  feed(30, 5, 1, 0, NULL);
  CHECK(out(9) && out(10), "two rows");
  wr(2, 0);
  dm_row(1, 0, 0, 0, 0, 0, 0, 0, 0);

  // CLASS2.LEVEL1: 16 byte GUID, then the Level I data
  uint8_t l2[19] = { 0 }; l2[16] = 0; l2[17] = 0; l2[18] = 9;
  feed(512 + 30, 5, 1, 19, l2);
  CHECK(out(9), "CLASS2.LEVEL1 TurnOn");
  wr(2, 0);
  feed(1040, 5, 1, 0, NULL);
  CHECK(!out(9), "Level II class ignored");
  dm_row(7, 0, 0, 0, 0, 0, 0, 0, 0);

  printf("* CLASS1.PROTOCOL register access and page select\n");
  clear();
  protocol(VSCP_TYPE_PROTOCOL_WRITE_REGISTER, 3, (uint8_t[]){ 0x10, 2, 0x02 });
  CHECK(out(4) && 1 == count(0, 10), "pin 4 on via protocol write, RW response (n=%d)", g_nev);
  const rec_t *rw = find(0, 10);
  CHECK(rw && rw->n >= 2, "RW response data");
  wr(2, 0);
  // Page 1 over Level II: extended page read (node, page MSB, page LSB, offset, count)
  wrp(1, 0, 0x77); wrp(1, 1, 0x88);
  clear();
  protocol(VSCP_TYPE_PROTOCOL_EXTENDED_PAGE_READ, 5, (uint8_t[]){ 0x10, 0, 1, 0, 2 });
  rw = find(0, VSCP_TYPE_PROTOCOL_EXTENDED_PAGE_RESPONSE);
  CHECK(rw && 6 == rw->n && 0 == rw->d[1] && 1 == rw->d[2] && 0 == rw->d[3] && 0x77 == rw->d[4] && 0x88 == rw->d[5],
        "extended page read page 1 (n=%d)", rw ? rw->n : -1);
  clear();
  protocol(VSCP_TYPE_PROTOCOL_EXTENDED_PAGE_WRITE, 5, (uint8_t[]){ 0x10, 0, 1, 2, 0x99 });
  CHECK(0x99 == rdp(1, 2), "extended page write page 1");
  wrp(1, 0, 0); wrp(1, 1, 0); wrp(1, 2, 0);
  clear();
  protocol(VSCP_TYPE_PROTOCOL_GET_MATRIX_INFO, 1, (uint8_t[]){ 0x10 });
  rw = find(0, VSCP_TYPE_PROTOCOL_GET_MATRIX_INFO_RESPONSE);
  CHECK(rw && 22 == rw->n && 8 == rw->d[16] && 8 == rw->d[17] && 0x01 == rw->d[20] && 0 == rw->d[21], "matrix info Level II");

  printf("* Manual: getting started example (extended page write, TurnOn)\n");
  protocol(VSCP_TYPE_PROTOCOL_EXTENDED_PAGE_WRITE, 8, (uint8_t[]){ 0x10, 0, 1, 0, 0x00, 0x80, 0xff, 0x1e });
  protocol(VSCP_TYPE_PROTOCOL_EXTENDED_PAGE_WRITE, 8, (uint8_t[]){ 0x10, 0, 1, 4, 0xff, 0x05, 0x01, 0x83 });
  CHECK(0x80 == rdp(1, 1) && 0x1e == rdp(1, 3) && 0x83 == rdp(1, 7), "row 1 written");
  clear(); feed(30, 5, 0, 3, (uint8_t[]){ 0, 0, 3 });
  e = find(20, 3);
  CHECK(out(3) && e && 0 == e->d[0] && 3 == e->d[2], "pin 3 set, On sent");
  wr(2, 0);

  printf("* Manual: wall switch recipe (zone check, pin subzone)\n");
  wr(0, 1);
  dm_row(0, 0, 0x90, 0xff, 30, 0xff, 5, 0x01, 0x87);
  dm_row(1, 0, 0x90, 0xff, 30, 0xff, 6, 0x02, 0x87);
  feed(30, 5, 0, 3, (uint8_t[]){ 0, 1, 7 });
  CHECK(out(7) && 0x10 == rd(2), "TurnOn zone 1 subzone 7 -> pin 7");
  feed(30, 5, 0, 3, (uint8_t[]){ 0, 2, 7 });
  feed(30, 6, 0, 3, (uint8_t[]){ 0, 1, 6 });
  CHECK(out(7), "other zone / other subzone: no change");
  clear(); feed(30, 6, 0, 3, (uint8_t[]){ 0, 1, 7 });
  e = find(20, 4);
  CHECK(!out(7) && e && 4 == e->d[0] && 1 == e->d[1] && 7 == e->d[2], "TurnOff -> pin 7 off, Off index 4");
  wr(0, 0);
  dm_row(0, 0, 0, 0, 0, 0, 0, 0, 0); dm_row(1, 0, 0, 0, 0, 0, 0, 0, 0);

  printf("* Restore defaults\n");
  wr(0, 3); wr(5, 99); wr(2, 0xff); wrp(1, 9, 0x80);
  cb_restore_defaults(&s_fw);
  CHECK(0 == rd(0) && 3 == rd(5) && 0 == rd(2) && 0 == s_out && 0 == rdp(1, 9) && 1 == rd(23) && 0 == s_regs.page0[2], "defaults");

  printf("* Level I (CAN): page select, matrix info\n");
  s_regs.page0[REG_TRANSPORT] = ODESSA_TRANSPORT_CAN;
  s_regs.nickname             = 0x20;
  regs_save();
  CHECK(ODESSA_TRANSPORT_CAN == vscp_core_init(), "CAN transport");
  vscp_core_start(guid);
  for (int i = 0; i < 10 && FRMW2_STATE_ACTIVE != s_fw.state; i++) vscp_frmw2_work(&s_fw, NULL);
  CHECK(FRMW2_STATE_ACTIVE == s_fw.state && 0x20 == s_fw.nickname && VSCP_LEVEL1 == s_fw.level, "Level I active, state %d", s_fw.state);
  CHECK(0 == s_fw.regOffsetDm && 1 == s_fw.pageDm, "DM offset 0, page 1");
  wrp(1, 0, 0x77);
  protocol(VSCP_TYPE_PROTOCOL_WRITE_REGISTER, 3, (uint8_t[]){ 0x20, 0x93, 1 });
  CHECK(1 == s_fw.page_select, "page select %d", s_fw.page_select);
  clear();
  protocol(VSCP_TYPE_PROTOCOL_READ_REGISTER, 2, (uint8_t[]){ 0x20, 0 });
  rw = find(0, 10);
  CHECK(rw && 2 == rw->n && 0 == rw->d[0] && 0x77 == rw->d[1], "page 1 reg 0 via read register");
  protocol(VSCP_TYPE_PROTOCOL_WRITE_REGISTER, 3, (uint8_t[]){ 0x20, 0, 0x11 });
  CHECK(0x11 == rdp(1, 0), "write page 1 reg 0");
  protocol(VSCP_TYPE_PROTOCOL_WRITE_REGISTER, 3, (uint8_t[]){ 0x20, 0x93, 0 });
  protocol(VSCP_TYPE_PROTOCOL_WRITE_REGISTER, 3, (uint8_t[]){ 0x20, 2, 0x01 });
  CHECK(out(3), "page 0 again: control register");
  clear();
  protocol(VSCP_TYPE_PROTOCOL_GET_MATRIX_INFO, 1, (uint8_t[]){ 0x20 });
  rw = find(0, VSCP_TYPE_PROTOCOL_GET_MATRIX_INFO_RESPONSE);
  CHECK(rw && 4 == rw->n && 8 == rw->d[0] && 0 == rw->d[1] && 0 == rw->d[2] && 1 == rw->d[3], "matrix info Level I: 8 rows, offset 0, page 1");

  printf("\n%d passed, %d failed\n", g_pass, g_fail);
  return g_fail ? 1 : 0;
}
