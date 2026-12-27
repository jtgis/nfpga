// nfpga cart reader: link to the console (UART, 2.685 Mbaud).
#pragma once
#include <stdbool.h>
#include <stdint.h>
#include "cart.h"

typedef void (*link_tx_fn)(const uint8_t *p, uint32_t n);

// "NFCR" frame: iNES image dumped straight from the cart, then the save. Returns the dump check.
bool link_send_cart(link_tx_fn tx, const cart_t *c, const uint8_t *save);
void link_send_eject(link_tx_fn tx);
// "NFPD" frame: wireless pad buttons of players 1 and 2 (NES order, see pads.h).
void link_send_pads(link_tx_fn tx, uint8_t p1, uint8_t p2);

// Save writes coming back from the console: three bytes each, see save_mirror.v.
typedef struct { uint8_t b[3]; int n; } link_rx_t;
bool link_rx_byte(link_rx_t *r, uint8_t b, uint16_t *off, uint8_t *d);
