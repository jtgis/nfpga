// nfpga cart reader: wired USB pads, the hardware-free part (see usb_pads.h).
#include <string.h>
#include "usb_pads.h"

// ---------------------------------------------------------------------------- which pad is it
usbpad_kind usbpad_kind_of_hid(uint16_t vid, uint16_t pid)
{
    if (vid == 0x054C && (pid == 0x05C4 || pid == 0x09CC || pid == 0x0BA0)) return USBPAD_DS4;   // DS4 v1, v2, USB dongle
    if (vid == 0x054C && (pid == 0x0CE6 || pid == 0x0DF2)) return USBPAD_DS5;                    // DualSense, DualSense Edge
    if (vid == 0x057E && pid == 0x2009) return USBPAD_SWITCH;                                    // Switch Pro (8BitDo in Switch mode too)
    return USBPAD_HID;
}

usbpad_kind usbpad_kind_of_vendor(uint8_t cls, uint8_t subclass, uint8_t protocol, uint8_t itf_num)
{
    if (cls != 0xFF) return USBPAD_NONE;
    if (subclass == 0x5D && protocol == 0x01) return USBPAD_X360;                     // XInput pad interface
    if (subclass == 0x47 && protocol == 0xD0 && itf_num == 0) return USBPAD_XONE;    // GIP; interface 0 only (the others are audio)
    return USBPAD_NONE;
}

// ---------------------------------------------------------------------------- helpers
static int16_t rd16(const uint8_t *p) { return (int16_t)(p[0] | (p[1] << 8)); }
static int u8_axis(uint8_t v) { return ((int)v - 128) * 4; }                     // 0..255 -> -512..508
static int s16_axis(int16_t v) { return v / 64; }                                // -32768..32767 -> -512..511

// Hat switch 0..7 = N, NE, E, SE, S, SW, W, NW; anything else = centred.
static void hat_to_dpad(int h, pad_in *p)
{
    if (h < 0 || h > 7) return;
    p->up    = h == 7 || h == 0 || h == 1;
    p->right = h >= 1 && h <= 3;
    p->down  = h >= 3 && h <= 5;
    p->left  = h >= 5 && h <= 7;
}

// ---------------------------------------------------------------------------- plain HID: report descriptor
enum { MAIN = 0, GLOBAL = 1, LOCAL = 2 };
#define MAX_USAGES 16
#define MAX_IDS    8

bool hid_parse_layout(const uint8_t *d, uint16_t len, hid_layout *L)
{
    memset(L, 0, sizeof *L);
    uint16_t page = 0; int32_t lmin = 0, lmax = 0; uint32_t rsize = 0, rcount = 0; uint8_t rid = 0;
    struct { uint16_t page; int32_t lmin, lmax; uint32_t rsize, rcount; uint8_t rid; } stack[2];
    int sp = 0;
    uint32_t usages[MAX_USAGES]; int nu = 0; uint32_t umin = 0, umax = 0; bool have_range = false;
    uint8_t ids[MAX_IDS]; uint16_t pos[MAX_IDS]; int nids = 0;
    int depth = 0, pad_depth = -1;          // pad_depth: depth of the gamepad collection we are inside, -1 outside
    bool pad_done = false, found = false;

    for (uint16_t i = 0; i < len;) {
        uint8_t b = d[i++];
        if (b == 0xFE) {                    // long item: skip it
            if (i + 1 >= len) break;
            i = (uint16_t)(i + 2 + d[i]);
            continue;
        }
        int size = (b & 3) == 3 ? 4 : (b & 3), type = (b >> 2) & 3, tag = b >> 4;
        if (i + size > len) break;
        uint32_t u = 0;
        for (int k = 0; k < size; k++) u |= (uint32_t)d[i + k] << (8 * k);
        int32_t s = size == 1 ? (int8_t)u : size == 2 ? (int16_t)u : (int32_t)u;
        i = (uint16_t)(i + size);

        if (type == GLOBAL) {
            switch (tag) {
            case 0: page = (uint16_t)u; break;
            case 1: lmin = s; break;
            case 2: lmax = s; break;
            case 7: rsize = u; break;
            case 8: rid = (uint8_t)u; L->uses_ids = true; break;
            case 9: rcount = u; break;
            case 10: if (sp < 2) { stack[sp].page = page; stack[sp].lmin = lmin; stack[sp].lmax = lmax;
                                   stack[sp].rsize = rsize; stack[sp].rcount = rcount; stack[sp].rid = rid; sp++; } break;
            case 11: if (sp > 0) { sp--; page = stack[sp].page; lmin = stack[sp].lmin; lmax = stack[sp].lmax;
                                   rsize = stack[sp].rsize; rcount = stack[sp].rcount; rid = stack[sp].rid; } break;
            }
            continue;
        }
        if (type == LOCAL) {
            uint32_t full = size == 4 ? u : ((uint32_t)page << 16) | u;
            if (tag == 0 && nu < MAX_USAGES) usages[nu++] = full;
            if (tag == 1) { umin = full; have_range = true; }
            if (tag == 2) { umax = full; have_range = true; }
            continue;
        }
        if (type != MAIN) continue;

        if (tag == 10) {                    // Collection
            uint32_t us = nu ? usages[0] : 0;
            if (u == 1 && pad_depth < 0 && !pad_done &&
                (us == 0x10004 || us == 0x10005 || us == 0x10008)) { pad_depth = depth; found = true; }   // joystick, gamepad, multi-axis
            depth++;
        } else if (tag == 12) {             // End Collection
            if (depth > 0) depth--;
            if (pad_depth >= 0 && depth == pad_depth) { pad_depth = -1; pad_done = true; }
        } else if (tag == 8 || tag == 9 || tag == 11) {    // Input, Output, Feature
            int k;
            for (k = 0; k < nids && ids[k] != rid; k++) ;
            if (k == nids && nids < MAX_IDS) { ids[nids] = rid; pos[nids] = 0; nids++; }
            bool in_pad = tag == 8 && pad_depth >= 0 && !(u & 1) && (u & 2);   // pad's own variable, non-constant inputs
            if (k < nids && tag == 8) {     // only input reports are walked; outputs and features have their own bit counts
                for (uint32_t f = 0; f < rcount; f++) {
                    uint32_t use = nu ? usages[f < (uint32_t)nu ? f : (uint32_t)nu - 1]
                                      : have_range ? (umin + f <= umax ? umin + f : 0) : 0;
                    hid_field fl = { true, rid, (uint16_t)(pos[k] + f * rsize), (uint8_t)rsize, lmin, lmax };
                    if (in_pad && rsize > 0 && rsize <= 32) {
                        uint16_t up = (uint16_t)(use >> 16), us = (uint16_t)use;
                        if (up == 0x01 && us == 0x30 && !L->x.ok) L->x = fl;
                        else if (up == 0x01 && us == 0x31 && !L->y.ok) L->y = fl;
                        else if (up == 0x01 && us == 0x39 && !L->hat.ok) L->hat = fl;
                        else if (up == 0x09 && us >= 1 && us <= HID_BUTTONS && !L->btn[us - 1].ok) L->btn[us - 1] = fl;
                    }
                }
                pos[k] = (uint16_t)(pos[k] + rcount * rsize);
            }
        }
        nu = 0; have_range = false; umin = umax = 0;    // local items end at every main item
    }
    if (!found) return false;
    int n = L->x.ok + L->y.ok + L->hat.ok;
    for (int k = 0; k < HID_BUTTONS; k++) n += L->btn[k].ok;
    return n > 0;
}

static bool field_get(const hid_layout *L, const hid_field *f, const uint8_t *r, uint16_t n, int32_t *v)
{
    if (!f->ok) return false;
    const uint8_t *data = r; uint16_t dn = n;
    if (L->uses_ids) { if (!n || r[0] != f->id) return false; data++; dn--; }
    if (f->bit + f->size > dn * 8u) return false;
    uint32_t x = 0;
    for (int k = 0; k < f->size; k++) {
        uint16_t b = (uint16_t)(f->bit + k);
        x |= (uint32_t)((data[b >> 3] >> (b & 7)) & 1) << k;
    }
    if (f->lmin < 0 && f->size < 32 && (x >> (f->size - 1)) & 1) x |= ~0u << f->size;   // sign-extend
    *v = (int32_t)x;
    return true;
}

static int axis_norm(const hid_field *f, int32_t v)
{
    int64_t lo = f->lmin, hi = f->lmax;
    if (f->lmin >= 0 && f->lmax < f->lmin) hi = (1LL << f->size) - 1;     // max written as a negative byte
    if (hi <= lo) return 0;
    if (v < lo) v = (int32_t)lo;
    if (v > hi) v = (int32_t)hi;
    return (int)(((int64_t)v - lo) * 1024 / (hi - lo + 1)) - 512;
}

bool hid_decode(const hid_layout *L, const uint8_t *r, uint16_t n, pad_in *p)
{
    if (L->uses_ids) {                      // is this the pad's report?
        bool mine = false;
        const hid_field *all[3 + HID_BUTTONS] = { &L->x, &L->y, &L->hat };
        for (int k = 0; k < HID_BUTTONS; k++) all[3 + k] = &L->btn[k];
        for (int k = 0; k < 3 + HID_BUTTONS; k++) if (all[k]->ok && n && all[k]->id == r[0]) mine = true;
        if (!mine) return false;
    }
    memset(p, 0, sizeof *p);
    int32_t v;
    if (field_get(L, &L->x, r, n, &v)) p->stick_x = axis_norm(&L->x, v);
    if (field_get(L, &L->y, r, n, &v)) p->stick_y = axis_norm(&L->y, v);
    if (field_get(L, &L->hat, r, n, &v)) hat_to_dpad((int)(v - L->hat.lmin), p);
    bool b[HID_BUTTONS] = { 0 };
    for (int k = 0; k < HID_BUTTONS; k++) b[k] = field_get(L, &L->btn[k], r, n, &v) && v;
    p->north = b[0]; p->east = b[1]; p->south = b[2]; p->west = b[3];
    p->select = b[8]; p->start = b[9];
    return true;
}

// ---------------------------------------------------------------------------- fixed layouts
bool ds4_decode(const uint8_t *r, uint16_t n, pad_in *p)
{
    if (n < 10 || r[0] != 0x01) return false;
    memset(p, 0, sizeof *p);
    p->stick_x = u8_axis(r[1]); p->stick_y = u8_axis(r[2]);
    hat_to_dpad(r[5] & 0x0F, p);
    p->west = r[5] & 0x10; p->south = r[5] & 0x20; p->east = r[5] & 0x40; p->north = r[5] & 0x80;
    p->select = r[6] & 0x10; p->start = r[6] & 0x20;            // Share, Options
    return true;
}

bool ds5_decode(const uint8_t *r, uint16_t n, pad_in *p)
{
    if (n < 11 || r[0] != 0x01) return false;
    memset(p, 0, sizeof *p);
    p->stick_x = u8_axis(r[1]); p->stick_y = u8_axis(r[2]);
    hat_to_dpad(r[8] & 0x0F, p);
    p->west = r[8] & 0x10; p->south = r[8] & 0x20; p->east = r[8] & 0x40; p->north = r[8] & 0x80;
    p->select = r[9] & 0x10; p->start = r[9] & 0x20;            // Create, Options
    return true;
}

bool switch_decode(const uint8_t *r, uint16_t n, pad_in *p)
{
    if (n < 12 || r[0] != 0x30) return false;                   // full report
    memset(p, 0, sizeof *p);
    p->west = r[3] & 0x01; p->north = r[3] & 0x02; p->south = r[3] & 0x04; p->east = r[3] & 0x08;   // Y X B A
    p->select = r[4] & 0x01; p->start = r[4] & 0x02;            // -, +
    p->down = r[5] & 0x01; p->up = r[5] & 0x02; p->right = r[5] & 0x04; p->left = r[5] & 0x08;
    int x = r[6] | ((r[7] & 0x0F) << 8), y = (r[7] >> 4) | (r[8] << 4);                          // 12-bit, up positive
    p->stick_x = (x - 2048) / 4; p->stick_y = -(y - 2048) / 4;
    return true;
}

bool x360_decode(const uint8_t *r, uint16_t n, pad_in *p)
{
    if (n < 14 || r[0] != 0x00 || r[1] < 0x0E) return false;   // input report: type 0, length 20
    memset(p, 0, sizeof *p);
    p->up = r[2] & 0x01; p->down = r[2] & 0x02; p->left = r[2] & 0x04; p->right = r[2] & 0x08;
    p->start = r[2] & 0x10; p->select = r[2] & 0x20;            // Start, Back
    p->south = r[3] & 0x10; p->east = r[3] & 0x20; p->west = r[3] & 0x40; p->north = r[3] & 0x80;  // A B X Y
    p->stick_x = s16_axis(rd16(r + 6)); p->stick_y = -s16_axis(rd16(r + 8));                      // Y is up positive
    return true;
}

bool xone_decode(const uint8_t *r, uint16_t n, pad_in *p)
{
    if (n < 14 || r[0] != 0x20) return false;                   // GIP input report
    memset(p, 0, sizeof *p);
    p->start = r[4] & 0x04; p->select = r[4] & 0x08;            // Menu, View
    p->south = r[4] & 0x10; p->east = r[4] & 0x20; p->west = r[4] & 0x40; p->north = r[4] & 0x80;
    p->up = r[5] & 0x01; p->down = r[5] & 0x02; p->left = r[5] & 0x04; p->right = r[5] & 0x08;
    p->stick_x = s16_axis(rd16(r + 10)); p->stick_y = -s16_axis(rd16(r + 12));
    return true;
}

// ---------------------------------------------------------------------------- start-up packets
void switch_start_init(switch_start *s) { memset(s, 0, sizeof *s); }

enum { SW_STEPS = 5 };
static const uint8_t sw_usb_cmd[4] = { 0x02, 0x03, 0x02, 0x04 };    // handshake, 3 Mbit/s, handshake, no timeout

void switch_start_report(switch_start *s, const uint8_t *r, uint16_t n)
{
    if (!s->waiting || !n) return;
    if (s->step < 4 && r[0] == 0x81 && n >= 2 && r[1] == sw_usb_cmd[s->step]) { s->waiting = false; s->step++; }
    else if (s->step == 4 && (r[0] == 0x21 || r[0] == 0x30)) { s->waiting = false; s->step++; }   // subcommand reply, or reports already
}

int switch_start_next(switch_start *s, uint32_t now_ms, uint8_t out[16])
{
    if (s->step >= SW_STEPS) return 0;
    if (s->waiting) {
        if (now_ms - s->sent_at < 100) return 0;
        s->waiting = false; s->step++;                          // no reply: go on anyway
        if (s->step >= SW_STEPS) return 0;
    }
    s->waiting = true; s->sent_at = now_ms;
    if (s->step < 4) { out[0] = 0x80; out[1] = sw_usb_cmd[s->step]; return 2; }
    // subcommand 0x03 (input report mode) = 0x30 (full reports), with the "no rumble" bytes in front
    static const uint8_t rumble[8] = { 0x00, 0x01, 0x40, 0x40, 0x00, 0x01, 0x40, 0x40 };
    out[0] = 0x01; out[1] = (uint8_t)(s->counter++ & 0x0F);
    memcpy(out + 2, rumble, 8);
    out[10] = 0x03; out[11] = 0x30;
    return 12;
}

bool switch_start_done(const switch_start *s) { return s->step >= SW_STEPS; }

int xone_start_packet(uint8_t out[8])
{
    static const uint8_t p[5] = { 0x05, 0x20, 0x00, 0x01, 0x00 };   // GIP "power on"
    memcpy(out, p, 5);
    return 5;
}

int x360_led_packet(int player, uint8_t out[8])
{
    out[0] = 0x01; out[1] = 0x03; out[2] = (uint8_t)(0x06 + (player & 3));   // 6 = ring 1 on, 7 = ring 2 ...
    return 3;
}
