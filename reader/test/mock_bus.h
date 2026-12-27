#pragma once
#include <stdint.h>

enum { R_CTRL = 1, R_CHR0 = 2, R_CHR1 = 3, R_PRG = 4,   // MMC1 order: $8000 $A000 $C000 $E000
       R_BS = 7, R_PROT = 8, R_R = 10,   // R_R..R_R+11
       R_C = 24, R_5100 = 32, R_5101, R_5102, R_5103, R_5114, R_5115, R_5116, R_5117, R_5120,
       R_5130 = 49, R_NINA, R_RAMEN, R_E800, R_F800, R_MODE, R_CMD };

typedef struct {
    int      mapper, conflicts, mmc6, snrom;
    uint8_t *prg, *chr;
    uint32_t prg_size, chr_size, ram_size;
    uint8_t  ram[8192];
    uint32_t r[64];
    uint32_t sr, sn;
    int      latch0, latch1;
} mock_t;

extern mock_t M;
extern long bus_cycles;
void mock_power_on(void);
