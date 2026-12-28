// nfpga cart reader: wired USB pads on the Pico's own USB port (TinyUSB in host mode).
//
// The USB host runs on the Pico's second core, so it never waits on the cart reader or Bluetooth,
// which stay on the first core. HID pads go through TinyUSB's HID driver; XInput and Xbox One pads
// are vendor-class devices, read by the small driver below. Each pad's buttons land in pads_usb[],
// which the main loop sends to the console with the Bluetooth ones.
//
// The first USB pad is player 1 and the second (through a USB hub) player 2.
#include <string.h>
#include "pico/stdlib.h"
#include "pico/multicore.h"
#include "pico/flash.h"
#include "tusb.h"
#include "host/usbh_pvt.h"
#include "usb_pads.h"

static uint32_t now_ms(void) { return to_ms_since_boot(get_absolute_time()); }

// ---------------------------------------------------------------------------- the two players
typedef struct {
    bool         used;
    uint8_t      daddr, idx;        // HID: device and HID instance; XInput: device and our own slot
    usbpad_kind  kind;
    hid_layout   L;
    switch_start sw;
} player_t;
static player_t pl[2];
static volatile int npads;

static int player_new(uint8_t daddr, uint8_t idx, usbpad_kind kind)
{
    for (int i = 0; i < 2; i++) if (!pl[i].used) {
        memset(&pl[i], 0, sizeof pl[i]);
        pl[i].used = true; pl[i].daddr = daddr; pl[i].idx = idx; pl[i].kind = kind;
        npads++;
        return i;
    }
    return -1;                      // already two pads
}
static int player_find(uint8_t daddr, uint8_t idx, bool vendor)
{
    for (int i = 0; i < 2; i++)
        if (pl[i].used && pl[i].daddr == daddr && pl[i].idx == idx &&
            vendor == (pl[i].kind == USBPAD_X360 || pl[i].kind == USBPAD_XONE)) return i;
    return -1;
}
static void player_gone(int i)
{
    if (i < 0) return;
    pl[i].used = false; pads_usb[i] = 0;
    if (npads > 0) npads--;
}
static void player_input(int i, const uint8_t *r, uint16_t n)
{
    pad_in p;
    bool ok = false;
    switch (pl[i].kind) {
    case USBPAD_HID:    ok = hid_decode(&pl[i].L, r, n, &p); break;
    case USBPAD_DS4:    ok = ds4_decode(r, n, &p); break;
    case USBPAD_DS5:    ok = ds5_decode(r, n, &p); break;
    case USBPAD_SWITCH: switch_start_report(&pl[i].sw, r, n); ok = switch_decode(r, n, &p); break;
    case USBPAD_X360:   ok = x360_decode(r, n, &p); break;
    case USBPAD_XONE:   ok = xone_decode(r, n, &p); break;
    default: break;
    }
    if (ok) pads_usb[i] = pad_to_nes(&p);
}

// ---------------------------------------------------------------------------- HID pads (TinyUSB's driver)
void tuh_hid_mount_cb(uint8_t daddr, uint8_t idx, uint8_t const *desc, uint16_t len)
{
    uint16_t vid = 0, pid = 0;
    tuh_vid_pid_get(daddr, &vid, &pid);
    usbpad_kind k = usbpad_kind_of_hid(vid, pid);
    hid_layout L;
    if (k == USBPAD_HID && !hid_parse_layout(desc, len, &L)) return;     // a keyboard, a mouse, a pad's extra interface...
    int i = player_new(daddr, idx, k);
    if (i < 0) return;
    if (k == USBPAD_HID) pl[i].L = L;
    if (k == USBPAD_SWITCH) switch_start_init(&pl[i].sw);
    tuh_hid_receive_report(daddr, idx);
}

void tuh_hid_umount_cb(uint8_t daddr, uint8_t idx) { player_gone(player_find(daddr, idx, false)); }

void tuh_hid_report_received_cb(uint8_t daddr, uint8_t idx, uint8_t const *r, uint16_t n)
{
    int i = player_find(daddr, idx, false);
    if (i >= 0) player_input(i, r, n);
    tuh_hid_receive_report(daddr, idx);
}

// ---------------------------------------------------------------------------- XInput and Xbox One (vendor class)
typedef struct {
    bool    used;
    uint8_t daddr, itf, ep_in, ep_out;
    usbpad_kind kind;
    int     player;
} xin_t;
static xin_t xin[2];
TU_ATTR_ALIGNED(4) static uint8_t xin_buf_in[2][64];
TU_ATTR_ALIGNED(4) static uint8_t xin_buf_out[2][8];

static bool xin_init(void) { memset(xin, 0, sizeof xin); return true; }
static bool xin_deinit(void) { return true; }

static bool xin_open(uint8_t rhport, uint8_t daddr, tusb_desc_interface_t const *d, uint16_t max_len)
{
    (void)rhport;
    usbpad_kind k = usbpad_kind_of_vendor(d->bInterfaceClass, d->bInterfaceSubClass, d->bInterfaceProtocol, d->bInterfaceNumber);
    if (k == USBPAD_NONE) return false;
    int s;
    for (s = 0; s < 2 && xin[s].used; s++) ;
    if (s == 2) return false;
    xin_t *x = &xin[s];
    memset(x, 0, sizeof *x);
    x->daddr = daddr; x->itf = d->bInterfaceNumber; x->kind = k; x->player = -1;
    uint8_t const *p = (uint8_t const *)d, *end = p + max_len;
    int eps = 0;
    for (p = tu_desc_next(p); p < end && eps < d->bNumEndpoints; p = tu_desc_next(p)) {
        if (tu_desc_type(p) == TUSB_DESC_INTERFACE) break;
        if (tu_desc_type(p) != TUSB_DESC_ENDPOINT) continue;           // XInput's own class descriptor sits before the endpoints
        tusb_desc_endpoint_t const *ep = (tusb_desc_endpoint_t const *)p;
        if (ep->bmAttributes.xfer != TUSB_XFER_INTERRUPT) { eps++; continue; }
        TU_ASSERT(tuh_edpt_open(daddr, ep));
        if (tu_edpt_dir(ep->bEndpointAddress) == TUSB_DIR_IN) x->ep_in = ep->bEndpointAddress;
        else x->ep_out = ep->bEndpointAddress;
        eps++;
    }
    if (!x->ep_in) return false;
    x->used = true;
    return true;
}

static void xin_read(int s)
{
    xin_t *x = &xin[s];
    if (usbh_edpt_claim(x->daddr, x->ep_in)) usbh_edpt_xfer(x->daddr, x->ep_in, xin_buf_in[s], sizeof xin_buf_in[s]);
}
static void xin_write(int s, int n)
{
    xin_t *x = &xin[s];
    if (x->ep_out && n > 0 && usbh_edpt_claim(x->daddr, x->ep_out)) usbh_edpt_xfer(x->daddr, x->ep_out, xin_buf_out[s], (uint16_t)n);
}

static bool xin_set_config(uint8_t daddr, uint8_t itf)
{
    for (int s = 0; s < 2; s++) {
        xin_t *x = &xin[s];
        if (!x->used || x->daddr != daddr || x->itf != itf) continue;
        x->player = player_new(daddr, (uint8_t)s, x->kind);
        if (x->kind == USBPAD_XONE) xin_write(s, xone_start_packet(xin_buf_out[s]));
        else if (x->player >= 0) xin_write(s, x360_led_packet(x->player, xin_buf_out[s]));
        xin_read(s);
    }
    usbh_driver_set_config_complete(daddr, itf);
    return true;
}

static bool xin_xfer_cb(uint8_t daddr, uint8_t ep_addr, xfer_result_t result, uint32_t n)
{
    for (int s = 0; s < 2; s++) {
        xin_t *x = &xin[s];
        if (!x->used || x->daddr != daddr) continue;
        if (ep_addr == x->ep_in) {
            if (result == XFER_RESULT_SUCCESS && x->player >= 0) player_input(x->player, xin_buf_in[s], (uint16_t)n);
            xin_read(s);
            return true;
        }
        if (ep_addr == x->ep_out) return true;
    }
    return false;
}

static void xin_close(uint8_t daddr)
{
    for (int s = 0; s < 2; s++)
        if (xin[s].used && xin[s].daddr == daddr) { player_gone(xin[s].player); xin[s].used = false; }
}

static usbh_class_driver_t const xin_driver = {
    .name = "XINPUT",
    .init = xin_init,
    .deinit = xin_deinit,
    .open = xin_open,
    .set_config = xin_set_config,
    .xfer_cb = xin_xfer_cb,
    .close = xin_close,
};

usbh_class_driver_t const *usbh_app_driver_get_cb(uint8_t *count)
{
    *count = 1;
    return &xin_driver;
}

// ---------------------------------------------------------------------------- the second core
static void core1_main(void)
{
    flash_safe_execute_core_init();     // lets the first core pause this one while it writes flash (save backups, pairing keys)
    tuh_init(0);
    uint8_t out[16];
    for (;;) {
        tuh_task();
        uint32_t now = now_ms();
        for (int i = 0; i < 2; i++) {   // Switch Pro pads: their start-up exchange
            if (!pl[i].used || pl[i].kind != USBPAD_SWITCH || switch_start_done(&pl[i].sw)) continue;
            if (!tuh_hid_send_ready(pl[i].daddr, pl[i].idx)) continue;
            int n = switch_start_next(&pl[i].sw, now, out);
            if (n > 0) tuh_hid_send_report(pl[i].daddr, pl[i].idx, out[0], out + 1, (uint16_t)(n - 1));
        }
    }
}

void usb_pads_start(void) { multicore_launch_core1(core1_main); }
int  usb_pads_connected(void) { return npads; }
