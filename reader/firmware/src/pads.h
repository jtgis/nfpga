// nfpga cart reader: wireless pads (Pico W build) and wired USB pads (usb_pads.h). Buttons are NES order, bit 0..7 = A B Select Start Up Down Left Right.
#pragma once
#include <stdbool.h>
#include <stdint.h>

enum { NES_A = 1, NES_B = 2, NES_SELECT = 4, NES_START = 8, NES_UP = 16, NES_DOWN = 32, NES_LEFT = 64, NES_RIGHT = 128 };

// What a modern pad reports, by position (Xbox names: south = A, east = B, west = X, north = Y).
typedef struct {
    bool south, east, west, north, select, start, up, down, left, right;
    int  stick_x, stick_y;          // left stick, -512..511, right and down positive
} pad_in;

// NES A = the right-hand face buttons (east, north), NES B = the left-hand ones (south, west), as on an
// SNES pad playing NES games. The left stick works as the D-pad. Opposite directions never go out together.
uint8_t pad_to_nes(const pad_in *p);

// Current buttons of players 1 and 2: pads_now from Bluetooth, pads_usb from USB pads (written by the
// Pico's second core). The main loop sends both together; each presses the same buttons as the
// NES pad in that player's port.
extern volatile uint8_t pads_now[2];
extern volatile uint8_t pads_usb[2];

#ifdef NFPGA_BT
bool bt_init(void);                 // starts Bluetooth; pads then pair and reconnect on their own
void bt_forget_pads(void);          // forget every paired pad
int  bt_pads_connected(void);
#endif
