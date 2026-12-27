#!/usr/bin/env python3
"""Builds a tiny MMC1 + battery test cart (SNROM-like) and the link frame the reader would send for it.
mkrom.py name        the save and expansion port test
mkrom.py name pad    a cart that reads pad 1 and records the buttons it saw in its save RAM"""
import random, struct, sys
out = sys.argv[1]
code = bytes.fromhex(
    "78 D8 A2 FF 9A A2 00"
    "BD 00 60 18 69 01 9D 00 61 E8 D0 F4"      # $6100+X = $6000+X + 1
    "EE 00 62"                                  # INC $6200 (read-modify-write)
    "A9 5A 8D FF 7F"                            # $7FFF = $5A
    "A9 05 8D 16 40"                            # $4016 = 5  (OUT0 and OUT2 high)
    "AD 16 40 8D 00 63"                         # $6300 = $4016
    "AD 17 40 8D 01 63"                         # $6301 = $4017
    "A9 00 8D 16 40"
    "AD 16 40 8D 02 63 AD 17 40 8D 03 63"
    "A9 A5 8D 04 63")
hang = 0xC000 + len(code)
code += bytes([0x4C, hang & 0xFF, hang >> 8])
if len(sys.argv) > 2 and sys.argv[2] == "pad":      # pad test: read pad 1 for ever, OR what it sees into $6310
    code = bytes.fromhex(
        "78 D8 A2 FF 9A A9 00 85 10 A9 A5 8D 12 63"         # $6312 = $A5: the test ran
        "A9 01 8D 16 40 A9 00 8D 16 40 A2 08"               # strobe
        "AD 16 40 4A 26 12 CA D0 F7"                        # 8 reads, first button (A) ends in bit 7
        "A5 12 05 10 C5 10 F0 E3 85 10 8D 10 63 4C 0E C0")  # new buttons: $6310 = everything seen so far
    hang = 0xC000 + len(code)
prg = bytearray([0xEA] * 32768)
prg[0x4000:0x4000 + len(code)] = code
prg[0x7FFA:0x8000] = struct.pack("<HHH", hang, 0xC000, hang)
hdr = bytes([0x4E, 0x45, 0x53, 0x1A, 2, 0, 0x12, 0x08, 0, 0, 0x70, 0x07, 0, 0, 0, 1])   # mapper 1, battery, 8 KB NVRAM, CHR RAM
random.seed(7)
save = bytes(random.randrange(256) for _ in range(8192))
img = hdr + bytes(prg)
s = sum(img) + sum(save)
frame = b"NFCR" + struct.pack("<IH", len(img), len(save)) + img + save + struct.pack("<H", s & 0xFFFF)
open(out + ".frame", "wb").write(frame)
open(out + ".save", "wb").write(save)
print(len(frame), "byte frame")
