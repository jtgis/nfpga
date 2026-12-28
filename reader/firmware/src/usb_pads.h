// nfpga cart reader: wired USB pads, read by the Pico's own USB port working as a USB host.
// This file is the part that needs no hardware: it recognises a pad and turns its reports into
// pad_in (pads.h). usb_host_pico.c runs TinyUSB on the Pico's second core and calls it.
//
// Pads it reads:
//   Xbox 360 wired pads and every XInput pad (most PC pads, 8BitDo pads in X-input mode)
//   Xbox One and Series pads, wired (untested on real pads)
//   PlayStation 4 (DualShock 4) and PlayStation 5 (DualSense) pads
//   Switch Pro pads, and 8BitDo pads in Switch mode
//   plain USB HID pads and joysticks (USB SNES-style pads, 8BitDo pads in D-input mode, most cheap pads)
#pragma once
#include <stdbool.h>
#include <stdint.h>
#include "pads.h"

typedef enum {
    USBPAD_NONE = 0,
    USBPAD_HID,         // plain HID pad: buttons and axes found from its report descriptor
    USBPAD_DS4,         // DualShock 4, fixed report layout
    USBPAD_DS5,         // DualSense, fixed report layout
    USBPAD_SWITCH,      // Switch Pro: needs a start-up exchange (switch_start_*) before it sends reports
    USBPAD_X360,        // XInput (vendor class, not HID)
    USBPAD_XONE,        // Xbox One / Series (GIP, vendor class, not HID)
} usbpad_kind;

// A pad with a known VID:PID that has its own decoder; USBPAD_HID for everything else.
usbpad_kind usbpad_kind_of_hid(uint16_t vid, uint16_t pid);
// An XInput or GIP interface (class 0xFF); USBPAD_NONE for every other interface.
usbpad_kind usbpad_kind_of_vendor(uint8_t cls, uint8_t subclass, uint8_t protocol, uint8_t itf_num);

// ---- plain HID pads: where each control sits in the input report
typedef struct {
    bool     ok;
    uint8_t  id;            // report ID (0 = the device uses none)
    uint16_t bit;           // first bit after the report ID byte
    uint8_t  size;          // bits
    int32_t  lmin, lmax;    // logical range
} hid_field;

#define HID_BUTTONS 16
typedef struct {
    bool      uses_ids;     // reports start with a report ID byte
    hid_field x, y, hat;
    hid_field btn[HID_BUTTONS];     // HID buttons 1..16
} hid_layout;

// Reads a report descriptor. False if it has no gamepad or joystick in it (a keyboard, a mouse...).
bool hid_parse_layout(const uint8_t *desc, uint16_t len, hid_layout *L);
// Turns one input report into pad_in. False if the report isn't the pad's (another report ID).
// Plain pads number their buttons in no fixed order. These are set for the common USB SNES-style
// pads: button 1 = X (top), 2 = A (right), 3 = B (bottom), 4 = Y (left), 9 = Select, 10 = Start.
bool hid_decode(const hid_layout *L, const uint8_t *r, uint16_t n, pad_in *p);

// ---- pads with a fixed layout (r = the whole report as it arrived, report ID byte included)
bool ds4_decode(const uint8_t *r, uint16_t n, pad_in *p);
bool ds5_decode(const uint8_t *r, uint16_t n, pad_in *p);
bool switch_decode(const uint8_t *r, uint16_t n, pad_in *p);
bool x360_decode(const uint8_t *r, uint16_t n, pad_in *p);
bool xone_decode(const uint8_t *r, uint16_t n, pad_in *p);

// ---- Switch Pro start-up over USB (as Linux's hid-nintendo does it): handshake, 3 Mbit/s, handshake,
// no timeout, then "send full reports". Each step waits for the pad's reply, or 100 ms.
typedef struct { uint8_t step; uint8_t counter; uint32_t sent_at; bool waiting; } switch_start;
void switch_start_init(switch_start *s);
// A report from the pad: notes a reply to the step being waited on.
void switch_start_report(switch_start *s, const uint8_t *r, uint16_t n);
// Next output report to send (report ID in out[0]), or 0 if nothing to send now. 0 forever once done.
int  switch_start_next(switch_start *s, uint32_t now_ms, uint8_t out[16]);
bool switch_start_done(const switch_start *s);

// The first-ever Xbox One / Series packet: "power on, start sending reports". Returns its length.
int  xone_start_packet(uint8_t out[8]);
// Xbox 360: light the player's ring (player 0 or 1). Returns its length.
int  x360_led_packet(int player, uint8_t out[8]);

#ifdef NFPGA_USB
// The Pico side (usb_host_pico.c): starts the second core, which runs the USB host.
void usb_pads_start(void);
int  usb_pads_connected(void);
#endif
