// option2_panel_instrument.scad — "PANEL INSTRUMENT"
//
// The literal one. A square-flanged instrument can, exactly the way a gauge
// comes out of an aircraft panel, bolted through four corner screws onto a
// small section of panel standing on your desk. It doesn't imitate a radar so
// much as claim to have been removed from one.
//
// PART = "assembly" | "instrument" | "stand" | "bezel"
PART = "assembly";

include <common.scad>

tilt        = 15;

// ---- the instrument ----
flange      = 100;    // square across the flats
flange_t    =  6;
flange_r    =  6;
corner_off  = 40;    // corner screws, from centre, both axes
can_back    = head_depth;
can_inner   = head_depth - floor_t;

// ---- the panel it bolts to ----
plate_w     = 140;
plate_h     = 122;
plate_t     =  7;
plate_r     =  7;
plate_bore  = sleeve_od + 3;
gusset_t    =   5;
gusset_x    =  50;
plate_btm_z =   8;   // height of the plate's bottom edge off the desk

// Plate centre, worked back from where its bottom edge should land.
plate_ctr   = [0, 6, plate_btm_z + (plate_h / 2) * cos(tilt)];

module plate_xf() {
    translate(plate_ctr) rotate([-(90 + tilt), 0, 0]) rotate([0, 0, 180])
        children();
}

module rsquare(w, h, r) {
    hull()
        for (sx = [-1, 1], sy = [-1, 1])
            translate([sx * (w / 2 - r), sy * (h / 2 - r), 0])
                circle(r = r);
}

// ---------------------------------------------------------------------------
// The instrument. Flange, can, board tray, four corner holes.
// ---------------------------------------------------------------------------
module instrument_body() {
    difference() {
        union() {
            difference() {
                union() {
                    linear_extrude(flange_t) rsquare(flange, flange, flange_r);
                    head_socket();
                }
                head_socket_void();
            }
            board_snap_mount(can_inner, 90);
            body_posts(skirt_depth + 8);
        }
        body_post_bores();
        cable_slot(can_inner, 90, 26);
        for (sx = [-1, 1], sy = [-1, 1])              // panel screws
            translate([sx * corner_off, sy * corner_off, -eps])
                cylinder(d = screw_free_d, h = flange_t + 2 * eps);
        // maker's legend, bottom of the flange
        translate([0, -flange / 2 + 5.5, 0])
            engraved_legend("FLIGHT DECK", 4.0);
    }
}

// ---------------------------------------------------------------------------
// The panel section it mounts to. Printed face-down: the plate's front face is
// on the bed and the two gussets rise off it, so nothing overhangs.
// ---------------------------------------------------------------------------
// The leading edge deliberately sits 2 mm inside the plate's back face for the
// whole of its length, so the gusset welds into the plate instead of grazing it.
module gusset_tri() { polygon([[-5, 0], [48, 0], [13, 66]]); }

module gusset_profile() {
    difference() {                 // a bracket, not a slab: keeps the stand
        gusset_tri();              // reading as legs rather than a second wedge
        offset(r = -9) gusset_tri();
    }
}

// Rivet line round the plate, the way a real panel section is fastened down.
module plate_rivets() {
    inset = 7;
    nx = 9; ny = 7;
    for (i = [0 : nx - 1]) {
        x = -plate_w / 2 + inset + i * (plate_w - 2 * inset) / (nx - 1);
        for (sy = [-1, 1])
            translate([x, sy * (plate_h / 2 - inset), -eps])
                cylinder(d = 2.3, h = 0.65);
    }
    for (j = [1 : ny - 2]) {
        y = -plate_h / 2 + inset + j * (plate_h - 2 * inset) / (ny - 1);
        for (sx = [-1, 1])
            translate([sx * (plate_w / 2 - inset), y, -eps])
                cylinder(d = 2.3, h = 0.65);
    }
}

module panel_stand() {
    difference() {
        union() {
            plate_xf() linear_extrude(plate_t) rsquare(plate_w, plate_h, plate_r);
            for (sx = [-1, 1])
                translate([sx * gusset_x, 0, 0])
                    rotate([90, 0, 90])
                        linear_extrude(gusset_t, center = true)
                            gusset_profile();
            for (sx = [-1, 1])                        // base rails
                translate([sx * gusset_x, 21, 0]) rbar(15, 58, 5);
            translate([0, 44, 0])                     // rear tie
                rbar(2 * gusset_x + 15, 12, 5);
        }
        plate_xf() {
            translate([0, 0, -eps]) cylinder(d = plate_bore, h = plate_t + 2 * eps);
            for (sx = [-1, 1], sy = [-1, 1])          // inserts, from the front
                translate([sx * corner_off, sy * corner_off, -eps])
                    cylinder(d = insert_hole_d, h = insert_depth + eps);
            plate_rivets();
        }
        for (sx = [-1, 1], sy = [-2, 46])
            translate([sx * gusset_x, sy, 0]) foot_recess();
    }
}

module rbar(w, d, h) {
    hull()
        for (sx = [-1, 1], sy = [-1, 1])
            translate([sx * (w / 2 - 3), sy * (d / 2 - 3), 0])
                cylinder(r = 3, h = h);
}

module mock_panel_screws() {
    for (sx = [-1, 1], sy = [-1, 1])
        translate([sx * corner_off, sy * corner_off, -1.6])
            color("#2a2a2a") cylinder(d = 6.4, h = 1.7);
}

if      (PART == "instrument") instrument_body();
else if (PART == "stand")      panel_stand();
else if (PART == "bezel")      head_front();
else {
    color("#a5aaa0") panel_stand();
    plate_xf() translate([0, 0, -flange_t]) {
        color("#2a2f31") instrument_body();
        color("#191d1e") head_front();
        mock_panel();
        mock_screws();
        mock_panel_screws();
    }
}
