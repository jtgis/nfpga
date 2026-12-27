// Simulation stand-ins for Gowin primitives and the parts of NESTang not under test (HDMI, SD menu CPU).
module gowin_pll_nes(input clkin, output clkoutd3, output clkout, output clkoutp);
    assign clkoutd3 = clkin; assign clkout = clkin; assign clkoutp = clkin;
endmodule
module gowin_pll_hdmi(input clkin, output clkout); assign clkout = clkin; endmodule
module CLKDIV #(parameter DIV_MODE = 2) (output CLKOUT, input HCLKIN, input RESETN, input CALIB); assign CLKOUT = HCLKIN; endmodule
module ODDR(output reg Q0, output Q1, input D0, input D1, input TX, input CLK);
    always @(posedge CLK) Q0 <= D0;      // first of the two samples per clock
    assign Q1 = 1'b0;
endmodule
module nes2hdmi(input clk, input resetn, input [5:0] color, input [8:0] cycle, input [8:0] scanline, input [15:0] sample,
    input overlay, output [10:0] overlay_x, output [9:0] overlay_y, input [15:0] overlay_color,
    input clk_pixel, input clk_5x_pixel, output tmds_clk_n, output tmds_clk_p, output [2:0] tmds_d_n, output [2:0] tmds_d_p);
    assign overlay_x = 0; assign overlay_y = 0; assign tmds_clk_n = 0; assign tmds_clk_p = 0; assign tmds_d_n = 0; assign tmds_d_p = 0;
endmodule
module iosys #(parameter FREQ = 21_477_000, parameter [14:0] COLOR_LOGO = 0, parameter [15:0] CORE_ID = 1) (
    input clk, input hclk, input resetn, output overlay, input [10:0] overlay_x, input [9:0] overlay_y, output [15:0] overlay_color,
    input [11:0] joy1, input [11:0] joy2, output reg rom_loading, output [7:0] rom_do, output reg rom_do_valid,
    output rv_valid, input rv_ready, output [22:0] rv_addr, output [31:0] rv_wdata, output [3:0] rv_wstrb, input [31:0] rv_rdata,
    input ram_busy, output flash_spi_cs_n, input flash_spi_miso, output flash_spi_mosi, output flash_spi_clk,
    output flash_spi_wp_n, output flash_spi_hold_n, input uart_rx, output uart_tx,
    output sd_clk, inout sd_cmd, input sd_dat0, output sd_dat1, output sd_dat2, output sd_dat3);
    // the SD menu, idle: its overlay is up (as at power-on) and it never loads a ROM
    assign overlay = 1'b1; assign overlay_color = 0; assign rom_do = 0; assign rv_valid = 0; assign rv_addr = 0; assign rv_wdata = 0;
    assign rv_wstrb = 0; assign flash_spi_cs_n = 1; assign flash_spi_mosi = 0; assign flash_spi_clk = 0; assign flash_spi_wp_n = 1;
    assign flash_spi_hold_n = 1; assign uart_tx = 1; assign sd_clk = 0; assign sd_dat1 = 1; assign sd_dat2 = 1; assign sd_dat3 = 1;
    initial begin rom_loading = 0; rom_do_valid = 0; end
endmodule
