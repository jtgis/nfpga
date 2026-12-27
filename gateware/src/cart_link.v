// ============================================================================
// nfpga cart link: receives a cartridge image from the cart reader (a Raspberry
// Pi Pico) over one UART wire and feeds it to NESTang's ROM loader, exactly as
// the SD-card menu does.
//
// Line: 8N1, LSB first, BAUD = clk / CLKS_PER_BIT (21.477 MHz / 8 = 2.685 Mbaud).
// Frames from the reader:
//   cart:  "NFCR"            4 sync bytes
//          image length      4 bytes, little endian: bytes of iNES image to follow
//          save length       2 bytes, little endian: bytes of battery save RAM (0 = none)
//          image             the .nes file: 16-byte iNES/NES 2.0 header, PRG, CHR
//          save              the cartridge's save RAM as read from the cart
//          sum               2 bytes, little endian: 16-bit sum of image + save bytes
//   eject: "NFEJ"            cart pulled out: the top level resets to the SD menu
//   pads:  "NFPD" p1 p2 chk  wireless pads (Pico W): buttons of players 1 and 2, bit 0..7 =
//                            A B Select Start Up Down Left Right, chk = p1 ^ p2 ^ 8'h5A.
//                            Sent on every change and at least every 50 ms; the buttons
//                            are released if no pads frame arrives for ~0.4 s.
//
// While the frame streams in, `loading` is high. Each image byte is presented on
// dout with a one-clock dout_valid (to the ROM loader); each save byte on dout
// with sav_we and its offset on sav_off (written into the game's PRG-RAM, so the
// game starts with the cart's own save). `cart_active` goes high once a whole
// frame has been received (the top level then hides the SD menu); `sum_error`
// goes high if the checksum did not match (the game still runs, the LED tells).
//
// `ready` tells the reader the console is up and listening: it is low during
// reset and for ~0.5 s after, and while the SD menu is loading a file.
// ============================================================================
module cart_link #(
    parameter CLKS_PER_BIT = 8,
    parameter READY_DELAY  = 22'd2_000_000,      // ~93 ms at 21.477 MHz, x5 below
    parameter PAD_AGE_BITS = 23                  // wireless pads released after 2^23 clocks (~0.4 s) of silence
)(
    input            clk,
    input            resetn,
    input            rx,            // from the reader (idle high)
    input            busy,          // SD menu is loading a ROM: don't start
    output           ready,         // to the reader
    output reg       loading = 1'b0,
    output reg [7:0] dout = 8'd0,
    output reg       dout_valid = 1'b0,
    output reg       cart_active = 1'b0,
    output reg       sum_error = 1'b0,
    output reg       sav_we = 1'b0,
    output reg [15:0] sav_off = 16'd0,
    output reg       eject = 1'b0,      // one-clock pulse
    output reg [7:0] pad1 = 8'd0,       // wireless pad buttons (A B Sel Start U D L R)
    output reg [7:0] pad2 = 8'd0
);

// ---------------------------------------------------------------- ready
reg [2:0]  rdy_stage = 0;
reg [21:0] rdy_cnt = 0;
always @(posedge clk) begin
    if (!resetn) begin rdy_cnt <= 0; rdy_stage <= 0; end
    else if (rdy_stage != 3'd5) begin
        rdy_cnt <= rdy_cnt + 1'b1;
        if (rdy_cnt == READY_DELAY) begin rdy_cnt <= 0; rdy_stage <= rdy_stage + 1'b1; end
    end
end
assign ready = (rdy_stage == 3'd5) && !busy && !cart_active;

// ---------------------------------------------------------------- UART receiver
reg [2:0] rx_s = 3'b111;
always @(posedge clk) rx_s <= {rx_s[1:0], rx};
wire rxd = rx_s[2];

localparam HALF = CLKS_PER_BIT / 2;
reg [7:0] bcnt = 0;      // clocks within a bit
reg [3:0] bitn = 0;      // 0 = idle, 1 = start, 2..9 = data, 10 = stop
reg [7:0] shreg = 0;
reg       byte_stb = 0;
reg [7:0] byte_val = 0;
always @(posedge clk) begin
    byte_stb <= 1'b0;
    if (!resetn) begin bitn <= 0; bcnt <= 0; end
    else if (bitn == 0) begin
        if (!rxd) begin bitn <= 1; bcnt <= 0; end          // falling edge: start bit
    end else begin
        bcnt <= bcnt + 1'b1;
        if (bitn == 1 && bcnt == HALF - 1) begin            // middle of the start bit
            bcnt <= 0;
            if (rxd) bitn <= 0;                             // glitch, not a start bit
            else bitn <= 2;
        end else if (bitn != 1 && bcnt == CLKS_PER_BIT - 1) begin   // middle of a data/stop bit
            bcnt <= 0;
            if (bitn == 10) begin
                bitn <= 0;
                if (rxd) begin byte_stb <= 1'b1; byte_val <= shreg; end   // good stop bit
            end else begin
                shreg <= {rxd, shreg[7:1]};
                bitn <= bitn + 1'b1;
            end
        end
    end
end

// ---------------------------------------------------------------- framing
localparam S_SYNC = 0, S_LEN = 1, S_DATA = 2, S_SUM = 3, S_SAVE = 4;
reg [2:0]  st = S_SYNC;
reg [2:0]  idx = 0;
reg  [1:0] kind = 0;                 // third sync byte: 0 'C' (cart), 1 'E' (eject), 2 'P' (pads)
reg  [7:0] p1_rx = 0, p2_rx = 0;
reg [PAD_AGE_BITS-1:0] pad_age = 0;              // clocks since the last pads frame
localparam S_PAD = 5;
reg [31:0] len = 0, left = 0;
reg [15:0] slen = 0;
reg [15:0] sum = 0, sum_rx = 0;
reg [23:0] idle = 0;                 // abandon a frame after ~0.8 s of silence

always @(posedge clk) begin
    dout_valid <= 1'b0;
    sav_we <= 1'b0;
    eject <= 1'b0;
    if (!resetn) begin
        st <= S_SYNC; idx <= 0; loading <= 1'b0; cart_active <= 1'b0; sum_error <= 1'b0; idle <= 0;
        pad1 <= 8'd0; pad2 <= 8'd0; pad_age <= 0;
    end else begin
        if (&pad_age) begin pad1 <= 8'd0; pad2 <= 8'd0; end else pad_age <= pad_age + 1'b1;
        idle <= byte_stb ? 24'd0 : (idle == 24'hFFFFFF ? idle : idle + 1'b1);
        if (idle == 24'hFFFFFF && st != S_SYNC) begin st <= S_SYNC; idx <= 0; loading <= 1'b0; end
        if (byte_stb) case (st)
        S_SYNC: begin                                        // cart and eject frames are ignored while the SD menu loads
            if      (idx == 0 && byte_val == "N") idx <= 1;
            else if (idx == 1 && byte_val == "F") idx <= 2;
            else if (idx == 2 && byte_val == "C") begin idx <= 3; kind <= 2'd0; end
            else if (idx == 2 && byte_val == "E") begin idx <= 3; kind <= 2'd1; end
            else if (idx == 2 && byte_val == "P") begin idx <= 3; kind <= 2'd2; end
            else if (idx == 3 && kind == 2'd0 && byte_val == "R" && !busy) begin st <= S_LEN; idx <= 0; end
            else if (idx == 3 && kind == 2'd1 && byte_val == "J") begin idx <= 0; if (cart_active && !busy) eject <= 1'b1; end
            else if (idx == 3 && kind == 2'd2 && byte_val == "D") begin st <= S_PAD; idx <= 0; end
            else idx <= (byte_val == "N") ? 3'd1 : 3'd0;
        end
        S_PAD: begin
            idx <= idx + 1'b1;
            if (idx == 3'd0) p1_rx <= byte_val;
            else if (idx == 3'd1) p2_rx <= byte_val;
            else begin
                st <= S_SYNC; idx <= 0;
                if (byte_val == (p1_rx ^ p2_rx ^ 8'h5A)) begin pad1 <= p1_rx; pad2 <= p2_rx; pad_age <= 0; end
            end
        end
        S_LEN: begin                                         // 4 bytes image length, 2 bytes save length
            if (idx < 4) len  <= {byte_val, len[31:8]};
            else         slen <= {byte_val, slen[15:8]};
            idx <= idx + 1'b1;
            if (idx == 3'd5) begin
                left <= len;
                st <= (len != 0) ? S_DATA : S_SUM; idx <= 0; sum <= 0;
                sav_off <= 16'hFFFF;
                loading <= 1'b1;
            end
        end
        S_DATA: begin
            dout <= byte_val; dout_valid <= 1'b1;
            sum <= sum + byte_val;
            left <= left - 1'b1;
            if (left == 32'd1) st <= (slen != 0) ? S_SAVE : S_SUM;
        end
        S_SAVE: begin
            dout <= byte_val; sav_we <= 1'b1; sav_off <= sav_off + 1'b1;
            sum <= sum + byte_val;
            slen <= slen - 1'b1;
            if (slen == 16'd1) st <= S_SUM;
        end
        S_SUM: begin
            sum_rx <= {byte_val, sum_rx[15:8]};
            idx <= idx + 1'b1;
            if (idx == 3'd1) begin
                st <= S_SYNC; idx <= 0;
                loading <= 1'b0;
                cart_active <= 1'b1;
                sum_error <= ({byte_val, sum_rx[15:8]} != sum);
            end
        end
        endcase
    end
end

endmodule
