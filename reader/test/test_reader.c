// Host test of the cart reader firmware against model carts (test/mock_bus.c).
// For every supported mapper (several sizes, bus conflicts, battery RAM) and many
// random power-on states: identify, dump, check the frame byte for byte, load the
// save, mirror save writes back, lock. Also checks the save-write decoder against
// the console's encoding (gateware/src/save_mirror.v).
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "mock_bus.h"
#include "../firmware/src/cart.h"
#define cartdb cartdb_firmware_view          // the firmware's const view; the test fills its own
#include "../firmware/src/cartdb.h"
#undef cartdb
#include "../firmware/src/bus.h"
#include "../firmware/src/link.h"

// A test database, filled at run time (the firmware sees it as its const cartdb[]).
cartdb_entry cartdb[64];
const char cartdb_names[] = "test cart\0";
const uint32_t cartdb_count = 64;

typedef struct { int mapper, sub, prg_k, chr_k, battery, conflicts, nvram_shift; } cfg_t;
static const cfg_t cfgs[] = {
    { 0, 0, 16, 8, 0, 0, 0 },  { 0, 0, 32, 8, 0, 0, 0 },
    { 1, 0, 128, 128, 0, 0, 0 }, { 1, 0, 256, 0, 1, 0, 7 },   // SNROM (Zelda): CHR RAM, 8 KB battery
    { 1, 0, 512, 0, 1, 0, 7 },                                // SUROM (Dragon Warrior IV)
    { 2, 2, 128, 0, 0, 1, 0 }, { 2, 0, 256, 0, 0, 0, 0 },
    { 3, 2, 32, 32, 0, 1, 0 },
    { 4, 0, 256, 128, 1, 0, 7 }, { 4, 0, 512, 256, 0, 0, 0 },  // TKROM with battery, TSROM
    { 4, 1, 256, 128, 1, 0, 4 },                               // MMC6 (StarTropics): 1 KB
    { 5, 0, 256, 256, 1, 0, 7 },
    { 7, 2, 256, 0, 0, 1, 0 }, { 7, 0, 128, 0, 0, 0, 0 },
    { 9, 0, 128, 128, 0, 0, 0 }, { 10, 0, 128, 128, 1, 0, 7 },
    { 11, 0, 128, 128, 0, 1, 0 }, { 16, 0, 256, 256, 0, 0, 0 }, { 18, 0, 256, 128, 1, 0, 7 },
    { 19, 0, 256, 256, 1, 0, 7 }, { 30, 0, 256, 0, 0, 1, 0 }, { 32, 0, 128, 128, 0, 0, 0 },
    { 33, 0, 128, 256, 0, 0, 0 }, { 34, 0, 128, 0, 0, 1, 0 }, { 34, 1, 64, 64, 0, 0, 0 },
    { 48, 0, 256, 256, 0, 0, 0 }, { 64, 0, 128, 128, 0, 0, 0 }, { 65, 0, 256, 256, 0, 0, 0 },
    { 66, 0, 128, 32, 0, 1, 0 }, { 68, 0, 128, 256, 1, 0, 7 }, { 69, 0, 256, 256, 1, 0, 7 },
    { 70, 0, 128, 128, 0, 1, 0 }, { 71, 0, 256, 0, 0, 0, 0 }, { 87, 0, 32, 32, 0, 0, 0 },
    { 118, 0, 256, 128, 0, 0, 0 }, { 119, 0, 128, 64, 0, 0, 0 }, { 152, 0, 128, 128, 0, 1, 0 },
    { 159, 0, 256, 256, 0, 0, 0 }, { 184, 0, 32, 32, 0, 0, 0 }, { 206, 0, 128, 64, 0, 0, 0 },
    { 210, 0, 256, 256, 0, 0, 0 },
};
#define NCFG (int)(sizeof cfgs / sizeof cfgs[0])

static uint8_t prg[512 * 1024], chr[256 * 1024];
static uint8_t frame[1 << 20];
static uint32_t flen;
static void tx(const uint8_t *p, uint32_t n) { memcpy(frame + flen, p, n); flen += n; }
static int fails;
#define CHECK(c, ...) do { if (!(c)) { fails++; printf("  FAIL %s: ", #c); printf(__VA_ARGS__); printf("\n"); } } while (0)

static void make_header(uint8_t *h, const cfg_t *c)
{
    memset(h, 0, 16);
    memcpy(h, "NES\x1a", 4);
    h[4] = (uint8_t)(c->prg_k / 16); h[5] = (uint8_t)(c->chr_k / 8);
    h[6] = (uint8_t)(((c->mapper & 15) << 4) | (c->battery ? 2 : 0));
    h[7] = (uint8_t)((c->mapper & 0xF0) | 0x08);
    h[8] = (uint8_t)((c->sub << 4) | (c->mapper >> 8));
    h[10] = (uint8_t)(c->nvram_shift << 4);
}

static int cmp_db(const void *a, const void *b)
{
    uint32_t x = ((const cartdb_entry *)a)->crc8k, y = ((const cartdb_entry *)b)->crc8k;
    return x < y ? -1 : x > y;
}

int main(void)
{
    srand(12345);
    // ---- the decoder for save writes coming back from the console
    link_rx_t rx = { 0 };
    for (int i = 0; i < 100000; i++) {
        uint16_t off = rand() & 0x1FFF; uint8_t d = rand(), b[3];
        b[0] = 0x80 | (off >> 6); b[1] = ((off & 0x3F) << 1) | (d >> 7); b[2] = d & 0x7F;   // save_mirror.v
        uint16_t o2 = 0; uint8_t d2 = 0; int got = 0;
        if (rand() % 50 == 0) link_rx_byte(&rx, rand() & 0x7F, &o2, &d2);     // stray byte
        for (int k = 0; k < 3; k++) got += link_rx_byte(&rx, b[k], &o2, &d2);
        if (got != 1 || o2 != off || d2 != d) { fails++; printf("decoder: %x %x -> %x %x\n", off, d, o2, d2); break; }
    }

    // ---- one database entry per configuration
    unsigned seeds[NCFG];
    for (int i = 0; i < NCFG; i++) seeds[i] = 1000 + i;
    for (int i = 0; i < 64; i++) { memset(&cartdb[i], 0xFF, sizeof cartdb[i]); cartdb[i].name = 0; }
    for (int i = 0; i < NCFG; i++) {
        const cfg_t *c = &cfgs[i];
        srand(seeds[i]);
        for (int k = 0; k < c->prg_k * 1024; k++) prg[k] = rand();
        for (int k = 0; k < c->chr_k * 1024; k++) chr[k] = rand();
        uint32_t crc = crc32_update(0, prg, c->prg_k * 1024);
        crc = crc32_update(crc, chr, c->chr_k * 1024);
        cartdb[i].crc8k = crc32_update(0, prg + c->prg_k * 1024 - 8192, 8192);
        cartdb[i].crc = crc;
        make_header(cartdb[i].hdr, c);
        cartdb[i].name = 0;
    }
    qsort(cartdb, 64, sizeof cartdb[0], cmp_db);

    // ---- every configuration, many power-on states
    for (int i = 0; i < NCFG; i++) {
        const cfg_t *c = &cfgs[i];
        srand(seeds[i]);
        for (int k = 0; k < c->prg_k * 1024; k++) prg[k] = rand();
        for (int k = 0; k < c->chr_k * 1024; k++) chr[k] = rand();
        int f0 = fails;
        long cyc = 0;
        for (int run = 0; run < 12; run++) {
            srand(run * 7919 + i);
            memset(&M, 0, sizeof M);
            M.mapper = c->mapper; M.conflicts = c->conflicts; M.prg = prg; M.chr = chr;
            M.prg_size = c->prg_k * 1024; M.chr_size = c->chr_k * 1024;
            M.mmc6 = c->mapper == 4 && c->sub == 1;
            M.snrom = c->mapper == 1 && c->chr_k == 0 && c->prg_k <= 256;
            M.ram_size = c->battery ? (M.mmc6 ? 1024 : 8192) : (c->mapper == 34 && c->chr_k ? 8192 : 0);
            for (uint32_t k = 0; k < M.ram_size; k++) M.ram[k] = rand();
            mock_power_on();
            bus_cycles = 0;

            cart_t cart;
            int r = cart_identify(&cart);
            CHECK(r == CART_OK, "mapper %d run %d: identify %d", c->mapper, run, r);
            if (r != CART_OK) continue;
            CHECK(cart.mapper == c->mapper && cart.prg_size == (uint32_t)c->prg_k * 1024 && cart.chr_size == (uint32_t)c->chr_k * 1024,
                  "mapper %d: header decoded as %d %u %u", c->mapper, cart.mapper, cart.prg_size, cart.chr_size);
            uint32_t want_save = c->battery ? (M.mmc6 ? 1024 : 8192) : 0;
            CHECK(cart.save_size == want_save && cart.save_ok == (want_save != 0), "mapper %d: save %u ok %d", c->mapper, cart.save_size, cart.save_ok);

            static uint8_t save[SAVE_MAX];
            if (cart.save_size) cart_save_read(&cart, save);
            flen = 0;
            bool good = link_send_cart(tx, &cart, save);
            CHECK(good, "mapper %d run %d: dump CRC mismatch", c->mapper, run);

            // frame layout
            uint32_t len = 16 + M.prg_size + M.chr_size;
            CHECK(flen == 10 + len + cart.save_size + 2, "frame length %u", flen);
            CHECK(!memcmp(frame, "NFCR", 4), "sync");
            uint32_t l = frame[4] | frame[5] << 8 | frame[6] << 16 | (uint32_t)frame[7] << 24;
            uint32_t sl = frame[8] | frame[9] << 8;
            CHECK(l == len && sl == cart.save_size, "lengths %u %u", l, sl);
            CHECK(!memcmp(frame + 10 + 16, prg, M.prg_size), "mapper %d run %d: PRG differs", c->mapper, run);
            CHECK(!memcmp(frame + 10 + 16 + M.prg_size, chr, M.chr_size), "mapper %d run %d: CHR differs", c->mapper, run);
            CHECK(!memcmp(frame + 10 + len, M.ram, cart.save_size), "mapper %d: save in frame differs", c->mapper);
            uint16_t sum = 0;
            for (uint32_t k = 10; k < 10 + len + cart.save_size; k++) sum += frame[k];
            CHECK((frame[flen - 2] | frame[flen - 1] << 8) == sum, "checksum");
            if (run == 0 && c->mapper == 1 && c->battery && c->prg_k == 256) {   // for the console-side co-simulation
                FILE *f = fopen("frame_snrom.bin", "wb"); fwrite(frame, 1, flen, f); fclose(f);
            }

            // save writes mirrored back to the cart, then locked
            if (cart.save_ok) {
                static uint8_t want[8192];
                memcpy(want, M.ram, M.ram_size);
                for (int w = 0; w < 3000; w++) {
                    uint16_t off = rand() % cart.save_size; uint8_t d = rand();
                    CHECK(cart_save_write(&cart, off, d), "mapper %d: write did not stick", c->mapper);
                    want[off] = d;
                    if (rand() % 500 == 0) cart_save_lock(&cart);
                }
                CHECK(!memcmp(want, M.ram, cart.save_size), "mapper %d: cart save differs from game", c->mapper);
                cart_save_lock(&cart);
                uint16_t base = M.mmc6 ? 0x7000 : 0x6000;
                uint8_t before = M.ram[5];
                cpu_write(base + 5, before ^ 0xFF);
                if (c->mapper != 10 && c->mapper != 0)          // MMC4 has no write protect
                    CHECK(M.ram[5] == before, "mapper %d: save RAM writable after lock", c->mapper);
            }
            cyc += bus_cycles;
        }
        printf("%s mapper %3d%s  PRG %3dK CHR %3dK%s%s  (%ld bus cycles per load)\n", fails == f0 ? "ok  " : "FAIL",
               c->mapper, c->sub ? (c->mapper == 4 ? " MMC6" : " sub") : "     ", c->prg_k, c->chr_k,
               c->battery ? " battery" : "        ", c->conflicts ? " conflicts" : "", cyc / 12);
    }
    printf(fails ? "FAILED: %d checks\n" : "PASS: all mappers identified, dumped exactly, saves loaded, mirrored and locked\n", fails);
    return fails != 0;
}
