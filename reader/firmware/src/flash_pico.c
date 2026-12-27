// Backup area: BACKUP_BYTES near the end of the Pico's 2 MB flash (the firmware and cart database use well under 1 MB).
// The last two 4 KB sectors are left alone: on the Pico W the Bluetooth stack keeps its pairing keys there.
#include <string.h>
#include "pico/stdlib.h"
#include "hardware/flash.h"
#include "hardware/sync.h"
#include "backup.h"

#define AREA (PICO_FLASH_SIZE_BYTES - 2 * FLASH_SECTOR_SIZE - BACKUP_BYTES)

void hal_flash_read(uint32_t off, void *buf, uint32_t n) { memcpy(buf, (const uint8_t *)(XIP_BASE + AREA + off), n); }
void hal_flash_erase(uint32_t off, uint32_t n)
{
    uint32_t s = save_and_disable_interrupts();
    flash_range_erase(AREA + off, n);
    restore_interrupts(s);
}
void hal_flash_program(uint32_t off, const void *buf, uint32_t n)
{
    uint32_t s = save_and_disable_interrupts();
    flash_range_program(AREA + off, buf, n);
    restore_interrupts(s);
}
