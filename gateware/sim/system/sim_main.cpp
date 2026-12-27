// System simulation of the patched NESTang top level (hardware branch) for the Tang Nano 20K.
// Plays the part of the cart reader (UART frame in, save writes back), two NES pads, the RESET
// button, the Zapper lines and the Famicom expansion port, and grabs the picture.
//
//   Vnestang_top frame.bin [options]
//     --frames N            run N video frames after the cart is loaded
//     --shot F:file.ppm     save frame F (repeatable)
//     --btpad1 A-B:mask     the same from a wireless pad: pads frames over the link, one per video frame
//     --pad1 A-B:mask       hold pad 1 buttons (A B Sel Start U D L R = bits 0..7) during frames A..B (repeatable)
//     --reset F             press RESET for frame F..F+3
//     --eject F             send the eject frame at frame F
//     --save file           the cart's save at start (to check mirrored writes)
//     --exp j1d1:j2         wire levels on the expansion port inputs (default 1:1f = idle)
//     --savelog file        write every mirrored save byte (offset value) to file
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>
#include "Vnestang_top.h"
#include "Vnestang_top___024root.h"
#include "Vnestang_top_nestang_top.h"
#include "verilated.h"
#include "nes_palette.h"

static Vnestang_top *top;
static uint64_t ticks;
static std::vector<uint8_t> frame;

struct Pad { uint8_t buttons = 0, sr = 0; int n = 8; bool last_clk = true; };
static void pad_step(Pad &p, bool strb, bool clk, uint8_t &data)
{
    if (strb) { p.sr = p.buttons; p.n = 0; }
    else if (clk && !p.last_clk) { p.sr >>= 1; p.n++; }
    p.last_clk = clk;
    // 4021: a pressed button reads low; after 8 bits the grounded serial input shifts in (low)
    data = (p.n < 8) ? !(p.sr & 1) : 0;
}

struct Range { int a, b; unsigned v; };

int main(int argc, char **argv)
{
    Verilated::commandArgs(argc, argv);
    if (argc < 2) return 2;
    FILE *f = fopen(argv[1], "rb");
    if (!f) { perror(argv[1]); return 2; }
    frame.resize(1 << 21);
    frame.resize(fread(frame.data(), 1, frame.size(), f));
    fclose(f);

    int nframes = 60, reset_at = -1, eject_at = -1, exp_j1 = 1, exp_j2 = 0x1f;
    std::vector<std::pair<int, std::string>> shots;
    std::vector<Range> pad1, btpad1;
    std::vector<uint8_t> cart(8192, 0);
    bool have_save = false;
    const char *savelog = nullptr;
    for (int i = 2; i < argc; i++) {
        std::string a = argv[i];
        if (a == "--frames") nframes = atoi(argv[++i]);
        else if (a == "--shot") { std::string s = argv[++i]; size_t c = s.find(':'); shots.push_back({atoi(s.c_str()), s.substr(c + 1)}); }
        else if (a == "--btpad1") { Range r; sscanf(argv[++i], "%d-%d:%x", &r.a, &r.b, &r.v); btpad1.push_back(r); }
        else if (a == "--pad1") { Range r; sscanf(argv[++i], "%d-%d:%x", &r.a, &r.b, &r.v); pad1.push_back(r); }
        else if (a == "--reset") reset_at = atoi(argv[++i]);
        else if (a == "--eject") eject_at = atoi(argv[++i]);
        else if (a == "--exp") sscanf(argv[++i], "%x:%x", &exp_j1, &exp_j2);
        else if (a == "--savelog") savelog = argv[++i];
        else if (a == "--save") { FILE *s = fopen(argv[++i], "rb"); if (s) { fread(cart.data(), 1, 8192, s); fclose(s); have_save = true; } }
    }

    top = new Vnestang_top;
    auto *r = top->rootp;
    top->link_rx = 1; top->reset_btn_n = 1; top->zap_light = 1; top->zap_trig = 1;
    top->exp_j1d1 = exp_j1; top->exp_j2 = exp_j2; top->joy1_data = 1; top->joy2_data = 1; top->s1 = 0;
    top->sd_dat0 = 1; top->flash_spi_miso = 1; top->UART_RXD = 1;

    // ---- UART to the console: 8 clocks per bit
    std::vector<uint8_t> txq;
    size_t txpos = 0; int txbit = -1, txclk = 0; bool sent = false;
    // ---- UART from the console (save writes)
    int rxstate = 0, rxclk = 0, rxbit = 0; uint8_t rxbyte = 0, tri[3]; int trin = 0; long mirrored = 0, framing = 0;
    FILE *slog = savelog ? fopen(savelog, "w") : nullptr;
    // ---- picture
    static uint32_t fb[240][256];
    int vframe = 0; unsigned last_scan = 0; long nonblack = 0;
    Pad p1, p2;
    bool was_ready = false, loaded = false, last_loading = false;
    uint64_t ready_tick = 0, load_start = 0, load_end = 0;
    int exp_out_seen = 0; long oe1 = 0, oe2 = 0; unsigned last_oe = 3;
    unsigned max_out = 0;
    int base_frame = -1;
    bool ejected = false; int resets = 0; uint64_t reset_tick = 0, eject_tick = 0;

    while (!Verilated::gotFinish()) {
        top->sys_clk = 0; top->eval();
        top->sys_clk = 1; top->eval();
        ticks++;

        // reader side: wait for ready, then stream the frame
        if (top->link_ready && !was_ready) { was_ready = true; ready_tick = ticks; }
        if (was_ready && !sent && ticks > ready_tick + 1000) { txq = frame; txpos = 0; sent = true; printf("ready at clock %llu; sending %zu bytes\n", (unsigned long long)ready_tick, frame.size()); }
        if (txpos < txq.size()) {
            if (txbit < 0) { txbit = 0; txclk = 0; }
            int b = txbit == 0 ? 0 : txbit <= 8 ? (txq[txpos] >> (txbit - 1)) & 1 : 1;
            top->link_rx = b;
            if (++txclk == 8) { txclk = 0; if (++txbit == 10) { txbit = -1; txpos++; } }
        } else top->link_rx = 1;

        // save writes coming back
        bool rx = top->link_tx;
        if (rxstate == 0) { if (!rx) { rxstate = 1; rxclk = 0; rxbit = 0; rxbyte = 0; } }
        else if (++rxclk == (rxstate == 1 ? 12 : 8)) {
            rxclk = 0;
            if (rxbit < 8) { rxbyte |= rx << rxbit; rxbit++; rxstate = 2; }
            else {
                if (!rx) framing++;
                rxstate = 0;
                if (rxbyte & 0x80) { tri[0] = rxbyte; trin = 1; }
                else if (trin) {
                    tri[trin++] = rxbyte;
                    if (trin == 3) {
                        unsigned off = ((tri[0] & 0x7F) << 6) | ((tri[1] >> 1) & 0x3F), d = ((tri[1] & 1) << 7) | (tri[2] & 0x7F);
                        cart[off] = d; mirrored++; trin = 0;
                        if (slog) fprintf(slog, "%04x %02x\n", off, d);
                    }
                }
            }
        }

        // pads
        uint8_t d;
        p1.buttons = 0;
        for (auto &rg : pad1) if (base_frame >= 0 && vframe - base_frame >= rg.a && vframe - base_frame <= rg.b) p1.buttons |= rg.v;
        pad_step(p1, top->joy1_strb, top->joy1_clk, d); top->joy1_data = d;
        pad_step(p2, top->joy2_strb, top->joy2_clk, d); top->joy2_data = d;

        // expansion port outputs
        max_out |= top->exp_out;
        if ((last_oe & 1) && !(top->exp_oe_n & 1)) oe1++;
        if ((last_oe & 2) && !(top->exp_oe_n & 2)) oe2++;
        last_oe = top->exp_oe_n;

        bool loading = r->nestang_top->loading;
        if (loading && !last_loading) load_start = ticks;
        if (!loading && last_loading) { load_end = ticks; loaded = true; base_frame = vframe;
            printf("cart loaded in %.2f s of console time; mapper_flags %llx, cart_active %d, sum_error %d\n", (load_end - load_start) / 21477270.0,
                   (unsigned long long)r->nestang_top->mapper_flags, (int)r->nestang_top->cart_active, (int)r->nestang_top->cart_sum_error); }
        last_loading = loading;

        // RESET is held for 0.15 s (the console stops making frames while it is held)
        if (reset_tick && top->reset_btn_n == 0 && ticks > reset_tick + 3200000) { top->reset_btn_n = 1; printf("RESET released\n"); }
        // picture
        unsigned scan = r->nestang_top->scanline, cyc = r->nestang_top->cycle;
        if (scan < 240 && cyc >= 1 && cyc <= 256) { uint32_t c = NES_PALETTE[r->nestang_top->color & 63]; fb[scan][cyc - 1] = c; }
        if (scan != last_scan && scan == 240) {
            if (loaded) {
                int rel = vframe - base_frame;
                for (auto &s : shots) if (s.first == rel) {
                    FILE *o = fopen(s.second.c_str(), "wb"); fprintf(o, "P6 256 240 255\n");
                    long nb = 0;
                    for (int y = 0; y < 240; y++) for (int x = 0; x < 256; x++) { uint8_t px[3] = { (uint8_t)(fb[y][x] >> 16), (uint8_t)(fb[y][x] >> 8), (uint8_t)fb[y][x] }; fwrite(px, 1, 3, o); if (fb[y][x]) nb++; }
                    fclose(o); printf("frame %d -> %s (%ld lit pixels)\n", rel, s.second.c_str(), nb);
                }
                if (rel == reset_at && !reset_tick) { top->reset_btn_n = 0; reset_tick = ticks; printf("RESET pressed at frame %d\n", rel); }
                if (!btpad1.empty() && txpos >= txq.size() && !ejected) {
                    uint8_t b1 = 0; for (auto &rg : btpad1) if (rel >= rg.a && rel <= rg.b) b1 |= rg.v;
                    const uint8_t pf[7] = {'N', 'F', 'P', 'D', b1, 0, (uint8_t)(b1 ^ 0x5A)}; txq.assign(pf, pf + 7); txpos = 0;
                }
                if (rel == eject_at && !ejected) { static const uint8_t ej[4] = {'N', 'F', 'E', 'J'}; txq.assign(ej, ej + 4); txpos = 0; ejected = true; printf("eject sent at frame %d\n", rel); }
                if (rel >= nframes) break;
            }
            vframe++;
        }
        last_scan = scan;
        if (ejected && !eject_tick && txpos >= txq.size()) eject_tick = ticks;
        if (eject_tick && ticks > eject_tick + 12000000) { printf("0.56 s after eject\n"); break; }   // the console makes no frames with no game
        if (!loaded && ticks > 400000000ull) { printf("FAIL: cart never loaded\n"); return 1; }
    }
    if (slog) fclose(slog);
    printf("ran %d frames; %ld save bytes mirrored back (%ld framing errors); exp_out seen %x, /OE1 pulses %ld, /OE2 pulses %ld\n",
           vframe - base_frame, mirrored, framing, max_out, oe1, oe2);
    printf("after run: cart_active %d, link_ready %d, sys_resetn %d, reset_nes %d\n", (int)r->nestang_top->cart_active, (int)top->link_ready,
           (int)r->nestang_top->sys_resetn, (int)r->nestang_top->reset_nes);
    FILE *o = fopen("cart_after.bin", "wb"); fwrite(cart.data(), 1, 8192, o); fclose(o);
    (void)have_save; (void)resets; (void)exp_out_seen;
    return 0;
}
