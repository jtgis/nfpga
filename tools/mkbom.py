#!/usr/bin/env python3
"""Writes bom.csv and nfpga_bom_by_stage.xlsx (parts per build stage, estimated cost in CA$, buy links).

Prices are estimates from typical AliExpress / Amazon.ca listings (US$), not live quotes.
Run: python3 tools/mkbom.py
"""
import csv, os
from urllib.parse import quote_plus
from openpyxl import Workbook
from openpyxl.styles import Font, PatternFill, Alignment, Side, Border
from openpyxl.utils import get_column_letter

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
def ali(q): return "https://www.aliexpress.com/w/wholesale-" + q.strip().replace(" ", "-") + ".html"
def amz(q): return "https://www.amazon.ca/s?k=" + quote_plus(q)

STAGES = {1: "Stage 1: first build (case, pads, Pico W, POWER, RESET)", 2: "Stage 2: cart reader (NES + Famicom slots)",
          3: "Stage 3: Famicom expansion port", 4: "Stage 4: composite, audio and Zapper", 5: "Optional"}
# (stage, qty, part, search, est US$ each, notes)
B = [
 (1, 1, "Sipeed Tang Nano 20K (with pin headers)", "Sipeed Tang Nano 20K", 26.0,
  "GW2AR-18 FPGA with HDMI and microSD on board. Runs NESTang 0.12; get the version with headers"),
 (1, 1, "microSD card, 8–32 GB", "microSD card 32GB", 6.0, "FAT32 or exFAT, ROMs in folders"),
 (1, 2, "NES controller port, 7-pin replacement", "NES controller port 7 pin replacement", 3.5,
  "Front ports. Wired to the Nano at 3.3 V in stage 1, through buffers at 5 V from stage 4"),
 (1, 1, "Double-sided perfboard 9 x 15 cm (pack of 5)", "9x15 cm double sided prototype PCB", 4.0,
  "Reader board (with a slot cut for the Famicom connector), NES slot board, Famicom slot board, Nano carrier 28 x 96 mm, AV strip"),
 (1, 1, "2.54 mm female header strips (pack)", "2.54mm female header strip 40 pin", 1.5,
  "Two 20-pin sockets so the Nano plugs into its carrier and can come out"),
 (1, 1, "2.54 mm male pin headers (pack)", "2.54mm male header strip", 1.0, "Connector headers on the perfboards; the Pico's pins"),
 (1, 1, "30 AWG wire-wrap wire, several colours", "30AWG wire wrap wire", 3.0, "Point-to-point wiring on the perfboards, and the bundle of about 50 wires from the NES slot board to the reader board. Any thin insulated wire you have works (26–30 AWG)"),
 (1, 1, "Raspberry Pi Pico W with headers (Pico WH)", "Raspberry Pi Pico WH", 8.0,
  "Stage 1: Bluetooth and USB pads, on the reader board. From stage 2 it also reads the carts. The original Pico W (RP2040), not the Pico 2 W. A plain Pico (about US$5) also works, with USB pads but without Bluetooth"),
 (1, 1, "USB-A female breakout board (pack)", "USB A female breakout board", 1.5,
  "J10: the USB pad socket, held upright behind the rear left panel. The kind with the socket at the board's edge and VBUS, D-, D+, GND pads"),
 (1, 1, "Micro-USB male plug breakout board (pack)", "micro USB male plug breakout board", 1.5,
  "J11: plugs into the Pico's own USB port; four wires to J10"),
 (2, 1, "72-pin NES cartridge slot connector (straight)", "NES top loader 72 pin cartridge slot", 9.0,
  "Front slot on its own board behind the flap. Straight 2 x 36 2.54 mm card edge, not the front-loader ZIF"),
 (2, 1, "Famicom 60-pin cartridge slot connector", "Famicom 60 pin cartridge slot connector", 6.0,
  "The open slot in the top, on its own small board. Straight 2 x 30 2.54 mm card edge"),
 (2, 1, "74HCT595 shift register DIP-16 (pack of 10)", "74HCT595N DIP16", 2.0, "4 used (U1–U4): CPU and PPU address. Must be HCT"),
 (2, 1, "74HCT04 hex inverter DIP-14 (pack)", "74HCT04N DIP14", 1.5, "1 used (U5): PPU /A13 and the slot select"),
 (2, 1, "74HCT245 octal buffer DIP-20 (pack of 10)", "74HCT245N DIP20", 2.5, "3 used: U8 (bus control at 5 V), U13 in stage 3 (expansion port outputs), U11 in stage 4 (port clocks)"),
 (2, 1, "74HCT157 quad 2-to-1 mux DIP-16 (pack of 5)", "74HCT157 DIP16", 2.0, "2 used (U9, U10): only the selected slot sees the strobes"),
 (2, 3, "74LVC4245A level translator SOIC-24", "74LVC4245 SOIC24", 0.6, "1 used (U6): CPU data, both ways. SOIC-24 (D/DW), not TSSOP; spares for soldering slips"),
 (2, 1, "74LVC245A transceiver SOIC-20 (pack of 10)", "74LVC245AD SOIC20", 2.0, "3 used: U7 (PPU data in), U14 in stage 3 (expansion port data in), U12 in stage 4 (port data in)"),
 (2, 3, "SOIC-24 to DIP-24 adapter board", "SOP24 to DIP24 adapter", 0.25, "For U6"),
 (2, 5, "SOIC-20 to DIP-20 adapter board", "SOP20 to DIP20 adapter", 0.2, "For U7, U14 and U12"),
 (3, 1, "DA-15 female connector, solder cup, with 4-40 hex posts", "DB15 female solder cup 2 row", 1.5,
  "Famicom expansion port, in the rear left panel (keyboard, expansion pads). DA-15 / DB-15 two-row, not the three-row VGA kind. Its hole stays empty until stage 3"),
 (1, 1, "1N5817 Schottky diode (pack)", "1N5817 diode", 1.0, "D1: +5V into the Pico's VSYS"),
 (1, 1, "6 x 6 mm tactile switch, 5 mm tall (pack)", "6x6 tactile switch 5mm", 1.0, "RESET key on the nose: restarts the game; from stage 2, hold 2 s to switch cart / SD. Same height as the POWER switch"),
 (2, 1, "KW10 mini lever microswitch (pack)", "KW10 micro switch lever", 1.5, "2 used (SW2, SW3): one per slot, pressed by a seated cart"),
 (1, 1, "3 mm LED (pack)", "3mm LED red", 1.0, "Cart LED, shining through the POWER key; from the Pico through 330 Ω"),
 (1, 1, "Resistor kit, 1/4 W 1% metal film, E24", "1% metal film resistor kit E24", 3.0,
  "330 Ω ×2 (stage 1); 10 kΩ ×8 (stage 2); 10 kΩ ×6 (stage 3); 330 Ω, 680 Ω, 1.3 kΩ, 2.7 kΩ, 1 kΩ ×2, 10 kΩ ×5 (stage 4)"),
 (2, 1, "Capacitor kit (100 nF ceramic + electrolytics)", "ceramic capacitor kit 100nF", 3.0,
  "100 nF ×11, 10 µF ×1 (stage 2); 100 nF ×2 (stage 3); 100 nF ×2, 10 nF ×2, 10 µF (stage 4)"),
 (4, 1, "RCA panel-mount jacks, yellow + white (pack)", "RCA female panel mount jack yellow white", 2.0,
  "Composite video and line audio, in the rear left panel; 1/4 inch bushing (6.6 mm hole). Their holes stay empty until stage 4"),
 (1, 1, "microSD extension cable (TF extender), 25–48 cm", "micro SD TF extension cable", 3.0, "Card end in the Nano's slot (under its front end), socket end screwed to the rear right panel. The flat-ribbon kind, 25 cm or more"),
 (1, 1, "USB-C female breakout with D+/D− and 5.1 kΩ CC", "USB type C female breakout 16 pin D+ D-", 2.0,
  "Rear port: power and programming. Needs D+/D− pins (the 2- and 6-pin power-only boards won't program the Nano)"),
 (1, 1, "USB-C male plug breakout with D+/D−", "USB C male plug breakout board 24 pin", 2.0, "Plugs into the Nano's USB-C"),
 (1, 1, "7 x 7 mm self-locking push switch, 5 mm tall (pack)", "7x7 self locking push button switch", 1.5, "POWER key on the nose, in the VBUS line. It must latch; 7 × 7 mm or smaller"),
 (1, 1, "M3 heat-set inserts (pack)", "M3 heat set insert 5mm", 2.0, "4 used, in the body's corner posts"),
 (1, 1, "M3 screws: 25 mm countersunk x4 + 8 mm pan x5", "M3x25 countersunk screw", 2.5, "Up through the base into the body (4), deck to its posts (5)"),
 (1, 1, "M2.5 x 6 pan head screws (pack)", "M2.5 6mm pan head screw", 1.5, "8 used: reader board (6), USB-C breakout (2)"),
 (1, 1, "M2 x 6 pan head screws (pack)", "M2 6mm pan head screw", 1.5, "4 used: microSD socket board (2), switch board (2). M2 x 10 and two M2 nuts only if your switches stand taller than 5 mm"),
 (1, 1, "10 mm rubber feet (pack)", "10mm self adhesive rubber feet", 1.0, "4 used, in the base's round recesses"),
 (1, 2, "PETG filament, graphite grey + black (1 kg each)", "PETG filament 1.75mm 1kg grey", 17.7,
  "Graphite: body and deck (about 160 g). Black: base, flap, RESET key and the three port panels (about 143 g). A 136 mm length is the flap's hinge pin"),
 (1, 1, "PETG filament, red (sample coil)", "PETG filament 1.75mm red sample", 4.0, "POWER key, about 2 g"),
 (5, 1, "NES Zapper", "NES Zapper", 15.0, "Port 2, on a CRT via composite"),
 (5, 1, "USB logic analyzer, 24 MHz 8-channel", "24MHz 8CH USB logic analyzer", 8.0, "Bring-up helper with PulseView: see M2, /ROMSEL and the data bus"),
]
B.sort(key=lambda r: r[0])                  # stable: grouped by stage, in the order above

with open(os.path.join(ROOT, "bom.csv"), "w", newline="") as f:
    w = csv.writer(f)
    w.writerow(["stage", "qty", "part", "est_usd_each", "est_usd_line", "aliexpress", "amazon_ca", "notes"])
    for st, q, p, s, u, n in B:
        w.writerow([st, q, p, u, round(q * u, 2), ali(s), amz(s), n])

F = "Arial"
base = Font(name=F, size=10); bold = Font(name=F, size=10, bold=True); blue = Font(name=F, size=10, color="0000FF")
link = Font(name=F, size=10, color="1155CC", underline="single"); title = Font(name=F, size=14, bold=True)
hfill = PatternFill("solid", fgColor="2B2D31"); hfont = Font(name=F, size=10, bold=True, color="FFFFFF")
yellow = PatternFill("solid", fgColor="FFFF00"); grey = PatternFill("solid", fgColor="E8E8E8")
CAD = '"CA$"#,##0.00'; USD = '"US$"#,##0.00'
wb = Workbook()
S = wb.active; S.title = "Summary"
A = wb.create_sheet("Assumptions"); O = wb.create_sheet("Order List")

A["A1"] = "Assumptions (edit the yellow cells)"; A["A1"].font = title
for j, h in enumerate(["Assumption", "Value", "Note"], 1):
    c = A.cell(3, j, h); c.font = hfont; c.fill = hfill
rows = [("US$ to CA$ rate", 1.40, "0.00", "Approximate; check today's rate"),
        ("Sales tax (HST, New Brunswick)", 0.15, "0%", "Charged on imports and Amazon.ca orders"),
        ("Shipping and fees, AliExpress (CA$)", 10, CAD, "Most items ship free; allows for a handling fee"),
        ("Shipping, Amazon.ca (CA$)", 0, CAD, "0 with Prime or a CA$35+ cart")]
for i, (k, v, fmt, n) in enumerate(rows, 4):
    A.cell(i, 1, k).font = base; c = A.cell(i, 2, v); c.font = blue; c.fill = yellow; c.number_format = fmt; A.cell(i, 3, n).font = base
A.column_dimensions["A"].width = 38; A.column_dimensions["B"].width = 10; A.column_dimensions["C"].width = 50
RATE, TAX = "Assumptions!$B$4", "Assumptions!$B$5"

O["A1"] = "nfpga parts by stage"; O["A1"].font = title
O["A2"] = "Prices are estimates from typical listings, not quotes. Blue = inputs you can change."; O["A2"].font = Font(name=F, size=10, italic=True)
heads = ["Stage", "Qty", "Part", "Est. each (US$)", "Line (US$)", "Line (CA$, with tax)", "AliExpress", "Amazon.ca", "Notes"]
for j, h in enumerate(heads, 1):
    c = O.cell(4, j, h); c.font = hfont; c.fill = hfill; c.alignment = Alignment(wrap_text=True, vertical="center")
r0 = 5
for i, (st, q, p, s, u, n) in enumerate(B):
    r = r0 + i
    O.cell(r, 1, st).font = base
    c = O.cell(r, 2, q); c.font = blue
    O.cell(r, 3, p).font = base
    c = O.cell(r, 4, u); c.font = blue; c.number_format = USD
    c = O.cell(r, 5, f"=B{r}*D{r}"); c.number_format = USD; c.font = base
    c = O.cell(r, 6, f"=E{r}*{RATE}*(1+{TAX})"); c.number_format = CAD; c.font = base
    for col, url, label in ((7, ali(s), "search"), (8, amz(s), "search")):
        c = O.cell(r, col, label); c.hyperlink = url; c.font = link
    O.cell(r, 9, n).font = base
    O.cell(r, 9).alignment = Alignment(wrap_text=True, vertical="top")
r1 = r0 + len(B) - 1
for col, wd in zip("ABCDEFGHI", [7, 5, 46, 12, 11, 14, 11, 11, 80]): O.column_dimensions[col].width = wd
O.freeze_panes = "A5"

S["A1"] = "nfpga: cost by stage (CA$, estimated)"; S["A1"].font = title
S["A2"] = "From the Order List and Assumptions tabs. Packs are counted once, in the stage that first needs them."; S["A2"].font = Font(name=F, size=10, italic=True)
for j, h in enumerate(["Stage", "Parts (CA$, with tax)", "Running total"], 1):
    c = S.cell(4, j, h); c.font = hfont; c.fill = hfill
for k, (st, name) in enumerate(STAGES.items()):
    r = 5 + k
    S.cell(r, 1, name).font = base
    c = S.cell(r, 2, f"=SUMIFS('Order List'!$F${r0}:$F${r1},'Order List'!$A${r0}:$A${r1},{st})"); c.number_format = CAD; c.font = base
    if st <= 4:
        c = S.cell(r, 3, f"=SUM($B$5:B{r})"); c.number_format = CAD; c.font = base
r = 5 + len(STAGES)
S.cell(r, 1, "Shipping and fees (AliExpress + Amazon.ca)").font = base
c = S.cell(r, 2, "=Assumptions!$B$6+Assumptions!$B$7"); c.number_format = CAD
S.cell(r + 1, 1, "Whole console (stages 1–4 + shipping)").font = bold
c = S.cell(r + 1, 2, f"=C8+B{r}"); c.number_format = CAD; c.font = bold; c.fill = grey
S.column_dimensions["A"].width = 44; S.column_dimensions["B"].width = 22; S.column_dimensions["C"].width = 16
wb.save(os.path.join(ROOT, "nfpga_bom_by_stage.xlsx"))
print(f"{len(B)} lines -> bom.csv, nfpga_bom_by_stage.xlsx")
