# Building the UMD-USB drive

This is the hardware half of the UMD-USB Bridge: a PSP-2000 cut down to the UMD drive and board, in a slim 3D-printed desk case. The UMD door faces up, the LCD faces the desk behind a window, USB comes out the back, and a small button on top turns it on. Insert a disc and it shows up on your computer.

<img src="renders/finished-top.jpg" alt="The finished build: the PSP's UMD door between two printed end caps, the power button on the left cap" width="100%">

<img src="renders/finished-back.jpg" alt="The back of the finished build, with the mini-USB port in its notch" width="49%"> <img src="renders/finished-lcd.jpg" alt="The underside of the finished build, with the LCD behind its window" width="49%">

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
- Thin wire (30 AWG wire-wrap or similar), for the USB jumper and the button

**Tools**
- Small Phillips screwdriver and spudger, to take the PSP apart
- A Dremel or other rotary tool with a cutting disc, plus flush cutters, a hobby knife and a file, to trim the board and the back chassis
- A fine-tipped soldering iron and a multimeter

## The steps

1. Install ARK-5 and the bridge, and test that it serves a UMD over USB.
2. Take the PSP apart, trim the board, and cut the back chassis down to match. The front faceplate isn't used.
3. Remove the Memory Stick slot, and keep only the ribbon with the power switch.
4. Jumper USB power to the barrel jack's 5 V line, so it runs from USB with no battery.
5. Wire a momentary switch across the PSP's power switch.
6. Print the case and put it together.

## 1. Install the software first

Do this while the PSP is still whole, with its screen, buttons and battery working. It's much harder to fix anything afterwards.

1. Follow steps 1 to 4 of the [main README](../README.md#getting-started): put the PSP on official firmware 6.60 or 6.61, install ARK-5 with FasterARK and its custom IPL, try the bridge from the Memory Stick, then install it in flash0. For a PSP that will have no screen, use the headless build.
2. Power on with no Memory Stick. The PSP should boot straight into the bridge with no XMB.
3. Plug it into your computer and insert a UMD. A drive named after the game should appear, holding `UMD9660.ISO`.

Only take it apart once all three work. After the trim there's no Memory Stick slot, so the bridge has to run from flash0.

## 2. Trim the board and the shell

<img src="renders/photo-lcd-side.jpg" alt="The stripped PSP, LCD side up" width="49%"> <img src="renders/photo-flex-out.jpg" alt="The back of the trimmed PSP with the power switch ribbon pulled out of the battery bay" width="49%">

Of the PSP's case, only the back chassis is kept, with the UMD drive in it. The front faceplate is not used. Apart from those, this is all the PSP hardware the mod keeps: the trimmed main board, the LCD, and the ribbon with the power switch. Everything else is removed.

<img src="renders/photo-parts-kept.jpg" alt="The parts that are kept: the trimmed TA-088 main board, the LCD panel, and the ribbon with the power switch" width="80%">

1. Take out the battery and Memory Stick, and take the PSP apart.
2. Trim the board following the [PSP-2000 board trimming](https://bitbuilt.net/forums/threads/psp-2000-board-trimming.7329/) thread on BitBuilt. It covers which parts of the board can go and where it's safe to cut.
3. Remove the Memory Stick slot.

   This build's trim on a TA-088 board, with the three cuts marked. The edges show pink where they were cut, and the mounting ear (①) stays:

   <img src="renders/photo-board-trim.jpg" alt="A trimmed TA-088 board with three cut lines marked along its edge, next to the mounting ear marked ①" width="60%">

4. Of the ribbon cables, keep only the one that carries the power switch. The others can come off.
5. Leave off the front faceplate and buttons: only the back chassis goes back on. The LCD can stay: it's optional for a headless drive, but it shows the bridge's status and the case has a window for it.
6. Narrow the back chassis with a Dremel (or similar rotary tool):
   - Cut away the left side of the chassis so it lines up with the edge of the trimmed board, where the PCB is now exposed.
   - Cut back the battery compartment to match.

   Cut a little at a time, test-fit the board as you go, and file the edges smooth. Stay well clear of the UMD door's own edges: cuts close to the door look rough and can stop it closing.

   The cut chassis. The left side and the battery compartment are cut back in line with the board. The ribbon hanging off the left side is the one with the power switch, and it gets rolled into the battery compartment:

   <img src="renders/photo-chassis-top.jpg" alt="The cut chassis from straight above: the battery compartment cut back beside the UMD door, the power switch ribbon off to the left" width="49%"> <img src="renders/photo-chassis-cut.jpg" alt="The back chassis cut down: left side and battery compartment cut back in line with the board, with the power switch ribbon hanging off the left" width="49%">

This build ended up at **115.5 × 71.6 × 18.7 mm**: the back chassis with the UMD drive, the board, and the cut-back battery bay beside it.

The kept ribbon folds back over the end of the shell and rolls into the empty battery bay. The case leaves a 3.5 mm gap at that end so the fold isn't crushed.

<img src="renders/photo-flex-rolled.jpg" alt="The power switch ribbon rolled into the old battery bay" width="60%">

**The board's mounting ear** at the UMD end (marked ① on the board) sticks out past the shell. You don't need to cut it: that end of the case is 6.5 mm longer and has a pocket for it.

**Optional: the LED transistors.** On the back of the board, the transistors that drive the Memory Stick and Wi-Fi LEDs can catch on the shell. In the TA-085 service manual these are Q5503 (Memory Stick LED) and Q5501/Q5504 (Wi-Fi LED). Desolder them rather than cutting them off: their pads connect to the SYS_+1.9V and LED_+5.5V rails, and a cut that leaves a sliver shorting either one to ground will stop the board booting. Check the designators on your board, because TA-088 layouts differ from the TA-085 manual.

## 3. Wire it

### Power over USB

With no battery, the PSP won't run from the mini-USB port on its own, but it will run from the barrel jack (the DC-in for the PSP's own charger). So solder a jumper wire from the **5 V pin of the mini-USB port** to the **5 V line of the barrel jack**. USB then powers the PSP the way its charger would.

1. **At the mini-USB port:** solder the wire to pin 1, the outermost pin at one end of the row. That's VBUS, the 5 V supply from the computer.
2. **At the barrel jack:** run the wire across the board and solder it directly to the solder pad of the jack's left-hand pin, with the board turned as in the photo below. That's the pin nearest fuse F602 (marked 2.5A).

Keep the wire short and flat against the board so the case still closes, and check with a multimeter that it isn't shorted to ground before you power it on.

<img src="renders/power-usb-pin.jpg" alt="The jumper wire soldered to pin 1 of the mini-USB port" width="49%"> <img src="renders/power-barrel-jack.jpg" alt="The other end of the jumper soldered to the pad of the barrel jack's left-hand pin, next to fuse F602" width="49%">

> [!CAUTION]
> Once the jumper is in, don't plug the PSP's own charger into the barrel jack while it's connected to a computer. The two supplies would be joined, and the charger could push current back into the computer's USB port.

### Power button

The PSP's power switch is on the ribbon you kept. Solder a momentary switch across its power-on contacts, so pressing it does the same as sliding the PSP's switch up to turn it on.

Behind the scenes, sliding the switch up briefly connects **/KEY_POWER** to **GND**. In the TA-085 service manual that's S301 on the SW-510 power board, which reaches the main board through CN5201 (pin 10 is /KEY_POWER, pin 9 is GND). If you're not sure which contacts are which, use a multimeter: /KEY_POWER reads as connected to GND only while the slide switch is held up. Leave /KEY_HOLD alone.

The case takes a 12 × 12 mm tact switch as the button. Use one leg on each side of it: the two legs on the same side are joined inside it.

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
5. **Wires.** Solder the switch wires across the power switch contacts (step 3), and tuck them into the bay with the ribbon.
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
