#!/usr/bin/env python3
"""
Builds gateware/nfpga-nano20k.patch from a clean NESTang v0.12 checkout.

  python3 tools/make_patch.py /path/to/nestang      (checked out at tag v0.12)

Every change is an exact text replacement that must match once, so this fails
loudly if upstream code differs from the release the design was written against.
What it changes (all for the Tang Nano 20K build only, behind `define NFPGA):
  src/nano20k/config.v      NFPGA on, DualShock 2 off (frees its 8 pins), VGA left out
  src/nano20k/nestang.cst   pins for the cart link, RESET, composite, audio, Zapper, Famicom expansion port
  src/nestang_top.sv        cart link into the ROM loader (the SD menu still works
                            with no cart), cart save RAM loaded and mirrored back, RESET button, Zapper on port 2,
                            composite + line audio
  build.tcl, nestang_nano20k.gprj   the two nfpga source files, output name
"""
import os, shutil, subprocess, sys, tempfile

UP = sys.argv[1]
HERE = os.path.dirname(os.path.abspath(__file__))
OUT = os.path.join(os.path.dirname(HERE), "nfpga-nano20k.patch")


def rep(s, old, new, count=1):
    n = s.count(old)
    if n != count:
        sys.exit(f"patch anchor found {n} times (expected {count}):\n{old[:200]}")
    return s.replace(old, new)


def patch_config(s):
    s = rep(s, "`define NANO\n", "`define NANO\n`define NFPGA           // nfpga: cart reader link, RESET, composite, audio, Zapper\n`define NFPGA_NO_VGA    // composite only\n")
    s = rep(s, "`define CONTROLLER_DS2\n", "// `define CONTROLLER_DS2     // nfpga: off, its pins carry the cart link and AV\n")
    return s


def patch_cst(s):
    a = s.index("IO_LOC \"ds_clk\" 17;")
    b = s.index("// SNES controller 1")
    s = s[:a] + "// DualShock 2 pins are used by nfpga (see the end of this file)\n\n" + s[b:]
    for led in ('IO_LOC "led[1]" 16;\nIO_PORT "led[1]" IO_TYPE=LVCMOS33 PULL_MODE=UP DRIVE=8 BANK_VCCIO=3.3;\n',
                'IO_LOC "led[0]" 15;\nIO_PORT "led[0]" IO_TYPE=LVCMOS33 PULL_MODE=UP DRIVE=8 BANK_VCCIO=3.3;\n'):
        s = rep(s, led, "")
    s += """
//------------------------------------------------------------------------------------
// nfpga
// cart reader link (Raspberry Pi Pico): cart image from the Pico, save writes and ready back to it
IO_LOC "link_rx" 31;
IO_PORT "link_rx" IO_TYPE=LVCMOS33 PULL_MODE=UP BANK_VCCIO=3.3;
IO_LOC "link_tx" 75;
IO_PORT "link_tx" IO_TYPE=LVCMOS33 PULL_MODE=NONE DRIVE=8 BANK_VCCIO=3.3;
IO_LOC "link_ready" 41;
IO_PORT "link_ready" IO_TYPE=LVCMOS33 PULL_MODE=NONE DRIVE=8 BANK_VCCIO=3.3;
// front RESET button to GND (restarts the game, like the NES button)
IO_LOC "reset_btn_n" 71;
IO_PORT "reset_btn_n" IO_TYPE=LVCMOS33 PULL_MODE=UP BANK_VCCIO=3.3;
// composite video: 4-bit resistor DAC (330R, 680R, 1.3k, 2.7k into the TV's 75 ohm)
IO_LOC "cvbs[0]" 17;
IO_PORT "cvbs[0]" IO_TYPE=LVCMOS33 PULL_MODE=NONE DRIVE=8 BANK_VCCIO=3.3;
IO_LOC "cvbs[1]" 18;
IO_PORT "cvbs[1]" IO_TYPE=LVCMOS33 PULL_MODE=NONE DRIVE=8 BANK_VCCIO=3.3;
IO_LOC "cvbs[2]" 19;
IO_PORT "cvbs[2]" IO_TYPE=LVCMOS33 PULL_MODE=NONE DRIVE=8 BANK_VCCIO=3.3;
IO_LOC "cvbs[3]" 20;
IO_PORT "cvbs[3]" IO_TYPE=LVCMOS33 PULL_MODE=NONE DRIVE=8 BANK_VCCIO=3.3;
// line audio: 1-bit sigma-delta, RC-filtered on the AV board
IO_LOC "audio_out" 72;
IO_PORT "audio_out" IO_TYPE=LVCMOS33 PULL_MODE=NONE DRIVE=8 BANK_VCCIO=3.3;
// Zapper on port 2 (D3 = light, D4 = trigger), through the 5 V port buffers
IO_LOC "zap_light" 73;
IO_PORT "zap_light" IO_TYPE=LVCMOS33 PULL_MODE=UP BANK_VCCIO=3.3;
IO_LOC "zap_trig" 74;
IO_PORT "zap_trig" IO_TYPE=LVCMOS33 PULL_MODE=UP BANK_VCCIO=3.3;
// on-board speaker amplifier held off (its I2S pins 56/54/55 carry expansion port outputs)
IO_LOC "amp_en" 51;
IO_PORT "amp_en" IO_TYPE=LVCMOS33 PULL_MODE=NONE DRIVE=8 BANK_VCCIO=3.3;
// Famicom expansion port (side DA-15), through 5 V buffers on the reader board
IO_LOC "exp_out[0]" 56;
IO_PORT "exp_out[0]" IO_TYPE=LVCMOS33 PULL_MODE=NONE DRIVE=8 BANK_VCCIO=3.3;
IO_LOC "exp_out[1]" 54;
IO_PORT "exp_out[1]" IO_TYPE=LVCMOS33 PULL_MODE=NONE DRIVE=8 BANK_VCCIO=3.3;
IO_LOC "exp_out[2]" 55;
IO_PORT "exp_out[2]" IO_TYPE=LVCMOS33 PULL_MODE=NONE DRIVE=8 BANK_VCCIO=3.3;
IO_LOC "exp_oe_n[0]" 15;
IO_PORT "exp_oe_n[0]" IO_TYPE=LVCMOS33 PULL_MODE=NONE DRIVE=8 BANK_VCCIO=3.3;
IO_LOC "exp_oe_n[1]" 16;
IO_PORT "exp_oe_n[1]" IO_TYPE=LVCMOS33 PULL_MODE=NONE DRIVE=8 BANK_VCCIO=3.3;
IO_LOC "exp_j1d1" 48;
IO_PORT "exp_j1d1" IO_TYPE=LVCMOS33 PULL_MODE=UP BANK_VCCIO=3.3;
IO_LOC "exp_j2[0]" 49;
IO_PORT "exp_j2[0]" IO_TYPE=LVCMOS33 PULL_MODE=UP BANK_VCCIO=3.3;
IO_LOC "exp_j2[1]" 42;
IO_PORT "exp_j2[1]" IO_TYPE=LVCMOS33 PULL_MODE=UP BANK_VCCIO=3.3;
IO_LOC "exp_j2[2]" 86;
IO_PORT "exp_j2[2]" IO_TYPE=LVCMOS33 PULL_MODE=UP BANK_VCCIO=3.3;
IO_LOC "exp_j2[3]" 76;
IO_PORT "exp_j2[3]" IO_TYPE=LVCMOS33 PULL_MODE=UP BANK_VCCIO=3.3;
IO_LOC "exp_j2[4]" 77;
IO_PORT "exp_j2[4]" IO_TYPE=LVCMOS33 PULL_MODE=UP BANK_VCCIO=3.3;
"""
    return s


def patch_top(s):
    # the two board LEDs' pins (15, 16) carry the expansion port strobes
    s = rep(s, """    output [1:0] led,
""", """`ifndef NFPGA
    output [1:0] led,
`endif
""")
    s = rep(s, """assign led = {joy1_btns[1], joy1_btns[0]};""", """`ifndef NFPGA
assign led = {joy1_btns[1], joy1_btns[0]};
`else
assign amp_en = 1'b0;
`endif""")
    s = rep(s, """reg sys_resetn = 0;
reg [7:0] reset_cnt = 255;      // reset for 255 cycles before start everything
always @(posedge clk) begin
    reset_cnt <= reset_cnt == 0 ? 0 : reset_cnt - 1;
    if (reset_cnt == 0)
//    if (reset_cnt == 0 && s1)     // for nano
        sys_resetn <= ~(joy1_btns[5] && joy1_btns[2]);    // 8BitDo Home button = Select + Down
end""", """reg sys_resetn = 0;
reg [7:0] reset_cnt = 255;      // reset for 255 cycles before start everything
`ifdef NFPGA
wire link_eject;                // cart pulled out: restart into the SD menu
`endif
always @(posedge clk) begin
    reset_cnt <= reset_cnt == 0 ? 0 : reset_cnt - 1;
    if (reset_cnt == 0)
//    if (reset_cnt == 0 && s1)     // for nano
        sys_resetn <= ~(joy1_btns[5] && joy1_btns[2]);    // 8BitDo Home button = Select + Down
`ifdef NFPGA
    if (link_eject) begin
        reset_cnt <= 255;
        sys_resetn <= 0;
    end
`endif
end""")
    # the cart's save RAM is written into the game's PRG-RAM while the cart loads
    s = rep(s, """	if (loader_write) begin
		loader_addr_mem <= loader_addr;
		loader_write_data_mem <= loader_write_data;
	end
""", """	if (loader_write) begin
		loader_addr_mem <= loader_addr;
		loader_write_data_mem <= loader_write_data;
	end
`ifdef NFPGA
    link_sav_we_r <= link_sav_we;
    if (link_sav_we || link_sav_we_r) loader_write_mem <= 1;
    if (link_sav_we) begin
        loader_addr_mem <= {6'b11_1100, link_sav_off};      // PRG-RAM ($6000) lives at 0x3C0000
        loader_write_data_mem <= link_do;
    end
`endif
""")
    s = rep(s, """// loader_write -> clock when data available
reg loader_write_mem;""", """// loader_write -> clock when data available
`ifdef NFPGA
wire        link_sav_we;
wire [15:0] link_sav_off;
wire  [7:0] link_do;
reg         link_sav_we_r = 0;
`endif
reg loader_write_mem;""")
    s = rep(s, """    // HDMI TX
    output       tmds_clk_n,""", """`ifdef NFPGA
    // nfpga: cart reader link, RESET, composite + audio, Zapper
    input        link_rx,
    output       link_tx,
    output       link_ready,
    input        reset_btn_n,
    output [3:0] cvbs,
    output       audio_out,
    input        zap_light,
    input        zap_trig,
    output [2:0] exp_out,        // Famicom expansion port: OUT0-2
    output [1:0] exp_oe_n,       //   /OE1 ($4016 read), /OE2 ($4017 read)
    input        exp_j1d1,       //   $4016 D1
    input  [4:0] exp_j2,         //   $4017 D0-D4
    output       amp_en,         // on-board speaker amplifier: held off
`endif

    // HDMI TX
    output       tmds_clk_n,""")
    # RESET button: hold the NES in reset while pressed (game restarts, nothing reloads)
    s = rep(s, """always @(posedge clk) begin
    clkref <= ~clkref;
    if (~loading && loading_r) begin
        reset_nes <= 0;
        clkref <= 1;
    end else if (loading && ~loading_r)
        reset_nes <= 1;
    if (~sys_resetn)
        reset_nes <= 1;
end""", """`ifdef NFPGA
reg [2:0]  rst_s = 3'b111;
reg [17:0] rst_db = 0;          // ~12 ms debounce
reg        rst_btn = 0, rst_btn_r = 0;
always @(posedge clk) begin
    rst_s <= {rst_s[1:0], ~reset_btn_n};
    if (rst_s[2] == rst_btn) rst_db <= 0;
    else begin rst_db <= rst_db + 1'b1; if (&rst_db) rst_btn <= rst_s[2]; end
    rst_btn_r <= rst_btn;
end
`endif

always @(posedge clk) begin
    clkref <= ~clkref;
    if (~loading && loading_r) begin
        reset_nes <= 0;
        clkref <= 1;
    end else if (loading && ~loading_r)
        reset_nes <= 1;
`ifdef NFPGA
    if (rst_btn)
        reset_nes <= 1;
    else if (rst_btn_r && ~loading)
        reset_nes <= 0;
`endif
    if (~sys_resetn)
        reset_nes <= 1;
end""")
    # iosys ROM output goes through the cart-link mux
    s = rep(s, """    .rom_loading(loading), .rom_do(loader_do), .rom_do_valid(loader_do_valid), """,
            """`ifdef NFPGA
    .rom_loading(io_loading), .rom_do(io_do), .rom_do_valid(io_do_valid),
`else
    .rom_loading(loading), .rom_do(loader_do), .rom_do_valid(loader_do_valid),
`endif""")
    s = rep(s, """    .joy1(joy1_btns), .joy2(joy2_btns),\n""", """`ifdef NFPGA
    .joy1(joy1_btns & {12{~cart_active}}), .joy2(joy2_btns & {12{~cart_active}}),   // menu ignores pads while a cart plays
`else
    .joy1(joy1_btns), .joy2(joy2_btns),
`endif
""")
    s = rep(s, """    .overlay(overlay), .overlay_x(overlay_x), .overlay_y(overlay_y),
    .overlay_color(overlay_color),
    .clk_pixel(hclk)""", """`ifdef NFPGA
    .overlay(overlay & ~cart_active), .overlay_x(overlay_x), .overlay_y(overlay_y),
`else
    .overlay(overlay), .overlay_x(overlay_x), .overlay_y(overlay_y),
`endif
    .overlay_color(overlay_color),
    .clk_pixel(hclk)""")
    s = rep(s, """// For physical board, there's HDMI, iosys, joypads, and USB
wire overlay;                   // iosys controls overlay""", """// For physical board, there's HDMI, iosys, joypads, and USB
wire overlay;                   // iosys controls overlay

`ifdef NFPGA
// ---- nfpga: the cart reader streams the cartridge into the same ROM loader the SD menu uses
wire       io_loading, io_do_valid;
wire [7:0] io_do;
wire       link_loading, link_valid, cart_active, cart_sum_error;
wire [7:0] bt_pad1, bt_pad2;
cart_link cart_link (
    .clk(clk), .resetn(sys_resetn), .rx(link_rx), .busy(io_loading), .ready(link_ready),
    .loading(link_loading), .dout(link_do), .dout_valid(link_valid),
    .cart_active(cart_active), .sum_error(cart_sum_error),
    .sav_we(link_sav_we), .sav_off(link_sav_off), .eject(link_eject),
    .pad1(bt_pad1), .pad2(bt_pad2)
);
// wireless pads (Pico W) press the same buttons as the wired ones (joy*_btns are wired-OR)
assign joy1_btns = {4'b0, bt_pad1};
assign joy2_btns = {4'b0, bt_pad2};

// ---- nfpga: every write the game makes to a battery cart's save RAM goes back to the cart
reg link_loading_r = 0;
always @(posedge clk) link_loading_r <= link_loading;
save_mirror save_mirror (
    .clk(clk), .resetn(sys_resetn),
    .enable(cart_active & mapper_flags[25]),            // iNES "battery" bit
    .clear(link_loading & ~link_loading_r),
    .mem_addr(memory_addr_cpu), .mem_we(memory_write_cpu), .mem_din(memory_dout_cpu),
    .load_we(link_sav_we), .load_off(link_sav_off), .load_d(link_do),
    .tx(link_tx)
);
assign loading         = io_loading | link_loading;
assign loader_do       = link_loading ? link_do : io_do;
assign loader_do_valid = link_loading ? link_valid : io_do_valid;

// ---- nfpga: NTSC composite (2C02 waveform, two DAC samples per clock) and line audio
wire [3:0] cvbs_a, cvbs_b;
analog_video av (
    .clk(clk), .reset(~sys_resetn),
    .color(color), .cycle(cycle), .scanline(scanline),
    .overlay(1'b0), .overlay_x(), .overlay_y(), .overlay_color(15'd0),
    .vga_r(), .vga_g(), .vga_b(), .vga_hs(), .vga_vs(),
    .cvbs_a(cvbs_a), .cvbs_b(cvbs_b)
);
genvar cvi;
generate for (cvi = 0; cvi < 4; cvi = cvi + 1) begin : cvbs_ddr
    ODDR cv_oddr (.Q0(cvbs[cvi]), .Q1(), .D0(cvbs_a[cvi]), .D1(cvbs_b[cvi]), .TX(1'b0), .CLK(clk));
end endgenerate
reg [16:0] sd_acc = 0;          // first-order sigma-delta on the APU's unsigned 16-bit mix
reg        sd_out = 0;
always @(posedge clk) begin
    sd_acc <= {1'b0, sd_acc[15:0]} + {1'b0, sample};
    sd_out <= sd_acc[16];
end
assign audio_out = sd_out;
`endif""")
    # Zapper on port 2 and the Famicom expansion port: data inverted like the console's 74HC368s
    s = rep(s, """assign joypad1_data[0] = joypad_bits[0];
assign joypad2_data[0] = joypad_bits2[0];""", """`ifndef NFPGA
assign joypad1_data[0] = joypad_bits[0];
assign joypad2_data[0] = joypad_bits2[0];
`else
reg [1:0] zl_s = 2'b11, zt_s = 2'b11;
reg [5:0] ex_s1 = 6'h3f, ex_s2 = 6'h3f;           // {$4017 D4..D0, $4016 D1} from the expansion port
always @(posedge clk) begin
    zl_s <= {zl_s[0], zap_light}; zt_s <= {zt_s[0], zap_trig};
    ex_s1 <= {exp_j2, exp_j1d1}; ex_s2 <= ex_s1;
end
assign joypad1_data[0]   = joypad_bits[0];
assign joypad1_data[1]   = ~ex_s2[0];
assign joypad1_data[4:2] = 3'b0;
assign joypad2_data[0]   = joypad_bits2[0] | ~ex_s2[1];
assign joypad2_data[1]   = ~ex_s2[2];
assign joypad2_data[2]   = ~ex_s2[3];
assign joypad2_data[3]   = ~(zl_s[1] & ex_s2[4]);  // Zapper light (port 2) or expansion D3
assign joypad2_data[4]   = ~(zt_s[1] & ex_s2[5]);  // Zapper trigger (port 2) or expansion D4
// Famicom expansion port outputs: OUT0-2 ($4016 writes) and the two read strobes, live as the CPU makes them
reg [2:0] exo = 3'b000;
reg [1:0] exoe = 2'b11;
always @(posedge clk) begin exo <= joypad_out; exoe <= ~joypad_clock; end
assign exp_out  = exo;
assign exp_oe_n = exoe;
`endif""")
    return s


def patch_build(s):
    s = rep(s, """add_file -type verilog "src/apu.v"\n""", """add_file -type verilog "src/apu.v"
if {$dev eq "nano20k"} {
    add_file -type verilog "src/nfpga/cart_link.v"
    add_file -type verilog "src/nfpga/analog_video.v"
    add_file -type verilog "src/nfpga/save_mirror.v"
}
""")
    s = rep(s, """    # nano20k supports both controllers simultaneously
    set_option -output_base_name nestang_${dev}""", """    # nfpga build: SNES/NES pads, cart reader link, composite, audio, Zapper
    set_option -output_base_name nfpga_${dev}""")
    return s


def patch_gprj(s):
    s = rep(s, """        <File path="src/apu.v" type="file.verilog" enable="1"/>\n""",
            """        <File path="src/apu.v" type="file.verilog" enable="1"/>
        <File path="src/nfpga/cart_link.v" type="file.verilog" enable="1"/>
        <File path="src/nfpga/analog_video.v" type="file.verilog" enable="1"/>
        <File path="src/nfpga/save_mirror.v" type="file.verilog" enable="1"/>
""")
    return s


FILES = [("src/nano20k/config.v", patch_config), ("src/nano20k/nestang.cst", patch_cst),
         ("src/nestang_top.sv", patch_top), ("build.tcl", patch_build), ("nestang_nano20k.gprj", patch_gprj)]
tmp = tempfile.mkdtemp()
for rel, fn in FILES:
    a = os.path.join(tmp, "a", rel); b = os.path.join(tmp, "b", rel)
    os.makedirs(os.path.dirname(a), exist_ok=True); os.makedirs(os.path.dirname(b), exist_ok=True)
    src = open(os.path.join(UP, rel), newline="").read()
    open(a, "w", newline="").write(src)
    open(b, "w", newline="").write(fn(src))
d = subprocess.run(["diff", "-ruN", "a", "b"], cwd=tmp, capture_output=True, text=True).stdout
open(OUT, "w").write(d)
shutil.rmtree(tmp)
print(f"wrote {OUT} ({d.count(chr(10))} lines)")
