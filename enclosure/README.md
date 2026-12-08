# Building the UMD-USB drive

This is the hardware half of the UMD-USB Bridge: a PSP-2000 cut down to the UMD drive and board, in a slim 3D-printed desk case. The UMD door faces up, the LCD faces the desk behind a window, USB comes out the back, and a small button on top turns it on. Insert a disc and it shows up on your computer.

<img src="renders/assembled.jpg" alt="The case assembled, with the PSP's back and UMD door showing between the two end caps" width="100%">

> [!NOTE]
> This documents one build. The shell was trimmed by hand, so no two will be quite the same: print the fit test first and adjust the parameters in `case.py` to your unit (see [Changing the design](#changing-the-design)). Everything here is generated from that one script.

## What you need

**The PSP**
- A PSP-2000. To boot straight into the bridge with no Memory Stick you need ARK's custom IPL, which only some boards support: **TA-085, TA-088v1 or TA-088v2**. Check yours with PSPident before you start.

**Printed parts** (PLA is fine, PETG for the clips)
- `tray.stl`, `cap_batt.stl`, `cap_umd.stl`, and optionally a clip. See [Printing](#printing).

**Hardware**
- 1 × 12 × 12 mm momentary tact switch, normally open, 4 legs, **7.7 mm tall** from the underside of the body to the top of its round 6.7 mm plunger. The plunger is the power button
- 4 × M2 × 8 countersunk self-tapping screws, for the two caps
- 4 × 8 mm stick-on silicone bumpers, for the feet
- Thin wire (30 AWG wire-wrap or similar)

**Tools**
- Small Phillips screwdriver and spudger, to take the PSP apart
- Flush cutters, a hobby knife and a file, to trim the shell
- A fine-tipped soldering iron and a multimeter

## 1. Install the software first

Do this while the PSP is still whole, with its screen, buttons and battery working. It's much harder to fix anything afterwards.

1. Install ARK and its custom IPL, then the bridge in flash0. Follow [Download](../README.md#download) in the main README and the `INSTALL.txt` in the flash0 zip, and read the warning there about flash0 first.
2. Power on with no Memory Stick. The PSP should boot straight into the bridge with no XMB.
3. Plug it into your computer and insert a UMD. A drive named after the game should appear, holding `UMD9660.ISO`.

Only cut once all three work.

## 2. Strip and trim the PSP

<img src="renders/photo-lcd-side.jpg" alt="The stripped PSP, LCD side up, with the faceplate and buttons removed" width="49%"> <img src="renders/photo-flex-out.jpg" alt="The back of the trimmed PSP with the button flex pulled out of the battery bay" width="49%">

1. Take out the battery and Memory Stick, and take the PSP apart.
2. Leave off the front faceplate and buttons. The LCD stays on the board: it's optional for a headless drive, but it shows the bridge's status and the case has a window for it.
3. Trim the back shell's ends back to the UMD drive. This build ended up at **115.5 × 71.6 × 18.7 mm**: the UMD door, the empty battery bay beside it, and not much else. Cut a little at a time and file the edges smooth. Stay well clear of the UMD door's own edges and the memory card end: cuts close to the door look rough and can stop it closing.
4. The button membranes stay connected on their flex. Fold the flex back over the end of the shell and roll it into the empty battery bay. The case leaves a 3.5 mm gap at that end so the fold isn't crushed.

<img src="renders/photo-flex-rolled.jpg" alt="The flex rolled into the old battery bay" width="60%">

**The board's mounting ear** at the UMD end (marked ① on the board) sticks out past the shell. You don't need to cut it: that end of the case is 6.5 mm longer and has a pocket for it.

**Optional: the LED transistors.** On the back of the board, the transistors that drive the Memory Stick and Wi-Fi LEDs can catch on the shell. In the TA-085 service manual these are Q5503 (Memory Stick LED) and Q5501/Q5504 (Wi-Fi LED). Desolder them rather than cutting them off: their pads connect to the SYS_+1.9V and LED_+5.5V rails, and a cut that leaves a sliver shorting either one to ground will stop the board booting. Check the designators on your board, because TA-088 layouts differ from the TA-085 manual.

## 3. Wire it

### Power over USB

The case is designed around a PSP with no battery, running from the mini-USB port on its back.

> [!IMPORTANT]
> This step isn't written up yet. Without a battery, a PSP-2000 won't power on from USB alone, and how the board is wired to do it is still to be documented here.

### Power button

The PSP's own power switch turns the console on by briefly connecting **/KEY_POWER** to **GND**. Wire your tact switch across the same two points:

- **On the power switch:** in the TA-085 service manual it's S301 on the SW-510 power board. Solder to the two contacts it bridges when you slide it up.
- **At the board connector:** CN5201, where pin 10 is /KEY_POWER and pin 9 is GND.

Leave /KEY_HOLD alone. If you're not sure which contacts are which, use a multimeter: /KEY_POWER reads as connected to GND only while the original switch is held in the power-on position. Again, check against your own board if it isn't a TA-085.

Use one leg on each side of the tact switch: the two legs on the same side are joined inside it.

## Printing

| STL | Orientation | Notes |
|---|---|---|
| `fit_test.stl` | as it comes, ~10 min | A 4 mm slice of the tray's walls. Print this first and drop the PSP in to check the footprint, the corners and the USB notch |
| `tray.stl` | floor down, no supports | 134.5 × 79.6 × 20.3 mm. LCD window, recesses for the bumpers, the USB notch, a pocket for the mounting ear, the flex gap at the battery end, and a fingernail dip for the UMD door |
| `cap_batt.stl` | top face down, no supports | The plate over the battery bay. Underneath: a sleeve the power switch snaps into, two stops that hold the PSP down, and a shallow relief where the flex folds over |
| `cap_umd.stl` | flat | The plate over the UMD end |
| `clip_*.stl` | on its side, PETG | Optional back plates for mounting it on another handheld. See [Clips](#clips) |

No supports are needed for any part.

## 4. Assemble

<img src="renders/exploded.jpg" alt="Exploded view: the tray, the PSP, and the two caps above it" width="100%">

1. **Feet.** Stick the four bumpers into the recesses on the underside of the tray.
2. **The switch.** Turn the battery cap over. Hold the tact switch plunger up, with its legs facing the sleeve's open sides (front and back), and push it up into the sleeve until it clicks. The two end walls flex out and their lips catch under the switch body, so pressing it can't push it out. No glue. To remove it, ease one wall outward with a fingernail.

   <img src="renders/button-exploded.jpg" alt="The battery cap from underneath, with the tact switch below its sleeve" width="49%"> <img src="renders/button-section.jpg" alt="Cut-away: the switch held in the sleeve, its plunger up through the cap" width="49%">

3. **The PSP.** Lower it into the tray LCD down, UMD end first, so the mounting ear goes into its pocket and the mini-USB port lines up with the notch in the back wall.
4. **The flex.** Make sure it comes up through the gap at the battery end and curves over into the bay, without a sharp crease.
5. **Wires.** Solder the switch wires to the power points from step 3, and tuck them into the bay.
6. **Caps.** Lay the battery cap over the bay, then the UMD cap over the other end, and fit two screws in each. The screws cut their own threads into the end walls, so stop as soon as they're snug, or they'll strip the plastic.
7. **Test.** Plug in USB and press the button. Insert a disc and check it opens and closes freely: the door hinges along the front and lifts from the back, and the dip in the back wall is there for your fingernail.

<img src="renders/nail.jpg" alt="The fingernail dip in the back wall beside the UMD door" width="100%">

## Clips

The `clip_*` plates mount the drive on the back of another handheld. Each plate's ears snap into the grooves in the tray's end walls, its hooks go over the top and bottom edges of the other device, and the LCD window stays open.

| STL | For |
|---|---|
| `clip_vita1000.stl` | PS Vita 1000 |
| `clip_vita2000.stl` | PS Vita 2000 (slim) |
| `clip_pspgo.stl` | PSP Go |
| `clip_generic.stl` | a placeholder, until the AYN Thor top half is measured |

<img src="renders/clip_vita.jpg" alt="The case clipped to the back of a PS Vita-sized block" width="100%">

## Changing the design

Everything is generated by `case.py`, which builds the parts in Blender and exports the STLs:

```
blender -b -P case.py -- --out . --scan scan-back-mm.blend   # rebuilds stl/ and umd-usb-case.blend
blender -b umd-usb-case.blend -P render.py -- renders         # preview images
```

`scan-back-mm.blend` is a 3D scan of the trimmed PSP from this build, scaled to millimetres and placed in the tray, so you can check the fit in Blender. It's only a reference: it doesn't change the parts.

### Parameters

These are at the top of `case.py`. The scan is accurate to about ±1–2 mm, so measure your own unit:

- `DEV_L, DEV_W, DEV_T`: 115.5 × 71.6 × 18.7, the trimmed shell's length, front-to-back depth and thickness
- `CLR`, `EXTRA_Y`: clearance around the shell, and extra room front and back
- `FLEX_GAP`: the gap at the battery end for the flex (3.5 mm)
- `POCKET_R`: the pocket's corner radius. It's tight (1.5 mm) because the trimmed end of the shell is square
- `DOOR_X0, DOOR_X1`: -37 / +34, where the UMD door starts and ends, measured from the middle of the shell. The UMD cap stops 0.8 mm short of it, the battery cap 3.8 mm
- `USB_X`: -3, the mini-USB position along the back edge, measured from the middle
- `NAIL_X, NAIL_R`: the fingernail dip's position and radius (16 mm wide, centred 2 mm in from the door's battery-end edge)
- `SW12, SW_TOTAL, SW_ACT, SW_PROUD`: the switch's body width, height to the plunger top, plunger diameter, and how far it stands above the cap. Change `SW_TOTAL` for a switch of a different height
- `EAR_EXTRA, TAB_Y, TAB_W`: how much longer the UMD end is (6.5 mm) for the mounting ear, and where the ear's pocket sits along the back edge
- `LCD_X, LCD_Y, LCD_W, LCD_H`: the screen window

### Adding a clip

Add a line to `CLIPS` in `case.py`: the device's height (the edge-to-edge span the hooks grab), its thickness at those edges, and where along the plate the hooks sit. Choose hook positions that miss ports and shoulder buttons.

### Thickness

| | |
|---|---|
| PSP (scan) | 18.7 mm |
| Floor under the LCD | 1.6 mm |
| Caps over each end | 1.6 mm |
| **Case** | **21.9 mm**, or 20.3 mm across the door channel |
| On the bumpers | about 23 mm |
| With a clip plate | +2 mm |

The tray finishes flush with the back shell. The caps are 1.6 mm plates over each end, so the UMD door sits in a full-width channel between them, with nothing beside it to stop it opening.
