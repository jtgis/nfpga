## Overview

nfpga is a NES and Famicom console built around a Sipeed Tang Nano 20K FPGA board running NESTang. It plays games from a microSD card over HDMI, and from real NES and Famicom carts, which a small cart reader (a Raspberry Pi Pico W) copies into the console in a couple of seconds. Battery saves stay in the cart: the console loads the cart's save at start and writes every change back as you play. It takes two wired NES pads, wired USB pads through the Pico W's own USB port, and, through the Pico W's radio, two Bluetooth controllers. It also has a Famicom expansion port on the back for the keyboard and expansion controllers, composite video and line audio for a CRT, the Zapper, and a printed case with a front-loading NES slot behind a flap, an open Famicom slot in the top, and every port in a panel you can reprint on its own.

It is built in four stages. The first is a whole console in its case, playing games from the SD card; each later stage adds one thing and leaves you with a console you can play:

| Stage | You add | You can play |
|---|---|---|
| 1 | The case, two NES controller ports, the Pico W, a USB pad socket, POWER and RESET | ROMs from the microSD card on HDMI, with NES, USB and Bluetooth pads, in the finished case |
| 2 | The cart reader: NES and Famicom slots and their chips | Your NES and Famicom carts, with their saves, or the SD card |
| 3 | The Famicom expansion port | The Famicom keyboard, expansion pads and light gun |
| 4 | Composite video, line audio, port buffers | A CRT through composite, the Zapper |

```mermaid
flowchart LR
  SD[microSD card] --> NANO
  P1[Port 1] --> NANO
  P2[Port 2 / Zapper] --> NANO
  NES[NES slot] --> PICO
  FC[Famicom slot] --> PICO
  USB[USB pad socket] --> PICO
  BT[Bluetooth controllers] -.-> PICO
  PICO[Cart reader: Raspberry Pi Pico W] -- cart image, save, pads --> NANO[Tang Nano 20K running NESTang]
  NANO -- save writes --> PICO
  NANO --> HDMI[HDMI]
  NANO --> AV[Composite + audio]
```

**How the cart reader works.** At power-on the Pico reads 8 KB of the cart, looks its fingerprint up in a database of about 7,400 NES and Famicom carts, which gives the mapper and sizes, then reads every bank through the cart's own mapper and streams the image and the cart's battery save to the Nano over one wire. NESTang loads it exactly as it loads a file from the SD card. Every byte the game then writes to its save RAM goes back over a second wire, and the Pico writes it into the cart, so the cart's save is always current and still works in a real NES or Famicom.

All project files are in **nfpga.zip**: `hardware/wiring.md` (every connection, stage by stage), `bom.csv` and `nfpga_bom_by_stage.xlsx`, `gateware/` (the NESTang changes), `reader/` (Pico firmware and its tests), `case/` (the case's design, STLs and 3MF print plates).

## Parts by stage

The full list with search links is `nfpga_bom_by_stage.xlsx` (cost per stage in CA$ with tax; prices are estimates from typical listings). Packs are listed once, in the stage that first needs them.

| Stage | Main parts |
|---|---|
| 1 | Tang Nano 20K, microSD card, 2 NES controller ports, perfboard, header sockets, wire; Raspberry Pi Pico W (the Pico WH has its headers fitted), 1N5817, RESET switch, POWER switch, LED, resistor kit; for USB pads: a USB-A female breakout and a micro-USB male plug breakout; for the case: microSD extension, USB-C female breakout with D+/D−, USB-C male plug breakout, inserts, screws, feet, three colours of PETG |
| 2 | 72-pin NES slot, 60-pin Famicom slot, 74HCT595 ×4, 74HCT04, 74LVC4245A, 74LVC245, 74HCT245, 74HCT157 ×2 (packs, with spares for stages 3 and 4), SOIC adapters, 2 KW10 lever switches, capacitor kit |
| 3 | DA-15 female socket; a 74HCT245 and 74LVC245 from the stage 2 packs; resistors and capacitors from the kits |
| 4 | Yellow and white RCA jacks; a 74HCT245 and 74LVC245 from the stage 2 packs; resistors and capacitors from the kits |

Estimated cost to New Brunswick: about CA$196 for stage 1 (about CA$91 of it is the case parts and filament, and about CA$5 the USB pad socket), CA$249 through stage 2, CA$252 through stage 3 and CA$255 through stage 4, or CA$265 with shipping (edit the rate and tax in the sheet).

## What the parts do

A plain-language guide to the less obvious parts. Stage 1 uses only the Pico W, the two USB boards, the 1N5817 diode, two 330 Ω resistors, the LED and the switches from this list; the chips come in at stage 2. Everything here is an ordinary through-hole or surface-mount part; where it goes and what it connects to is in `hardware/wiring.md`.

**Why there are level shifters at all.** Carts and NES controllers were built for 5 V signals. The Nano and the Pico work at 3.3 V and can be damaged by 5 V on their pins, and a 3.3 V signal is too weak for some 5 V chips to read reliably. So every signal between the two worlds passes through a chip made for that job, in the direction it travels.

**Chip families.** The letters in a 74-series name matter. **HCT** chips run on 5 V but accept 3.3 V signals as "high", so they turn the Pico's and Nano's 3.3 V outputs into full 5 V outputs. **LVC** chips run on 3.3 V but tolerate 5 V on their inputs, so they bring 5 V signals down safely. Don't swap in **HC** or **LS** versions: they look the same and won't work reliably here.

| Part | What it is | What it does here |
|---|---|---|
| 74HCT595 (×4) | Shift register: 8 outputs that you load one bit at a time over 3 wires, then switch on together | The Pico has too few pins to drive the 29 cart address lines directly. It sends the address down 3 wires into the four 595s, which hold it on their 32 outputs at 5 V |
| 74HCT04 | Six inverters: each output is the opposite of its input | Makes the cart's PPU /A13 line (the opposite of A13, which carts need), and turns the Famicom slot's switch into the "Famicom selected" signal |
| 74LVC4245A | Level translator with two power pins (5 V and 3.3 V), 8 lines, direction set by one pin | Carries the cart's CPU data lines between the 5 V cart and the 3.3 V Pico, both ways: in when reading the game, out when writing saves |
| 74LVC245 (×3) | 8-line buffer on 3.3 V that accepts 5 V inputs | Reader board: brings the cart's graphics (PPU) data in to the Pico (stage 2), and the expansion port's data lines in to the Nano (stage 3). Stage 4: brings the controller and Zapper data in to the Nano |
| 74HCT245 (×3) | 8-line buffer on 5 V that accepts 3.3 V inputs | Reader board: sends R/W, M2, /ROMSEL and /RD out to the carts at 5 V (stage 2), and the expansion port's OUT and read-strobe lines out at 5 V (stage 3). Stage 4: sends the controller clock and latch out at 5 V |
| 74HCT157 (×2) | Four 2-way switches: each output copies one of two inputs, picked by one select pin | Only the selected slot gets the "read now" signals. The other slot's lines are held idle, so two carts can never answer at once |
| SOIC adapter boards | Small boards that turn a surface-mount chip into a DIP footprint | The LVC chips only come in SOIC (1.27 mm pin spacing). Solder the chip onto its adapter first (tack two corners, then each pin with flux), check for bridges with a magnifier, then treat it like a normal DIP chip |
| Raspberry Pi Pico W | Small microcontroller board (RP2040) with a Bluetooth and Wi-Fi radio | Runs the cart reader program: identifies the cart, reads it, sends it to the Nano and writes saves back. Its radio connects Bluetooth controllers, and its own USB port reads a wired USB pad; both pass their buttons to the Nano over the same wire as the cart. A plain Pico fits the same place and does everything but Bluetooth |
| USB-A female breakout and micro-USB male plug breakout | Two small boards: a USB-A socket with four solder pads, and a micro-USB plug with four solder pads | The socket stands upright in the rear left panel for a wired USB pad. Four wires join it to the plug, which goes into the Pico's own USB port. The socket's 5 V comes from the Nano's 5V pin, not from the Pico |
| 1N5817 | Schottky diode: lets current through one way only, with a small voltage drop | Feeds 5 V into the Pico's VSYS pin while stopping it from flowing back into a computer if you plug the Pico's own USB in. The band marks the end that goes to VSYS |
| KW10 lever switches (×2) | Tiny switches with a metal lever | One per slot, mounted so a fully seated cart presses the lever. Tells the Pico a cart is in, and which slot it is in |
| DA-15 female socket | The 15-pin, two-row D connector the Famicom uses for its expansion port | The expansion port, in the rear left panel. Famicom add-ons (keyboard, expansion pads, the Famicom light gun) have the matching plug. Its two hex posts screw through the rear left panel and hold it |
| Header sockets | Strips of female 2.54 mm sockets | The Nano plugs into them on its carrier board, so it can be taken out to flash or replace |

**Resistors.**

| Value | Where | What it does |
|---|---|---|
| 10 kΩ pull-ups and pull-downs (R2–R9, stage 2) | Pico control and switch lines | While the Pico starts up its pins float. These hold each line in its safe state (R/W high, M2 low, buffers off) so nothing can write to a cart's save by accident. On the switch lines they make "no cart" read as high |
| 330 Ω (R1) | Pico GP0 to Nano pin 31 | A small series resistor on the link wire: limits current if one end is powered and the other isn't, and tames ringing on the fast signal |
| 330 Ω (R10) | Cart LED | Limits the LED's current to a few milliamps so it lights without burning out |
| 330 Ω, 680 Ω, 1.3 kΩ, 2.7 kΩ (R20–R23) | Composite video | A simple digital-to-analog converter: each Nano pin adds a weighted amount of current, and the four together make the video voltage levels. Use 1% resistors |
| 1 kΩ ×2 + 10 nF ×2 (R24, R25, C24, C25) | Audio | A filter: the Nano outputs sound as a very fast on/off pulse stream, and the filter smooths it into a normal audio waveform |
| 10 kΩ (R26) | Audio output | Gives the output a load so it settles at 0 V when nothing is plugged in |
| 10 kΩ (R31–R36) | Expansion port inputs | Same job for the six expansion port data lines |
| 10 kΩ (R27–R30) | Controller port inputs | Hold the inputs high when no pad or Zapper is plugged in, so the console reads "no buttons" instead of noise |

**Capacitors.**

| Value | Where | What it does |
|---|---|---|
| 100 nF ceramic (one per chip, two on the 74LVC4245A) | Across each chip's power and ground pins, as close to the chip as you can | When a chip switches, it pulls a short burst of current. The capacitor supplies it locally so the burst doesn't disturb the power for every other chip. Without them, logic boards glitch in ways that are very hard to find. Not polarised: either way round |
| 10 µF electrolytic (C20) | Across +5V and GND near the slots | A larger reserve for the cart's own chips when it powers up. **Polarised**: the stripe on the can marks the negative leg, which goes to GND |
| 10 µF electrolytic (C26) | In series with the audio output | Blocks the DC (the audio sits around 1.6 V after the filter) and passes only the sound, as line inputs expect. **Polarised**: + toward the filter, − toward the jack |
| 10 nF ceramic (C24, C25) | Audio filter | Part of the filter above |

## Stage 1: your first build

Stage 1 is a whole console in its case: games from the microSD card on HDMI, two NES pads, wired USB pads and Bluetooth controllers through the Pico W, and the POWER and RESET keys. The cart slots, the Famicom expansion port and the composite and audio jacks come later; their places in the case stay empty until then.

Build the electronics on the bench first, check they work, then print the case and put them in.

### 1. The Nano and the controller ports

1. Solder the Nano's pin headers if they are not on, and a pair of 20-pin header sockets on the carrier perfboard (28 × 96 mm) so the Nano plugs in and can come out again. Put the sockets at one end of the carrier, so the Nano's HDMI end reaches that end's edge: in the case that end sits just inside the rear right panel.
2. Wire the two NES ports to the Nano (table below). Use the Nano's 3V3 pin for the pads' power; NES pads run fine at 3.3 V.
3. Optional quick test before the Pico goes on: flash plain NESTang 0.12 (release `nestang-0.12.zip`): in Gowin Programmer pick device GW2AR-18C, **External Flash Mode**, operation **exFlash Erase, Program thru GAO-Bridge**; program `nestang_nano20k.fs` at address 0x000000, then `firmware.bin` at 0x500000. Copy ROMs onto a FAT32 or exFAT microSD card, put it in the Nano, connect HDMI and USB-C power: the menu comes up and pad 1 picks a game. This tests the pads and the card on their own. Do it before the Pico is wired, since plain NESTang uses some of the Pico's pins for other things.

| Port pin | Port 1 → Nano | Port 2 → Nano |
|---|---|---|
| 1 GND | GND | GND |
| 2 CLK | 27 | 26 |
| 3 LATCH | 28 | 29 |
| 4 D0 | 25 | 30 |
| 5 +V | 3V3 | 3V3 |

Port pins 6 and 7 (D3, D4) stay free until stage 4. The ports have no numbers on them, so go by position. Looking into a port from the front of the console, the left column from the top is 1 GND (the lone pin at the top of the D shape), 2 CLK, 3 LATCH, 4 D0; the right column from the top is 5 +V, 6 D3, 7 D4.

### 2. The Pico, RESET and the cart LED

The Pico lives on the reader board, the 9 × 15 cm perfboard that sits on the case's deck and gets the cart chips in stage 2. Prepare the whole board now, so nothing needs cutting once parts are on it:

1. Cut the 90 × 16 mm slot for the Famicom connector, centred side to side with its front edge 43 mm from the board's front edge, and drill the six 2.7 mm screw holes, each 3 mm in from two edges: one at each corner and one in the middle of each long edge.
2. Solder the Pico to the board, with D1 (1N5817, band toward VSYS) and R1 (330 Ω) beside it. Keep it clear of the Famicom slot and leave the board's left edge free: U1–U10 go around the slot in stage 2, and U13 and U14 at the left edge in stage 3. Parts can stand about 16.9 mm tall away from the slot.
3. Wire it to the Nano: Pico GP0 through R1 to Nano 31, Nano 75 to GP1, Nano 41 to GP22, Nano 5V to D1's anode (D1's cathode to VSYS), and GND to GND.
4. RESET (the 6 × 6 mm tact switch): one leg to GND, the other to both Nano 71 and Pico GP4. The cart LED: Pico GP28 through R10 (330 Ω) to the LED's long leg, short leg to GND. Both go on the switch board behind the nose (see the case, below), so give them wires about 25 cm long; on the bench they can hang loose.
5. USB pad socket: solder four wires about 15 cm long between the USB-A female breakout (J10) and the micro-USB male plug breakout (J11): D+ to D+ and D− to D− (twist these two together), GND to GND. Run J10's VBUS to the Nano's 5V pin (or D1's anode), and leave J11's VBUS unconnected, so the Pico isn't fed from that side. Plug J11 into the Pico's own USB port. In the case J10 stands upright in the rear left panel; on the bench it can hang loose.
6. Leave every other Pico pin unconnected. The cart-switch inputs (GP26, GP27) have the Pico's own pull-ups switched on by the firmware, so with nothing on them it sees no cart. The pull-up resistors R2–R9 and the chips come in stage 2.

`hardware/wiring.md` has the same wiring as tables (stage 1).

### 3. Software

1. Nano: from stage 1 it runs the nfpga version of NESTang, because plain NESTang doesn't know the RESET key or the link to the Pico. Run `gateware/setup.sh` (fetches NESTang 0.12 and applies `nfpga-nano20k.patch`), open `nestang_nano20k.gprj` in Gowin EDA and press Run All, or run `gw_sh build.tcl nano20k`. Program `impl/pnr/nfpga_nano20k.fs` at 0x000000 as above. NESTang's `firmware.bin` stays as it is.
2. Pico W: unplug J11 from the Pico's USB port, hold BOOTSEL, plug the Pico into a computer and copy `nfpga_reader_w.uf2` onto it, then plug J11 back in. That file is built from `reader/firmware` with the Pico SDK (with its TinyUSB) and Bluepad32 4.2.0 (the commands are in the README and at the top of `reader/firmware/CMakeLists.txt`); it is not kept in the repo, because the Bluetooth stack inside it (BTstack) has its own licence. A plain Pico takes `reader/nfpga_reader.uf2` (ready-built in the repo), with USB pads but no Bluetooth. The same Pico firmware reads carts from stage 2: nothing to reflash then.

   The build makes a second file for each board, `nfpga_reader_w_serial.uf2` (`nfpga_reader_serial.uf2` for a plain Pico). With it the Pico's USB port is a serial port instead of the USB pad socket, for the save-backup menu and, on the Pico W, the Bluetooth commands (see Using it). Copy it on when you need those, then go back to `nfpga_reader_w.uf2`: the Pico SDK can't run its USB serial and USB pads in one firmware. `reader/nfpga_reader_serial.uf2` is the ready-built one for a plain Pico.

The patch adds the cart link (into NESTang's own ROM loader, so the SD menu still works), the wireless pad buttons that arrive over it, the save mirror, the RESET button, the Zapper bits on port 2, the expansion port, and composite and audio outputs. The parts for stages 2–4 plug into this same bitstream, so the Nano needs no reflashing later. It turns off the DualShock 2 option, whose pins it uses.

### 4. First power-on

Put the ROMs on the microSD card, plug in HDMI, the pads and USB-C power. What to expect in stage 1:

- The SD menu comes up, as there is no cart. Pick a game with pad 1; Select + Down on pad 1 goes back to the menu.
- The cart LED stays off. It only lights for a cart, from stage 2.
- RESET (a short press) restarts the game. Holding it for 2 seconds switches between cart and SD from stage 2; for now nothing visible happens.
- USB pad: plug it into the socket on the back. It is player 1 and works alongside the NES pad in port 1; a small USB hub in the socket takes a second pad, as player 2.
- Bluetooth: put a controller in pairing mode next to the console (see Using it). The Pico W's own LED comes on when it connects, and the pad works alongside the wired one on that port. With the serial-menu firmware on the Pico and the Pico on a computer by USB, its serial port answers p (how many pads are connected) and f (forget every paired pad).

### 5. Print and build the case

The case is 214 × 142 mm and 54 mm tall, printed in three colours of PETG: a graphite body, a black base and a red POWER key. A 45° nose across the front carries POWER, RESET, the nfpga name and the port numbers, all cut into the slope so they print cleanly. The Famicom slot is an open, recessed slot in the top, and the NES flap sits in the front under the nose. Every opening that a cable or controller plugs into is in one of three port panels, which lift out once the body is off, so you can reprint a panel until its sockets fit without reprinting the rest.

![nfpga, front left: a graphite body on a black base, with the red POWER key, RESET and the nfpga name on the sloped nose, the NES flap below it, two controller ports at right and the open Famicom slot in the top](blob/9e4c2b6a-153a)

![Front: POWER, RESET, nfpga and the port numbers on the nose; the NES flap and the front port panel below](blob/d1b37e9c-4353)

![A Famicom cart standing in the top slot and an NES cart in the front slot](blob/ebd78239-2620)

![Rear: vent slots under the top edge, the rear right panel with HDMI, USB-C and the microSD slot, and the rear left panel with the video and audio jacks and the Famicom expansion port](blob/1c37faab-ea71)

This rear picture shows the older panels: the rear right panel's USB-C port is now labelled POWER, and the rear left panel now has the USB pad socket between the video and audio jacks, with their labels above them.

**Where everything goes:**

- **Nose:** the red POWER key, with the cart LED shining through the slot in it, and the RESET key. Both press switches on a small switch board screwed inside the body. Above the controller ports, the numbers 1 and 2.
- **Front:** the NES flap, hung on a 1.75 mm filament pin and closing by its own weight; the front port panel at right, holding both controller ports.
- **Top:** the Famicom slot, open and recessed, straight over its connector.
- **Rear:** vent slots under the top edge. The rear left panel holds the expansion port (DA-15, held by its hex posts; stage 3), the USB pad socket (stage 1), VIDEO (yellow) and AUDIO (white) (stage 4); the rear right panel holds the microSD slot, POWER (USB-C: power, and programming the Nano) and the opening for the Nano's own HDMI socket. Each opening is labelled.
- **Inside, lower level:** the NES tunnel and cart rails, the NES slot board in two slotted posts (stage 2), and the Nano's carrier in four corner clips with its HDMI end at the back.
- **Inside, upper level:** the deck on five posts, with a notch at each end for the wire bundles (the NES bundle on the left, the Nano's wires on the right); the Famicom slot board between the deck's two fences (stage 2); the reader board on six standoffs above it, with the Pico on it from stage 1. Parts on the reader board can stand about 9.9 mm tall under the Famicom slot's collar and about 16.9 mm elsewhere.

![Taken apart from the back: the body lifted off the base, the three port panels lifted out of their windows, and the boards inside](blob/be67715f-f96f)

![Upper level with the body off: the deck, the Famicom slot board between its fences and the reader board above it](blob/62990e81-5b47)

![Lower level with the deck and reader board out: the NES tunnel and slot board, the Nano on its carrier, the controller ports and the rear sockets in their panels](blob/31959c73-33cb)

**Power and USB in the case.** The rear POWER (USB-C) breakout's VBUS goes through the POWER switch on the switch board to a USB-C plug breakout that plugs into the Nano; D+ and D− go straight through as a short twisted pair. The same rear port powers the console and lets Gowin Programmer reach the Nano. The Nano's own HDMI socket is the console's HDMI port: it sits just inside the rear right panel. The microSD extension plugs into the Nano's card slot, and its socket screws to the rear right panel. The Pico, and from stage 2 the reader and the carts, take their 5 V from the Nano's 5V pin, so POWER switches everything.

**Before you print:**

1. Build and test the stage 1 electronics on the bench (above). Leave the wires to each rear socket about 15 cm, so its panel can lift out.
2. Check the two front switches. POWER must latch: a self-locking push switch, 7 × 7 mm or smaller. RESET is a 6 × 6 mm tact switch. Measure each from its base to the top of its button, not pressed: 5 mm is right. If they're taller, note by how much (step 8 of the assembly).
3. Make the switch board. Cut perfboard to 48 × 12 mm and drill two 2.2 mm holes, 3 mm from each end and 3.5 mm up from the bottom edge. Solder POWER 12 mm right of the left hole and RESET 31 mm right of it, on that line. Drill a 3 mm hole 5.5 mm above POWER's centre, push the cart LED up through it from the back until it stands 1 mm proud, and glue it. RESET and the LED are already wired from step 2; solder POWER into the USB-C VBUS line (wiring below) with wires about 25 cm long.
4. Check the rear boards' holes: 22 mm apart on the USB-C breakout and 20 mm on the microSD socket board, centre to centre. If yours differ, have the rear right panel changed before you print it.

**Print settings** (files in `case/stl`, or laid out on plates in `case/3mf`; PETG, 0.4 mm nozzle, 0.2 mm layers; set for an Ender 3 V2 with a Sprite Pro direct-drive extruder). About 305 g in all: the body takes about 117 g of graphite, the base and the small black parts about 143 g of black, and the POWER key 2 g of red. The deck (44 g) is hidden inside, so print it in whichever colour you have more of. The 3MF files hold three plates: the base, the body, and everything else; on the third, move the POWER key to a plate of its own and print it in red.

| Part | Colour | How it prints | Walls, infill | About |
|---|---|---|---|---|
| nfpga_nose_body.stl | Graphite | Top down, no supports: every slope is 45°, and a short bridge forms over the POWER key hole | 3, 15% | 117 g |
| nfpga_nose_base.stl | Black | Floor down | 3, 20% | 122 g |
| nfpga_nose_deck.stl | Either (hidden inside) | As laid out | 3, 20% | 44 g |
| nfpga_nose_front_panel.stl, nfpga_nose_rear_panel_left.stl, nfpga_nose_rear_panel_right.stl | Black | Face down, so the labels print clean | 3, 30% | 3, 5 and 6 g |
| nfpga_nose_flap.stl | Black | On its back, barrel up | 3, 30% | 9 g |
| nfpga_nose_power_key.stl | Red | On its flange, cap up | 3, 40% | 2 g |
| nfpga_nose_reset_key.stl | Black | On its flange, cap up | 3, 40% | 1 g |

The body and the base each take 214 mm of the 220 mm bed: keep the skirt within 2 mm and use no brim. Print the three panels first and try each socket in its opening; a rough panel can simply be printed again. In stage 1 the front panel (controller ports), the rear right panel (POWER, microSD, HDMI) and the rear left panel's USB pad socket hold something; the rear left panel's EXP, VIDEO and AUDIO openings stay empty until stages 3 and 4. Try the USB-A socket in its pocket too: its metal shell should sit 1 mm behind the face, and a pad's plug should push fully home. If you have the DA-15 socket and RCA jacks to hand, try them in their openings now anyway, so a bad fit shows before the case is closed. Then:

- Run a 2 mm drill bit through the base's two hinge posts by hand, slowly, so the flap's pin turns freely.
- Pick any strings out of the lettering and numbers with a hobby knife.
- With the body upside down, melt an M3 insert into each corner post with the iron at about 230 °C, straight and flush, letting each cool before the next.

**Assembly (stage 1):**

1. Lay the front panel face down, slide the two controller ports into its frames from behind, noses through the openings, and tack each with two dabs of hot glue: it peels off if you reprint the panel. Lower the panel, face out, into its window at the base's front right.
2. Lay the Nano's carrier in the four corner clips, HDMI end to the back. The two slotted posts in front of it stay empty until the NES slot board goes in (stage 2).
3. Cut 136 mm of 1.75 mm filament with a slanted tip. Hold the flap between the hinge posts, barrel up, and push the pin in from the left, twisting, until its end is flush with the right post. The flap should swing in and fall shut.
4. Lay the rear left panel face down and push the USB-A socket (J10) into its pocket from behind, standing upright with its board toward AUDIO, until its shell sits against the face; tack it with two dabs of hot glue. Drop the panel into its window, face out. Its EXP, VIDEO and AUDIO openings stay empty for now.
5. Drop the rear right panel into its window. Push the POWER (USB-C) breakout and the microSD socket board into their openings and screw them to the bosses: M2.5 × 6 mm for USB-C, M2 × 6 mm for the microSD. Plug the microSD extension and the USB-C plug breakout into the Nano.
6. Slide the deck in, with the Nano's wires in the notch at its right end, and screw it to the five posts with M3 × 8 mm screws.
7. Lower the reader board, with the Pico on it, onto the six standoffs and screw it down with M2.5 × 6 mm screws. The space between the deck's fences, under the board's slot, stays empty until the Famicom slot board goes in (stage 2).
8. Turn the body upside down on a soft cloth and drop the red POWER key and the RESET key into their holes from inside, flange last. Set the switch board on its two bosses, switches on the keys, and screw it down with M2 × 6 mm screws. If your switches stand taller than 5 mm, first pack each boss with M2 nuts by the difference and use 10 mm screws. Press POWER: it should click on, and click off.
9. Tuck the wires in clear of the seam, turn the body over and lower it straight down: the rear panels' tops go under its hooks. Check that every panel sits flat in its window.
10. Hold the halves together, turn the case over and drive the four M3 × 25 mm countersunk screws up into the inserts, snug but not tight. Stick a rubber foot in each round recess.
11. Plug in HDMI and USB-C power and press POWER: the menu comes up. A USB pad in the socket on the back works straight away.

Until stage 2 the Famicom slot in the top opens straight onto the reader board: a strip of tape over it keeps dust and small objects out.

**Reprinting a panel.** Take out the four screws under the base, lift off the body and lift the panel straight out; it takes its sockets with it. How tightly the panels fit is one setting in the case's design, "Gap round each port panel" (0.25 mm now): a bigger gap makes all three looser.

**The design files.** The case was designed in Claude's 3D Builds. `case/design` holds its source (Partdown text files), `case/stl` one STL per printed part, each laid on its print face, and `case/3mf` the parts laid out on three plates for the Ender 3 V2.

**Opening it for the later stages.** Each later stage starts the same way: power off and unplug, take out the four screws under the base, lift the body straight off and set it upside down (the switch board stays in it, on its wires). Unscrew the reader board and lift it out on its wires; take out the deck's five screws if you need the lower level. Close it up in the reverse order, as in the assembly above.

## Stage 2: the cart reader

Stage 2 adds the two cart slots and the chips that read them. The Pico, its link to the Nano, RESET, the LED and the bitstream are already in place from stage 1: no new wires to the Nano and no reflashing.

**The boards.** Open the case and take the reader board out (see Opening it, above). U1–U10 go on the reader board around the Pico. The NES connector goes on its own board (126 × 22 mm, standing behind the front flap), joined to the reader board by a bundle of plain wires: one wire for each connector pin that is used, 54 wires about 20 cm long, soldered at both ends (the J1 table in `wiring.md` lists them). Colour them by group, tie the bundle every few centimetres and spread the ground wires through it. The Famicom connector goes on a 100 × 26 mm board under the reader board, its pins wired straight up through the slot. `hardware/wiring.md` (stage 2) lists every pin of every chip; this is what each part does:

| Part | Job |
|---|---|
| U1–U4 74HCT595 | Hold the CPU (A0–A14) and PPU (A0–A13) address, shifted in from the Pico |
| U5 74HCT04 | PPU /A13 for the carts; turns the Famicom slot's switch into the slot select |
| U6 74LVC4245A | CPU data between the 5 V carts and the 3.3 V Pico, both ways (save writes) |
| U7 74LVC245 | PPU data (CHR) from the carts to the Pico |
| U8 74HCT245 | R/W, M2, /ROMSEL and PPU /RD out at a full 5 V |
| U9, U10 74HCT157 | Give the strobes only to the selected slot, so only one cart ever answers |
| SW2, SW3 KW10 | One per slot, pressed by a seated cart: tells the Pico a cart is in, and which |
| R2–R9 | Keep R/W high, M2 low and the data buffers off while the Pico boots, so nothing can write to a save; R2 and R3 hold the cart-switch lines high |

The reader and the carts take 5 V from the Nano's 5V pin, the same wire that already feeds the Pico through D1, so you can still plug the Pico's own USB in while the console is on.

**First power-on with the slots, in this order:**

1. Before the chips go on (solder them straight to the board, or use low sockets: the case leaves about 9.9 mm of room under the Famicom slot and 16.9 mm elsewhere), power the board and check 5 V at every chip's power pin and 3.3 V at U6 pins 23/24 and U7 pin 20. With no cart in, the cart LED stays off and the console boots to the SD menu as in stage 1.
2. Fit the chips, no cart: the console boots to the SD menu as before.
3. A simple cart first (Super Mario Bros., any NROM game): power off, insert, power on. After about a second the cart LED lights steadily and the game starts. A slow blink means the read did not check out, so the cart plays read-only and its save is left alone: clean the cart's contacts with isopropyl alcohol and try again. A fast blink means the cart was not recognised, or its mapper is not supported, and the SD menu stays up.
4. A battery cart (Zelda, Final Fantasy, StarTropics): save in the game, power off, check the save is still there in a real NES if you have one.
5. Hold RESET for 2 seconds with a cart in: the console switches to the SD menu, and back again.

If the Pico is connected to a computer by USB, it prints what it found ("Legend of Zelda, The (USA): mapper 1, PRG 128K, save 8192, dump verified") on its USB serial port.

**Back in the case.** Slide the NES slot board down into its two slotted posts, connector to the front, with its bundle through the notch at the deck's left end. Lay the Famicom slot board flat between the deck's fences, connector up, lower the reader board over it with the connector up through its slot, and screw it down. Take the tape off the Famicom slot.

**What it reads.** 33 mapper types: NROM, MMC1, UxROM, CNROM, MMC3 (including MMC6, TxSROM, TQROM), MMC5, AxROM, MMC2, MMC4, Color Dreams, Namco 163/175/340, BNROM, NINA-001, GxROM, Sunsoft FME-7/5B, -1 and -4, Camerica, Bandai FCG/LZ93D50, Jaleco SS88006 and JF, Irem G-101 and H3001, Taito TC0190/TC0690, Tengen RAMBO-1, Namcot 108, UNROM 512 and the Bandai 74161 boards: about two thirds of the database, and almost every licensed cart. Konami VRC carts are not read, because NESTang on the Nano does not run them.

## Stage 3: the Famicom expansion port

A DA-15 female socket in the rear left panel's EXP opening, wired like the Famicom's: the Family BASIC keyboard, third-party expansion pads, the Famicom light gun and other add-ons plug in. The FPGA puts the console's own OUT0–OUT2 and read strobes on the port the moment the game makes them, and reads the six data lines back, so add-ons behave as on a Famicom. The bitstream already has this; until the port is fitted, the FPGA's own pull-ups keep its inputs idle.

1. Open the case and take the reader board out. Fit U13 (74HCT245) and U14 (74LVC245) at its left edge, beside the Famicom connector board's fence, with their 100 nF capacitors and the pull-ups R31–R36 (10 kΩ to 5 V).
2. Wire U13 and U14 to the Nano: Nano 56, 54, 55, 15 and 16 into U13, and U14's outputs to Nano 48, 49, 42, 86, 76 and 77 (table in `wiring.md`, stage 3). Header pins 52, 53, 79, 80 and 85 belong to the board's own HDMI, RGB LED and microSD card: leave them unconnected.
3. Lift the rear left panel out, hold the DA-15 socket on from inside, wide side up, and screw its two hex posts in from outside. Wire its 13 used pins (pins 2 SOUND and 3 /IRQ stay free) to U13 and U14 with wires about 15 cm long, so the panel can lift out with the socket on it (table J9 in `wiring.md`). Drop the panel back in its window.
4. Close the case and try an add-on: an expansion pad as player 1 or 2 in most Famicom games, or the keyboard with Family BASIC.

## Stage 4: composite, audio and the Zapper

**Composite and audio** go on a small strip soldered to the two RCA jacks in the rear left panel. Lift the panel out and nut the yellow jack into VIDEO and the white one into AUDIO.

| From | Through | To |
|---|---|---|
| Nano 17 (bit 0) | 2.7 kΩ | yellow RCA tip |
| Nano 18 (bit 1) | 1.3 kΩ | yellow RCA tip |
| Nano 19 (bit 2) | 680 Ω | yellow RCA tip |
| Nano 20 (bit 3) | 330 Ω | yellow RCA tip |
| Nano 72 (audio) | 1 kΩ, 10 nF to GND, 1 kΩ, 10 nF to GND, 10 µF (+ toward the filter), 10 kΩ to GND | white RCA tip |

The four resistors meet at the yellow tip; the TV's 75 Ω input makes the NES's own 1 V signal. Use 1% resistors, keep the four wires under 15 cm with a ground wire beside them, and leave about 15 cm to the jacks so the panel can lift out. HDMI and composite work at the same time; the SD menu shows on HDMI only.

**Port buffers.** The Zapper needs 5 V, so the ports move to 5 V and are read through buffers that keep the Nano's pins at 3.3 V. Fit U11 (74HCT245: clocks and latches out at 5 V) and U12 (74LVC245 powered from the Nano's 3V3: data in) on the Nano carrier, unsolder the stage 1 port wires and rewire the ports through them (table in `wiring.md`, stage 4). Port 2 gets D3 (light) to Nano 73 and D4 (trigger) to Nano 74 through U12. 10 kΩ pull-ups to 5 V hold the four port inputs high with nothing plugged in.

The Zapper goes in port 2 and needs a CRT on the composite output: HDMI TVs add too much delay for any light gun.

## Using it

- **Cart or SD** (from stage 2). A cart in either slot at power-on plays. No cart: the SD menu. **Hold RESET for 2 seconds** to switch between the cart and the SD menu without taking the cart out.
- **RESET** (a short press) restarts the game, like the NES button. Select + Down on pad 1 restarts the whole console (the cart is read again).
- **USB pads** (from stage 1). Plug a wired pad into the USB socket on the back: Xbox 360 and other XInput pads (most PC pads, 8BitDo pads in X-input mode), Xbox One and Series pads, PlayStation 4 and 5 pads, Switch Pro pads (and 8BitDo pads in Switch mode) and plain USB pads such as USB SNES-style pads. It is player 1, alongside the NES pad in port 1; a small USB hub in the socket takes a second pad, as player 2. Buttons are as for Bluetooth controllers, below. Plain USB pads number their buttons in no fixed order: the firmware follows the common USB SNES-style pads, so on another plain pad A and B may come out swapped.
- **Bluetooth controllers** (Pico W). Put the controller in pairing mode near the console: PlayStation 4 and 5 pads, hold Share (Create) and PS until the light flashes fast; Switch Pro and Xbox pads, hold the small pair button; 8BitDo pads, their Bluetooth pairing button. It connects in a few seconds and reconnects by itself the next time you switch it on. The first controller to connect is player 1, the second player 2, and each works together with the wired pad on that port. Buttons: the D-pad or the left stick for directions; the right-hand face button and the top one are A, the bottom and left-hand ones are B (as an SNES pad plays NES games); Start is Start (Options, +, Menu) and Select is Select (Share, −, View). To make the console forget every paired controller, copy the serial-menu firmware onto the Pico (step 3 of stage 1), connect the Pico's USB to a computer, open its serial port and type f; p shows how many are connected.
- **Saves** in battery carts live in the cart and are written as the game saves; switch off when the game says it has saved, as on an NES. The reader also keeps the save it found at power-on in its own memory (the last 16), so a save that goes wrong can be put back: copy the serial-menu firmware onto the Pico (step 3 of stage 1), connect the Pico's USB to a computer, open its serial port, and type l to list them or r and a number to write one back into the cart. Then copy the normal firmware back for USB pads. Games loaded from the SD card do not keep saves (NESTang 0.12 does not save to the card).
- **Famicom add-ons** (from stage 3) go in the port at the back (EXP): the keyboard (with Family BASIC), expansion pads (most Famicom games accept one as player 1 or 2) and the Famicom light gun (on a CRT, like the Zapper, from stage 4).
- **Swap carts with the power off**, as on an NES. Pulling a cart out while it plays drops back to the SD menu.
- **The light in the POWER key** (the cart LED): on = cart playing and verified; slow blink = playing read-only because the read did not check out, the cart's save is not touched (clean the contacts); fast blink = cart not recognised or its mapper not supported (the SD menu is up); double flash = a save write did not read back.

## Known limits

- The case hasn't been printed yet. The port panels' fit and the flap's swing on its pin are the first things to check, and the screw spacing on the USB-C and microSD bosses comes from typical boards, so measure yours.
- Konami VRC carts (Castlevania III JP, Gradius II, Contra JP and others) are not supported; neither are the Famicom Disk System or carts outside the database.
- Saves larger than 8 KB (SOROM and SXROM boards such as Dragon Warrior III and IV, some Koei MMC5 carts) stay on the cart: the game plays, the console does not load or update that save. Bandai carts that save to an EEPROM play without saves.
- Famicom expansion sound comes from NESTang's own MMC5, Namco 163 and Sunsoft 5B sound, not from the cart.
- The expansion port's SOUND (pin 2) and /IRQ (pin 3) are not connected; the few add-ons that need them won't work.
- Bluetooth has not been tried with real controllers yet: the button path from the reader into the console is tested in simulation and the Pico W firmware builds, but pairing can only be checked on hardware. It uses Bluepad32, which lists DualShock 3 and 4, DualSense, Switch Pro and Joy-Cons, Wii and Wii U, Xbox Wireless (the Bluetooth models) and 8BitDo pads. Wireless keyboards and mice are ignored. The Zapper and Famicom add-ons stay wired.
- USB pads have not been tried on hardware yet, and neither has Bluetooth and USB running together on one Pico W: test both on the bench before the case is closed. The button mapping of each pad family is checked by host tests in `reader/test`, and the firmware builds cleanly with Pico SDK 2.1.1 and Bluepad32 4.2.0, but it has not run on a Pico yet. Xbox One and Series pads, and pads through a hub, are the least certain.
- The Zapper needs a CRT on composite. The SD menu is on HDMI only.
- Untested on hardware so far. In simulation the whole patched console loads a cart from the reader, runs it, takes pad input and mirrors saves, and the reader firmware passes its tests against model carts; but the FPGA build has not been run through Gowin's tools here, and real carts are the real test. Bring stage 2 up with a few common carts first.

**Sources:** [NESTang](https://github.com/nand2mario/nestang) (GPLv3, the NES core and SD menu) · [sanni cartreader](https://github.com/sanni/cartreader) (the cart database, GPLv3) · [Bluepad32](https://github.com/ricardoquesada/bluepad32) (Bluetooth controllers, Apache 2.0) · [TinyUSB](https://github.com/hathach/tinyusb) (USB host for wired controllers, MIT, part of the Pico SDK) · [NESdev wiki](https://www.nesdev.org/wiki/) (cartridge connectors, mappers, 2C02 video levels) · [Tang Nano 20K](https://wiki.sipeed.com/hardware/en/tang/tang-nano-20k/nano-20k.html) (board and pin headers)
