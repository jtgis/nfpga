#!/bin/sh
# Runs the nfpga gateware unit tests with Icarus Verilog.
set -e
cd "$(dirname "$0")"
iverilog -g2012 -o /tmp/nfpga_cl ../src/cart_link.v tb_cart_link.v && vvp -n /tmp/nfpga_cl | grep -E "PASS|FAIL"
iverilog -g2012 -o /tmp/nfpga_sm ../src/save_mirror.v tb_save_mirror.v && vvp -n /tmp/nfpga_sm | grep -E "PASS|FAIL"
# reader-to-console co-simulation (needs reader/test/frame_snrom.bin from the reader host test)
F=../../reader/test/frame_snrom.bin
if [ -f "$F" ]; then iverilog -g2012 -DFRAME="\"$F\"" -o /tmp/nfpga_cs ../src/cart_link.v tb_link_cosim.v && vvp -n /tmp/nfpga_cs | grep -E "PASS|FAIL"; fi
