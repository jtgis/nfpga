<p align="center"><img src="docs/assets/hero.jpg" alt="nfpga: a graphite console on a black base, with a red POWER key on its sloped nose, an NES flap in front, two controller ports and a Famicom slot in the top" width="820"></p>

<h1 align="center">nfpga</h1>
<p align="center"><b>NES + Famicom, in hardware.</b> Your cartridges. Your saves.</p>
<p align="center">
  <a href="docs/nfpga_build_guide.pdf"><b>Build guide (PDF)</b></a> ·
  <a href="docs/nfpga_bom.pdf">Parts list (PDF)</a> ·
  <a href="docs/assets/nfpga_film.mp4">Film</a> ·
  <a href="hardware/wiring.md">Wiring</a>
</p>

nfpga is a NES and Famicom console built around a Sipeed **Tang Nano 20K** FPGA running
[NESTang](https://github.com/nand2mario/nestang). It plays your **NES and Famicom cartridges** — a
Raspberry Pi Pico W reads the cart into the console in a couple of seconds and writes every **battery
save back to the cart** as you play — or games from a **microSD** card. HDMI and composite video,
line audio, two NES controller ports, **wired USB and Bluetooth controllers**, a Famicom expansion port and the Zapper, in a printed case with a front-loading NES slot
behind a flap, an open Famicom slot in the top, and every port in a panel you can reprint on its own.

> **Status:** design complete; the gateware and reader firmware pass their simulations and tests
> against model carts. The first hardware build is in progress.

## Build it in four stages

The first stage is a whole console in its case; each later stage adds one thing.

| Stage | You add | You can play |
|---|---|---|
| 1 | The case (fits a 220 × 220 bed), two NES controller ports, the Pico W, a USB pad socket, POWER and RESET | ROMs from microSD on HDMI, with NES, USB and Bluetooth pads, in the finished case |
| 2 | The cart reader: NES and Famicom slots and their chips | Your carts, with their saves, or the SD card |
| 3 | The Famicom expansion port | Famicom keyboard, expansion pads and light gun |
| 4 | Composite video, line audio, port buffers | A CRT through composite, the Zapper |

Everything you need is in the **[build guide](docs/nfpga_build_guide.pdf)**: parts per stage with
estimated cost, every wire, bring-up order, print settings and assembly.

## Quick start

| What | How |
|---|---|
| Pico firmware | Pico W (USB and Bluetooth controllers): build `nfpga_reader_w.uf2` (below). Plain Pico (USB controllers): [`reader/nfpga_reader.uf2`](reader/nfpga_reader.uf2). Unplug the USB pad lead from the Pico, hold BOOTSEL, plug the Pico in, copy the file onto it. The `_serial` files instead give the USB serial menu for save backups ([`reader/nfpga_reader_serial.uf2`](reader/nfpga_reader_serial.uf2) for a plain Pico) |
| FPGA bitstream | `gateware/setup.sh`, open `nestang/nestang_nano20k.gprj` in Gowin EDA, Run All; program `impl/pnr/nfpga_nano20k.fs` with Gowin Programmer |
| Case | Print the STLs in [`case/stl`](case/stl), or the plates in [`case/3mf`](case/3mf) (PETG in three colours; settings in the guide and [`case/README.md`](case/README.md)) |

## What's in here

| Folder | What |
|---|---|
| [`docs/`](docs) | Build guide and parts list (PDF and Markdown), and the project web page (GitHub Pages) |
| [`hardware/`](hardware) | `wiring.md`: every connection, stage by stage; `netlist.csv`; `gen_design.py` builds and checks both |
| [`gateware/`](gateware) | The NESTang v0.12 patch for the Nano 20K, the cart link, save mirror and composite modules, simulations |
| [`reader/`](reader) | Pico firmware (C, Pico SDK; TinyUSB for wired USB controllers, Bluepad32 for the Pico W's Bluetooth controllers), the cart database tool, host tests against model carts and USB pad reports |
| [`case/`](case) | The case: its 3D design source, printable STLs, 3MF print plates, renders |
| `bom.csv`, `nfpga_bom_by_stage.xlsx` | Parts per stage with search links and estimated cost |
| [`tools/`](tools) | Builds the BOM, the PDFs and the web page; `built2stl.py` turns the case design into the studio's parts |
| [`marketing/`](marketing) | The 3D studio and score used for the renders and film |

## Tests

```sh
make -C reader/test && reader/test/test_reader && reader/test/test_backup && reader/test/test_pads && reader/test/test_usb_pads   # every supported mapper: identify, dump, saves; save backups; wireless pad mapping; USB pad reports
gateware/sim/run.sh                              # cart link, save mirror, reader-to-console co-simulation (Icarus Verilog)
gateware/sim/system/run.sh nestang               # the whole patched console in Verilator: loads a cart over the link, runs it, mirrors saves, takes wireless pad buttons
NESTANG_CST=/path/to/nestang/src/nano20k/nestang.cst python3 hardware/gen_design.py   # wiring regenerated and checked against gateware, firmware and the board's own pin uses
```

`reader/test/mkframe game.nes out.frame` runs the real reader firmware and database on a model cart built from a
`.nes` file; `gateware/sim/system/work/obj/Vnestang_top out.frame --frames 200 --shot 150:shot.ppm` then plays it on
the simulated console and saves a screenshot.

## Build the Pico firmware (USB and Bluetooth controllers)

The Pico W build links [Bluepad32](https://github.com/ricardoquesada/bluepad32) 4.2.0 and the Pico SDK's
BTstack. Its `.uf2` is not kept in this repo (see Licence), so build it once:

```sh
git clone --branch 2.1.1 https://github.com/raspberrypi/pico-sdk
git -C pico-sdk submodule update --init lib/btstack lib/cyw43-driver lib/tinyusb
git clone --branch 4.2.0 https://github.com/ricardoquesada/bluepad32
cd reader/firmware
cmake -B build_w -DPICO_BOARD=pico_w -DPICO_SDK_PATH=$PWD/../../pico-sdk -DBLUEPAD32_ROOT=$PWD/../../bluepad32
make -C build_w          # -> build_w/nfpga_reader_w.uf2 and nfpga_reader_w_serial.uf2
```

A plain Pico builds the same way without `-DPICO_BOARD=pico_w` and `-DBLUEPAD32_ROOT`, giving
`nfpga_reader.uf2` (USB pads) and `nfpga_reader_serial.uf2`.

`nfpga_reader_w.uf2` reads wired USB pads on the Pico's own USB port (TinyUSB host, on the Pico's second
core) and Bluetooth pads together; `nfpga_reader_w_serial.uf2` swaps the USB pads for the USB serial
menu (save backups, forget paired pads), because the Pico SDK can't have both in one firmware.
Put a controller in pairing mode near the console and it connects: the first is player 1, the second
player 2, alongside the wired pads. A USB pad is player 1 (a second one, through a hub, player 2).
USB pads and Bluetooth together are untested on hardware. Details are in the build guide under "Using it".

## Rebuild the docs and page

```sh
python3 tools/mkbom.py     # bom.csv + nfpga_bom_by_stage.xlsx
python3 tools/mkpdf.py     # docs/nfpga_build_guide.pdf + docs/nfpga_bom.pdf
python3 tools/mksite.py    # docs/index.html + docs/assets from marketing/web/ad_page.dc.html
```

## Web page

`docs/` is a ready GitHub Pages site: **Settings → Pages → Deploy from a branch → `main` / `/docs`**.
It is published at `https://<you>.github.io/<repo>/`, and its GitHub links point back to this repo
on their own. Elsewhere, set `REPO_URL` in `tools/mksite.py` (or edit the `data-repo` links in
`docs/index.html`).

## Licence

GPL-3.0 (see [LICENSE](LICENSE)). The gateware patches [NESTang](https://github.com/nand2mario/nestang)
(GPL-3.0) and the reader firmware includes a database compiled from the
[sanni cartreader](https://github.com/sanni/cartreader) `nes.txt` (GPL-3.0).

The Pico W build also links [Bluepad32](https://github.com/ricardoquesada/bluepad32) (Apache 2.0) and
[BTstack](https://github.com/bluekitchen/btstack), which has its own licence: free for personal,
non-commercial use, and through the Raspberry Pi Pico SDK's licence on Pico W boards. Whether a binary that
combines it with GPL code may be passed on is a question this repo avoids by shipping the source and the
build steps for that variant, not the binary. Build it for yourself.

NES and Famicom are trademarks of Nintendo. nfpga is an independent hobby project, not affiliated
with or endorsed by Nintendo.
