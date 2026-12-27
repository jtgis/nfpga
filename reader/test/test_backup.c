// Host test of the save backups (firmware/src/backup.c) against a RAM model of the Pico's flash
// (erase sets a sector to FF, programming can only clear bits).
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../firmware/src/backup.h"
#include "../firmware/src/cart.h"

static uint8_t fl[BACKUP_BYTES];
static int erases, fails;
void hal_flash_read(uint32_t off, void *buf, uint32_t n) { memcpy(buf, fl + off, n); }
void hal_flash_erase(uint32_t off, uint32_t n) { if (off % 4096 || n % 4096) { fails++; printf("FAIL erase not on sectors\n"); } memset(fl + off, 0xFF, n); erases++; }
void hal_flash_program(uint32_t off, const void *buf, uint32_t n)
{
    if (off % 256 || n % 256) { fails++; printf("FAIL program not on pages\n"); }
    for (uint32_t i = 0; i < n; i++) fl[off + i] &= ((const uint8_t *)buf)[i];
}
#define CHECK(c, msg) do { if (!(c)) { fails++; printf("FAIL %s\n", msg); } } while (0)

int main(void)
{
    static uint8_t a[8192], b[8192], out[8192];
    backup_hdr h;
    srand(3);
    for (int i = 0; i < BACKUP_BYTES; i++) fl[i] = rand();            // flash as found: garbage
    for (int i = 0; i < 8192; i++) { a[i] = rand(); b[i] = rand(); }
    for (int i = 0; i < BACKUP_SLOTS; i++) CHECK(!backup_get(i, &h, NULL), "garbage slot read as a backup");
    int s1 = backup_store(0x1111, "Game One", a, 8192);
    CHECK(s1 >= 0 && backup_get(s1, &h, out) && !memcmp(out, a, 8192) && h.cart_id == 0x1111 && !strcmp(h.name, "Game One"), "store and read back");
    CHECK(backup_store(0x1111, "Game One", a, 8192) == -1, "same save stored twice");
    int e = erases;
    CHECK(backup_store(0x1111, "Game One", a, 8192) == -1 && erases == e, "unchanged save touched the flash");
    int s2 = backup_store(0x1111, "Game One", b, 8192);
    CHECK(s2 >= 0 && s2 != s1 && backup_get(s1, &h, out) && !memcmp(out, a, 8192), "new save overwrote the previous backup");
    int s3 = backup_store(0x2222, "MMC6 game", a, 1024);
    CHECK(s3 >= 0 && backup_get(s3, &h, out) && h.size == 1024 && !memcmp(out, a, 1024), "1 KB save");
    // going back to an older save is a change too
    CHECK(backup_store(0x1111, "Game One", a, 8192) >= 0, "older content not stored again");
    // fill well past 16 slots: the oldest go first, the newest 16 are all readable
    for (int k = 0; k < 40; k++) { a[0] = (uint8_t)k; a[1] = 0x77; CHECK(backup_store(0x3000 + k, "fill", a, 8192) >= 0, "fill"); }
    int seen[40] = { 0 }, n = 0;
    for (int i = 0; i < BACKUP_SLOTS; i++) if (backup_get(i, &h, out)) { n++; if (h.cart_id >= 0x3000 && h.cart_id < 0x3028 && out[0] == h.cart_id - 0x3000) seen[h.cart_id - 0x3000] = 1; }
    int newest16 = 1; for (int k = 24; k < 40; k++) newest16 &= seen[k];
    CHECK(n == BACKUP_SLOTS && newest16, "rotation keeps the newest 16");
    // a write cut off before the header leaves an empty slot, not a wrong backup
    memset(fl + 5 * BACKUP_SLOT_SIZE, 0xFF, 4096);
    CHECK(!backup_get(5, &h, NULL), "slot without header read as a backup");
    fl[7 * BACKUP_SLOT_SIZE + 4096 + 100] ^= 1;
    CHECK(!backup_get(7, &h, NULL), "damaged data not detected");
    CHECK(backup_store(0x4444, "after damage", b, 8192) == 5 || backup_store(0x4445, "x", b, 8192) >= 0, "store after damage");
    printf(fails ? "FAILED: %d\n" : "PASS: save backups store, skip unchanged saves, rotate, and reject damaged slots\n", fails);
    return fails != 0;
}
