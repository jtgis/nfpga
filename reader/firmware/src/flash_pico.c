// Backup area: BACKUP_BYTES near the end of the Pico's 2 MB flash (the firmware and cart database use well under 1 MB).
// The last two 4 KB sectors are left alone: on the Pico W the Bluetooth stack keeps its pairing keys there.
#include <string.h>
#include "pico/stdlib.h"
#include "hardware/flash.h"
#include "pico/flash.h"
#include "backup.h"

#define AREA (PICO_FLASH_SIZE_BYTES - 2 * FLASH_SECTOR_SIZE - BACKUP_BYTES)

void hal_flash_read(uint32_t off, void *buf, uint32_t n) { memcpy(buf, (const uint8_t *)(XIP_BASE + AREA + off), n); }

// flash_safe_execute pauses the other core too (the USB-pad builds run the USB host there) and switches
// interrupts off while the flash is busy.
typedef struct { uint32_t off, n; const void *buf; } flash_op;
static void do_erase(void *p) { flash_op *o = p; flash_range_erase(AREA + o->off, o->n); }
static void do_program(void *p) { flash_op *o = p; flash_range_program(AREA + o->off, o->buf, o->n); }
void hal_flash_erase(uint32_t off, uint32_t n) { flash_op o = { off, n, NULL }; flash_safe_execute(do_erase, &o, UINT32_MAX); }
void hal_flash_program(uint32_t off, const void *buf, uint32_t n) { flash_op o = { off, n, buf }; flash_safe_execute(do_program, &o, UINT32_MAX); }
