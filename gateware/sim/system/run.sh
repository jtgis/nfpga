#!/bin/sh
# Whole-console simulation (Verilator): the patched NESTang top level for the Nano 20K, with stand-ins
# only for the vendor primitives, HDMI and the SD menu CPU. A test cart is sent over the cart link as
# the reader sends it; the real NES core runs it; its save-RAM writes come back over the link.
#   sim/system/run.sh /path/to/nestang          (the tree gateware/setup.sh made)
#   then, to play any link frame (reader/test/mkframe makes one from a .nes file):
#   work/obj/Vnestang_top game.frame --frames 200 --shot 150:shot.ppm --pad1 100-108:8
set -e
HERE=$(cd "$(dirname "$0")" && pwd)
NT=$(cd "${1:?path to the patched nestang tree}" && pwd)
W="$HERE/work"; rm -rf "$W"; mkdir -p "$W"; cp -r "$NT/src" "$W/src"; cd "$W"
# Verilator has no wired-OR nets: spell the OR of the wired and wireless pads out
sed -i -e 's/^wor \[11:0\] joy1_btns, joy2_btns;/wire [11:0] joy1_btns, joy2_btns, joy1_wired, joy2_wired;/' \
       -e 's/\.buttons(joy\([12]\)_btns)/.buttons(joy\1_wired)/' \
       -e "s/^assign joy\([12]\)_btns = {4'b0, bt_pad\([12]\)};/assign joy\1_btns = joy\1_wired | {4'b0, bt_pad\2};/" src/nestang_top.sv
grep -q "joy1_wired | " src/nestang_top.sv && ! grep -q "^wor " src/nestang_top.sv
awk '/^module /{has=0} /prg_allow/ && /output/{has=1} /^wire prg_allow;/ && has {next} {print}' src/mappers/generic.sv > g.sv && mv g.sv src/mappers/generic.sv   # upstream declares it as a port and again as a wire
SRC=$(grep -o '"src/[^"]*\.s\?v"' "$NT/build.tcl" | tr -d '"' | grep -v "primer25k\|mega\|hdmi2\|iosys/\|gowin_pll\|sdram_nes\|usb_\|nes2hdmi\|T65_Pack\|config.v" | sort -u)
verilator --top-module nestang_top -UVERILATOR -Wno-fatal -Wno-lint -Wno-style -Wno-TIMESCALEMOD -Wno-MULTIDRIVEN --public-flat-rw -cc -O3 \
    --x-assign 0 --x-initial 0 --exe -CFLAGS "-O2 -I$NT/verilator" -Mdir obj -Isrc -Isrc/nano20k \
    src/nano20k/config.v src/t65/T65_Pack.v src/verilator/sdram_sim.v $SRC "$HERE/stubs.sv" "$HERE/sim_main.cpp" > verilate.log 2>&1
make -C obj -f Vnestang_top.mk -j4 > build.log 2>&1
python3 "$HERE/mkrom.py" savetest
./obj/Vnestang_top savetest.frame --save savetest.save --frames 20 --exp 0:0a | grep -v "^ready"
python3 "$HERE/check_save.py" savetest.save cart_after.bin
# wireless pads: a cart that reads pad 1 must see A + Start (as $90) from pads frames over the link, and nothing with no press
python3 "$HERE/mkrom.py" padtest pad > /dev/null
./obj/Vnestang_top padtest.frame --save padtest.save --frames 20 --btpad1 5-12:9 > pad.log
python3 -c "
import sys; c = open('cart_after.bin', 'rb').read()
ok = c[0x312] == 0xA5 and c[0x310] == 0x90
print(('PASS' if ok else 'FAIL'), 'system: wireless pad buttons sent over the link reached the game (it read %02X, expected 90)' % c[0x310]); sys.exit(0 if ok else 1)"
