// nfpga cart reader: identify, dump and save handling.
//
// Identify: the CRC32 of 8 KB of PRG seen at $8000 and at $E000 is looked up in
// the cart database, whose fingerprint is the CRC32 of the last 8 KB of PRG (the
// same as the sanni cart reader). If neither matches as the cart powered up, the
// last bank is selected on the boards that switch all of $8000-$FFFF and it is
// tried again. The database gives the NES 2.0 header (mapper, sizes, battery).
//
// Dump: per mapper, every PRG bank through the CPU bus and every CHR bank through
// the PPU bus, streamed out as they are read.
//
// Save: battery save RAM at $6000 (MMC6: $7000), unlocked the way each mapper
// needs, written byte by byte and read back, and locked again when idle.
#include <string.h>
#include "bus.h"
#include "cart.h"
#include "cartdb.h"

// ---------------------------------------------------------------- CRC32
static uint32_t crc_tab[256];
uint32_t crc32_update(uint32_t crc, const uint8_t *p, uint32_t n)
{
    if (!crc_tab[1])
        for (uint32_t i = 0; i < 256; i++) {
            uint32_t c = i;
            for (int k = 0; k < 8; k++) c = (c & 1) ? 0xEDB88320u ^ (c >> 1) : c >> 1;
            crc_tab[i] = c;
        }
    crc = ~crc;
    while (n--) crc = crc_tab[(crc ^ *p++) & 0xFF] ^ (crc >> 8);
    return ~crc;
}

#define CRC_ALL_FF 0xB4293435u      // 8 KB of $FF: nothing there

static uint32_t crc8k_at(uint16_t base)
{
    uint8_t buf[256];
    uint32_t crc = 0;
    for (uint32_t i = 0; i < 8192; i += 256) {
        for (int j = 0; j < 256; j++) buf[j] = cpu_read(base + i + j);
        crc = crc32_update(crc, buf, 256);
    }
    return crc;
}

// ---------------------------------------------------------------- database
static int db_find(uint32_t crc8k, int *last)
{
    int lo = 0, hi = (int)cartdb_count - 1, hit = -1;
    if (crc8k == CRC_ALL_FF) return -1;
    while (lo <= hi) {                          // first entry with this fingerprint
        int mid = (lo + hi) / 2;
        if (cartdb[mid].crc8k < crc8k) lo = mid + 1;
        else { if (cartdb[mid].crc8k == crc8k) hit = mid; hi = mid - 1; }
    }
    if (hit >= 0 && last) {
        *last = hit;
        while (*last + 1 < (int)cartdb_count && cartdb[*last + 1].crc8k == crc8k) (*last)++;
    }
    return hit;
}

// ---------------------------------------------------------------- mapper helpers
// MMC1 ignores a write on the cycle right after a write, so every write follows a read
static void mmc1_reset(void) { cpu_read(0x8000); cpu_write(0x8000, 0x80); cpu_read(0x8000); }
static void mmc1_w(uint16_t a, uint8_t v)
{
    for (int i = 0; i < 5; i++) { cpu_read(0x8000); cpu_write(a, (v >> i) & 1); }   // five serial writes, LSB first
}

// Boards with bus conflicts: the ROM drives the bus too, so write a value at an
// address where the ROM holds that same value.
static uint16_t ct_addr[256];
static uint16_t ct_lo, ct_hi;
static int      ct_valid;
static void conflict_table(uint16_t lo, uint16_t hi)
{
    if (ct_valid && ct_lo == lo && ct_hi == hi) return;
    for (int v = 0; v < 256; v++) ct_addr[v] = 0;
    for (uint32_t a = lo; a <= hi; a++) {
        uint8_t v = cpu_read((uint16_t)a);
        if (!ct_addr[v]) ct_addr[v] = (uint16_t)a;
    }
    ct_lo = lo; ct_hi = hi; ct_valid = 1;
}
static void write_fixed(uint8_t v, uint16_t lo, uint16_t hi)     // ROM in lo..hi never changes
{
    conflict_table(lo, hi);
    cpu_write(ct_addr[v] ? ct_addr[v] : lo, v);
}
static void write_search(uint8_t v)          // whole $8000-$FFFF switches: search what is there now
{
    for (uint32_t a = 0x8000; a <= 0xFFFF; a++)
        if (cpu_read((uint16_t)a) == v) { cpu_write((uint16_t)a, v); return; }
    cpu_write(0x8000, v);
}

// The database fingerprint is the last 8 KB of PRG. Most mappers fix the last bank
// at $E000; those that switch all 32 KB power up in any bank. If the cart is not
// recognised as it powered up, select the last bank everywhere and look again
// ($FF selects the last bank on every board; written where the ROM holds $FF, so
// boards with bus conflicts see it too).
static void normalise(void)
{
    cpu_write(0x5117, 0xFF);                                // MMC5: last bank at $E000
    mmc1_reset();                                           // MMC1: shift register empty, PRG mode 3
    mmc1_w(0xA000, 0x10); mmc1_w(0xC000, 0x10);             // MMC1 SUROM: upper 256 KB
    cpu_write(0x7FFD, 0xFF);                                // NINA-001
    write_search(0xFF);                                     // AxROM, BNROM, GxROM, Color Dreams (and an MMC1 reset)
}

// ---------------------------------------------------------------- dumping
typedef struct {
    emit_fn  emit;
    void    *ctx;
    uint32_t crc;            // CRC32 of PRG+CHR
    uint32_t crc_h;          // CRC32 of header+PRG+CHR
} dump_t;

static void out(dump_t *d, const uint8_t *p, uint32_t n)
{
    d->crc = crc32_update(d->crc, p, n);
    d->crc_h = crc32_update(d->crc_h, p, n);
    d->emit(p, n, d->ctx);
}
static void prg(dump_t *d, uint16_t base, uint32_t len)
{
    uint8_t buf[256];
    for (uint32_t i = 0; i < len; i += 256) {
        for (int j = 0; j < 256; j++) buf[j] = cpu_read(base + i + j);
        out(d, buf, 256);
    }
}
static void chr(dump_t *d, uint16_t base, uint32_t len)
{
    uint8_t buf[256];
    for (uint32_t i = 0; i < len; i += 256) {
        for (int j = 0; j < 256; j++) buf[j] = ppu_read(base + i + j);
        out(d, buf, 256);
    }
}

static void dump_mapper(const cart_t *c, dump_t *d)
{
    uint32_t p8 = c->prg_size / 8192, p16 = c->prg_size / 16384, p32 = c->prg_size / 32768;
    uint32_t c1 = c->chr_size / 1024, c2 = c->chr_size / 2048, c4 = c->chr_size / 4096, c8 = c->chr_size / 8192;
    ct_valid = 0;
    switch (c->mapper) {
    case 0:                                                  // NROM
        prg(d, c->prg_size > 16384 ? 0x8000 : 0xC000, c->prg_size);
        chr(d, 0, c->chr_size);
        break;
    case 1:                                                  // MMC1
        mmc1_reset();
        mmc1_w(0x8000, 0x1E);                                // CHR 4 KB mode, PRG mode 3
        for (uint32_t b = 0; b < p16; b++) {
            uint8_t outer = (uint8_t)((b >> 4) << 4);        // SUROM: 256 KB half from CHR bit 4
            mmc1_w(0xA000, outer); mmc1_w(0xC000, outer);
            mmc1_w(0xE000, (uint8_t)(b & 15));
            prg(d, 0x8000, 16384);
        }
        for (uint32_t b = 0; b < c4; b++) { mmc1_w(0xA000, (uint8_t)b); chr(d, 0, 4096); }
        break;
    case 2:                                                  // UxROM
        for (uint32_t b = 0; b < p16; b++) { write_fixed((uint8_t)b, 0xC000, 0xFFFF); prg(d, 0x8000, 16384); }
        break;
    case 3:                                                  // CNROM
        prg(d, c->prg_size > 16384 ? 0x8000 : 0xC000, c->prg_size);
        for (uint32_t b = 0; b < c8; b++) { write_fixed((uint8_t)b, 0x8000, 0xFFFF); chr(d, 0, 8192); }
        break;
    case 4: case 118: case 119: case 206: case 64:           // MMC3, TxSROM, TQROM, Namcot 108, RAMBO-1
        for (uint32_t b = 0; b < p8; b++) { cpu_write(0x8000, 6); cpu_write(0x8001, (uint8_t)b); prg(d, 0x8000, 8192); }
        for (uint32_t b = 0; b < c1; b++) { cpu_write(0x8000, 2); cpu_write(0x8001, (uint8_t)b); chr(d, 0x1000, 1024); }
        break;
    case 5:                                                  // MMC5
        cpu_write(0x5100, 3); cpu_write(0x5101, 3);
        for (uint32_t b = 0; b < p8; b++) { cpu_write(0x5117, (uint8_t)(0x80 | b)); prg(d, 0xE000, 8192); }
        for (uint32_t b = 0; b < c1; b++) {
            cpu_write(0x5130, (uint8_t)((b >> 8) & 3)); cpu_write(0x5120, (uint8_t)b);
            chr(d, 0, 1024);
        }
        break;
    case 7:                                                  // AxROM
        for (uint32_t b = 0; b < p32; b++) { write_search((uint8_t)b); prg(d, 0x8000, 32768); }
        break;
    case 9:                                                  // MMC2
        for (uint32_t b = 0; b < p8; b++) { cpu_write(0xA000, (uint8_t)b); prg(d, 0x8000, 8192); }
        for (uint32_t b = 0; b < c4; b++) { cpu_write(0xB000, (uint8_t)b); cpu_write(0xC000, (uint8_t)b); chr(d, 0, 4096); }
        break;
    case 10:                                                 // MMC4
        for (uint32_t b = 0; b < p16; b++) { cpu_write(0xA000, (uint8_t)b); prg(d, 0x8000, 16384); }
        for (uint32_t b = 0; b < c4; b++) { cpu_write(0xB000, (uint8_t)b); cpu_write(0xC000, (uint8_t)b); chr(d, 0, 4096); }
        break;
    case 11:                                                 // Color Dreams
        for (uint32_t b = 0; b < p32; b++) { write_search((uint8_t)b); prg(d, 0x8000, 32768); }
        for (uint32_t b = 0; b < c8; b++) { write_search((uint8_t)(b << 4)); chr(d, 0, 8192); }
        break;
    case 19:                                                 // Namco 163
        for (uint32_t b = 0; b < p8; b++) { cpu_write(0xE000, (uint8_t)(b & 0x3F)); prg(d, 0x8000, 8192); }
        cpu_write(0xE800, 0xC0);                             // pattern tables always from CHR ROM
        for (uint32_t b = 0; b < c1; b++) { cpu_write(0x8000, (uint8_t)b); chr(d, 0, 1024); }
        break;
    case 34:
        if (c->chr_size == 0) {                              // BNROM
            for (uint32_t b = 0; b < p32; b++) { write_search((uint8_t)b); prg(d, 0x8000, 32768); }
        } else {                                             // NINA-001
            for (uint32_t b = 0; b < p32; b++) { cpu_write(0x7FFD, (uint8_t)b); prg(d, 0x8000, 32768); }
            for (uint32_t b = 0; b < c4; b++) { cpu_write(0x7FFE, (uint8_t)b); chr(d, 0, 4096); }
        }
        break;
    case 66:                                                 // GxROM
        for (uint32_t b = 0; b < p32; b++) { write_search((uint8_t)(b << 4)); prg(d, 0x8000, 32768); }
        for (uint32_t b = 0; b < c8; b++) { write_search((uint8_t)b); chr(d, 0, 8192); }
        break;
    case 69:                                                 // Sunsoft FME-7 / 5B
        for (uint32_t b = 0; b < p8; b++) { cpu_write(0x8000, 9); cpu_write(0xA000, (uint8_t)b); prg(d, 0x8000, 8192); }
        for (uint32_t b = 0; b < c1; b++) { cpu_write(0x8000, 0); cpu_write(0xA000, (uint8_t)b); chr(d, 0, 1024); }
        break;
    case 71:                                                 // Camerica
        for (uint32_t b = 0; b < p16; b++) { cpu_write(0xC000, (uint8_t)b); prg(d, 0x8000, 16384); }
        break;
    case 16: case 159:                                       // Bandai FCG / LZ93D50 (registers at $6000 or $8000)
        for (uint32_t b = 0; b < p16; b++) { cpu_write(0x6008, (uint8_t)b); cpu_write(0x8008, (uint8_t)b); prg(d, 0x8000, 16384); }
        for (uint32_t b = 0; b < c1; b++) { cpu_write(0x6000, (uint8_t)b); cpu_write(0x8000, (uint8_t)b); chr(d, 0, 1024); }
        break;
    case 18:                                                 // Jaleco SS88006
        for (uint32_t b = 0; b < p8; b++) { cpu_write(0x8000, (uint8_t)(b & 15)); cpu_write(0x8001, (uint8_t)(b >> 4)); prg(d, 0x8000, 8192); }
        for (uint32_t b = 0; b < c1; b++) { cpu_write(0xA000, (uint8_t)(b & 15)); cpu_write(0xA001, (uint8_t)(b >> 4)); chr(d, 0, 1024); }
        break;
    case 30:                                                 // UNROM 512
        for (uint32_t b = 0; b < p16; b++) { write_fixed((uint8_t)b, 0xC000, 0xFFFF); prg(d, 0x8000, 16384); }
        break;
    case 32:                                                 // Irem G-101
        cpu_write(0x9000, 0);
        for (uint32_t b = 0; b < p8; b++) { cpu_write(0x8000, (uint8_t)b); prg(d, 0x8000, 8192); }
        for (uint32_t b = 0; b < c1; b++) { cpu_write(0xB000, (uint8_t)b); chr(d, 0, 1024); }
        break;
    case 33: case 48:                                        // Taito TC0190 / TC0690
        for (uint32_t b = 0; b < p8; b++) { cpu_write(0x8000, (uint8_t)b); prg(d, 0x8000, 8192); }
        for (uint32_t b = 0; b < c2; b++) { cpu_write(0x8002, (uint8_t)b); chr(d, 0, 2048); }
        break;
    case 65:                                                 // Irem H3001
        cpu_write(0x9000, 0);
        for (uint32_t b = 0; b < p8; b++) { cpu_write(0x8000, (uint8_t)b); prg(d, 0x8000, 8192); }
        for (uint32_t b = 0; b < c1; b++) { cpu_write(0xB000, (uint8_t)b); chr(d, 0, 1024); }
        break;
    case 68:                                                 // Sunsoft-4
        for (uint32_t b = 0; b < p16; b++) { cpu_write(0xF000, (uint8_t)b); prg(d, 0x8000, 16384); }
        for (uint32_t b = 0; b < c2; b++) { cpu_write(0x8000, (uint8_t)b); chr(d, 0, 2048); }
        break;
    case 70: case 152:                                       // Bandai 74161 boards
        for (uint32_t b = 0; b < p16; b++) { write_fixed((uint8_t)(b << 4), 0xC000, 0xFFFF); prg(d, 0x8000, 16384); }
        for (uint32_t b = 0; b < c8; b++) { write_fixed((uint8_t)b, 0xC000, 0xFFFF); chr(d, 0, 8192); }
        break;
    case 87:                                                 // Jaleco JF-xx (CHR bank bits swapped)
        prg(d, c->prg_size > 16384 ? 0x8000 : 0xC000, c->prg_size);
        for (uint32_t b = 0; b < c8; b++) { cpu_write(0x6000, (uint8_t)(((b & 1) << 1) | ((b >> 1) & 1))); chr(d, 0, 8192); }
        break;
    case 184:                                                // Sunsoft-1
        prg(d, c->prg_size > 16384 ? 0x8000 : 0xC000, c->prg_size);
        for (uint32_t b = 0; b < c4; b++) { cpu_write(0x6000, (uint8_t)b); chr(d, 0, 4096); }
        break;
    case 210:                                                // Namco 175 / 340
        for (uint32_t b = 0; b < p8; b++) { cpu_write(0xE000, (uint8_t)(b & 0x3F)); prg(d, 0x8000, 8192); }
        for (uint32_t b = 0; b < c1; b++) { cpu_write(0x8000, (uint8_t)b); chr(d, 0, 1024); }
        break;
    }
}

static const int supported[] = { 0, 1, 2, 3, 4, 5, 7, 9, 10, 11, 16, 18, 19, 30, 32, 33, 34, 48, 64, 65, 66,
                                 68, 69, 70, 71, 87, 118, 119, 152, 159, 184, 206, 210 };
bool cart_mapper_supported(int m)
{
    for (unsigned i = 0; i < sizeof supported / sizeof supported[0]; i++) if (supported[i] == m) return true;
    return false;
}

// ---------------------------------------------------------------- save RAM
static bool is_mmc6(const cart_t *c) { return c->mapper == 4 && c->submapper == 1; }
static uint16_t save_addr(const cart_t *c, uint16_t off) { return (uint16_t)((is_mmc6(c) ? 0x7000 : 0x6000) + off); }
static bool save_mapper(int m)
{
    return m == 0 || m == 1 || m == 4 || m == 5 || m == 10 || m == 18 || m == 19 || m == 68 || m == 69 || m == 118 || m == 119;
}

static bool unlocked;
static void save_unlock(const cart_t *c)
{
    if (unlocked) return;
    switch (c->mapper) {
    case 1:  mmc1_reset(); mmc1_w(0xA000, 0); mmc1_w(0xC000, 0); mmc1_w(0xE000, 0x00); break;   // SNROM: CHR A16 low; WRAM on
    case 4: case 118: case 119:
        if (is_mmc6(c)) { cpu_write(0x8000, 0x26); cpu_write(0xA001, 0xF0); }
        else cpu_write(0xA001, 0x80);
        break;
    case 5:  cpu_write(0x5102, 2); cpu_write(0x5103, 1); cpu_write(0x5113, 0); break;
    case 18: cpu_write(0x9002, 0x03); break;
    case 19: cpu_write(0xF800, 0x40); break;
    case 68: cpu_write(0xF000, 0x10); break;
    case 69: cpu_write(0x8000, 8); cpu_write(0xA000, 0xC0); break;
    }
    unlocked = true;
}
void cart_save_lock(const cart_t *c)
{
    switch (c->mapper) {
    case 1:  mmc1_reset(); mmc1_w(0xE000, 0x10); break;
    case 4: case 118: case 119:
        cpu_write(0xA001, 0x00);
        if (is_mmc6(c)) cpu_write(0x8000, 0x06);
        break;
    case 5:  cpu_write(0x5102, 0); cpu_write(0x5103, 0); break;
    case 18: cpu_write(0x9002, 0x00); break;
    case 19: cpu_write(0xF800, 0x00); break;
    case 68: cpu_write(0xF000, 0x00); break;
    case 69: cpu_write(0x8000, 8); cpu_write(0xA000, 0x00); break;
    }
    unlocked = false;
}
void cart_save_read(const cart_t *c, uint8_t *buf)
{
    save_unlock(c);
    for (uint32_t i = 0; i < c->save_size; i++) buf[i] = cpu_read(save_addr(c, (uint16_t)i));
    cart_save_lock(c);
}
bool cart_save_write(const cart_t *c, uint16_t off, uint8_t v)
{
    if (!c->save_ok || off >= c->save_size) return false;
    save_unlock(c);
    for (int tries = 0; tries < 3; tries++) {
        cpu_write(save_addr(c, off), v);
        if (cpu_read(save_addr(c, off)) == v) return true;
    }
    return false;
}

// ---------------------------------------------------------------- identify / dump
static uint32_t nes2_size(uint8_t lsb, uint8_t msb, uint32_t unit)
{
    if (msb == 0xF) return (1u << (lsb >> 2)) * ((lsb & 3) * 2 + 1);
    return ((uint32_t)msb << 8 | lsb) * unit;
}

int cart_identify(cart_t *c)
{
    memset(c, 0, sizeof *c);
    unlocked = false;
    uint32_t a = crc8k_at(0x8000), b = crc8k_at(0xE000);
    if (a == CRC_ALL_FF && b == CRC_ALL_FF) return CART_EMPTY;
    int last = -1, i = db_find(a, &last);
    if (i < 0) i = db_find(b, &last);
    if (i < 0) {
        normalise();
        a = crc8k_at(0x8000); b = crc8k_at(0xE000);
        i = db_find(a, &last);
        if (i < 0) i = db_find(b, &last);
    }
    if (i < 0) return CART_UNKNOWN;
    const uint8_t *h = cartdb[i].hdr;
    memcpy(c->hdr, h, 16);
    c->db_first = i; c->db_last = last; c->id = cartdb[i].crc8k;
    c->name = &cartdb_names[cartdb[i].name];
    c->mapper = (h[6] >> 4) | (h[7] & 0xF0) | ((h[8] & 0x0F) << 8);
    c->submapper = h[8] >> 4;
    c->prg_size = nes2_size(h[4], h[9] & 0x0F, 16384);
    c->chr_size = nes2_size(h[5], h[9] >> 4, 8192);
    c->battery = (h[6] & 2) != 0;
    if (c->battery) {
        c->save_size = (h[10] >> 4) ? 64u << (h[10] >> 4) : 8192;
        if (is_mmc6(c)) c->save_size = 1024;
        // Larger saves (SOROM, SXROM, some MMC5) are kept by the cart but not loaded or mirrored
        c->save_ok = save_mapper(c->mapper) && c->save_size <= SAVE_MAX;
        if (!c->save_ok) c->save_size = 0;
    }
    if (!cart_mapper_supported(c->mapper)) return CART_UNSUPPORTED;
    return CART_OK;
}

bool cart_dump(const cart_t *c, emit_fn emit, void *ctx)
{
    dump_t d = { emit, ctx, 0, crc32_update(0, c->hdr, 16) };
    dump_mapper(c, &d);
    unlocked = false;
    for (int i = c->db_first; i <= c->db_last; i++)
        if (cartdb[i].crc == d.crc || cartdb[i].crc == d.crc_h) return true;
    return false;
}
