// nfpga cart reader: the cartridge bus on the reader board.
//
//   GP2  SCK   -> 74HCT595 SRCLK (U1-U4)      GP3  MOSI -> U1 SER      GP5 -> RCLK (latch)
//      U1 CPU A0-7, U2 CPU A8-14, U3 PPU A0-7, U4 PPU A8-13 (PPU /A13 from a 74HCT04)
//   GP6-13 D0-7 <-> 74LVC4245A (CPU D0-7, both ways) and 74LVC245 (PPU D0-7, read only)
//   GP14 CPU data /OE   GP15 CPU data DIR (1 = cart to Pico)   GP16 PPU data /OE
//   GP17 R/W  GP18 M2  GP19 /ROMSEL  GP20 PPU /RD   (to the slots through a 74HCT245)
#include "pico/stdlib.h"
#include "hardware/spi.h"
#include "hardware/gpio.h"
#include "hardware/clocks.h"
#include "bus.h"

#define SR_SCK  2
#define SR_MOSI 3
#define SR_LAT  5
#define D0      6
#define CPU_OE  14
#define CPU_DIR 15
#define PPU_OE  16
#define RW      17
#define M2      18
#define ROMSEL  19
#define PPU_RD  20
#define DMASK   (0xFFu << D0)

static uint16_t cur_cpu = 0xFFFF, cur_ppu = 0xFFFF;

static uint32_t cyc_per_us = 125;
static inline void wait_ns(uint32_t ns) { busy_wait_at_least_cycles((ns * cyc_per_us + 999u) / 1000u); }

static void set_addr(uint16_t cpu, uint16_t ppu)
{
    cpu &= 0x7FFF; ppu &= 0x3FFF;
    if (cpu == cur_cpu && ppu == cur_ppu) return;
    uint8_t b[4] = { (uint8_t)(ppu >> 8), (uint8_t)ppu, (uint8_t)(cpu >> 8), (uint8_t)cpu };
    spi_write_blocking(spi0, b, 4);
    gpio_put(SR_LAT, 1); wait_ns(30); gpio_put(SR_LAT, 0);
    cur_cpu = cpu; cur_ppu = ppu;
}

void bus_init(void)
{
    cyc_per_us = (clock_get_hz(clk_sys) + 999999u) / 1000000u;
    spi_init(spi0, 16 * 1000 * 1000);
    gpio_set_function(SR_SCK, GPIO_FUNC_SPI);
    gpio_set_function(SR_MOSI, GPIO_FUNC_SPI);
    const uint outs[] = { SR_LAT, CPU_OE, CPU_DIR, PPU_OE, RW, M2, ROMSEL, PPU_RD };
    const bool init[] = { 0, 1, 1, 1, 1, 0, 1, 1 };
    for (unsigned i = 0; i < sizeof outs / sizeof outs[0]; i++) {
        gpio_init(outs[i]); gpio_put(outs[i], init[i]); gpio_set_dir(outs[i], GPIO_OUT);
    }
    gpio_init_mask(DMASK);
    gpio_set_dir_in_masked(DMASK);
    gpio_put(CPU_OE, 0);                 // idle: CPU data buffer on, cart -> Pico
    set_addr(0, 0);
}

uint8_t cpu_read(uint16_t a)
{
    set_addr(a, cur_ppu);
    gpio_put(M2, 1);
    if (a & 0x8000) gpio_put(ROMSEL, 0);
    wait_ns(500);                        // old mask ROMs and a 20 cm harness: be generous
    uint8_t d = (uint8_t)(gpio_get_all() >> D0);
    gpio_put(ROMSEL, 1);
    gpio_put(M2, 0);
    wait_ns(100);
    return d;
}

void cpu_write(uint16_t a, uint8_t d)
{
    set_addr(a, cur_ppu);
    gpio_put(CPU_OE, 1);
    gpio_put(CPU_DIR, 0);                // Pico -> cart
    gpio_put_masked(DMASK, (uint32_t)d << D0);
    gpio_set_dir_out_masked(DMASK);
    gpio_put(CPU_OE, 0);
    gpio_put(RW, 0);
    wait_ns(50);
    gpio_put(M2, 1);
    if (a & 0x8000) gpio_put(ROMSEL, 0);
    wait_ns(300);
    gpio_put(ROMSEL, 1);
    gpio_put(M2, 0);
    wait_ns(30);
    gpio_put(RW, 1);
    gpio_put(CPU_OE, 1);
    gpio_set_dir_in_masked(DMASK);
    gpio_put(CPU_DIR, 1);
    gpio_put(CPU_OE, 0);
    wait_ns(100);
}

uint8_t ppu_read(uint16_t a)
{
    gpio_put(CPU_OE, 1);                 // only one buffer on the Pico's data pins
    set_addr(cur_cpu, a);
    gpio_put(PPU_OE, 0);
    gpio_put(PPU_RD, 0);
    wait_ns(450);
    uint8_t d = (uint8_t)(gpio_get_all() >> D0);
    gpio_put(PPU_RD, 1);
    gpio_put(PPU_OE, 1);
    gpio_put(CPU_OE, 0);
    return d;
}
