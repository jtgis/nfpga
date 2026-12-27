// nfpga cart reader: backups of cartridge saves in the Pico's own flash.
// Each time a battery cart is loaded and its save differs from the newest backup of that cart,
// the save (as read from the cart, before anything is written back) is stored in the oldest of
// 16 slots. A bad session can therefore always be undone from the USB serial console.
#pragma once
#include <stdbool.h>
#include <stdint.h>

#define BACKUP_SLOTS     16
#define BACKUP_SLOT_SIZE (3 * 4096)             // one sector of header, two of data (8 KB)
#define BACKUP_BYTES     (BACKUP_SLOTS * BACKUP_SLOT_SIZE)

typedef struct {
    uint32_t magic;                             // 'NFSV'
    uint32_t cart_id;                           // the cart's database fingerprint
    uint32_t size;                              // bytes of save
    uint32_t seq;                               // higher = newer
    uint32_t data_crc;
    char     name[64];
} backup_hdr;

// Flash access, relative to the start of the backup area (Pico: flash_pico.c; tests: a RAM array)
void hal_flash_read(uint32_t off, void *buf, uint32_t n);
void hal_flash_erase(uint32_t off, uint32_t n);                 // whole 4096-byte sectors
void hal_flash_program(uint32_t off, const void *buf, uint32_t n);   // whole 256-byte pages

// Returns the slot written, or -1 if the newest backup of this cart already holds this save.
int  backup_store(uint32_t cart_id, const char *name, const uint8_t *save, uint32_t size);
// Slot contents; false if the slot is empty or damaged. data may be NULL.
bool backup_get(int slot, backup_hdr *h, uint8_t *data);
