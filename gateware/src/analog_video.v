// ============================================================================
// nfpga analogue video: NTSC composite, the way the NES makes it (and VGA, 480p
// line-doubled, unless NFPGA_NO_VGA is defined; the Tang Nano 20K build leaves it out).
//
// Both are genlocked to the PPU: no frame buffer, one NES line of latency for VGA,
// none for composite.
//
// VGA. One NES line (341 dots x 4 clk = 1364 clk = 63.5 us) is exactly two VGA lines
//   (682 clk = 31.75 us, 31.47 kHz), so each NES line is written into a line buffer
//   and shown twice during the next NES line. 262 NES lines -> 524 VGA lines at 60.1 Hz.
//   Active 256 px x 2 clk, centred in the 640-pixel window. Negative syncs (640x480).
//   3 bits per colour through a resistor DAC; colours come from the same 2C02 palette
//   as HDMI.
//
// Composite. The 2C02 builds its video from a 12-phase square wave at the colour
//   subcarrier (master / 6 = 3.58 MHz), stepping on both edges of the master clock.
//   Here a 4-bit DAC is updated twice per clk (two samples per clock, sent with DDR
//   output registers), so every pixel, border, sync and colour burst sample is the
//   NES's own: hue = phase of the square wave, luma level = its low / high voltages
//   (NESdev "NTSC video"). The subcarrier phase runs freely across lines, which gives
//   the real console's 3-line dot crawl and its colour artifacts.
//
// The menu overlay (256 x 224, from iosys's second textdisp port, 2-clock latency)
// replaces the picture on both outputs while it is on. For composite its few colours
// are mapped to the nearest NES colours.
// ============================================================================
module analog_video (
    input            clk,          // 21.477 MHz
    input            reset,
    input      [5:0] color,        // PPU pixel, valid for dot (cycle, scanline)
    input      [8:0] cycle,        // 0..340
    input      [8:0] scanline,     // 0..261 (0-239 visible)

    input            overlay,      // menu on
    output     [7:0] overlay_x,
    output     [7:0] overlay_y,
    input     [14:0] overlay_color, // BGR5, 2 clocks after x/y

    output reg [2:0] vga_r, vga_g, vga_b,
    output reg       vga_hs, vga_vs,

    output reg [3:0] cvbs_a,       // composite DAC code, first half of the clock
    output reg [3:0] cvbs_b        //                     second half
);

// ---------------------------------------------------------------- 2C02 palette (RGB 3:3:3 for VGA)
function [8:0] pal9(input [5:0] c);
    reg [23:0] p;
    begin
        case (c)
        6'h00: p = 24'h545454; 6'h01: p = 24'h001e74; 6'h02: p = 24'h081090; 6'h03: p = 24'h300088;
        6'h04: p = 24'h440064; 6'h05: p = 24'h5c0030; 6'h06: p = 24'h540400; 6'h07: p = 24'h3c1800;
        6'h08: p = 24'h202a00; 6'h09: p = 24'h083a00; 6'h0a: p = 24'h004000; 6'h0b: p = 24'h003c00;
        6'h0c: p = 24'h00323c; 6'h10: p = 24'h989698; 6'h11: p = 24'h084cc4; 6'h12: p = 24'h3032ec;
        6'h13: p = 24'h5c1ee4; 6'h14: p = 24'h8814b0; 6'h15: p = 24'ha01464; 6'h16: p = 24'h982220;
        6'h17: p = 24'h783c00; 6'h18: p = 24'h545a00; 6'h19: p = 24'h287200; 6'h1a: p = 24'h087c00;
        6'h1b: p = 24'h007628; 6'h1c: p = 24'h006678; 6'h20: p = 24'heceeec; 6'h21: p = 24'h4c9aec;
        6'h22: p = 24'h787cec; 6'h23: p = 24'hb062ec; 6'h24: p = 24'he454ec; 6'h25: p = 24'hec58b4;
        6'h26: p = 24'hec6a64; 6'h27: p = 24'hd48820; 6'h28: p = 24'ha0aa00; 6'h29: p = 24'h74c400;
        6'h2a: p = 24'h4cd020; 6'h2b: p = 24'h38cc6c; 6'h2c: p = 24'h38b4cc; 6'h2d: p = 24'h3c3c3c;
        6'h30: p = 24'heceeec; 6'h31: p = 24'ha8ccec; 6'h32: p = 24'hbcbcec; 6'h33: p = 24'hd4b2ec;
        6'h34: p = 24'hecaeec; 6'h35: p = 24'hecaed4; 6'h36: p = 24'hecb4b0; 6'h37: p = 24'he4c490;
        6'h38: p = 24'hccd278; 6'h39: p = 24'hb4de78; 6'h3a: p = 24'ha8e290; 6'h3b: p = 24'h98e2b4;
        6'h3c: p = 24'ha0d6e4; 6'h3d: p = 24'ha0a2a0;
        default: p = 24'h000000;
        endcase
        pal9 = {p[23:21], p[15:13], p[7:5]};
    end
endfunction

// overlay colour (BGR5) -> nearest NES colour, for composite
function [5:0] ov2nes(input [14:0] c);
    reg [2:0] r, g, b;
    begin
        r = c[4:2]; g = c[9:7]; b = c[14:12];
        if (r < 2 && g < 2 && b < 2)  ov2nes = 6'h0F;   // black
        else if (r >= 4 && g >= 6)    ov2nes = 6'h38;   // yellow (text)
        else if (r >= 4 && g >= 3)    ov2nes = 6'h27;   // orange (cursor)
        else if (r >= 4)              ov2nes = 6'h16;   // red (logo)
        else if (g >= 4)              ov2nes = 6'h2A;   // green
        else if (b >= 4)              ov2nes = 6'h12;   // blue
        else                          ov2nes = 6'h00;   // grey
    end
endfunction

// ---------------------------------------------------------------- pixel + overlay, per NES dot
wire visible = (scanline < 9'd240) && (cycle < 9'd256);
assign overlay_x = cycle[7:0];
assign overlay_y = scanline[7:0] - 8'd8;
wire ov_area = (scanline >= 9'd8) && (scanline < 9'd232);
reg [5:0] color_d1, color_d2;
reg visible_d1, visible_d2, ov_area_d1, ov_area_d2;
always @(posedge clk) begin
    color_d1 <= color;  color_d2 <= color_d1;
    visible_d1 <= visible; visible_d2 <= visible_d1;
    ov_area_d1 <= ov_area; ov_area_d2 <= ov_area_d1;
end
// the pixel as both outputs should show it (2 clocks after the dot starts)
wire [5:0] pix_nes = !visible_d2 ? 6'h0F : overlay ? (ov_area_d2 ? ov2nes(overlay_color) : 6'h0F) : color_d2;
wire [8:0] pix_rgb = !visible_d2 ? 9'd0 :
                     overlay ? (ov_area_d2 ? {overlay_color[4:2], overlay_color[9:7], overlay_color[14:12]} : 9'd0) :
                     pal9(color_d2);

// ---------------------------------------------------------------- VGA line doubler
reg [8:0] cyc_d1, cyc_d2, sl_d1, sl_d2;
always @(posedge clk) begin
    cyc_d1 <= cycle; cyc_d2 <= cyc_d1; sl_d1 <= scanline; sl_d2 <= sl_d1;
end
`ifdef NFPGA_NO_VGA
// composite only (Tang Nano 20K build): no line buffer, VGA outputs held idle
always @(posedge clk) begin {vga_r, vga_g, vga_b} <= 9'd0; vga_hs <= 1'b1; vga_vs <= 1'b1; end
`else
reg [8:0] lbuf [0:511];                // two lines of 256 pixels, RGB 3:3:3
reg [1:0] sub;                         // clock within the dot
always @(posedge clk) begin
    sub <= (cycle != cyc_d1) ? 2'd0 : sub + 1'b1;
    // write the last clock of each visible dot (overlay data has settled by then)
    if (visible_d2 && sub == 2'd2) lbuf[{sl_d2[0], cyc_d2[7:0]}] <= pix_rgb;
end

// VGA counters: restart at the start of every NES line, two VGA lines per NES line
localparam HS_LEN = 82, H_ACT0 = 140, H_ACT1 = 140 + 512, HALF = 682;
reg [10:0] hc = 0;
reg        half = 0;                   // 0 = first VGA copy of the line, 1 = second
reg [8:0]  nl = 0;                     // NES line being written now
wire line_start = (cycle == 9'd0) && (cyc_d1 != 9'd0);
always @(posedge clk) begin
    if (line_start) begin hc <= 0; half <= 0; nl <= scanline; end
    else if (hc == HALF - 1) begin hc <= 0; half <= 1'b1; end
    else hc <= hc + 1'b1;
end
// shown line = previous NES line. Active VGA lines while NES lines 1..240 are being written.
wire [8:0] shown = nl - 1'b1;
wire v_active = (nl >= 9'd1) && (nl <= 9'd240);
wire v_sync   = (nl == 9'd246);                          // 2 VGA lines
wire h_active = (hc >= H_ACT0) && (hc < H_ACT1);
wire [7:0] px = (hc - H_ACT0) >> 1;
reg [8:0] rd;
reg act_d;
always @(posedge clk) begin
    rd <= lbuf[{shown[0], px}];
    act_d <= v_active && h_active;
    vga_hs <= ~(hc < HS_LEN);
    vga_vs <= ~v_sync;
    {vga_r, vga_g, vga_b} <= act_d ? rd : 9'd0;
    if (reset) begin {vga_r, vga_g, vga_b} <= 0; end
end
`endif

// ---------------------------------------------------------------- composite
// DAC codes for the 2C02's output voltages (NESdev, terminated): code = (V - 48 mV) / 70 mV
localparam [3:0] SYNC = 4'd0, BURST_LO = 4'd1, BURST_HI = 4'd7, BLACK = 4'd4;   // 48, 148, 524, 312 mV
function [3:0] lo(input [1:0] l); lo = (l == 0) ? 4'd3 : (l == 1) ? 4'd4 : (l == 2) ? 4'd7 : 4'd12; endfunction
function [3:0] hi(input [1:0] l); hi = (l == 0) ? 4'd8 : (l == 1) ? 4'd11 : 4'd15; endfunction   // 616, 840, 1100 mV
function in_phase(input [3:0] hue, input [3:0] ph);   // (hue + phase) mod 12 < 6
    reg [4:0] s;
    begin s = hue + ph; if (s >= 12) s = s - 12; if (s >= 12) s = s - 12; in_phase = s < 6; end
endfunction
function [3:0] level(input [5:0] c, input [3:0] ph);
    reg [3:0] hue; reg [1:0] l;
    begin
        hue = c[3:0]; l = c[5:4];
        if (hue > 4'd13) begin hue = 4'd13; l = 2'd1; end       // $xE/$xF: black
        if (hue == 4'd0)       level = hi(l);
        else if (hue == 4'd13) level = lo(l);
        else                   level = in_phase(hue, ph) ? hi(l) : lo(l);
    end
endfunction

reg [3:0] ph = 0;                      // subcarrier phase in half-clocks, 0..11 (steps of 2 per clk)
always @(posedge clk) ph <= (ph >= 4'd10) ? 4'd0 : ph + 4'd2;

// position in the line, from the dot being shown (2 clocks behind the PPU, like pix_nes)
wire [8:0] d = cyc_d2;
wire [8:0] s = sl_d2;
wire vsync_line = (s >= 9'd244) && (s <= 9'd246);
wire in_sync  = (d >= 9'd276) && (d < 9'd301);
wire in_burst = (d >= 9'd305) && (d < 9'd320);
wire in_pic   = (d < 9'd256) && (s < 9'd240);

always @(posedge clk) begin
    if (reset) begin cvbs_a <= BLACK; cvbs_b <= BLACK; end
    else if (vsync_line) begin                       // broad pulses: sync, black at the hsync slot
        cvbs_a <= in_sync ? BLACK : SYNC; cvbs_b <= in_sync ? BLACK : SYNC;
    end else if (in_sync) begin
        cvbs_a <= SYNC; cvbs_b <= SYNC;
    end else if (in_burst) begin                     // colour burst = hue 8
        cvbs_a <= in_phase(4'd8, ph) ? BURST_HI : BURST_LO;
        cvbs_b <= in_phase(4'd8, ph + 4'd1) ? BURST_HI : BURST_LO;
    end else if (in_pic) begin
        cvbs_a <= level(pix_nes, ph);
        cvbs_b <= level(pix_nes, ph + 4'd1);
    end else begin                                   // borders, porches
        cvbs_a <= BLACK; cvbs_b <= BLACK;
    end
end

endmodule
