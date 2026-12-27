#!/bin/sh
# Rebuilds parts/ for the studio (studio/studio.html): every case part and board stand-in, one STL each,
# in its assembled position. The case is a 3D Builds design (case/design). Export it as "built" JSON
# (every body's mesh and placement) to marketing/built.json, then run this script. The offset puts the
# case's centre at (102.5, 71, 0), where the studio's cameras look. The two carts (nescart.stl,
# fccart.stl) are kept as they are.
set -e
cd "$(dirname "$0")"
python3 ../tools/built2stl.py built.json parts 102.5 71 0
ls parts
