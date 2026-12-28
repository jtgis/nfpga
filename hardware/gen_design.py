#!/usr/bin/env python3
"""
nfpga (Tang Nano 20K + cart reader): single source of truth for the wiring.

Builds every connection from the tables below, checks them, and writes
  hardware/wiring.md     stage-by-stage wiring tables for perfboard
  hardware/netlist.csv   every net and every pin on it

Checks: every Nano pin matches the gateware's pin constraints (taken from the
patch), every Pico pin matches the firmware's #defines, no chip pin is used
twice, every net has a driver and somewhere to go, and every cart-slot signal
the reader needs reaches both slots.

Run: python3 hardware/gen_design.py
"""
import collections, csv, os, re, sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)

# ---------------------------------------------------------------------------- connectors
NES = {1:"GND",2:"CPU A11",3:"CPU A10",4:"CPU A9",5:"CPU A8",6:"CPU A7",7:"CPU A6",8:"CPU A5",9:"CPU A4",
       10:"CPU A3",11:"CPU A2",12:"CPU A1",13:"CPU A0",14:"CPU R/W",15:"/IRQ",16:"EXP0",17:"EXP1",18:"EXP2",
       19:"EXP3",20:"EXP4",21:"PPU /RD",22:"CIRAM A10",23:"PPU A6",24:"PPU A5",25:"PPU A4",26:"PPU A3",
       27:"PPU A2",28:"PPU A1",29:"PPU A0",30:"PPU D0",31:"PPU D1",32:"PPU D2",33:"PPU D3",34:"CIC toPak",
       35:"CIC toMB",36:"+5V",37:"SYSTEM CLK",38:"M2",39:"CPU A12",40:"CPU A13",41:"CPU A14",42:"CPU D7",
       43:"CPU D6",44:"CPU D5",45:"CPU D4",46:"CPU D3",47:"CPU D2",48:"CPU D1",49:"CPU D0",50:"/ROMSEL",
       51:"EXP9",52:"EXP8",53:"EXP7",54:"EXP6",55:"EXP5",56:"PPU /WR",57:"/CIRAM CE",58:"PPU /A13",
       59:"PPU A7",60:"PPU A8",61:"PPU A9",62:"PPU A11",63:"PPU A10",64:"PPU A12",65:"PPU A13",66:"PPU D7",
       67:"PPU D6",68:"PPU D5",69:"PPU D4",70:"CIC +RST",71:"CIC CLK",72:"GND"}
FC = {1:"GND",2:"CPU A11",3:"CPU A10",4:"CPU A9",5:"CPU A8",6:"CPU A7",7:"CPU A6",8:"CPU A5",9:"CPU A4",
      10:"CPU A3",11:"CPU A2",12:"CPU A1",13:"CPU A0",14:"CPU R/W",15:"/IRQ",16:"GND",17:"PPU /RD",
      18:"CIRAM A10",19:"PPU A6",20:"PPU A5",21:"PPU A4",22:"PPU A3",23:"PPU A2",24:"PPU A1",25:"PPU A0",
      26:"PPU D0",27:"PPU D1",28:"PPU D2",29:"PPU D3",30:"+5V",31:"+5V",32:"M2",33:"CPU A12",34:"CPU A13",
      35:"CPU A14",36:"CPU D7",37:"CPU D6",38:"CPU D5",39:"CPU D4",40:"CPU D3",41:"CPU D2",42:"CPU D1",
      43:"CPU D0",44:"/ROMSEL",45:"Audio from 2A03",46:"Audio to RF",47:"PPU /WR",48:"/CIRAM CE",
      49:"PPU /A13",50:"PPU A7",51:"PPU A8",52:"PPU A9",53:"PPU A10",54:"PPU A11",55:"PPU A12",56:"PPU A13",
      57:"PPU D7",58:"PPU D6",59:"PPU D5",60:"PPU D4"}
# NES controller port, numbered as on NESdev: left column 1-4 top to bottom, right column 5-7 top to bottom
PORT = {1:"GND", 2:"CLK", 3:"LATCH", 4:"D0", 5:"+V", 6:"D3", 7:"D4"}
PORT_DRAWING = """```
Looking into a port from the front of the console:

            .-
   1 GND    |O\\
   2 CLK    |OO\\   5 +V
   3 LATCH  |OO|   6 D3 (Zapper light)
   4 D0     |OO|   7 D4 (Zapper trigger)
            '--'
```
Replacement ports have no numbers on them: go by position (the lone pin at the top of the D shape is ground)."""
# Signals the reader drives per slot (gated so only the selected cart answers); the rest are shared
GATED = ("M2", "/ROMSEL", "PPU /RD")
NOT_USED = ("/IRQ", "CIRAM A10", "/CIRAM CE", "SYSTEM CLK", "CIC toPak", "CIC toMB", "CIC +RST", "CIC CLK",
            "Audio from 2A03", "Audio to RF") + tuple(f"EXP{i}" for i in range(10))

# ---------------------------------------------------------------------------- chips
# name: (pins, power pins, ground pins, package)
PKG = {
    "74HCT595":   (16, {16: "+5V"}, [8], "DIP-16"),
    "74HCT04":    (14, {14: "+5V"}, [7], "DIP-14"),
    "74HCT245":   (20, {20: "+5V"}, [10], "DIP-20"),
    "74HCT157":   (16, {16: "+5V"}, [8], "DIP-16"),
    "74LVC245":   (20, {20: "+3V3"}, [10], "SOIC-20 on a DIP-20 adapter"),
    "74LVC245N":  (20, {20: "+3V3_NANO"}, [10], "SOIC-20 on a DIP-20 adapter"),
    "74LVC4245A": (24, {1: "+5V", 23: "+3V3", 24: "+3V3"}, [11, 12, 13], "SOIC-24 on a DIP-24 adapter"),
}
SR595 = {"Q0": 15, "Q1": 1, "Q2": 2, "Q3": 3, "Q4": 4, "Q5": 5, "Q6": 6, "Q7": 7, "Q7'": 9,
         "/MR": 10, "SRCLK": 11, "RCLK": 12, "/OE": 13, "SER": 14}
P245 = {"DIR": 1, "/OE": 19, **{f"A{i}": 1 + i for i in range(1, 9)}, **{f"B{i}": 19 - i for i in range(1, 9)}}
P4245 = {"DIR": 2, "/OE": 22, **{f"A{i}": 2 + i for i in range(1, 9)}, **{f"B{i}": 22 - i for i in range(1, 9)}}
P157 = {"S": 1, "1I0": 2, "1I1": 3, "1Y": 4, "2I0": 5, "2I1": 6, "2Y": 7, "3Y": 9, "3I1": 10, "3I0": 11,
        "4Y": 12, "4I1": 13, "4I0": 14, "/E": 15}
P04 = {"1A": 1, "1Y": 2, "2A": 3, "2Y": 4, "3A": 5, "3Y": 6, "4Y": 8, "4A": 9, "5Y": 10, "5A": 11, "6Y": 12, "6A": 13}

# ---------------------------------------------------------------------------- netlist
NETS = collections.defaultdict(list)       # net -> [(ref, pin, note)]
USED = {}                                    # (ref, pin) -> net
PARTS = collections.OrderedDict()            # ref -> (type, stage, role)
STAGE = {}


def part(ref, typ, stage, role):
    PARTS[ref] = (typ, stage, role)


def con(net, ref, pin, note=""):
    key = (ref, str(pin))
    if key in USED and USED[key] != net:
        sys.exit(f"pin used twice: {ref}.{pin} on {USED[key]} and {net}")
    USED[key] = net
    NETS[net].append((ref, str(pin), note))


def chip(ref, typ, stage, role):
    part(ref, typ, stage, role)
    n, pw, gnd, _ = PKG[typ]
    for p, rail in pw.items(): con(rail, ref, p, "power")
    for p in gnd: con("GND", ref, p, "ground")


def cnet(sig): return "C_" + sig.replace(" ", "_").replace("/", "n")

# ---- Tang Nano 20K: header pins used, by stage
NANO = {}                                    # pin -> (net, stage, note)
def nano(pin, net, stage, note):
    NANO[pin] = (net, stage, note)
    con(net, "NANO", pin, note)
part("NANO", "Tang Nano 20K", 1, "FPGA board: NESTang, HDMI, microSD")
con("+5V", "NANO", "5V", "5 V in from the rear USB-C (or out to the reader)")
con("GND", "NANO", "GND", "ground")
con("+3V3_NANO", "NANO", "3V3", "3.3 V out (pad power in stages 1-3)")

# ---------------------------------------------------------------------------- stage 1: two NES pads
part("P1", "NES controller port", 1, "Port 1 (front left)")
part("P2", "NES controller port", 1, "Port 2 (front right)")
nano(27, "P1_CLK", 1, "port 1 clock");  nano(28, "P1_LATCH", 1, "port 1 latch"); nano(25, "P1_D0", 1, "port 1 data")
nano(26, "P2_CLK", 1, "port 2 clock");  nano(29, "P2_LATCH", 1, "port 2 latch"); nano(30, "P2_D0", 1, "port 2 data")
STAGE1_PORT = {"P1": {1: "GND", 2: "P1_CLK", 3: "P1_LATCH", 4: "P1_D0", 5: "+3V3_NANO"},
               "P2": {1: "GND", 2: "P2_CLK", 3: "P2_LATCH", 4: "P2_D0", 5: "+3V3_NANO"}}
# (stage 1 wiring is replaced in stage 4 by the port buffers; recorded in the stage 4 tables)

# ---------------------------------------------------------------------------- stage 1: the Pico (Bluetooth pads), RESET, cart LED
# ---------------------------------------------------------------------------- stage 2: cart reader (bus, chips, slots)
part("PICO", "Raspberry Pi Pico W", 1, "Bluetooth pads from stage 1; cart reader from stage 2")
PICO = {}
def pico(gp, net, note):
    PICO[gp] = (net, note)
    con(net, "PICO", f"GP{gp}", note)
pico(0, "LINK_RX", "UART TX: cart image to the console")
pico(1, "LINK_TX", "UART RX: save writes from the console")
pico(2, "SR_SCK", "74HCT595 shift clock")
pico(3, "SR_SER", "74HCT595 data")
pico(4, "RESET_N", "RESET button (shared with the console)")
pico(5, "SR_LAT", "74HCT595 latch")
for i in range(8): pico(6 + i, f"PD{i}", f"data bus D{i}")
pico(14, "CPU_OE_N", "CPU data buffer /OE")
pico(15, "CPU_DIR", "CPU data buffer direction (1 = cart to Pico)")
pico(16, "PPU_OE_N", "PPU data buffer /OE")
pico(17, "P_RW", "R/W")
pico(18, "P_M2", "M2")
pico(19, "P_ROMSEL", "/ROMSEL")
pico(20, "P_RD", "PPU /RD")
pico(22, "LINK_READY", "console ready")
pico(26, "FC_DET_N", "Famicom slot cart switch")
pico(27, "NES_DET_N", "NES slot cart switch")
pico(28, "LED_DRV", "cart LED in the POWER key (cart status)")
PICO_STAGE1 = {0, 1, 4, 22, 28}              # wired in stage 1; the rest come with the cart bus in stage 2
con("PICO_VSYS", "PICO", "VSYS", "power in (39)")
con("GND", "PICO", "GND", "ground (any GND pin)")
con("+3V3", "PICO", "3V3", "3.3 V out (36): powers U6 B side, U7, pull-ups")

nano(75, "LINK_TX", 1, "save writes out (to Pico GP1)")
nano(41, "LINK_READY", 1, "ready (to Pico GP22)")
nano(71, "RESET_N", 1, "front RESET button")

part("D1", "1N5817 Schottky", 1, "+5V → Pico VSYS (lets the Pico's own USB plug in safely)")
con("+5V", "D1", "A", "anode"); con("PICO_VSYS", "D1", "K", "cathode (band)")
part("R1", "330 Ω", 1, "Pico GP0 → Nano 31 (series)")
con("LINK_RX", "R1", 1); con("LINK_RX_N", "R1", 2)
nano(31, "LINK_RX_N", 1, "cart link in (from Pico GP0 via R1 330 Ω)")
part("R10", "330 Ω", 1, "cart LED current"); con("LED_DRV", "R10", 1); con("LED_A", "R10", 2)
part("LED1", "3 mm LED", 1, "cart LED, shining through the POWER key (on: cart playing; blinks: see the guide)"); con("LED_A", "LED1", "A (long leg)"); con("GND", "LED1", "K")
part("SW1", "6 x 6 mm tact switch, 5 mm tall", 1, "RESET (key on the nose, on the switch board)")
con("RESET_N", "SW1", 1); con("GND", "SW1", 2)
part("SW2", "KW10 lever microswitch", 2, "Famicom slot: pressed by a seated cart")
con("GND", "SW2", "COM"); con("FC_DET_N", "SW2", "NO")
part("SW3", "KW10 lever microswitch", 2, "NES slot: pressed by a seated cart")
con("GND", "SW3", "COM"); con("NES_DET_N", "SW3", "NO")

# Pull resistors: keep the bus quiet while the Pico boots (no stray write can reach a save)
PULLS = [("R2", "FC_DET_N", "+3V3"), ("R3", "NES_DET_N", "+3V3"), ("R4", "P_RW", "+3V3"),
         ("R5", "P_M2", "GND"), ("R6", "P_ROMSEL", "+3V3"), ("R7", "P_RD", "+3V3"),
         ("R8", "CPU_OE_N", "+3V3"), ("R9", "PPU_OE_N", "+3V3")]
for ref, net, rail in PULLS:
    part(ref, "10 kΩ", 2, f"{net} pull-{'up' if rail != 'GND' else 'down'}")
    con(net, ref, 1); con(rail, ref, 2)

# U1-U4: address shift registers
chip("U1", "74HCT595", 2, "CPU A0–A7"); chip("U2", "74HCT595", 2, "CPU A8–A14")
chip("U3", "74HCT595", 2, "PPU A0–A7"); chip("U4", "74HCT595", 2, "PPU A8–A13")
for i, ref in enumerate(["U1", "U2", "U3", "U4"]):
    con("SR_SCK", ref, SR595["SRCLK"]); con("SR_LAT", ref, SR595["RCLK"])
    con("+5V", ref, SR595["/MR"]); con("GND", ref, SR595["/OE"])
    con("SR_SER" if i == 0 else f"SR_CHAIN{i}", ref, SR595["SER"])
    if i < 3: con(f"SR_CHAIN{i + 1}", ref, SR595["Q7'"])
for i in range(8): con(cnet(f"CPU A{i}"), "U1", SR595[f"Q{i}"])
for i in range(7): con(cnet(f"CPU A{8 + i}"), "U2", SR595[f"Q{i}"])
for i in range(8): con(cnet(f"PPU A{i}"), "U3", SR595[f"Q{i}"])
for i in range(6): con(cnet(f"PPU A{8 + i}"), "U4", SR595[f"Q{i}"])

# U5: 74HCT04
chip("U5", "74HCT04", 2, "PPU /A13; slot select from the Famicom switch")
con(cnet("PPU A13"), "U5", P04["1A"]); con(cnet("PPU /A13"), "U5", P04["1Y"])
con("FC_DET_N", "U5", P04["2A"]); con("FC_SEL", "U5", P04["2Y"])
for g in "3456": con("GND", "U5", P04[f"{g}A"], "unused input")

# U6: 74LVC4245A CPU data, both ways. A = cart (5 V), B = Pico
chip("U6", "74LVC4245A", 2, "CPU D0–D7 both ways (A cart, B Pico)")
con("CPU_DIR", "U6", P4245["DIR"]); con("CPU_OE_N", "U6", P4245["/OE"])
for i in range(8): con(cnet(f"CPU D{i}"), "U6", P4245[f"A{i + 1}"]); con(f"PD{i}", "U6", P4245[f"B{i + 1}"])
# U7: 74LVC245 PPU data in (3.3 V supply, 5 V tolerant inputs)
chip("U7", "74LVC245", 2, "PPU D0–D7 in (A cart, B Pico)")
con("+3V3", "U7", P245["DIR"], "A → B"); con("PPU_OE_N", "U7", P245["/OE"])
for i in range(8): con(cnet(f"PPU D{i}"), "U7", P245[f"A{i + 1}"]); con(f"PD{i}", "U7", P245[f"B{i + 1}"])
# U8: 74HCT245 control out at 5 V
chip("U8", "74HCT245", 2, "R/W, M2, /ROMSEL, PPU /RD to 5 V")
con("+5V", "U8", P245["DIR"], "A → B"); con("GND", "U8", P245["/OE"])
for i, (src, dst) in enumerate([("P_RW", cnet("CPU R/W")), ("P_M2", "M2_SRC"), ("P_ROMSEL", "ROMSEL_SRC"), ("P_RD", "RD_SRC")]):
    con(src, "U8", P245[f"A{i + 1}"]); con(dst, "U8", P245[f"B{i + 1}"])
for i in range(5, 9): con("GND", "U8", P245[f"A{i}"], "unused input")
# U9, U10: slot gating (Y = S ? I1 : I0, S = FC_SEL)
IDLE = {"M2": "GND", "/ROMSEL": "+5V", "PPU /RD": "+5V"}
SRC = {"M2": "M2_SRC", "/ROMSEL": "ROMSEL_SRC", "PPU /RD": "RD_SRC"}
for ref, slot, sel in (("U9", "NES", "I0"), ("U10", "FC", "I1")):
    chip(ref, "74HCT157", 2, f"{'NES' if slot == 'NES' else 'Famicom'} slot strobes (idle unless that slot is selected)")
    con("FC_SEL", ref, P157["S"]); con("GND", ref, P157["/E"])
    for k, sig in enumerate(GATED, start=1):
        other = "I1" if sel == "I0" else "I0"
        con(SRC[sig], ref, P157[f"{k}{sel}"]); con(IDLE[sig], ref, P157[f"{k}{other}"], "idle level")
        con(f"{slot}_{sig.replace(' ', '_').replace('/', 'n')}", ref, P157[f"{k}Y"])
    con("GND", ref, P157["4I0"], "unused"); con("GND", ref, P157["4I1"], "unused")

# Slots
part("J1", "NES 72-pin cart connector", 2, "NES slot (front, behind the flap)")
part("J2", "Famicom 60-pin cart connector", 2, "Famicom slot (top)")
for ref, slot, table in (("J1", "NES", NES), ("J2", "FC", FC)):
    for p, sig in table.items():
        if sig in ("GND", "+5V"): con(sig, ref, p)
        elif sig in GATED: con(f"{slot}_{sig.replace(' ', '_').replace('/', 'n')}", ref, p)
        elif sig == "PPU /WR": con("+5V", ref, p, "never written")
        elif sig in NOT_USED: pass
        else: con(cnet(sig), ref, p)
# ---------------------------------------------------------------------------- stage 3: Famicom expansion port (rear DA-15): OUT0-2 and the read strobes out at 5 V, data in through U14
EXP = {1: "GND", 2: "SOUND", 3: "/IRQ", 4: "$4017 D4", 5: "$4017 D3", 6: "$4017 D2", 7: "$4017 D1", 8: "$4017 D0",
       9: "/OE2 ($4017 read)", 10: "OUT2", 11: "OUT1", 12: "OUT0", 13: "$4016 D1", 14: "/OE1 ($4016 read)", 15: "+5V"}
part("J9", "DA-15 female, panel mount (Famicom expansion port)", 3, "side: Famicom keyboard, expansion pads")
con("GND", "J9", 1); con("+5V", "J9", 15)
chip("U13", "74HCT245", 3, "Expansion port outputs at 5 V (OUT0-2, /OE1, /OE2)")
con("+5V", "U13", P245["DIR"], "A → B"); con("GND", "U13", P245["/OE"])
for i, (nanopin, net, jpin) in enumerate([(56, "EXP_OUT0", 12), (54, "EXP_OUT1", 11), (55, "EXP_OUT2", 10), (15, "EXP_OE1_N", 14), (16, "EXP_OE2_N", 9)]):
    nano(nanopin, net, 3, f"expansion port pin {jpin} ({EXP[jpin]})")
    con(net, "U13", P245[f"A{i + 1}"]); con(net + "_5", "U13", P245[f"B{i + 1}"]); con(net + "_5", "J9", jpin, EXP[jpin])
for i in range(6, 9): con("GND", "U13", P245[f"A{i}"], "unused input")
chip("U14", "74LVC245", 3, "Expansion port data in (5 V tolerant, 3.3 V out to the Nano)")
con("+3V3", "U14", P245["DIR"], "A → B"); con("GND", "U14", P245["/OE"])
for i, (jpin, net, nanopin) in enumerate([(13, "EXP_J1D1", 48), (8, "EXP_J2D0", 49), (7, "EXP_J2D1", 42), (6, "EXP_J2D2", 86), (5, "EXP_J2D3", 76), (4, "EXP_J2D4", 77)]):
    con(net + "_5", "J9", jpin, EXP[jpin]); con(net + "_5", "U14", P245[f"A{i + 1}"])
    con(net, "U14", P245[f"B{i + 1}"]); nano(nanopin, net, 3, f"expansion port pin {jpin} ({EXP[jpin]})")
    ref = f"R{31 + i}"
    part(ref, "10 kΩ", 3, f"expansion pin {jpin} pull-up (nothing plugged in reads idle)"); con(net + "_5", ref, 1); con("+5V", ref, 2)
for i in range(7, 9): con("GND", "U14", P245[f"A{i}"], "unused input")

# Decoupling
for ref in [r for r, v in PARTS.items() if v[0] in PKG]:
    typ = PARTS[ref][0]
    for rail in sorted(set(PKG[typ][1].values())):
        c = f"C{ref[1:]}{'b' if rail == '+3V3' and typ == '74LVC4245A' else ''}"
        part(c, "100 nF ceramic", PARTS[ref][1], f"{ref} {rail} decoupling")
        pin = [p for p, r in PKG[typ][1].items() if r == rail][0]
        con(rail, c, 1, f"at {ref} pin {pin}"); con("GND", c, 2)
part("C20", "10 µF electrolytic", 2, "+5V bulk at the slots"); con("+5V", "C20", "+"); con("GND", "C20", "-")

# ---------------------------------------------------------------------------- stage 4: AV out, port buffers, Zapper
for i, r in enumerate(["2.7 kΩ", "1.3 kΩ", "680 Ω", "330 Ω"]):
    ref = f"R{20 + i}"
    part(ref, f"{r} 1%", 4, f"composite DAC bit {i}")
    nano(17 + i, f"CVBS{i}", 4, f"composite bit {i}")
    con(f"CVBS{i}", ref, 1); con("CVBS_OUT", ref, 2)
part("J3", "RCA jack, yellow", 4, "Composite video"); con("CVBS_OUT", "J3", "tip"); con("GND", "J3", "sleeve")
nano(72, "AUD_PDM", 4, "line audio (1-bit)")
part("R24", "1 kΩ", 4, "audio filter 1"); con("AUD_PDM", "R24", 1); con("AUD_F1", "R24", 2)
part("C24", "10 nF", 4, "audio filter 1"); con("AUD_F1", "C24", 1); con("GND", "C24", 2)
part("R25", "1 kΩ", 4, "audio filter 2"); con("AUD_F1", "R25", 1); con("AUD_F2", "R25", 2)
part("C25", "10 nF", 4, "audio filter 2"); con("AUD_F2", "C25", 1); con("GND", "C25", 2)
part("C26", "10 µF electrolytic", 4, "audio DC block (+ toward the filter)"); con("AUD_F2", "C26", "+"); con("AUD_AC", "C26", "-")
part("R26", "10 kΩ", 4, "audio output load"); con("AUD_AC", "R26", 1); con("GND", "R26", 2)
part("J4", "RCA jack, white", 4, "Line audio"); con("AUD_AC", "J4", "tip"); con("GND", "J4", "sleeve")

# Port buffers: ports move to 5 V (the Zapper needs it); pads and Zapper read through U12
chip("U11", "74HCT245", 4, "Port clocks and latches out at 5 V")
con("+5V", "U11", P245["DIR"], "A → B"); con("GND", "U11", P245["/OE"])
for i, (n_in, n_out) in enumerate([("P1_CLK", "P1_CLK5"), ("P1_LATCH", "P1_LATCH5"), ("P2_CLK", "P2_CLK5"), ("P2_LATCH", "P2_LATCH5")]):
    con(n_in, "U11", P245[f"A{i + 1}"]); con(n_out, "U11", P245[f"B{i + 1}"])
for i in range(5, 9): con("GND", "U11", P245[f"A{i}"], "unused input")
chip("U12", "74LVC245N", 4, "Port data in (5 V tolerant, 3.3 V out to the Nano)")
con("+3V3_NANO", "U12", P245["DIR"], "A → B"); con("GND", "U12", P245["/OE"])
nano(73, "ZAP_LIGHT", 4, "Zapper light (port 2 D3)"); nano(74, "ZAP_TRIG", 4, "Zapper trigger (port 2 D4)")
for i, (n_in, n_out) in enumerate([("P1_D0_5", "P1_D0"), ("P2_D0_5", "P2_D0"), ("P2_D3_5", "ZAP_LIGHT"), ("P2_D4_5", "ZAP_TRIG")]):
    con(n_in, "U12", P245[f"A{i + 1}"]); con(n_out, "U12", P245[f"B{i + 1}"])
for i in range(5, 9): con("GND", "U12", P245[f"A{i}"], "unused input")
for k, net in enumerate(["P1_D0_5", "P2_D0_5", "P2_D3_5", "P2_D4_5"]):
    ref = f"R{27 + k}"
    part(ref, "10 kΩ", 4, f"{net} pull-up (nothing plugged in reads idle)"); con(net, ref, 1); con("+5V", ref, 2)
for ref, rail in (("C11", "+5V"), ("C12", "+3V3_NANO")):
    part(ref, "100 nF ceramic", 4, f"U{ref[1:]} decoupling"); con(rail, ref, 1); con("GND", ref, 2)
STAGE3_PORT = {"P1": {1: "GND", 2: "P1_CLK5", 3: "P1_LATCH5", 4: "P1_D0_5", 5: "+5V"},
               "P2": {1: "GND", 2: "P2_CLK5", 3: "P2_LATCH5", 4: "P2_D0_5", 5: "+5V", 6: "P2_D3_5", 7: "P2_D4_5"}}
for ref, pins in STAGE3_PORT.items():
    for p, net in pins.items(): con(net, ref, p, PORT[p])

# ---------------------------------------------------------------------------- stage 1, in the case: power switch and USB through the rear
part("J5", "USB-C female breakout (D+/D−, 5.1 kΩ CC)", 1, "rear USB-C: power and programming")
part("J6", "USB-C male plug breakout (D+/D−)", 1, "plugs into the Nano's USB-C")
part("SW4", "7 x 7 mm self-locking switch, 5 mm tall", 1, "POWER (key on the nose, on the switch board)")
for ref in ("J5", "J6"): con("GND", ref, "GND")
con("USB_DP", "J5", "D+"); con("USB_DP", "J6", "D+"); con("USB_DN", "J5", "D−"); con("USB_DN", "J6", "D−")
con("VBUS_IN", "J5", "VBUS"); con("VBUS_IN", "SW4", "COM"); con("+5V", "SW4", "NO"); con("+5V", "J6", "VBUS")
part("J8", "microSD extension", 1, "socket screwed to the rear right panel, card end in the Nano's slot")
# USB pads: a USB-A socket in the rear left panel, wired to a micro-USB plug in the Pico's own USB port
part("J10", "USB-A female breakout (VBUS, D−, D+, GND)", 1, "USB pad socket, held upright behind the rear left panel")
part("J11", "Micro-USB male plug breakout (VBUS, D−, D+, GND)", 1, "plugs into the Pico's own USB port")
con("+5V", "J10", "VBUS", "5 V for the pad"); con("GND", "J10", "GND"); con("GND", "J11", "GND")
con("PAD_DP", "J10", "D+"); con("PAD_DP", "J11", "D+"); con("PAD_DN", "J10", "D−"); con("PAD_DN", "J11", "D−")

# ---------------------------------------------------------------------------- checks
errors = []
# 1. Nano pins against the gateware's constraints
patch = open(os.path.join(ROOT, "gateware", "nfpga-nano20k.patch")).read()
up_cst = os.environ.get("NESTANG_CST", "/root/nt012/src/nano20k/nestang.cst")
cst = {}
for m in re.finditer(r'^\+?IO_LOC "([^"]+)" (\d+);', patch, re.M): cst[m.group(1)] = int(m.group(2))
if os.path.exists(up_cst):
    for m in re.finditer(r'^IO_LOC "([^"]+)" (\d+);', open(up_cst).read(), re.M): cst.setdefault(m.group(1), int(m.group(2)))
# gateware signal for each wired net (the pin numbers themselves come from the two tables being compared)
SIG = {"LINK_RX_N": "link_rx", "LINK_TX": "link_tx", "LINK_READY": "link_ready", "RESET_N": "reset_btn_n", "AUD_PDM": "audio_out",
       "ZAP_LIGHT": "zap_light", "ZAP_TRIG": "zap_trig", **{f"CVBS{i}": f"cvbs[{i}]" for i in range(4)},
       "P1_CLK": "joy1_clk", "P1_LATCH": "joy1_strb", "P1_D0": "joy1_data", "P2_CLK": "joy2_clk", "P2_LATCH": "joy2_strb", "P2_D0": "joy2_data",
       **{f"EXP_OUT{i}": f"exp_out[{i}]" for i in range(3)}, "EXP_OE1_N": "exp_oe_n[0]", "EXP_OE2_N": "exp_oe_n[1]", "EXP_J1D1": "exp_j1d1",
       **{f"EXP_J2D{i}": f"exp_j2[{i}]" for i in range(5)}}
want = {SIG[net]: pin for pin, (net, _, _) in NANO.items()}
# the board itself (Sipeed pin diagram): what is on the two headers, and which header pins the board also uses
HEADER = {73, 74, 75, 85, 77, 15, 16, 27, 28, 25, 26, 29, 30, 31, 17, 20, 19, 18, 76, 80, 42, 41, 56, 54, 51, 48, 55, 49, 86, 79, 72, 71, 53, 52}
ONBOARD = {85: "microSD D1", 80: "microSD D2", 79: "RGB LED data", 53: "HDMI EDID clock", 52: "HDMI EDID data", 51: "speaker amp enable"}
SHARED_OK = {15: "LED0", 16: "LED1", 17: "LED2", 18: "LED3", 19: "LED4", 20: "LED5", 56: "amp I2S (amp held off)", 54: "amp I2S (amp held off)", 55: "amp I2S (amp held off)"}
for pin, (net, _, _) in NANO.items():
    if pin not in HEADER: errors.append(f"Nano pin {pin} ({net}) is not on the headers")
    if pin in ONBOARD: errors.append(f"Nano pin {pin} ({net}) is used by the board: {ONBOARD[pin]}")
if cst.get("amp_en") != 51: errors.append("gateware must hold the speaker amp off on pin 51")
for sig in cst:
    if sig.startswith(("link_", "exp_", "cvbs", "zap_", "audio_out", "reset_btn")) and sig not in want: errors.append(f"gateware signal {sig} is not wired")
for sig, pin in want.items():
    if cst.get(sig) != pin: errors.append(f"gateware puts {sig} on {cst.get(sig)}, wiring on {pin}")
    if pin not in NANO: errors.append(f"Nano pin {pin} ({sig}) not wired")
# 2. Pico pins against the firmware
fw = open(os.path.join(ROOT, "reader/firmware/src/bus_pico.c")).read() + open(os.path.join(ROOT, "reader/firmware/src/main.c")).read()
defs = {m.group(1): int(m.group(2)) for m in re.finditer(r"#define (\w+)\s+(\d+)\b", fw)}
fwmap = {"LINK_TX": 0, "LINK_RX": 1, "SR_SCK": 2, "SR_MOSI": 3, "RESET_N": 4, "SR_LAT": 5, "D0": 6, "CPU_OE": 14,
         "CPU_DIR": 15, "PPU_OE": 16, "RW": 17, "M2": 18, "ROMSEL": 19, "PPU_RD": 20, "READY": 22, "FC_DET_N": 26, "NES_DET_N": 27, "LED_FRONT": 28}
for name, gp in fwmap.items():
    if defs.get(name) != gp: errors.append(f"firmware {name} = GP{defs.get(name)}, wiring GP{gp}")
    if gp not in PICO: errors.append(f"GP{gp} ({name}) not wired")
# 3. every net has at least two pins, and cart signals reach both slots
for net, pins in NETS.items():
    if len(pins) < 2: errors.append(f"net {net} has one pin: {pins}")
for sig in set(NES.values()) | set(FC.values()):
    if sig in NOT_USED or sig in ("GND", "+5V", "PPU /WR"): continue
    on = {r for r, _, _ in NETS[cnet(sig)]} if sig not in GATED else {"J1", "J2"}
    if not {"J1", "J2"} <= on: errors.append(f"{sig} does not reach both slots")
# 4. every signal net has exactly one driver (buses, switches and passive nets are listed by hand)
def drives(ref, pin, net):
    typ = PARTS.get(ref, ("",))[0]
    pin = str(pin)
    if ref == "NANO": return SIG.get(net, "").startswith(("link_tx", "link_ready", "audio", "cvbs", "exp_out", "exp_oe", "joy1_clk", "joy1_strb", "joy2_clk", "joy2_strb"))
    if ref == "PICO": return net in ("LINK_RX", "SR_SCK", "SR_SER", "SR_LAT", "CPU_OE_N", "CPU_DIR", "PPU_OE_N", "P_RW", "P_M2", "P_ROMSEL", "P_RD", "LED_DRV", "+3V3")
    if typ == "74HCT595": return int(pin) in (15, 1, 2, 3, 4, 5, 6, 7, 9)
    if typ == "74HCT04": return int(pin) in (2, 4, 6, 8, 10, 12)
    if typ in ("74HCT245", "74LVC245", "74LVC245N"): return 11 <= int(pin) <= 18
    if typ == "74HCT157": return int(pin) in (4, 7, 9, 12)
    return False
PASSIVE = ("SW", "R", "C", "D", "LED", "J", "P1", "P2")
BIDIR = lambda n: n.startswith(("PD", "C_CPU_D", "C_PPU_D"))
EXTERNAL = lambda n: n.endswith("_5") and n.startswith(("P1_D", "P2_D", "EXP_J")) or n in ("FC_DET_N", "NES_DET_N", "RESET_N", "CVBS_OUT", "AUD_F1", "AUD_F2", "AUD_AC", "LED_A", "LINK_RX_N", "USB_DP", "USB_DN", "VBUS_IN", "PICO_VSYS", "PAD_DP", "PAD_DN")
for net, pins in NETS.items():
    if net in ("GND", "+5V", "+3V3", "+3V3_NANO") or BIDIR(net) or EXTERNAL(net): continue
    d = [f"{r}.{p}" for r, p, _ in pins if drives(r, p, net)]
    if len(d) != 1: errors.append(f"net {net} has {len(d)} drivers: {d or pins}")
    loads = [r for r, p, _ in pins if not drives(r, p, net)]
    if not loads: errors.append(f"net {net} goes nowhere")
if errors:
    print("\n".join(errors)); sys.exit(1)

# ---------------------------------------------------------------------------- outputs
with open(os.path.join(HERE, "netlist.csv"), "w", newline="") as f:
    w = csv.writer(f); w.writerow(["net", "ref", "pin", "note"])
    for net in sorted(NETS):
        for ref, pin, note in NETS[net]: w.writerow([net, ref, pin, note])

def pins_of(ref):
    return sorted(((p, n, note) for n, lst in NETS.items() for r, p, note in lst if r == ref),
                  key=lambda x: (not x[0].isdigit(), int(x[0]) if x[0].isdigit() else 0, x[0]))

def others(net, ref):
    out = []
    for r, p, note in NETS[net]:
        if r == ref: continue
        if r.startswith("C") and r[1:].rstrip("b").isdigit() and net in ("+5V", "+3V3", "GND", "+3V3_NANO"): continue
        out.append(f"{r}.{p}")
    if net in ("+5V", "GND", "+3V3", "+3V3_NANO") : return {"+5V": "+5V rail", "GND": "ground", "+3V3": "Pico 3V3 rail", "+3V3_NANO": "Nano 3V3"}[net]
    return ", ".join(out[:8]) + (" …" if len(out) > 8 else "")

md = []
A = md.append
nano_of = {v[0]: k for k, v in NANO.items()}

def small_parts(stage, skip=()):
    A("| Ref | Part | Between | Job |\n|---|---|---|---|")
    for ref, (typ, st, role) in PARTS.items():
        if st == stage and typ not in PKG and ref not in ("PICO", "NANO", "P1", "P2") + tuple(skip):
            A(f"| {ref} | {typ} | " + " ↔ ".join(f"`{n}`" for _, n, _ in pins_of(ref)) + f" | {role} |")

def chip_tables(stage, level="###"):
    for ref in [r for r, v in PARTS.items() if v[1] == stage and v[0] in PKG]:
        typ = PARTS[ref][0]
        A(f"\n{level} {ref}: {typ} ({PKG[typ][3]}): {PARTS[ref][2]}\n")
        A("| Pin | Net | Also on |\n|---|---|---|")
        for p, net, note in pins_of(ref):
            A(f"| {p} | `{net}` | {others(net, ref)}{' (' + note + ')' if note and note not in ('power', 'ground') else ''} |")

def nano_table(stage):
    A("| Nano pin | Net | Goes to | Job |\n|---|---|---|---|")
    for p in sorted(k for k in NANO if NANO[k][1] == stage and not NANO[k][0].startswith(("P1_", "P2_"))):
        net, _, note = NANO[p]; A(f"| {p} | `{net}` | {others(net, 'NANO')} | {note} |")

A("# nfpga wiring (Tang Nano 20K + cart reader)\n")
A("Generated by `hardware/gen_design.py` from one table and checked against the gateware's pin constraints and the reader firmware. Don't edit by hand.\n")
A("Net names in `code`. `C_` nets are the cart-side 5 V buses shared by both slots. Pin numbers are the chip's own (DIP), the Nano's header labels, the Pico's GP numbers, and the NESdev connector numbering.\n")
A("The build has four stages. Stage 1 is a whole console in its case: SD card, two NES pads, the Pico W for Bluetooth and USB pads, POWER and RESET. Stage 2 adds the cart slots, stage 3 the Famicom expansion port, stage 4 composite, audio and the Zapper.\n")

# ---------------------------------------------------------------- stage 1
A("## Stage 1: first build (ports, Pico, POWER, RESET, in the case)\n")
A("### Controller ports\n")
A("Wire the two front ports straight to the Nano and power them from its 3V3 pin.\n")
A("| Port pin | Port 1 | Nano | Port 2 | Nano |\n|---|---|---|---|---|")
for p in (1, 2, 3, 4, 5):
    n1, n2 = STAGE1_PORT["P1"][p], STAGE1_PORT["P2"][p]
    def lab(n): return "3V3" if n == "+3V3_NANO" else "GND" if n == "GND" else str(nano_of[n])
    A(f"| {p} ({PORT[p]}) | `{n1}` | {lab(n1)} | `{n2}` | {lab(n2)} |")
A("\nPins 6 and 7 stay unconnected until stage 4.\n\n" + PORT_DRAWING + "\n")
A("### Console ↔ Pico, RESET and the cart LED\n")
A("The Pico sits on the reader board (the 9 × 15 cm perfboard that later carries the cart chips). In stage 1 it gives the console Bluetooth and USB pads over the link wire; RESET goes to the Nano and the Pico together.\n")
nano_table(1)
A("| 5V | `+5V` | D1 anode, J10 VBUS (and the reader's +5V rail from stage 2) | power for the Pico and the USB pad |")
A("| 51 | — | nothing | the FPGA holds this low to keep the board's speaker amplifier off; leave it unconnected |")
A("| GND | `GND` | Pico GND, SW1, LED1 cathode | |")
A("\n| GP | Net | Goes to | Job |\n|---|---|---|---|")
for gp in sorted(g for g in PICO if g in PICO_STAGE1):
    net, note = PICO[gp]; A(f"| GP{gp} | `{net}` | {others(net, 'PICO')} | {note} |")
A("| VSYS | `PICO_VSYS` | D1 cathode | powered from +5V through D1 |")
A("| GND | `GND` | ground | |")
A("\n")
small_parts(1, skip=("J5", "J6", "SW4", "J8", "J10", "J11"))
A("\n- Leave every other Pico pin unconnected in stage 1. GP26 and GP27 (the cart switches) are read with the Pico's own pull-ups switched on by the firmware, so with nothing on them it sees no cart and the console stays on the SD menu.")
A("- SW1 (RESET) and LED1 sit on the switch board behind the nose, beside POWER (SW4). Each wire about 25 cm.")
A("- Nano header pins 52, 53 (HDMI EDID), 79 (RGB LED), 80 and 85 (microSD) are used by the board itself: connect nothing to them.")
A("\n### USB pads: J10 and J11\n")
A("A wired USB pad plugs into a USB-A socket (J10) standing upright behind the rear left panel. Four wires join it to a micro-USB plug (J11) that goes into the Pico's own USB port, which the Pico runs as a USB host (firmware `nfpga_reader_w.uf2`).\n")
A("| USB-A socket (J10) | Wire | Micro-USB plug (J11) |\n|---|---|---|")
A("| VBUS | from `+5V` (the Nano's 5V pin or the reader board's +5V rail), not to J11 | VBUS: leave unconnected |")
A("| D+ | twisted pair, under 15 cm | D+ |")
A("| D− | twisted pair, under 15 cm | D− |")
A("| GND | | GND |")
A("\n- J11's VBUS stays unconnected, so the Pico isn't fed from that side and a computer can still plug straight into the Pico (unplug J11 first) to copy firmware on or use the serial-menu firmware.")
A("- One socket takes one pad. A small USB hub plugged into the socket takes a second pad (player 2); hubs work with most pads but are untested with cheap ones.")
A("- A USB pad uses no Pico pins, so it is the same from stage 1 to stage 4.")
A("\n### In the case: power switch, USB, HDMI and microSD\n")
A("| Rear USB-C breakout (J5) | Wire | Nano plug breakout (J6) |\n|---|---|---|")
A("| VBUS | → POWER switch SW4 (COM → NO) → | VBUS (`+5V`) |")
A("| D+ | twisted pair, under 15 cm | D+ |")
A("| D− | twisted pair, under 15 cm | D− |")
A("| GND | | GND |")
A("\n- J6 plugs into the Nano's USB-C, so the rear port both powers the console and programs the Nano (Gowin Programmer sees it as usual). Twist D+ and D− together and keep them short.")
A("- The Pico (and, from stage 2, the reader and the carts) take their 5 V from the Nano's 5V pin, so POWER switches everything.")
A("- The Nano's own HDMI socket sits just inside the rear right panel's HDMI opening. The microSD extension (J8) plugs into the Nano's card slot, and its socket screws to the rear right panel.")

# ---------------------------------------------------------------- stage 2
A("\n## Stage 2: the cart reader\n")
A("The reader board gets U1–U10 around the Pico that is already on it. The NES slot (J1) and the Famicom slot (J2) are wired to it, and the rest of the Pico's pins are used. No new wires to the Nano: the link, RESET and power are in place from stage 1.\n")
A("### Parts on the reader board\n")
A("| Ref | Part | Package | Power | Job |\n|---|---|---|---|---|")
for ref, (typ, st, role) in PARTS.items():
    if st == 2 and typ in PKG:
        pw = ", ".join(f"{r} ({p})" for p, r in PKG[typ][1].items()) + ", GND (" + ", ".join(map(str, PKG[typ][2])) + ")"
        A(f"| {ref} | {typ} | {PKG[typ][3]} | {pw} | {role} |")
A("\n### Pico pins added in stage 2\n")
A("| GP | Net | Goes to | Job |\n|---|---|---|---|")
for gp in sorted(g for g in PICO if g not in PICO_STAGE1):
    net, note = PICO[gp]; A(f"| GP{gp} | `{net}` | {others(net, 'PICO')} | {note} |")
A("| 3V3 (OUT) | `+3V3` | U6 pins 23/24, U7 pin 20, R2–R4, R6–R9 (U14 pin 20 in stage 3) | |")
chip_tables(2)
for ref, name, table in (("J1", "NES slot (72-pin)", NES), ("J2", "Famicom slot (60-pin)", FC)):
    A(f"\n### {ref}: {name}\n")
    A("| Pin | Signal | Net | From |\n|---|---|---|---|")
    for p, sig in table.items():
        net = USED.get((ref, str(p)))
        A(f"| {p} | {sig} | {'`' + net + '`' if net else '—'} | {others(net, ref) if net else 'not connected'} |")
A("\n### Small parts\n")
small_parts(2, skip=("J1", "J2"))
A(f"\n- J1 sits on its own small board behind the front flap. Join it to the reader board with plain wires, one per connected pin in the J1 table ({sum(1 for p in NES if USED.get(('J1', str(p))))} wires, about 20 cm), each soldered at both ends. Colour them by group (CPU address, CPU data, PPU address, PPU data, control), tie the bundle every few centimetres, and spread the ground wires through it.")
A("- J2 (Famicom) lies under the reader board: its wires run straight up through the board's slot, a few centimetres each.")
A("- Cart switches: mount each KW10 beside its connector so a fully seated cart's bottom edge presses the lever. COM → GND, NO → the net shown. R2 and R3 back up the Pico's own pull-ups on these two lines, which now run to the slots.")
A("- PPU /WR is tied to +5V at both slots: the reader never writes a cart's CHR.")
A("- The two slots never answer together: U9 and U10 hold the unselected slot's M2 low and its /ROMSEL and /RD high. `FC_SEL` is high while a Famicom cart presses SW2.")
A("- R4–R9 keep R/W high, M2 low and both data buffers off while the Pico starts, so nothing can write to a cart's save RAM before the firmware runs.")

# ---------------------------------------------------------------- stage 3
A("\n## Stage 3: the Famicom expansion port\n")
A("U13 and U14 go at the reader board's left edge. The DA-15 socket (J9) goes in the rear left panel's EXP opening, and eleven signal wires join U13 and U14 to the Nano.\n")
nano_table(3)
A("\nU14 is powered from the Pico's 3V3 (OUT) pin, the reader board's `+3V3` rail.")
chip_tables(3)
A("\n### J9: Famicom expansion port (DA-15 female, rear left panel)\n")
A("| Pin | Signal | Net | From |\n|---|---|---|---|")
for p, sig in EXP.items():
    net = USED.get(("J9", str(p)))
    A(f"| {p} | {sig} | {'`' + net + '`' if net else '—'} | {others(net, 'J9') if net else 'not connected'} |")
A("\n### Small parts\n")
small_parts(3, skip=("J9",))
A("\n- J9 is wired as on a Famicom: the keyboard, expansion pads and other Famicom add-ons plug in. Pins 2 (SOUND) and 3 (/IRQ) are left unconnected. Looking at the socket from outside, pin 1 is top right and pin 9 bottom right (the numbers are moulded next to the pins).")
A("- U13 sends OUT0–OUT2 and the two read strobes out at 5 V exactly when the console's CPU makes them; U14 brings the six data lines in. R31–R36 hold them high when nothing is plugged in (until then the FPGA's own pull-ups do). J9's wires are about 15 cm, so the rear left panel can lift out with the socket on it.")
A("- Stage 4's Zapper and expansion D3/D4 share their bits, as on a Famicom.")

# ---------------------------------------------------------------- stage 4
A("\n## Stage 4: composite, audio, port buffers and Zapper\n")
A("### Composite and audio (rear AV strip)\n")
A("| From | Part | To |\n|---|---|---|")
for i in range(4):
    A(f"| Nano {17 + i} (`CVBS{i}`) | R{20 + i} {PARTS[f'R{20 + i}'][0]} | yellow RCA tip (`CVBS_OUT`) |")
A("| Nano 72 (`AUD_PDM`) | R24 1 kΩ → `AUD_F1` (C24 10 nF to GND) → R25 1 kΩ → `AUD_F2` (C25 10 nF to GND) | C26 10 µF (+ toward R25) → `AUD_AC`, R26 10 kΩ to GND → white RCA tip |")
A("\n- Composite: the four resistors meet at the yellow tip; the TV's 75 Ω input makes 1 V from sync tip to white, the 2C02's own levels. Keep the four wires under 15 cm with a ground wire alongside. Sleeves → GND.")
A("- Audio: a two-pole low-pass at about 16 kHz turns the 1-bit stream into line-level sound.")
A("\n### Port buffers (U11, U12) and the Zapper\n")
A("The ports move from the Nano's 3V3 to +5V (the Zapper needs 5 V) and are read through U12, whose 3.3 V outputs are safe for the Nano. Unsolder the stage 1 port wires and rewire as below.\n")
chip_tables(4, level="####")
A("\n| Port pin | Port 1 | Port 2 |\n|---|---|---|")
for p in range(1, 8):
    A(f"| {p} ({PORT[p]}) | {'`' + STAGE3_PORT['P1'][p] + '`' if p in STAGE3_PORT['P1'] else '—'} | `{STAGE3_PORT['P2'][p]}` |")
A("\n- R27–R30 (10 kΩ to +5V) hold the four port inputs high when nothing is plugged in.")
A("- The Zapper goes in port 2. It works on a CRT through the composite output (HDMI and flat panels add too much delay for any light gun).")
open(os.path.join(HERE, "wiring.md"), "w").write(("\n".join(md) + "\n").replace("74LVC245N", "74LVC245"))
n_pins = sum(len(v) for v in NETS.values())
print(f"ok: {len(PARTS)} parts, {len(NETS)} nets, {n_pins} pin connections; Nano and Pico pins match gateware and firmware")
