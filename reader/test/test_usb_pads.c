// Host test: wired USB pads (usb_pads.c): finding a pad's controls in its report descriptor,
// each pad family's reports, and the Switch Pro start-up exchange.
#include <stdio.h>
#include <string.h>
#include "../firmware/src/usb_pads.h"

static int fails;
#define CHECK(c) do { if (!(c)) { fails++; printf("FAIL line %d: %s\n", __LINE__, #c); } } while (0)

// A USB SNES-style pad (DragonRise 0079:0011), as it describes itself
static const uint8_t snes_desc[] = {
    0x05,0x01, 0x09,0x04, 0xA1,0x01, 0xA1,0x02, 0x75,0x08, 0x95,0x05, 0x15,0x00, 0x26,0xFF,0x00, 0x35,0x00, 0x46,0xFF,0x00,
    0x09,0x30, 0x09,0x31, 0x09,0x32, 0x09,0x32, 0x09,0x35, 0x81,0x02, 0x75,0x04, 0x95,0x01, 0x25,0x07, 0x46,0x3B,0x01,
    0x65,0x14, 0x09,0x39, 0x81,0x42, 0x65,0x00, 0x75,0x01, 0x95,0x0C, 0x25,0x01, 0x45,0x01, 0x05,0x09, 0x19,0x01, 0x29,0x0C,
    0x81,0x02, 0x06,0x00,0xFF, 0x75,0x01, 0x95,0x08, 0x25,0x01, 0x45,0x01, 0x09,0x01, 0x81,0x02, 0xC0,
    0xA1,0x02, 0x75,0x08, 0x95,0x07, 0x46,0xFF,0x00, 0x26,0xFF,0x00, 0x09,0x02, 0x91,0x02, 0xC0, 0xC0 };

// A pad with report IDs: ID 1 = consumer keys (not the pad), ID 3 = the pad, with signed 16-bit sticks,
// a hat numbered 1..8 and 10 buttons
static const uint8_t id_desc[] = {
    0x05,0x0C, 0x09,0x01, 0xA1,0x01, 0x85,0x01, 0x15,0x00, 0x25,0x01, 0x75,0x01, 0x95,0x08, 0x09,0xE9, 0x81,0x02, 0xC0,
    0x05,0x01, 0x09,0x05, 0xA1,0x01, 0x85,0x03,
    0x16,0x00,0x80, 0x26,0xFF,0x7F, 0x75,0x10, 0x95,0x02, 0x09,0x30, 0x09,0x31, 0x81,0x02,
    0x15,0x01, 0x25,0x08, 0x75,0x04, 0x95,0x01, 0x09,0x39, 0x81,0x42,
    0x75,0x04, 0x95,0x01, 0x81,0x03,                                   // padding
    0x05,0x09, 0x19,0x01, 0x29,0x0A, 0x15,0x00, 0x25,0x01, 0x75,0x01, 0x95,0x0A, 0x81,0x02,
    0x75,0x06, 0x95,0x01, 0x81,0x03, 0xC0 };

// A boot keyboard and a boot mouse: not pads
static const uint8_t kbd_desc[] = { 0x05,0x01, 0x09,0x06, 0xA1,0x01, 0x05,0x07, 0x19,0xE0, 0x29,0xE7, 0x15,0x00, 0x25,0x01,
    0x75,0x01, 0x95,0x08, 0x81,0x02, 0x95,0x01, 0x75,0x08, 0x81,0x01, 0x95,0x06, 0x75,0x08, 0x15,0x00, 0x25,0x65,
    0x05,0x07, 0x19,0x00, 0x29,0x65, 0x81,0x00, 0xC0 };
static const uint8_t mouse_desc[] = { 0x05,0x01, 0x09,0x02, 0xA1,0x01, 0x09,0x01, 0xA1,0x00, 0x05,0x09, 0x19,0x01, 0x29,0x03,
    0x15,0x00, 0x25,0x01, 0x95,0x03, 0x75,0x01, 0x81,0x02, 0x95,0x01, 0x75,0x05, 0x81,0x01, 0x05,0x01, 0x09,0x30, 0x09,0x31,
    0x15,0x81, 0x25,0x7F, 0x75,0x08, 0x95,0x02, 0x81,0x06, 0xC0, 0xC0 };

static uint8_t nes(const pad_in *p) { return pad_to_nes(p); }

int main(void)
{
    hid_layout L; pad_in p;

    // ---- SNES-style pad: centred sticks, hat 0x0F (none), no buttons
    CHECK(hid_parse_layout(snes_desc, sizeof snes_desc, &L));
    CHECK(!L.uses_ids && L.x.ok && L.y.ok && L.hat.ok && L.btn[0].ok && L.btn[11].ok && !L.btn[12].ok);
    uint8_t r[8] = { 0x7F, 0x7F, 0x7F, 0x7F, 0x7F, 0x0F, 0x00, 0x00 };
    CHECK(hid_decode(&L, r, 8, &p) && nes(&p) == 0);
    r[0] = 0x00;                         CHECK(hid_decode(&L, r, 8, &p) && nes(&p) == NES_LEFT);
    r[0] = 0xFF; r[1] = 0x00;            CHECK(hid_decode(&L, r, 8, &p) && nes(&p) == (NES_RIGHT | NES_UP));
    r[0] = r[1] = 0x7F;
    r[5] = 0x2F;                         CHECK(hid_decode(&L, r, 8, &p) && nes(&p) == NES_A);         // button 2 = SNES A
    r[5] = 0x1F;                         CHECK(hid_decode(&L, r, 8, &p) && nes(&p) == NES_A);         // button 1 = SNES X
    r[5] = 0x4F;                         CHECK(hid_decode(&L, r, 8, &p) && nes(&p) == NES_B);         // button 3 = SNES B
    r[5] = 0x8F;                         CHECK(hid_decode(&L, r, 8, &p) && nes(&p) == NES_B);         // button 4 = SNES Y
    r[5] = 0x0F; r[6] = 0x10;            CHECK(hid_decode(&L, r, 8, &p) && nes(&p) == NES_SELECT);    // button 9
    r[6] = 0x20;                         CHECK(hid_decode(&L, r, 8, &p) && nes(&p) == NES_START);     // button 10
    r[6] = 0; r[5] = 0x02;               CHECK(hid_decode(&L, r, 8, &p) && nes(&p) == NES_RIGHT);     // hat E
    r[5] = 0x05;                         CHECK(hid_decode(&L, r, 8, &p) && nes(&p) == (NES_DOWN | NES_LEFT));   // hat SW
    CHECK(hid_decode(&L, r, 4, &p) && nes(&p) == 0);           // short report: the hat is past its end, so not read

    // ---- report IDs, signed axes, hat 1..8
    CHECK(hid_parse_layout(id_desc, sizeof id_desc, &L));
    CHECK(L.uses_ids && L.x.id == 3 && L.x.size == 16 && L.x.lmin < 0 && L.hat.lmin == 1 && L.btn[9].ok && !L.btn[10].ok);
    uint8_t k[2] = { 0x01, 0xFF };       CHECK(!hid_decode(&L, k, 2, &p));                            // the consumer-key report
    uint8_t q[8] = { 0x03, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 };
    CHECK(hid_decode(&L, q, 8, &p) && nes(&p) == 0);
    q[1] = 0x00; q[2] = 0x80;            CHECK(hid_decode(&L, q, 8, &p) && nes(&p) == NES_LEFT);      // x = -32768
    q[2] = 0x00; q[4] = 0x7F; q[3] = 0xFF; CHECK(hid_decode(&L, q, 8, &p) && nes(&p) == NES_DOWN);   // y = +32767
    q[3] = q[4] = 0;
    q[5] = 0x01;                         CHECK(hid_decode(&L, q, 8, &p) && nes(&p) == NES_UP);        // hat 1 = N
    q[5] = 0x00;                         CHECK(hid_decode(&L, q, 8, &p) && nes(&p) == 0);             // hat 0 = none here
    q[6] = 0x02;                         CHECK(hid_decode(&L, q, 8, &p) && nes(&p) == NES_A);         // button 2
    q[6] = 0x00; q[7] = 0x02;            CHECK(hid_decode(&L, q, 8, &p) && nes(&p) == NES_START);     // button 10

    CHECK(!hid_parse_layout(kbd_desc, sizeof kbd_desc, &L));
    CHECK(!hid_parse_layout(mouse_desc, sizeof mouse_desc, &L));

    // ---- which driver
    CHECK(usbpad_kind_of_hid(0x054C, 0x09CC) == USBPAD_DS4);
    CHECK(usbpad_kind_of_hid(0x054C, 0x0CE6) == USBPAD_DS5);
    CHECK(usbpad_kind_of_hid(0x057E, 0x2009) == USBPAD_SWITCH);
    CHECK(usbpad_kind_of_hid(0x0079, 0x0011) == USBPAD_HID);
    CHECK(usbpad_kind_of_vendor(0xFF, 0x5D, 0x01, 0) == USBPAD_X360);
    CHECK(usbpad_kind_of_vendor(0xFF, 0x5D, 0x03, 2) == USBPAD_NONE);       // a 360 pad's headset interface
    CHECK(usbpad_kind_of_vendor(0xFF, 0x47, 0xD0, 0) == USBPAD_XONE);
    CHECK(usbpad_kind_of_vendor(0xFF, 0x47, 0xD0, 1) == USBPAD_NONE);       // its audio interface
    CHECK(usbpad_kind_of_vendor(0x03, 0x00, 0x00, 0) == USBPAD_NONE);

    // ---- DualShock 4: cross = B, circle = A, Options = Start
    uint8_t d4[64] = { 0x01, 0x80, 0x80, 0x80, 0x80, 0x08, 0x00 };
    CHECK(ds4_decode(d4, 64, &p) && nes(&p) == 0);
    d4[5] = 0x28;                        CHECK(ds4_decode(d4, 64, &p) && nes(&p) == NES_B);
    d4[5] = 0x48;                        CHECK(ds4_decode(d4, 64, &p) && nes(&p) == NES_A);
    d4[5] = 0x06;                        CHECK(ds4_decode(d4, 64, &p) && nes(&p) == NES_LEFT);        // hat W
    d4[5] = 0x08; d4[6] = 0x20;          CHECK(ds4_decode(d4, 64, &p) && nes(&p) == NES_START);
    d4[0] = 0x11;                        CHECK(!ds4_decode(d4, 64, &p));

    // ---- DualSense
    uint8_t d5[64] = { 0x01, 0x80, 0x80, 0x80, 0x80, 0, 0, 0, 0x08, 0x00 };
    CHECK(ds5_decode(d5, 64, &p) && nes(&p) == 0);
    d5[8] = 0x88;                        CHECK(ds5_decode(d5, 64, &p) && nes(&p) == NES_A);           // triangle
    d5[8] = 0x00;                        CHECK(ds5_decode(d5, 64, &p) && nes(&p) == NES_UP);
    d5[8] = 0x08; d5[9] = 0x10;          CHECK(ds5_decode(d5, 64, &p) && nes(&p) == NES_SELECT);      // Create
    d5[9] = 0; d5[2] = 0xFF;             CHECK(ds5_decode(d5, 64, &p) && nes(&p) == NES_DOWN);        // stick down

    // ---- Switch Pro full report: centred sticks 2048
    uint8_t sw[49] = { 0x30, 0, 0x8E, 0, 0, 0, 0x00, 0x08, 0x80 };
    CHECK(switch_decode(sw, 49, &p) && nes(&p) == 0);
    sw[3] = 0x08;                        CHECK(switch_decode(sw, 49, &p) && nes(&p) == NES_A);        // A
    sw[3] = 0x04;                        CHECK(switch_decode(sw, 49, &p) && nes(&p) == NES_B);        // B
    sw[3] = 0; sw[4] = 0x02;             CHECK(switch_decode(sw, 49, &p) && nes(&p) == NES_START);    // +
    sw[4] = 0; sw[5] = 0x02;             CHECK(switch_decode(sw, 49, &p) && nes(&p) == NES_UP);
    sw[5] = 0; sw[8] = 0xFF; sw[7] = 0xF8; CHECK(switch_decode(sw, 49, &p) && nes(&p) == NES_UP);    // stick up (y = 4095)
    sw[0] = 0x21;                        CHECK(!switch_decode(sw, 49, &p));

    // ---- Xbox 360
    uint8_t x3[20] = { 0x00, 0x14 };
    CHECK(x360_decode(x3, 20, &p) && nes(&p) == 0);
    x3[3] = 0x10;                        CHECK(x360_decode(x3, 20, &p) && nes(&p) == NES_B);          // A (bottom)
    x3[3] = 0x20;                        CHECK(x360_decode(x3, 20, &p) && nes(&p) == NES_A);          // B (right)
    x3[3] = 0; x3[2] = 0x20;             CHECK(x360_decode(x3, 20, &p) && nes(&p) == NES_SELECT);     // Back
    x3[2] = 0; x3[8] = 0xFF; x3[9] = 0x7F; CHECK(x360_decode(x3, 20, &p) && nes(&p) == NES_UP);      // stick up
    x3[8] = 0; x3[9] = 0; x3[6] = 0x00; x3[7] = 0x80; CHECK(x360_decode(x3, 20, &p) && nes(&p) == NES_LEFT);
    uint8_t x3s[3] = { 0x01, 0x03, 0x06 }; CHECK(!x360_decode(x3s, 3, &p));                          // an LED report

    // ---- Xbox One / Series
    uint8_t x1[18] = { 0x20, 0x00, 0x01, 0x0E };
    CHECK(xone_decode(x1, 18, &p) && nes(&p) == 0);
    x1[4] = 0x80;                        CHECK(xone_decode(x1, 18, &p) && nes(&p) == NES_A);          // Y
    x1[4] = 0x04;                        CHECK(xone_decode(x1, 18, &p) && nes(&p) == NES_START);      // Menu
    x1[4] = 0; x1[5] = 0x08;             CHECK(xone_decode(x1, 18, &p) && nes(&p) == NES_RIGHT);
    x1[0] = 0x07;                        CHECK(!xone_decode(x1, 18, &p));                             // guide button report
    uint8_t o[16];
    CHECK(xone_start_packet(o) == 5 && o[0] == 0x05 && o[1] == 0x20 && o[3] == 0x01);
    CHECK(x360_led_packet(1, o) == 3 && o[2] == 0x07);

    // ---- Switch Pro start-up: four USB commands, then the report-mode subcommand; replies move it on
    switch_start s; switch_start_init(&s);
    static const uint8_t cmds[4] = { 0x02, 0x03, 0x02, 0x04 };
    uint32_t t = 1000;
    for (int i = 0; i < 4; i++) {
        CHECK(switch_start_next(&s, t, o) == 2 && o[0] == 0x80 && o[1] == cmds[i]);
        CHECK(switch_start_next(&s, t + 10, o) == 0);                    // waits for the reply
        uint8_t rep[2] = { 0x81, cmds[i] };
        switch_start_report(&s, rep, 2);
        t += 20;
    }
    CHECK(switch_start_next(&s, t, o) == 12 && o[0] == 0x01 && o[10] == 0x03 && o[11] == 0x30);
    CHECK(!switch_start_done(&s));
    uint8_t rep21[2] = { 0x21, 0 }; switch_start_report(&s, rep21, 2);
    CHECK(switch_start_done(&s) && switch_start_next(&s, t + 500, o) == 0);
    // a pad that never answers still gets every step, 100 ms apart
    switch_start_init(&s); t = 0; int sent = 0;
    for (int i = 0; i < 20; i++, t += 101) if (switch_start_next(&s, t, o)) sent++;
    CHECK(sent == 5 && switch_start_done(&s));

    printf(fails ? "FAILED usb pads: %d checks\n" : "PASS usb pads: descriptors, every pad family, Switch start-up\n", fails);
    return fails != 0;
}
