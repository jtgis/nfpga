// nfpga cart reader: identify, dump and save handling for NES and Famicom carts.
#pragma once
#include <stdbool.h>
#include <stdint.h>

#define SAVE_MAX 8192           // NESTang (and the console's mirror) keep 8 KB of save RAM

typedef struct {
    uint8_t     hdr[16];        // NES 2.0 header from the database
    int         mapper, submapper;
    uint32_t    prg_size, chr_size;
    bool        battery;        // save RAM kept by a battery in the cart
    uint32_t    save_size;      // bytes of battery save RAM (0 if none)
    bool        save_ok;        // reader can load and write back this cart's save
    const char *name;
    int         db_first, db_last;   // database entries sharing this cart's 8 KB fingerprint
    uint32_t    id;                  // that fingerprint: identifies the cart for save backups
} cart_t;

enum { CART_OK = 0, CART_EMPTY = -1, CART_UNKNOWN = -2, CART_UNSUPPORTED = -3 };

typedef void (*emit_fn)(const uint8_t *p, uint32_t n, void *ctx);

int  cart_identify(cart_t *c);
bool cart_mapper_supported(int mapper);
// Streams PRG then CHR through emit. Returns true if the dump's CRC32 matches the database.
bool cart_dump(const cart_t *c, emit_fn emit, void *ctx);
// Save RAM: read all of it; write one byte (returns true if it reads back); lock when idle.
void cart_save_read(const cart_t *c, uint8_t *buf);
bool cart_save_write(const cart_t *c, uint16_t off, uint8_t d);
void cart_save_lock(const cart_t *c);
uint32_t crc32_update(uint32_t crc, const uint8_t *p, uint32_t n);   // crc starts at 0
