// Host test: a model cartridge behind the bus.h interface, with each supported
// mapper's registers, bus conflicts, MMC1's ignore-consecutive-writes rule,
// random power-on state, and battery RAM with each mapper's enable/protect bits.
#include <stdlib.h>
#include <string.h>
#include "mock_bus.h"
#include "../firmware/src/bus.h"

mock_t M;
static int last_was_write;
long bus_cycles;

static uint8_t rnd(void) { return (uint8_t)rand(); }

void mock_power_on(void)
{
    for (int i = 0; i < 64; i++) M.r[i] = rnd();
    M.sr = rnd() & 0x1F; M.sn = rand() % 5;
    M.r[R_5117] = 0xFF;                  // MMC5 powers up with the last bank at $E000
    M.latch0 = rand() & 1; M.latch1 = rand() & 1;
    last_was_write = 0;
}
void bus_init(void) {}

static uint32_t prg8(uint32_t bank) { return (bank * 8192) % M.prg_size; }
static uint32_t last8(int n) { return M.prg_size / 8192 - (uint32_t)n; }   // n = 1: last bank

// ---- PRG mapping: returns the ROM offset for a CPU address $8000-$FFFF
static uint32_t prg_map(uint16_t a)
{
    uint32_t off = a & 0x1FFF, w = (a >> 13) & 3, b = 0;   // window 0..3 = $8000,$A000,$C000,$E000
    uint32_t a14 = a & 0x3FFF, a15 = a & 0x7FFF;
    switch (M.mapper) {
    case 0: case 3: case 87: case 184: return a15 % M.prg_size;
    case 1: {
        uint32_t mode = (M.r[R_CTRL] >> 2) & 3, outer = (M.prg_size > 262144) ? ((M.r[R_CHR0] >> 4) & 1) : 0;
        uint32_t p = M.r[R_PRG] & 15, n16 = (M.prg_size > 262144 ? 262144 : M.prg_size) / 16384, bank;
        if (mode < 2) bank = (p & 14) + (w >= 2);
        else if (mode == 2) bank = w < 2 ? 0 : p;
        else bank = w < 2 ? p : n16 - 1;
        bank = (bank % n16) + outer * 16;
        return (bank * 16384 + a14) % M.prg_size;
    }
    case 2: case 30: case 71: case 70: case 152: {
        uint32_t n16 = M.prg_size / 16384;
        uint32_t r = M.mapper == 2 ? M.r[0] : M.mapper == 30 ? (M.r[0] & 31) : M.mapper == 71 ? M.r[0] : (M.r[0] >> 4) & 7;
        return ((w < 2 ? r % n16 : n16 - 1) * 16384 + a14) % M.prg_size;
    }
    case 4: case 118: case 119: case 206: case 64: {
        int pm = (M.mapper == 206) ? 0 : (M.r[R_BS] >> 6) & 1;
        if (w == 3) b = last8(1);
        else if (w == 1) b = M.r[R_R + 7];
        else if ((w == 0) ^ pm) b = M.r[R_R + 6];
        else b = last8(2);
        return prg8(b & 0xFF) + off;
    }
    case 5: b = M.r[R_5114 + w] & 0x7F; if (w == 3) b = M.r[R_5117] & 0x7F; return prg8(b) + off;
    case 7: case 11: case 34: case 66: {
        uint32_t n32 = M.prg_size / 32768, r = M.mapper == 7 ? M.r[0] & 7 : M.mapper == 11 ? M.r[0] & 3
                     : M.mapper == 66 ? (M.r[0] >> 4) & 3 : M.r[0];
        if (M.mapper == 34 && M.chr_size) r = M.r[R_NINA];
        return (r % n32) * 32768 + a15;
    }
    case 9: b = w == 0 ? (M.r[R_PRG] & 15) : last8(4 - (int)w); return prg8(b) + off;
    case 10: case 16: case 159: case 68: {
        uint32_t n16 = M.prg_size / 16384;
        uint32_t r = M.mapper == 10 ? M.r[R_PRG] : M.mapper == 68 ? M.r[R_PRG] & 15 : M.r[R_PRG];
        return ((w < 2 ? r % n16 : n16 - 1) * 16384 + a14);
    }
    case 18: if (w == 3) b = last8(1); else b = M.r[R_R + w]; return prg8(b) + off;
    case 19: case 210: if (w == 3) b = last8(1); else b = M.r[R_R + w] & 0x3F; return prg8(b) + off;
    case 32: case 65: case 33: case 48:
        if (w == 3) b = last8(1); else if (w == 2) b = last8(2); else b = M.r[R_R + w];
        if (M.mapper == 33 || M.mapper == 48) b &= 0x3F;
        if ((M.mapper == 32 && (M.r[R_MODE] & 2)) || (M.mapper == 65 && (M.r[R_MODE] & 0x80))) {
            if (w == 0) b = last8(2); else if (w == 2) b = M.r[R_R];
        }
        return prg8(b) + off;
    case 69: b = w == 3 ? last8(1) : M.r[R_R + 9 + w] & 0x3F; return prg8(b) + off;
    }
    return a15 % M.prg_size;
}

// ---- CHR mapping: ROM offset for a PPU address $0000-$1FFF
static uint32_t chr_map(uint16_t a)
{
    uint32_t k = a >> 10, o1 = a & 0x3FF, b;
    switch (M.mapper) {
    case 0: return a % M.chr_size;
    case 1:
        if (M.r[R_CTRL] & 0x10) return ((a < 0x1000 ? M.r[R_CHR0] : M.r[R_CHR1]) * 4096u + (a & 0xFFF)) % M.chr_size;
        return ((M.r[R_CHR0] & 0x1E) * 4096u + a) % M.chr_size;
    case 3: case 70: case 152: case 87: case 11: case 66: {
        uint32_t r = M.mapper == 3 ? M.r[0] : M.mapper == 11 ? M.r[0] >> 4 : M.mapper == 66 ? M.r[0] & 3
                   : M.mapper == 87 ? M.r[R_CHR0] : M.r[0] & 15;
        return (r * 8192u + a) % M.chr_size;
    }
    case 4: case 118: case 119: case 206: case 64: {
        int inv = (M.mapper == 206) ? 0 : (M.r[R_BS] >> 7) & 1;
        uint32_t kk = inv ? k ^ 4 : k;
        if (kk < 4) b = (M.r[R_R + (kk >> 1)] & 0xFE) + (kk & 1);
        else b = M.r[R_R + 2 + (kk - 4)];
        if (M.mapper == 119 && (b & 0x40)) return 0xFFFFFFFF;   // CHR RAM
        return (b * 1024u + o1) % M.chr_size;
    }
    case 5: b = M.r[R_5120 + k] | ((M.r[R_5130] & 3) << 8); return (b * 1024u + o1) % M.chr_size;
    case 9: case 10: {
        uint32_t r = a < 0x1000 ? M.r[R_C + M.latch0] : M.r[R_C + 2 + M.latch1];
        return (r * 4096u + (a & 0xFFF)) % M.chr_size;
    }
    case 34: return ((a < 0x1000 ? M.r[R_CHR0] : M.r[R_CHR1]) * 4096u + (a & 0xFFF)) % M.chr_size;
    case 184: return ((a < 0x1000 ? (M.r[R_CHR0] & 7) : (M.r[R_CHR0] >> 4) & 7) * 4096u + (a & 0xFFF)) % M.chr_size;
    case 16: case 159: case 18: case 32: case 65: case 69: case 19: case 210:
        b = M.r[R_C + k];
        if (M.mapper == 19 && b >= 0xE0 && !((M.r[R_E800] >> (6 + (k >> 2))) & 1)) return 0xFFFFFFFF;   // CIRAM
        return (b * 1024u + o1) % M.chr_size;
    case 33: case 48:
        if (k < 4) return ((M.r[R_C + (k >> 1)] * 2u + (k & 1)) * 1024u + o1) % M.chr_size;
        return (M.r[R_C + 2 + (k - 4)] * 1024u + o1) % M.chr_size;
    case 68: return (M.r[R_C + (k >> 1)] * 2048u + (a & 0x7FF)) % M.chr_size;
    }
    return a % M.chr_size;
}

// ---- save RAM
static int ram_readable(uint16_t a)
{
    if (!M.ram_size) return 0;
    switch (M.mapper) {
    case 1:  return !(M.r[R_PRG] & 0x10) && !(M.snrom && (M.r[R_CHR0] & 0x10));
    case 4: case 118: case 119:
        if (M.mmc6) { if (a < 0x7000) return 0; return (M.r[R_BS] & 0x20) && ((a & 0x200) ? (M.r[R_PROT] & 0x80) : (M.r[R_PROT] & 0x20)); }
        return (M.r[R_PROT] & 0x80) != 0;
    case 18: return M.r[R_RAMEN] & 1;
    case 68: return (M.r[R_PRG] & 0x10) != 0;
    case 69: return (M.r[R_R + 8] & 0xC0) == 0xC0;
    }
    return 1;
}
static int ram_writable(uint16_t a)
{
    if (!ram_readable(a)) return 0;
    switch (M.mapper) {
    case 4: case 118: case 119:
        if (M.mmc6) return (a & 0x200) ? (M.r[R_PROT] & 0x40) : (M.r[R_PROT] & 0x10);
        return !(M.r[R_PROT] & 0x40);
    case 5: return M.r[R_5102] == 2 && M.r[R_5103] == 1;
    case 18: return (M.r[R_RAMEN] & 3) == 3;
    case 19: return (M.r[R_F800] & 0xF0) == 0x40 && !((M.r[R_F800] >> ((a - 0x6000) >> 11)) & 1);
    }
    return 1;
}
static uint32_t ram_off(uint16_t a) { return M.mmc6 ? (a & 0x3FF) : (a - 0x6000) % M.ram_size; }

uint8_t cpu_read(uint16_t a)
{
    bus_cycles++;
    last_was_write = 0;
    if (a >= 0x8000) return M.prg[prg_map(a)];
    if (a >= 0x6000 && ram_readable(a)) return M.ram[ram_off(a)];
    return (uint8_t)(a >> 8);                     // open bus
}

void cpu_write(uint16_t a, uint8_t d)
{
    bus_cycles++;
    int consecutive = last_was_write;
    last_was_write = 1;
    if (a >= 0x8000 && M.conflicts) d &= M.prg[prg_map(a)];
    if (a >= 0x6000 && a < 0x8000 && ram_writable(a)) M.ram[ram_off(a)] = d;
    switch (M.mapper) {
    case 1:
        if (a < 0x8000 || consecutive) break;
        if (d & 0x80) { M.sr = 0; M.sn = 0; M.r[R_CTRL] |= 0x0C; break; }
        M.sr |= (d & 1) << M.sn;
        if (++M.sn == 5) { M.r[R_CTRL + ((a >> 13) & 3)] = M.sr; M.sr = 0; M.sn = 0; }
        break;
    case 2: case 3: case 7: case 11: case 66: case 30: case 70: case 152:
        if (a >= 0x8000) M.r[0] = d;
        break;
    case 71: if (a >= 0xC000) M.r[0] = d; break;
    case 34:
        if (M.chr_size) { if (a == 0x7FFD) M.r[R_NINA] = d; if (a == 0x7FFE) M.r[R_CHR0] = d; if (a == 0x7FFF) M.r[R_CHR1] = d; }
        else if (a >= 0x8000) M.r[0] = d;
        break;
    case 4: case 118: case 119: case 206: case 64:
        if (a >= 0x8000 && a < 0xA000) {
            if (!(a & 1)) M.r[R_BS] = d;
            else M.r[R_R + (M.r[R_BS] & (M.mapper == 64 ? 15 : 7)) % 8] = d;
        } else if (a >= 0xA000 && a < 0xC000 && (a & 1)) M.r[R_PROT] = d;
        break;
    case 5:
        if (a == 0x5100) M.r[R_5100] = d;
        if (a == 0x5101) M.r[R_5101] = d;
        if (a == 0x5102) M.r[R_5102] = d;
        if (a == 0x5103) M.r[R_5103] = d;
        if (a >= 0x5114 && a <= 0x5117) M.r[R_5114 + (a - 0x5114)] = d;
        if (a >= 0x5120 && a <= 0x5127) M.r[R_5120 + (a - 0x5120)] = d;
        if (a == 0x5130) M.r[R_5130] = d;
        break;
    case 9: case 10:
        if ((a & 0xF000) == 0xA000) M.r[R_PRG] = d;
        if ((a & 0xF000) == 0xB000) M.r[R_C] = d;          // $0000, latch FD
        if ((a & 0xF000) == 0xC000) M.r[R_C + 1] = d;      // $0000, latch FE
        if ((a & 0xF000) == 0xD000) M.r[R_C + 2] = d;
        if ((a & 0xF000) == 0xE000) M.r[R_C + 3] = d;
        break;
    case 16: case 159:
        if ((M.mapper == 16 && a >= 0x6000) || a >= 0x8000) {
            int r = a & 15;
            if (r < 8) M.r[R_C + r] = d; else if (r == 8) M.r[R_PRG] = d;
        }
        break;
    case 18:
        if (a >= 0x8000 && a <= 0x8003) { int i = (a & 2) >> 1; M.r[R_R + i] = (a & 1) ? (M.r[R_R + i] & 15) | (d & 15) << 4 : (M.r[R_R + i] & 0xF0) | (d & 15); }
        if (a == 0x9000 || a == 0x9001) M.r[R_R + 2] = (a & 1) ? (M.r[R_R + 2] & 15) | (d & 15) << 4 : (M.r[R_R + 2] & 0xF0) | (d & 15);
        if (a == 0x9002) M.r[R_RAMEN] = d;
        if (a >= 0xA000 && a <= 0xDFFF) {
            int i = ((a - 0xA000) >> 12) * 2 + ((a >> 1) & 1);
            M.r[R_C + i] = (a & 1) ? (M.r[R_C + i] & 15) | (d & 15) << 4 : (M.r[R_C + i] & 0xF0) | (d & 15);
        }
        break;
    case 19: case 210:
        if (a >= 0x8000 && a < 0xC000) M.r[R_C + ((a - 0x8000) >> 11)] = d;
        if ((a & 0xF800) == 0xE000) M.r[R_R] = d;
        if ((a & 0xF800) == 0xE800) { M.r[R_R + 1] = d; M.r[R_E800] = d; }
        if ((a & 0xF800) == 0xF000) M.r[R_R + 2] = d;
        if ((a & 0xF800) == 0xF800) M.r[R_F800] = d;
        break;
    case 32:
        if ((a & 0xF000) == 0x8000) M.r[R_R] = d;
        if ((a & 0xF000) == 0x9000) M.r[R_MODE] = d;
        if ((a & 0xF000) == 0xA000) M.r[R_R + 1] = d;
        if ((a & 0xF000) == 0xB000) M.r[R_C + (a & 7)] = d;
        break;
    case 65:
        if (a == 0x8000) M.r[R_R] = d;
        if (a == 0x9000) M.r[R_MODE] = d;
        if (a == 0xA000) M.r[R_R + 1] = d;
        if (a >= 0xB000 && a <= 0xB007) M.r[R_C + (a & 7)] = d;
        break;
    case 33: case 48:
        if (a >= 0x8000 && a <= 0x8003) { if ((a & 3) < 2) M.r[R_R + (a & 3)] = d; else M.r[R_C + (a & 3) - 2] = d; }
        if (a >= 0xA000 && a <= 0xA003) M.r[R_C + 2 + (a & 3)] = d;
        break;
    case 68:
        if (a >= 0x8000 && a < 0xC000) M.r[R_C + ((a - 0x8000) >> 12)] = d;
        if (a >= 0xF000) M.r[R_PRG] = d;
        break;
    case 69:
        if ((a & 0xE000) == 0x8000) M.r[R_CMD] = d & 15;
        if ((a & 0xE000) == 0xA000) { if (M.r[R_CMD] < 8) M.r[R_C + M.r[R_CMD]] = d; else if (M.r[R_CMD] < 12) M.r[R_R + M.r[R_CMD]] = d; }
        break;
    case 87: if (a >= 0x6000 && a < 0x8000) M.r[R_CHR0] = ((d & 1) << 1) | ((d >> 1) & 1); break;
    case 184: if (a >= 0x6000 && a < 0x8000) M.r[R_CHR0] = d; break;
    }
}

uint8_t ppu_read(uint16_t a)
{
    bus_cycles++;
    a &= 0x3FFF;
    if (a >= 0x2000 || !M.chr_size) return 0xEE;
    uint32_t o = chr_map(a);
    uint8_t v = o == 0xFFFFFFFF ? 0xEE : M.chr[o];
    if (M.mapper == 9 || M.mapper == 10) {           // MMC2/4 latches
        if (a == 0x0FD8) M.latch0 = 0; else if (a == 0x0FE8) M.latch0 = 1;
        else if (a >= 0x1FD8 && a <= 0x1FDF) M.latch1 = 0; else if (a >= 0x1FE8 && a <= 0x1FEF) M.latch1 = 1;
    }
    return v;
}
