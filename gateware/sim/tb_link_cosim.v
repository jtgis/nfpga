// Co-simulation: the exact frame the reader firmware produced for a model SNROM
// cart with a battery save (reader/test/frame_snrom.bin) goes into cart_link at
// the Pico's baud rate; the bytes reaching the ROM loader and the PRG-RAM writes
// must be the file's image and save.
`timescale 1ns/1ps
module tb;
reg clk = 0; always #23.28 clk = ~clk;
reg resetn = 0, rx = 1;
wire ready, loading, dout_valid, cart_active, sum_error, sav_we, eject;
wire [7:0] dout; wire [15:0] sav_off;
cart_link #(.READY_DELAY(22'd200)) dut (.clk(clk), .resetn(resetn), .rx(rx), .busy(1'b0), .ready(ready),
    .loading(loading), .dout(dout), .dout_valid(dout_valid), .cart_active(cart_active), .sum_error(sum_error),
    .sav_we(sav_we), .sav_off(sav_off), .eject(eject));
real bit_ns = 1.0e9 / 2688172.0;
reg [7:0] f [0:600000];
integer k, n, fd, i, img = 0, sav = 0, errors = 0, ilen, slen;
always @(posedge clk) begin
    if (dout_valid) begin if (dout !== f[10 + img]) errors = errors + 1; img = img + 1; end
    if (sav_we) begin if (dout !== f[10 + ilen + sav] || sav_off != sav) errors = errors + 1; sav = sav + 1; end
end
initial begin
    fd = $fopen(`FRAME, "rb"); n = $fread(f, fd); $fclose(fd);
    ilen = f[4] | f[5] << 8 | f[6] << 16; slen = f[8] | f[9] << 8;
    #500 resetn = 1; wait (ready);
    for (i = 0; i < n; i = i + 1) begin
        rx = 0; #(bit_ns);
        for (k = 0; k < 8; k = k + 1) begin rx = f[i][k]; #(bit_ns); end
        rx = 1; #(bit_ns);
    end
    #3000;
    if (img != ilen || sav != slen || errors || !cart_active || sum_error)
        $display("FAIL co-sim: image %0d/%0d save %0d/%0d errors %0d active %b sum_error %b", img, ilen, sav, slen, errors, cart_active, sum_error);
    else $display("PASS co-sim: reader frame (%0d-byte SNROM image + %0d-byte save) received by the console exactly", ilen, slen);
    $finish;
end
endmodule
