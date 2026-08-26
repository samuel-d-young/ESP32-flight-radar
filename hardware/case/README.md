# Flight Deck — desk radar cases

**Option 1, the PPI Console, is the chosen design.** Options 2 and 3 stay in the
repo as alternates; all three share one bezel, so switching later is one body
print rather than a redesign.

Three printable desk enclosures for the round-panel Flight Deck build.

| | Option 1 — **PPI Console** | Option 2 — **Panel Instrument** | Option 3 — **Gimbal Scope** |
|---|---|---|---|
| Reads as | Cold War radar console | gauge pulled from a cockpit | searchlight / theodolite |
| Envelope (W×D×H) | 104 × 87 × 112 mm | 140 × 66 × 126 mm | 112 × 112 × 112 mm |
| Printed parts | body, bezel + card, 2 × knob | instrument, panel stand, bezel | scope can, yoke base, bezel |
| Model volume | 148 cm³ | 182 cm³ | 132 cm³ |
| Rough filament | 92–114 g | 113–140 g | 82–102 g |
| Screen angle | fixed 18° | fixed 15° | adjustable, friction pivots |
| Supports | a few in the scope recess | none | none |

Filament figures assume 3 perimeters and 15 % infill in PLA — slice it yourself
before buying a roll.

## Status — read this first

The geometry is **verified manifold and nothing more.** Every part exports from
OpenSCAD as a single closed solid with no warnings, which is what makes it
sliceable. None of it has been printed and nothing has been test-fitted. The
dev-board figures now come from the wall-clock build, so those are real; the
**panel** dimensions in `params.scad` are still the *nominal* sizes for the
module rather than numbers taken off your part with calipers.

Round TFT modules vary by more than a millimetre between vendors selling the
same panel, and module outer diameter is the dimension the entire case keys off.
**Measure first, then print the bezel on its own as a fit check.** It is 13 cm³
and about 25 minutes.

## The five measurements

Take these, put them in `params.scad`, and the rest follows.

| Measure | Variable | Ships as (2.1″ GC9B72) |
|---|---|---|
| Panel module outer diameter | `panel_od` | 57.00 mm |
| Panel lit area diameter | `panel_active_d` | 53.34 mm |
| Panel total thickness, glass to back, ignoring the ribbon | `panel_thick` | 3.20 mm |
| Dev board PCB length × width | `board_l`, `board_w` | 62.74 × 25.40 mm |
| Dev board total stack, PCB back to tallest component | `board_stack` | 13.0 mm |

The board figures come from the wall-clock build rather than a datasheet, so
they only need checking if yours is a clone rather than a DevKitC-1. They matter
more than they look: the mount plus its end wall reaches r = 36.7 mm inside a
37.6 mm bore, so a longer board does not fit.

## How the board is held

By snap fingers, not screws and not a pocket — the same arrangement as the wall
clock's housing, and for the same reason. The DevKitC-1 carries pad rows to
within **0.42 mm of both long edges**, so anything that grips the board's faces
is gripping copper. Instead:

- **rails** down both long edges touch the **1.60 mm edge only**, 0.20 mm of slop
- **two snap fingers** at the connector end, 18 × 1.5 mm, lips reaching 0.90 mm
  over the board and landing 1–5 mm along it — clear of the copper at 7.15 mm
- **posts** under bare board, **corner stops** at the connector end, and an
  **end wall** at the far end that takes the push when you insert the plug

Drop it in between the rails and press the connector end down until both fingers
close. Push both outward to get it back out.

**The print orientation is part of the design.** With the rear plate on the bed a
finger is a *wall*: its 18 mm length and its 1 mm of deflection both lie in the
XY plane. A finger standing up in Z bends across the layer bonds, which is
exactly where printed snap fits break. Strain works out at
`1.5 × 1.00 × 1.50 / 18²` = **0.69 %** against PLA's ~1.5 %, with L/t at 12:1
against a floor of 8:1.

## Which panel

`PANEL = 0` in `params.scad` is the **2.1″ GC9B72 360×360** — the same panel as
the Home Assistant wall clock, and `ACTIVE_BOARD 2` in the firmware's
`build_config.h`.

`PANEL = 1` switches every part to the **1.85″ ST77916** you already have
(`ACTIVE_BOARD 1`). The case rebuilds around the smaller module; the bezel keeps
its 80 mm outside diameter, so the compass ring simply gets wider and the scope
smaller. That still looks right — arguably more like a real PPI, where the
bezel dominates.

> **Wiring note, GC9B72 — still open after the init-table fix.** `4e82146` on
> main replaced the unverified GC9B72 init table with the hardware-verified one
> from [esphome-gc9b72-360x360](https://github.com/samuel-d-young/esphome-gc9b72-360x360).
> That was the register half of the problem. The **pin half is untouched**:
> `flight_deck/board_profiles.h` profile 2 still lists `dc = 9, rst = 8`, where
> the bring-up that verified the table used **DC = GPIO13, RST = GPIO14,
> BL = GPIO21**. Clock, MOSI and CS agree (12 / 11 / 10).
>
> A correct init table clocked out on the wrong DC line fails the same way a
> wrong table does, so decide which map you are building to and make the two
> agree before you close the case up. Five minutes now, a disassembly later.

## Printing

- **Layer** 0.2 mm, **perimeters** 3, **infill** 15 % gyroid.
- **Bezel + card** — face down on the plate, printed together as **two
  filaments**, the way the clock's numerals are done. `shared_bezel.stl` carries
  a 0.6 mm recess and `shared_bezel_card.stl` fills it exactly; load both at the
  origin — they are already in the same frame and an inlay needs no fit
  clearance — then assign the card to filament 2. Ticks are 1.6 mm wide (2.4 on
  the majors), which is what makes them survive a colour change; the 0.9 mm
  ticks this started with were two perimeters of a 0.4 nozzle and would not
  have. No supports.
- Single-filament fallback: print `shared_bezel.stl` alone and the card stays a
  0.6 mm engraving. Legible, but it reads as shadow rather than contrast.
- **Option 1 body** — base down. The 18° slope is self-supporting; the circular
  scope recess needs a little support inside it. Everything else is clear.
- **Option 2 instrument** — flange down. **Panel stand** — plate face down, so
  the two brackets rise off the bed. Neither needs support.
- **Option 3 scope can** — rear face down, walls vertical. **Yoke base** — base
  down, arms vertical. Neither needs support.
- Two colours look far better than one: light body, black bezel. The bezel is a
  separate print anyway.

Slowing the first two layers under the bezel helps the engraving.

## Bill of materials

| Qty | Item | For |
|---|---|---|
| 4 | M3 heat-set inserts, 4.6 mm OD × 5.7 mm | bezel to body, every option |
| 4 | M3 × 12 socket or button head | as above — heads stay proud on the bezel, that is the look |
| 2 | M3 heat-set inserts + M3 × 10 | option 3 pivots only |
| 4 | M3 × 16 | option 2, instrument to panel stand |
| 4 | M3 heat-set inserts | option 2, in the panel stand |
| 3–4 | Ø12 stick-on rubber feet | recesses are modelled |
| 1 | USB-C lead, slim moulding | supply and reflashing |

Insert bores are 4.20 mm for a 4.60 mm insert. If yours are a different size,
change `insert_hole_d` — do not force them.

## Assembly

1. Press the four M3 inserts into the body's posts. Iron at 200 °C, straight in,
   let it cool before you pull away.
2. Drop the ESP32-S3 in between the rails, component side toward the panel and
   the connector end toward the cable slot. Press that end down until both snap
   fingers close over it. No foam, no screws.
3. Plug the USB-C lead in and feed it out through the slot. **Leave it in.**
   There is no OTA in this firmware, so that lead is the only way to reflash
   without taking the bezel off again.
4. Connect the panel ribbon, then seat the panel into the bezel pocket, glass
   toward the card face. The ribbon exits through the slot at the top.
5. Offer the bezel up to the body and drive the four M3 × 12 from the front.
   Snug, not tight — you are pulling against printed posts.
6. Option 2: four M3 × 16 through the instrument's corners into the panel stand.
   Option 3: the two pivot screws set the tilt friction — tighten until the head
   stays where you put it.

## Rebuilding

```bash
openscad -o out.stl -D 'PART="body"' option1_ppi_console.scad
```

`PART` is `"assembly"` (default, for looking at), or a named part. Renders in
`renders/` were made with the same binary:

```bash
xvfb-run -a openscad -o hero.png --imgsize=1000,840 \
  --camera=0,-4,56,70,0,22,560 --projection=p option1_ppi_console.scad
```

Check any change with `grep Volumes` on the export. **A healthy part reports
`Volumes: 2`** — one solid plus the outside. Anything higher means a piece has
come adrift and will print as loose plastic in the middle of your case; that
happened twice while these were being built, both times because a boss met the
wall along a line rather than overlapping it.

## Files

| File | Contents |
|---|---|
| `params.scad` | every dimension worth changing |
| `common.scad` | bezel, compass engraving, board tray, cable slot, socket boss |
| `option1_ppi_console.scad` | console body, control knob |
| `option2_panel_instrument.scad` | instrument, riveted panel stand |
| `option3_gimbal_scope.scad` | scope can, yoke and base |
| `stl/` | exported parts, ready to slice — `shared_bezel` + `shared_bezel_card` are one two-filament print |
| `renders/` | the images used in the design write-up |
