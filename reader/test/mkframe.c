// Runs the real reader firmware (identify with the real cart database, dump, frame) against a model
// cartridge built from a .nes file, and writes the bytes the Pico would send to the console.
//   mkframe game.nes out.frame        (mappers the model cart supports; see mock_bus.c)
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "mock_bus.h"
#include "../firmware/src/cart.h"
#include "../firmware/src/link.h"

static FILE *out;
static void tx(const uint8_t *p, uint32_t n) { fwrite(p, 1, n, out); }

int main(int argc, char **argv)
{
    if (argc < 3) return 2;
    FILE *f = fopen(argv[1], "rb");
    if (!f) { perror(argv[1]); return 2; }
    static uint8_t rom[4 << 20];
    size_t n = fread(rom, 1, sizeof rom, f); fclose(f);
    (void)n;
    memset(&M, 0, sizeof M);
    M.mapper = (rom[6] >> 4) | (rom[7] & 0xF0);
    M.prg_size = rom[4] * 16384u; M.chr_size = rom[5] * 8192u;
    M.prg = rom + 16; M.chr = rom + 16 + M.prg_size;
    M.ram_size = (rom[6] & 2) ? 8192 : 0;
    srand(1); mock_power_on();
    cart_t c;
    int r = cart_identify(&c);
    if (r != CART_OK) { printf("identify failed: %d\n", r); return 1; }
    static uint8_t save[SAVE_MAX];
    if (c.save_size) cart_save_read(&c, save);
    out = fopen(argv[2], "wb");
    int good = link_send_cart(tx, &c, save);
    fclose(out);
    printf("%s: mapper %d, PRG %uK, CHR %uK, save %u, dump %s, %ld bus cycles\n", c.name, c.mapper, c.prg_size >> 10, c.chr_size >> 10,
           c.save_size, good ? "verified against the database" : "DIFFERS from the database", bus_cycles);
    return !good;
}
