#!/bin/sh
# Fetches NESTang v0.12, applies the nfpga changes and adds the nfpga source files.
# Then open nestang_nano20k.gprj in the Gowin IDE and press Run All
# (or: gw_sh build.tcl nano20k). The bitstream is impl/pnr/nfpga_nano20k.fs.
set -e
HERE=$(cd "$(dirname "$0")" && pwd)
DEST=${1:-nestang}
git clone --branch v0.12 --depth 1 https://github.com/nand2mario/nestang.git "$DEST"
cd "$DEST"
patch -p1 < "$HERE/nfpga-nano20k.patch"
mkdir -p src/nfpga
cp "$HERE/src/cart_link.v" "$HERE/src/analog_video.v" "$HERE/src/save_mirror.v" src/nfpga/
echo "Ready: $(pwd)/nestang_nano20k.gprj"
