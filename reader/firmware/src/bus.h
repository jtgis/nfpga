// nfpga cart reader: the cartridge bus, as the Pico drives it.
// Implemented by bus_pico.c on the reader board and by test/mock_bus.c on a PC.
#pragma once
#include <stdint.h>

void    bus_init(void);
uint8_t cpu_read(uint16_t addr);              // one CPU cycle: M2 high, /ROMSEL low for $8000+
void    cpu_write(uint16_t addr, uint8_t d);  // one CPU write cycle
uint8_t ppu_read(uint16_t addr);              // PPU /RD low at addr ($0000-$3FFF)
