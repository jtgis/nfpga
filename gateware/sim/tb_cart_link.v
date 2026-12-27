// cart_link unit test (Icarus): sends frames bit by bit at the reader's baud rate
// (with the Pico's real 0.13 % clock mismatch and random idle gaps) and checks
// every byte, the loading window, cart_active and the checksum flag.
`timescale 1ns/1ps
module tb;
reg clk = 0; always #23.28 clk = ~clk;          // 21.477 MHz
reg resetn = 0, rx = 1, busy = 0;
wire ready, loading, dout_valid, cart_active, sum_error, sav_we, eject;
wire [7:0] pad1, pad2;
wire [15:0] sav_off;
wire [7:0] dout;
cart_link #(.CLKS_PER_BIT(8), .READY_DELAY(22'd200), .PAD_AGE_BITS(13)) dut (
    .clk(clk), .resetn(resetn), .rx(rx), .busy(busy), .ready(ready),
    .loading(loading), .dout(dout), .dout_valid(dout_valid), .cart_active(cart_active), .sum_error(sum_error),
    .sav_we(sav_we), .sav_off(sav_off), .eject(eject), .pad1(pad1), .pad2(pad2));

real bit_ns = 1.0e9 / 2688172.0;                // the Pico's actual baud (125 MHz / 16 / (2 + 58/64))
task send_byte(input [7:0] b);
    integer i;
    begin
        rx = 0; #(bit_ns);
        for (i = 0; i < 8; i = i + 1) begin rx = b[i]; #(bit_ns); end
        rx = 1; #(bit_ns);
        if ($urandom % 8 == 0) #(bit_ns * ($urandom % 5));     // occasional idle gap
    end
endtask

integer N, S = 0, i, errors = 0, got = 0, loads = 0, sgot = 0, ejects = 0;
reg [7:0] img [0:70000];
reg [7:0] sav [0:8191];
always @(posedge clk) if (sav_we) begin
    if (dout !== sav[sgot] || sav_off != sgot) begin errors = errors + 1; if (errors < 5) $display("save %0d: got %02x@%0d", sgot, dout, sav_off); end
    if (!loading) begin errors = errors + 1; $display("save outside loading"); end
    sgot = sgot + 1;
end
always @(posedge clk) if (eject) ejects = ejects + 1;
reg [15:0] s;
always @(posedge clk) if (dout_valid) begin
    if (dout !== img[got]) begin errors = errors + 1; if (errors < 5) $display("byte %0d: got %02x want %02x", got, dout, img[got]); end
    if (!loading) begin errors = errors + 1; $display("data outside loading"); end
    got = got + 1;
end
reg loading_r = 0;
always @(posedge clk) begin loading_r <= loading; if (loading && !loading_r) loads = loads + 1; end

task send_frame(input integer n, input corrupt);
    begin
        send_byte("x"); send_byte("N"); send_byte("F"); send_byte("E"); send_byte("x"); send_byte("N"); send_byte("N"); send_byte("F"); send_byte("C"); send_byte("R");   // junk + resync
        send_byte(n[7:0]); send_byte(n[15:8]); send_byte(n[23:16]); send_byte(n[31:24]);
        send_byte(S[7:0]); send_byte(S[15:8]);
        s = 0;
        for (i = 0; i < n; i = i + 1) begin send_byte(img[i]); s = s + img[i]; end
        for (i = 0; i < S; i = i + 1) begin send_byte(sav[i]); s = s + sav[i]; end
        if (corrupt) s = s ^ 16'h0100;
        send_byte(s[7:0]); send_byte(s[15:8]);
        #2000;
    end
endtask

initial begin
    N = 16 + 16384 + 8192;                      // an NROM-128-sized image with an 8 KB save
    S = 8192;
    for (i = 0; i < N; i = i + 1) img[i] = $urandom;
    for (i = 0; i < S; i = i + 1) sav[i] = $urandom;
    img[0] = "N"; img[1] = "E"; img[2] = "S"; img[3] = 8'h1A;
    #500 resetn = 1;
    wait (ready);
    $display("ready after reset");
    send_frame(N, 0);
    if (got != N) begin errors = errors + 1; $display("received %0d of %0d bytes", got, N); end
    if (!cart_active) begin errors = errors + 1; $display("cart_active not set"); end
    if (sum_error) begin errors = errors + 1; $display("false checksum error"); end
    if (ready) begin errors = errors + 1; $display("still ready after a cart loaded"); end
    if (loads != 1) begin errors = errors + 1; $display("loading pulses: %0d", loads); end
    if (sgot != S) begin errors = errors + 1; $display("save bytes %0d of %0d", sgot, S); end
    // pulling the cart sends NFEJ: one eject pulse
    send_byte("N"); send_byte("F"); send_byte("E"); send_byte("J"); #2000;
    if (ejects != 1) begin errors = errors + 1; $display("eject pulses: %0d", ejects); end
    S = 0;
    // a corrupted frame after reset sets sum_error
    resetn = 0; #200 resetn = 1; got = 0; wait (ready);
    N = 600; send_frame(N, 1);
    if (!sum_error) begin errors = errors + 1; $display("checksum error not flagged"); end
    // while the SD menu is busy, frames are ignored
    resetn = 0; #200 resetn = 1; got = 0; busy = 1; #20000;
    if (ready) begin errors = errors + 1; $display("ready while busy"); end
    send_frame(100, 0);
    if (got != 0) begin errors = errors + 1; $display("accepted a frame while busy"); end
    // wireless pads: accepted while a game plays and while the SD menu is busy, bad checksum ignored, released on silence
    send_byte("N"); send_byte("F"); send_byte("P"); send_byte("D"); send_byte(8'h81); send_byte(8'h08); send_byte(8'h81 ^ 8'h08 ^ 8'h5A); #1000;
    if (pad1 !== 8'h81 || pad2 !== 8'h08) begin errors = errors + 1; $display("pads frame not taken: %02x %02x", pad1, pad2); end
    send_byte("N"); send_byte("F"); send_byte("P"); send_byte("D"); send_byte(8'hFF); send_byte(8'hFF); send_byte(8'h00); #1000;
    if (pad1 !== 8'h81 || pad2 !== 8'h08) begin errors = errors + 1; $display("pads frame with a bad check was taken"); end
    send_byte("N"); send_byte("N"); send_byte("F"); send_byte("P"); send_byte("D"); send_byte(8'h00); send_byte(8'h40); send_byte(8'h40 ^ 8'h5A); #1000;
    if (pad1 !== 8'h00 || pad2 !== 8'h40) begin errors = errors + 1; $display("second pads frame: %02x %02x", pad1, pad2); end
    #(47 * 8192 + 5000);
    if (pad1 !== 8'h00 || pad2 !== 8'h00) begin errors = errors + 1; $display("pads not released after silence"); end
    if (got != 0 || loading) begin errors = errors + 1; $display("pads frames disturbed the loader"); end
    if (errors == 0) $display("PASS cart_link: 24592-byte image + 8 KB save received exactly, eject, checksum checked, busy respected, wireless pads");
    else $display("FAIL cart_link: %0d errors", errors);
    $finish;
end
endmodule
