// ============================================================================
// nfpga save mirror: keeps the cartridge's battery save RAM in step with the
// game. Every byte the game writes to its save RAM ($6000-$7FFF, which NESTang
// keeps in SDRAM at 0x3C0000) is sent back to the cart reader, which writes it
// into the real cartridge. Saves therefore live in the cart, exactly as on an NES.
//
// A shadow copy of the 8 KB save RAM sits in block RAM with a "dirty" bit per
// byte. Game writes set the byte and its dirty bit; a scanner sweeps the shadow
// and sends each dirty byte, clearing the bit. However fast the game writes
// (a save routine clearing 8 KB in a tight loop) nothing is lost: repeated
// writes to one byte merge, and the reader is sent the latest value.
//
// To the reader: UART 8N1 at clk / CLKS_PER_BIT, three bytes per saved byte,
// self-synchronising (only the first has bit 7 set):
//     {1, off[12:6]}   {0, off[5:0], data[7]}   {0, data[6:0]}
// ============================================================================
module save_mirror #(
    parameter CLKS_PER_BIT = 8
)(
    input             clk,
    input             resetn,
    input             enable,       // a battery-backed cart is playing
    input             clear,        // a new cart is loading: forget everything
    // NES CPU side of NESTang's memory (sdram_nes port B)
    input      [21:0] mem_addr,
    input             mem_we,
    input       [7:0] mem_din,
    // the cart's save, as loaded at start (not sent back)
    input             load_we,
    input      [15:0] load_off,
    input       [7:0] load_d,
    output            tx
);

// ---------------------------------------------------------------- game write events
// The CPU's write strobe is held for the whole CPU cycle, and a read-modify-write
// instruction writes twice in a row; take the last value when the strobe ends or
// moves to another address.
wire       is_save = mem_we && mem_addr[21:13] == 9'b11_1100_000;
reg        w_act = 0;
reg [12:0] w_off = 0;
reg  [7:0] w_d = 0;
reg        ev = 0;
reg        ev_dirty = 0;
reg [12:0] ev_off = 0;
reg  [7:0] ev_d = 0;
always @(posedge clk) begin
    ev <= 1'b0;
    w_act <= is_save;
    if (is_save) begin w_off <= mem_addr[12:0]; w_d <= mem_din; end
    if (w_act && (!is_save || mem_addr[12:0] != w_off)) begin
        ev <= enable; ev_dirty <= 1'b1; ev_off <= w_off; ev_d <= w_d;
    end
    if (load_we && load_off[15:13] == 3'd0) begin
        ev <= 1'b1; ev_dirty <= 1'b0; ev_off <= load_off[12:0]; ev_d <= load_d;
    end
end

// ---------------------------------------------------------------- shadow: 8192 x {dirty, data}
reg  [8:0] mem [0:8191];
reg        m_we;
reg [12:0] m_addr;
reg  [8:0] m_din;
reg  [8:0] m_q;
always @(posedge clk) begin
    if (m_we) mem[m_addr] <= m_din;
    m_q <= mem[m_addr];
end

// ---------------------------------------------------------------- scanner
localparam S_RD = 0, S_CHK = 1, S_CLR = 2;
reg [1:0]  st = S_CLR;
reg [12:0] ptr = 0;
reg        tx_go = 0;
reg [20:0] tx_word = 0;
wire       tx_busy;

always @(*) begin
    m_we = 1'b0; m_addr = ptr; m_din = 9'd0;
    if (st == S_CLR) begin
        m_we = 1'b1;
    end else if (ev) begin
        m_we = 1'b1; m_addr = ev_off; m_din = {ev_dirty, ev_d};
    end else if (st == S_CHK && m_q[8] && !tx_busy && !tx_go && enable) begin
        m_we = 1'b1; m_din = {1'b0, m_q[7:0]};
    end
end

always @(posedge clk) begin
    tx_go <= 1'b0;
    if (!resetn || clear) begin
        st <= S_CLR; ptr <= 0;
    end else case (st)
    S_CLR: begin
        ptr <= ptr + 1'b1;
        if (&ptr) st <= S_RD;
    end
    S_RD: if (!ev) st <= S_CHK;                    // read of ptr issued this cycle
    S_CHK: begin
        st <= S_RD;
        if (!ev) begin                             // a game write this cycle: look again
            if (!m_q[8]) ptr <= ptr + 1'b1;
            else if (!tx_busy && !tx_go && enable) begin
                tx_word <= {ptr, m_q[7:0]};
                tx_go <= 1'b1;
                ptr <= ptr + 1'b1;
            end
        end
    end
    default: st <= S_RD;
    endcase
end

// ---------------------------------------------------------------- UART transmitter (3 bytes)
reg [29:0] sh = {30{1'b1}};
reg  [4:0] nbits = 0;
reg  [7:0] bclk = 0;
assign tx_busy = (nbits != 0);
assign tx = sh[0];
always @(posedge clk) begin
    if (!resetn) begin nbits <= 0; sh <= {30{1'b1}}; bclk <= 0; end
    else if (tx_go) begin
        // each byte: start(0), 8 data LSB first, stop(1)
        sh <= {1'b1, 1'b0, tx_word[6:0], 1'b0,
               1'b1, 1'b0, tx_word[13:8], tx_word[7], 1'b0,
               1'b1, 1'b1, tx_word[20:14], 1'b0};
        nbits <= 5'd30; bclk <= 0;
    end else if (nbits != 0) begin
        bclk <= bclk + 1'b1;
        if (bclk == CLKS_PER_BIT - 1) begin
            bclk <= 0;
            sh <= {1'b1, sh[29:1]};
            nbits <= nbits - 1'b1;
        end
    end
end

endmodule
