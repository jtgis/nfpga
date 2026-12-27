// Host test: wireless pad mapping (pads.c) and the pads frame (link.c) against the console's rule
// in gateware/src/cart_link.v: "NFPD" p1 p2 chk, chk = p1 ^ p2 ^ 0x5A.
#include <stdio.h>
#include <string.h>
#include "../firmware/src/pads.h"
#include "../firmware/src/link.h"

static uint8_t out[16]; static uint32_t n;
static void tx(const uint8_t *p, uint32_t len) { memcpy(out + n, p, len); n += len; }
static int fails;
#define CHECK(c) do { if (!(c)) { fails++; printf("FAIL line %d: %s\n", __LINE__, #c); } } while (0)

int main(void)
{
    pad_in p = { 0 };
    CHECK(pad_to_nes(&p) == 0);
    p.east = true;                    CHECK(pad_to_nes(&p) == NES_A);
    p = (pad_in){ .north = true };    CHECK(pad_to_nes(&p) == NES_A);
    p = (pad_in){ .south = true };    CHECK(pad_to_nes(&p) == NES_B);
    p = (pad_in){ .west = true };     CHECK(pad_to_nes(&p) == NES_B);
    p = (pad_in){ .select = true, .start = true };  CHECK(pad_to_nes(&p) == (NES_SELECT | NES_START));
    p = (pad_in){ .up = true, .right = true };      CHECK(pad_to_nes(&p) == (NES_UP | NES_RIGHT));
    p = (pad_in){ .left = true, .right = true, .up = true, .down = true };   CHECK(pad_to_nes(&p) == 0);     // never both ways at once
    p = (pad_in){ .stick_x = -400, .stick_y = 300 };  CHECK(pad_to_nes(&p) == (NES_LEFT | NES_DOWN));
    p = (pad_in){ .stick_x = 100, .stick_y = -100 };  CHECK(pad_to_nes(&p) == 0);                           // dead zone
    p = (pad_in){ .left = true, .stick_x = 500 };     CHECK(pad_to_nes(&p) == 0);
    for (int a = 0; a < 256; a += 5) for (int b = 0; b < 256; b += 7) {
        n = 0; link_send_pads(tx, (uint8_t)a, (uint8_t)b);
        CHECK(n == 7 && !memcmp(out, "NFPD", 4) && out[4] == a && out[5] == b && out[6] == (uint8_t)(a ^ b ^ 0x5A));
    }
    printf(fails ? "FAILED pads: %d checks\n" : "PASS pads: button mapping and pads frame\n", fails);
    return fails != 0;
}
