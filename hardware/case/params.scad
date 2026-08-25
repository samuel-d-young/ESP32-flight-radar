// params.scad — every tunable dimension for the Flight Deck desk-radar cases.
//
// MEASURE YOUR PARTS BEFORE PRINTING. The panel and dev-board figures below are
// the nominal sizes for the modules this project targets, not numbers taken off
// your specific units with calipers. A round TFT module's outer diameter varies
// by a millimetre or more between the vendors that sell the same panel, and
// that is exactly the dimension the whole case keys off. README.md has the
// five-measurement checklist.

// ---------------------------------------------------------------- resolution
$fa = 2;      // max fragment angle  — 2 deg keeps 76 mm circles smooth
$fs = 0.5;    // max fragment size   — drop to 0.3 for the final STL if you like

// -------------------------------------------------------------- which panel?
// 0 = 2.1" GC9B72  360x360 round  (board profile 2 — same panel as the wall clock)
// 1 = 1.85" ST77916 360x360 round (board profile 1 — the unit you have now)
PANEL = 0;

// Round TFT module. active_d = the lit area; od = the physical module edge.
panel_active_d = (PANEL == 0) ? 53.34 : 46.99;
panel_od       = (PANEL == 0) ? 57.00 : 50.00;
panel_thick    = (PANEL == 0) ?  3.20 :  3.00;   // glass + backer, no FPC
panel_fpc_w    = 12.0;                            // ribbon width, exits one side
panel_fpc_t    =  1.6;                            // slot depth for the ribbon

// How far the bezel laps over the lit area, per side. A little overlap hides
// the ragged first/last pixel column and the glass edge; 0 shows everything and
// every imperfection with it.
bezel_overlap  = 0.6;

// ------------------------------------------------------------ ESP32-S3 board
// ESP32-S3-DevKitC-1 (N16R8), no mounting holes — it is held by snap fingers,
// the same way the wall clock holds it. board_stack is PCB + the tallest part.
// Measured figures from the wall-clock build, not nominal ones.
board_l        = 62.74;
board_w        = 25.40;
board_pcb_t    =  1.60;
board_stack    = 13.0;
board_usb_w    = 10.0;   // USB-C cutout width
board_usb_h    =  4.5;   // USB-C cutout height
board_usb_z    =  1.8;   // port centre above the PCB top face

// ------------------------------------------------------------------ the head
// The "scope head" is the round part every option shares: engraved bezel ring
// in front, a can behind it holding the panel and the S3.
head_od        = 80.0;                              // bezel outer diameter
head_depth     = 26.0;                              // front face to back of can
bezel_face_t   =  3.0;                              // thickness of the front ring
aperture_d     = panel_active_d - 2 * bezel_overlap;

// ----------------------------------------------------------------- engraving
ring_engrave_d   = 0.6;    // tick/numeral depth
tick_minor_len   = 2.2;    // every 10 deg
tick_major_len   = 4.5;    // every 30 deg, where the numerals are
tick_minor_w     = 0.9;
tick_major_w     = 1.4;
numeral_size     = 4.2;
numeral_font     = "DejaVu Sans:style=Bold";
legend_font      = "DejaVu Sans:style=Bold";

// ------------------------------------------------------------------ fastening
// M3 brass heat-set inserts (Ruthex-style: 4.6 mm OD, 5.7 mm long) pressed into
// posts on the BEZEL; screws come from the rear so options 1 and 3 have a clean
// front face. Option 2 shows its corner screws on purpose.
insert_hole_d  =  4.20;
insert_depth   =  6.00;
screw_free_d   =  3.40;
screw_head_d   =  6.20;
screw_head_h   =  3.20;
boss_od        =  9.00;   // must overlap the can bore, not graze it
bolt_circle_d  = 68.00;

// ---------------------------------------------------------------- print rules
wall           =  2.40;   // 3 perimeters at a 0.4 nozzle
floor_t        =  2.00;
fit_clear      =  0.30;   // slip fit between printed parts
panel_clear    =  0.40;   // around the panel module

// ------------------------------------------------------------------- generic
foot_d         = 12.0;
foot_h         =  2.0;    // recess for a stick-on rubber foot
eps            =  0.01;   // co-planar-face nudge for clean differences
