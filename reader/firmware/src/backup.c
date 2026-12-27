#include <string.h>
#include "backup.h"
#include "cart.h"

#define MAGIC 0x5653464Eu       // "NFSV"

bool backup_get(int slot, backup_hdr *h, uint8_t *data)
{
    static uint8_t tmp[SAVE_MAX];
    if (slot < 0 || slot >= BACKUP_SLOTS) return false;
    hal_flash_read((uint32_t)slot * BACKUP_SLOT_SIZE, h, sizeof *h);
    if (h->magic != MAGIC || h->size == 0 || h->size > SAVE_MAX) return false;
    if (!data) data = tmp;
    hal_flash_read((uint32_t)slot * BACKUP_SLOT_SIZE + 4096, data, h->size);
    h->name[sizeof h->name - 1] = 0;
    return crc32_update(0, data, h->size) == h->data_crc;
}

int backup_store(uint32_t cart_id, const char *name, const uint8_t *save, uint32_t size)
{
    backup_hdr h;
    uint32_t crc = crc32_update(0, save, size), newest = 0, top = 0, oldest = 0xFFFFFFFFu;
    int newest_slot = -1, target = -1;
    if (size == 0 || size > SAVE_MAX) return -1;
    for (int i = 0; i < BACKUP_SLOTS; i++) {
        if (!backup_get(i, &h, NULL)) { if (oldest) { oldest = 0; target = i; } continue; }     // an empty slot is the first choice
        if (h.seq > top) top = h.seq;
        if (h.cart_id == cart_id && h.seq >= newest) { newest = h.seq; newest_slot = i; }
        if (h.seq < oldest) { oldest = h.seq; target = i; }
    }
    if (newest_slot >= 0 && backup_get(newest_slot, &h, NULL) && h.size == size && h.data_crc == crc) return -1;

    static uint8_t page[4096];
    uint32_t base = (uint32_t)target * BACKUP_SLOT_SIZE;
    hal_flash_erase(base, BACKUP_SLOT_SIZE);
    memset(page, 0xFF, sizeof page);
    for (uint32_t o = 0; o < 8192; o += 4096) {                 // data first, header last: a cut-off write leaves the slot empty
        memset(page, 0xFF, sizeof page);
        if (o < size) memcpy(page, save + o, size - o < 4096 ? size - o : 4096);
        hal_flash_program(base + 4096 + o, page, 4096);
    }
    memset(page, 0xFF, 256);
    memset(&h, 0, sizeof h);
    h.magic = MAGIC; h.cart_id = cart_id; h.size = size; h.seq = top + 1; h.data_crc = crc;
    strncpy(h.name, name ? name : "", sizeof h.name - 1);
    memcpy(page, &h, sizeof h);
    hal_flash_program(base, page, 256);
    return target;
}
