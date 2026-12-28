# The nfpga case

![The case from the front left: graphite body, black base, red POWER key on the sloped nose](renders/front.png)

214 × 142 × 54 mm, printed in PETG in three colours: a graphite body, a black base and a red POWER key.
It is designed for a 220 × 220 mm bed (an Ender 3 V2 here), and every part prints without supports.

The ports sit in three panels (one at the front for the controller ports, two at the back for the
other sockets) that lift out once the body is off, so a panel whose sockets don't fit can be reprinted
on its own.

## What's here

| Folder | What |
|---|---|
| [`stl/`](stl) | One STL per printed part, each lying on the face it prints on |
| [`3mf/`](3mf) | The same parts on three plates for a 220 × 220 mm bed: 1 the base, 2 the body, 3 everything else |
| [`design/`](design) | The source: Partdown text files from Claude's 3D Builds. `main.asm` puts the case together; each `.part` file is one printed part or a stand-in for a board or socket; `build_it.tab` holds the print and assembly steps and `try_it.tab` loads a cart of each kind |
| [`renders/`](renders) | Pictures of the case, closed, opened up and taken apart. They show the older rear panels: the rear right panel's USB-C port is now labelled POWER, and the rear left panel now has a USB pad socket between the video and audio jacks |

## Printing

| Part | Colour | How it prints | Walls, infill | About |
|---|---|---|---|---|
| `nfpga_nose_body.stl` | Graphite | Top down, no supports | 3, 15% | 117 g |
| `nfpga_nose_base.stl` | Black | Floor down | 3, 20% | 122 g |
| `nfpga_nose_deck.stl` | Either (hidden inside) | As laid out | 3, 20% | 44 g |
| `nfpga_nose_front_panel.stl`, `nfpga_nose_rear_panel_left.stl`, `nfpga_nose_rear_panel_right.stl` | Black | Face down | 3, 30% | 3, 5 and 6 g |
| `nfpga_nose_flap.stl` | Black | On its back, barrel up | 3, 30% | 9 g |
| `nfpga_nose_power_key.stl` | Red | On its flange | 3, 40% | 2 g |
| `nfpga_nose_reset_key.stl` | Black | On its flange | 3, 40% | 1 g |

PETG, 0.4 mm nozzle, 0.2 mm layers. The body and the base each take 214 mm of the bed, so keep the
skirt within 2 mm and use no brim. On plate 3, move the POWER key to a plate of its own and print it
in red. Print the three panels first and try the sockets in them.

The steps for printing, fitting the inserts and putting the console together are in the
[build guide](../docs/nfpga_build_guide.pdf), under "Stage 1: your first build", step 5 "Print and build the case".

## Changing it

The one setting meant for tuning is in `design/main.asm`: `panel_fit`, the gap round each port panel
(0.25 mm; anything from 0.1 to 0.5 mm). A bigger gap makes all three panels looser. The lettering's
size and depth are settings in `design/nose_body.part`.

## Before you print

The case hasn't been printed yet. Check the first prints of the panels and the flap's swing on its
pin before printing the body and the base. The screw bosses for the rear USB-C breakout and the
microSD socket board are spaced for typical boards (22 mm and 20 mm between holes): measure yours.
