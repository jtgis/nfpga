// nfpga cart reader: the frames sent to the console (see gateware/src/cart_link.v).
#include "link.h"

typedef struct { link_tx_fn tx; uint16_t sum; } frame_t;

static void send(frame_t *f, const uint8_t *p, uint32_t n, int summed)
{
    if (summed) for (uint32_t i = 0; i < n; i++) f->sum += p[i];
    f->tx(p, n);
}
static void emit(const uint8_t *p, uint32_t n, void *ctx) { send((frame_t *)ctx, p, n, 1); }

bool link_send_cart(link_tx_fn tx, const cart_t *c, const uint8_t *save)
{
    frame_t f = { tx, 0 };
    uint32_t len = 16 + c->prg_size + c->chr_size;
    uint16_t slen = (uint16_t)c->save_size;
    uint8_t hd[10] = { 'N', 'F', 'C', 'R',
                       (uint8_t)len, (uint8_t)(len >> 8), (uint8_t)(len >> 16), (uint8_t)(len >> 24),
                       (uint8_t)slen, (uint8_t)(slen >> 8) };
    send(&f, hd, sizeof hd, 0);
    send(&f, c->hdr, 16, 1);
    bool good = cart_dump(c, emit, &f);
    if (slen) send(&f, save, slen, 1);
    uint8_t s[2] = { (uint8_t)f.sum, (uint8_t)(f.sum >> 8) };
    send(&f, s, 2, 0);
    return good;
}

void link_send_eject(link_tx_fn tx)
{
    static const uint8_t ej[4] = { 'N', 'F', 'E', 'J' };
    tx(ej, 4);
}

void link_send_pads(link_tx_fn tx, uint8_t p1, uint8_t p2)
{
    const uint8_t f[7] = { 'N', 'F', 'P', 'D', p1, p2, (uint8_t)(p1 ^ p2 ^ 0x5A) };
    tx(f, 7);
}

bool link_rx_byte(link_rx_t *r, uint8_t b, uint16_t *off, uint8_t *d)
{
    if (b & 0x80) { r->b[0] = b; r->n = 1; return false; }
    if (r->n == 0) return false;                     // waiting for a first byte
    r->b[r->n++] = b;
    if (r->n < 3) return false;
    r->n = 0;
    *off = (uint16_t)(((r->b[0] & 0x7F) << 6) | ((r->b[1] >> 1) & 0x3F));
    *d = (uint8_t)(((r->b[1] & 1) << 7) | (r->b[2] & 0x7F));
    return true;
}
