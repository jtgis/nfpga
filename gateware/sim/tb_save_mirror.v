// save_mirror unit test (Icarus): drives NES CPU writes the way NESTang's memory
// port sees them (strobe held for a CPU cycle, back-to-back RMW writes, an 8 KB
// clear loop at full CPU speed), decodes the UART like the Pico does and applies
// each byte to a model cartridge. At the end the cart must equal the game's RAM.
`timescale 1ns/1ps
module tb;
reg clk = 0; always #23.28 clk = ~clk;
reg resetn = 0, enable = 0, clear = 0, mem_we = 0, load_we = 0;
reg [21:0] mem_addr = 0; reg [7:0] mem_din = 0;
reg [15:0] load_off = 0; reg [7:0] load_d = 0;
wire tx;
save_mirror dut (.clk(clk), .resetn(resetn), .enable(enable), .clear(clear),
    .mem_addr(mem_addr), .mem_we(mem_we), .mem_din(mem_din),
    .load_we(load_we), .load_off(load_off), .load_d(load_d), .tx(tx));

reg [7:0] game [0:8191];   // what the game's save RAM holds
reg [7:0] cart [0:8191];   // what the cartridge holds (reader applies received bytes)
integer i, j, errors = 0, rx_count = 0;

// ---- receiver (Pico model): 8 clocks per bit
reg [7:0] b0, b1;
integer k;
reg [7:0] rb;
task rx_byte(output [7:0] v);
    begin
        @(negedge tx);
        repeat (12) @(posedge clk);          // middle of bit 0 = 1.5 bits after start edge
        for (k = 0; k < 8; k = k + 1) begin v[k] = tx; repeat (8) @(posedge clk); end
        if (tx !== 1'b1) begin errors = errors + 1; $display("bad stop bit"); end
    end
endtask
initial begin : rx
    reg [7:0] a, b, c;
    forever begin
        rx_byte(a);
        if (!a[7]) begin errors = errors + 1; $display("lost sync %02x", a); end
        else begin
            rx_byte(b); rx_byte(c);
            cart[{a[6:0], b[6:1]}] = {b[0], c[6:0]};
            rx_count = rx_count + 1;
        end
    end
end

// ---- one CPU write: strobe held 12 clocks, data settles part way through
task cpu_write(input [12:0] off, input [7:0] d);
    begin
        @(posedge clk); mem_we <= 1; mem_addr <= {9'b11_1100_000, off}; mem_din <= 8'hxx;
        repeat (3) @(posedge clk); mem_din <= d;
        repeat (9) @(posedge clk); mem_we <= 0;
        game[off] = d;
    end
endtask
task cpu_rmw(input [12:0] off, input [7:0] d);   // dummy write of the old value, then the new
    begin
        @(posedge clk); mem_we <= 1; mem_addr <= {9'b11_1100_000, off}; mem_din <= game[off];
        repeat (12) @(posedge clk); mem_din <= d;
        repeat (12) @(posedge clk); mem_we <= 0;
        game[off] = d;
    end
endtask
task other_write;   // a write elsewhere (PRG ROM area / mapper register) must be ignored
    begin
        @(posedge clk); mem_we <= 1; mem_addr <= 22'h001234; mem_din <= 8'h55;
        repeat (12) @(posedge clk); mem_we <= 0;
    end
endtask

initial begin
    for (i = 0; i < 8192; i = i + 1) begin game[i] = $urandom; cart[i] = game[i]; end
    #500 resetn = 1;
    repeat (8300) @(posedge clk);
    // the cart's save arrives during loading: written to the shadow, never sent back
    for (i = 0; i < 8192; i = i + 1) begin
        @(posedge clk); load_we <= 1; load_off <= i; load_d <= game[i];
        @(posedge clk); load_we <= 0;
    end
    enable = 1;
    repeat (20000) @(posedge clk);
    if (rx_count != 0) begin errors = errors + 1; $display("loaded save was echoed (%0d)", rx_count); end
    // play: scattered writes, RMW, writes elsewhere
    for (i = 0; i < 300; i = i + 1) begin
        case ($urandom % 3)
        0: cpu_write($urandom, $urandom);
        1: cpu_rmw($urandom % 64, $urandom);
        2: other_write;
        endcase
        repeat ($urandom % 200) @(posedge clk);
    end
    // a save routine clearing all 8 KB as fast as the CPU can, then writing a pattern
    for (i = 0; i < 8192; i = i + 1) begin cpu_write(i, 8'h00); repeat (3) @(posedge clk); end
    for (i = 0; i < 8192; i = i + 7) cpu_write(i, i ^ 8'h3C);
    repeat (8192 * 240 + 50000) @(posedge clk);    // let the mirror drain
    for (i = 0; i < 8192; i = i + 1) if (cart[i] !== game[i]) begin
        errors = errors + 1; if (errors < 6) $display("cart[%0d] = %02x, game has %02x", i, cart[i], game[i]);
    end
    if (errors == 0) $display("PASS save_mirror: cart matches the game's 8 KB save RAM after %0d mirrored writes", rx_count);
    else $display("FAIL save_mirror: %0d errors", errors);
    $finish;
end
endmodule
