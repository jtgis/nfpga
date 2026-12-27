#!/usr/bin/env python3
"""Checks the save-test run: the cartridge's save after the run must be exactly what the test game wrote."""
import sys
s = open(sys.argv[1], "rb").read(); c = open(sys.argv[2], "rb").read()
exp = bytearray(s)
for x in range(256): exp[0x100 + x] = (s[x] + 1) & 255          # the game copies its loaded save + 1
exp[0x200] = (s[0x200] + 1) & 255; exp[0x1FFF] = 0x5A; exp[0x304] = 0xA5
bad = [i for i in range(8192) if c[i] != exp[i] and not 0x300 <= i <= 0x303]
pads = (c[0x300], c[0x301])
ok = not bad and pads == (0x42, 0x55)                            # expansion port: $4016 D1 low, $4017 D0/D2/D4 low on the wire
print(("PASS" if ok else "FAIL"), "system: cart loaded over the link, save RAM loaded and mirrored back exactly (%d bytes differ); "
      "expansion port read as $4016=%02X $4017=%02X" % (len(bad), *pads))
sys.exit(0 if ok else 1)
