// nfpga cart reader firmware (Raspberry Pi Pico).
//
// Cart in the slot at power-on: it is identified, dumped and sent to the console, with its
// battery save, and the console plays it. Every save write the game makes comes back over the
// link and is written into the cart. No cart: the console's SD-card menu works as normal.
//
// Hold RESET for 2 seconds to switch between the cart and the SD menu.
// Pull the cart out (power off first, as on an NES) and the console goes to the SD menu.
//
// Protecting saves: the cart's save is read twice and must match, and the game dump must match the
// database, or the cart plays read-only (nothing is written to it). The save as read is also
// kept in the Pico's flash (16 backups); over USB serial, "l" lists them and "r<n>" + Enter
// writes backup n back into the cart that is in the slot. USB serial is in the serial-menu builds
// (nfpga_reader*_serial.uf2) only: the others use the Pico's USB port for wired USB pads (NFPGA_USB).
//
// LED: off = SD mode / no cart; on = cart playing; slow blink = cart playing read-only because
// the read did not check out (clean the contacts); fast blink = cart not recognised or its
// mapper not supported; double flash = a save write did not stick.
#include <stdio.h>
#include <string.h>
#include "pico/stdlib.h"
#include "hardware/uart.h"
#include "hardware/irq.h"
#include "bus.h"
#include "cart.h"
#include "link.h"
#include "backup.h"
#include "pads.h"
#ifdef NFPGA_USB
#include "usb_pads.h"
#endif

#define LINK_TX   0      // -> console pin 31 (link_rx), through 330 ohm
#define LINK_RX   1      // <- console pin 75 (link_tx)
#define RESET_N   4      // front RESET button (shared with console pin 71)
#define READY     22     // <- console pin 41 (link_ready)
#ifndef NFPGA_BT
#define LED       25     // the Pico's own LED (on a Pico W that pin belongs to the radio; its LED shows a pad is connected)
#endif
#define LED_FRONT 28     // the front panel LED (through 330 ohm)
#define FC_DET_N  26     // Famicom slot cart-detect switch to GND
#define NES_DET_N 27     // NES slot cart-detect switch to GND

static void tx(const uint8_t *p, uint32_t n) { uart_write_blocking(uart0, p, n); }

// ---- bytes from the console are taken in an interrupt, so none are lost while the cart is being unlocked
#define RXQ 4096
static volatile uint8_t  rxq[RXQ];
static volatile uint16_t rx_head, rx_tail;
static volatile bool     rx_overrun;
static void on_uart_rx(void)
{
    while (uart_is_readable(uart0)) {
        uint8_t b = (uint8_t)uart_get_hw(uart0)->dr;
        uint16_t n = (uint16_t)((rx_head + 1) % RXQ);
        if (n == rx_tail) rx_overrun = true; else { rxq[rx_head] = b; rx_head = n; }
    }
}
static bool rx_pop(uint8_t *b)
{
    if (rx_tail == rx_head) return false;
    *b = rxq[rx_tail]; rx_tail = (uint16_t)((rx_tail + 1) % RXQ);
    return true;
}

enum { LED_OFF, LED_ON, LED_SLOW, LED_FAST, LED_SAVE_ERR };

static cart_t  cart;
static uint8_t save[SAVE_MAX], save2[SAVE_MAX];

static void led_update(int mode, uint32_t ms)
{
    bool on = false;
    switch (mode) {
    case LED_ON:   on = true; break;
    case LED_SLOW: on = (ms / 500) & 1; break;
    case LED_FAST: on = (ms / 100) & 1; break;
    case LED_SAVE_ERR: { uint32_t t = ms % 1000; on = t < 100 || (t >= 200 && t < 300); } break;
    }
#ifdef LED
    gpio_put(LED, on);
#endif
    gpio_put(LED_FRONT, on);
}

#ifndef NFPGA_USB
static void list_backups(void)
{
    backup_hdr h;
    int n = 0;
    for (int i = 0; i < BACKUP_SLOTS; i++)
        if (backup_get(i, &h, NULL)) { printf("  %2d  #%lu  %5lu bytes  %s\n", i, (unsigned long)h.seq, (unsigned long)h.size, h.name); n++; }
    printf(n ? "r<number> + Enter writes one back into the cart in the slot (higher # = newer)\n" : "  no backups yet\n");
}

// Writes backup `slot` into the cart in the slot. Returns true if every byte read back.
static bool restore_backup(int slot)
{
    backup_hdr h;
    cart_t c;
    if (!backup_get(slot, &h, save2)) { printf("no backup in slot %d\n", slot); return false; }
    if (cart_identify(&c) != CART_OK || !c.save_ok) { printf("no battery cart that can be written is in the slot\n"); return false; }
    if (c.id != h.cart_id || c.save_size != h.size) { printf("that backup is from another cart (%s)\n", h.name); return false; }
    bool ok = true;
    for (uint32_t i = 0; i < h.size; i++) ok &= cart_save_write(&c, (uint16_t)i, save2[i]);
    cart_save_lock(&c);
    printf(ok ? "backup %d written to the cart\n" : "backup %d: some bytes did not stick (dead battery or dirty contacts?)\n", slot);
    return ok;
}
#endif

int main(void)
{
#ifndef NFPGA_USB
    stdio_usb_init();
#endif
    bus_init();
    uart_init(uart0, 2684659);                   // the console's 21.477 MHz / 8 (cart_link.v, save_mirror.v)
    gpio_set_function(LINK_TX, GPIO_FUNC_UART);
    gpio_set_function(LINK_RX, GPIO_FUNC_UART);
    irq_set_exclusive_handler(UART0_IRQ, on_uart_rx);
    irq_set_enabled(UART0_IRQ, true);
    uart_set_irq_enables(uart0, true, false);
    const uint ins[] = { RESET_N, READY, FC_DET_N, NES_DET_N };
    for (unsigned i = 0; i < 4; i++) { gpio_init(ins[i]); gpio_set_dir(ins[i], GPIO_IN); gpio_pull_up(ins[i]); }
    gpio_pull_down(READY);
#ifdef LED
    gpio_init(LED); gpio_set_dir(LED, GPIO_OUT);
#endif
#ifdef NFPGA_BT
    bool bt_up = bt_init();
#endif
#ifdef NFPGA_USB
    usb_pads_start();                            // USB host on the second core
#endif
    gpio_init(LED_FRONT); gpio_set_dir(LED_FRONT, GPIO_OUT);

    bool sd_mode = false, loaded = false, failed = false, need_lock = false, present = false, writes_ok = false;
    uint32_t present_since = 0, absent_since = 0, sent_at = 0, last_write = 0, press_at = 0;
    bool long_done = false;
    int led = LED_OFF;
    link_rx_t rx = { 0 };
#ifndef NFPGA_USB
    char cmd[8]; int cmdn = 0;
#endif
#if defined(NFPGA_BT) || defined(NFPGA_USB)
    uint8_t sent_p1 = 0, sent_p2 = 0; uint32_t pads_at = 0;
#endif
#ifdef NFPGA_USB
    const bool pads_on = true;
#ifdef NFPGA_BT
    (void)bt_up;                                 // only the serial build reports it
#endif
#elif defined(NFPGA_BT)
    const bool pads_on = bt_up;
#endif

    for (;;) {
        uint32_t now = to_ms_since_boot(get_absolute_time());
        // cart switches, debounced: in after 500 ms closed, out only after 300 ms open (a lever can chatter)
        bool sw = !gpio_get(FC_DET_N) || !gpio_get(NES_DET_N);
        if (sw) { absent_since = 0; if (!present) { if (!present_since) present_since = now ? now : 1; } }
        else    { present_since = 0; if (present) { if (!absent_since) absent_since = now ? now : 1; } }
        if (!present && present_since && now - present_since > 500) present = true;
        if (present && absent_since && now - absent_since > 300) present = false;

        // ---- save writes from the console go into the cart
        uint8_t b;
        while (rx_pop(&b)) {
            uint16_t off; uint8_t d;
            if (link_rx_byte(&rx, b, &off, &d) && loaded && present && writes_ok) {
                if (!cart_save_write(&cart, off, d)) led = LED_SAVE_ERR;
                last_write = now; need_lock = true;
            }
        }
        if (rx_overrun) { rx_overrun = false; if (loaded && writes_ok) led = LED_SAVE_ERR; }
        if (need_lock && (now - last_write > 200 || !present)) { cart_save_lock(&cart); need_lock = false; }

#if defined(NFPGA_BT) || defined(NFPGA_USB)
        // ---- Bluetooth and USB pads: on every change, and every 50 ms so the console knows they are still there
        {
            uint8_t p1 = pads_now[0] | pads_usb[0], p2 = pads_now[1] | pads_usb[1];
            if (pads_on && (p1 != sent_p1 || p2 != sent_p2 || now - pads_at >= 50)) {
                link_send_pads(tx, p1, p2);
                sent_p1 = p1; sent_p2 = p2; pads_at = now;
            }
        }
#endif

        // ---- cart pulled out: back to the SD menu
        if (!present) {
            if (loaded) { link_send_eject(tx); loaded = false; printf("cart removed\n"); }
            failed = false;
            led = LED_OFF;
        }

        // ---- hold RESET 2 s: switch between cart and SD menu
        if (!gpio_get(RESET_N)) {
            if (!press_at) press_at = now ? now : 1;
            else if (!long_done && now - press_at > 2000) {
                long_done = true;
                sd_mode = !sd_mode;
                failed = false;
                printf(sd_mode ? "SD mode\n" : "cart mode\n");
                if (sd_mode && loaded) {
                    if (need_lock) { cart_save_lock(&cart); need_lock = false; }
                    link_send_eject(tx); loaded = false; led = LED_OFF;
                }
            }
        } else { press_at = 0; long_done = false; }

#ifndef NFPGA_USB
        // ---- USB serial: l = list save backups, r<n> = restore one
        int ch = getchar_timeout_us(0);
        if (ch == '\r' || ch == '\n') {
            cmd[cmdn] = 0;
            if (cmd[0] == 'l') list_backups();
#ifdef NFPGA_BT
            else if (cmd[0] == 'f') { bt_forget_pads(); printf("paired pads forgotten\n"); }
            else if (cmd[0] == 'p') printf(bt_up ? "Bluetooth on, %d pad(s) connected\n" : "Bluetooth did not start\n", bt_pads_connected());
#endif
            else if (cmd[0] == 'r' && cmdn > 1 && present) {
                int slot = 0;
                for (int i = 1; i < cmdn; i++) slot = slot * 10 + (cmd[i] - '0');
                if (loaded) { if (need_lock) { cart_save_lock(&cart); need_lock = false; } link_send_eject(tx); loaded = false; }
                restore_backup(slot);              // the cart is then read and started again below
            } else if (cmdn) printf("l = list save backups, r<number> = write a backup into the cart\n");
            cmdn = 0;
        } else if (ch >= ' ' && ch < 127 && cmdn < (int)sizeof cmd - 1) cmd[cmdn++] = (char)ch;
#endif

        bool ready = gpio_get(READY);
        // console restarted (Select + Down) with the cart loaded: send it again
        if (loaded && ready && now - sent_at > 1500) loaded = false;

        if (!sd_mode && present && !loaded && !failed && ready) {
#ifdef LED
            gpio_put(LED, 1);
#endif
            gpio_put(LED_FRONT, 1);
            int r = cart_identify(&cart);
            if (r != CART_OK) {
                failed = true; led = LED_FAST;
                printf(r == CART_UNKNOWN ? "cart not in database\n" : r == CART_EMPTY ? "no data from cart\n"
                       : "mapper %d not supported (%s)\n", cart.mapper, cart.name);
                continue;
            }
            bool save_good = true;
            if (cart.save_size) {
                cart_save_read(&cart, save);
                cart_save_read(&cart, save2);
                save_good = !memcmp(save, save2, cart.save_size);
                if (save_good && backup_store(cart.id, cart.name, save, cart.save_size) >= 0) printf("save backed up\n");
            }
            rx_tail = rx_head; rx.n = 0;
            bool good = link_send_cart(tx, &cart, save);
            sent_at = to_ms_since_boot(get_absolute_time());
            loaded = true;
            writes_ok = cart.save_ok && good && save_good;
            led = (good && save_good) ? LED_ON : LED_SLOW;
            printf("%s: mapper %d, PRG %luK, CHR %luK, save %lu%s, dump %s%s\n", cart.name, cart.mapper,
                   (unsigned long)(cart.prg_size >> 10), (unsigned long)(cart.chr_size >> 10),
                   (unsigned long)cart.save_size, cart.battery && !cart.save_ok ? " (kept on cart only)" : "",
                   good ? "verified" : "DIFFERS from database", (good && save_good) ? "" : "; playing read-only, the cart's save will not be changed");
        }
        led_update(led, now);
    }
}
