// common.scad — the parts every Flight Deck case option shares.
//
// The three options are three different desk objects built around ONE printed
// bezel. Print head_front() once and it fits the console, the instrument and
// the gimbal alike; only the body behind it changes.
//
// Coordinates: the glass face lies at z = 0 and the case runs rearward toward
// +z, so the viewer sits at -z looking forward. Anything cut into the front
// face therefore has to be mirrored in X to read correctly from outside —
// bearing_engraving() does that for you.

include <params.scad>

skirt_depth = 12.0;                     // front part: face plate + skirt
post_z0     = bezel_face_t;             // posts start behind the face
post_len    = skirt_depth - bezel_face_t;
post_angles = [45, 135, 225, 315];      // clear of the dev board's long axis

body_z0     = skirt_depth;              // where every option's body begins
inner_d     = head_od - 2 * wall;       // can bore

// ---------------------------------------------------------------------------
// Bearing ring — a 360 deg compass card, ticks every 10 deg, aviation-style
// two-digit numerals every 30 deg. Drawn as it should LOOK to someone in front
// of the case; bearing_engraving() handles the mirroring.
// ---------------------------------------------------------------------------
r_tick_out = head_od / 2 - 1.6;
r_num      = r_tick_out - tick_major_len - numeral_size / 2 - 1.2;

// The compass card as a 2-D shape, so the same geometry can be engraved into a
// face or extruded as a second-filament inlay. r_tick is the OUTER end of the
// ticks; they grow inward from there.
module compass_card_2d(r_tick, tw_minor, tw_major, len_minor, len_major,
                       r_numerals, num_size) {
    for (i = [0 : 35]) {
        a     = i * 10;
        major = (i % 3 == 0);
        len   = major ? len_major : len_minor;
        w     = major ? tw_major  : tw_minor;
        rotate([0, 0, -a])
            translate([0, r_tick - len / 2, 0])
                square([w, len], center = true);
    }
    for (i = [0 : 11]) {
        a = i * 30;
        // 36 at north, then 03, 06, 09 ... the way a compass card is marked.
        n = (i == 0) ? 36 : i * 3;
        rotate([0, 0, -a])
            translate([0, r_numerals, 0])
                text(str(n < 10 ? "0" : "", n),
                     size   = num_size,
                     font   = numeral_font,
                     halign = "center",
                     valign = "center");
    }
}

module bearing_pattern_2d() {
    compass_card_2d(r_tick_out, tick_minor_w, tick_major_w,
                    tick_minor_len, tick_major_len, r_num, numeral_size);
}

module bearing_engraving() {
    mirror([1, 0, 0])
        translate([0, 0, -eps])
            linear_extrude(ring_engrave_d + eps)
                bearing_pattern_2d();
}

// The same card as a solid, filling that recess exactly. Printed as part of the
// bezel and assigned filament 2 — the way the clock's numerals are done, rather
// than as a print of its own. Load both STLs at the origin; they are already in
// the same frame, and an inlay in one print needs no fit clearance.
module bearing_card() {
    mirror([1, 0, 0])
        linear_extrude(ring_engrave_d)
            bearing_pattern_2d();
}

// A short legend, engraved upright. Used on the option bodies rather than on
// the bezel — the compass card leaves no clean room inside the numeral ring.
// mirrored = true for a face whose material lies at +z and whose viewer is at
// -z (the bezel). Set it false when you have already rotated the face round to
// meet the viewer, as the option bodies do for their plinth legends.
module engraved_legend(txt, size = 3.4, depth = ring_engrave_d, mirrored = true) {
    mirror([mirrored ? 1 : 0, 0, 0])
        translate([0, 0, -eps])
            linear_extrude(depth + eps)
                text(txt, size = size, font = legend_font,
                     halign = "center", valign = "center");
}

// ---------------------------------------------------------------------------
// head_front() — the bezel. Face ring, panel pocket, skirt, four insert posts.
// Print this face-down: the engraving comes off the build plate crisp.
// ---------------------------------------------------------------------------
module head_front() {
    difference() {
        union() {
            cylinder(d = head_od, h = bezel_face_t);          // face ring
            tube(head_od, head_od - 2 * wall, skirt_depth);   // skirt
        }
        translate([0, 0, -eps])                               // aperture
            cylinder(d = aperture_d, h = bezel_face_t + 2 * eps);
        translate([0, 0, bezel_face_t])                       // panel pocket
            cylinder(d = panel_od + 2 * panel_clear,
                     h = panel_thick + panel_clear + eps);
        translate([-panel_fpc_w / 2,                          // ribbon slot
                   panel_od / 2 - 2,
                   bezel_face_t + panel_thick + panel_clear - panel_fpc_t])
            cube([panel_fpc_w, 12, panel_fpc_t + 4]);
        for (a = post_angles)                                 // screw clearance
            rotate([0, 0, a])
                translate([bolt_circle_d / 2, 0, -eps])
                    cylinder(d = screw_free_d, h = bezel_face_t + 2 * eps);
        bearing_engraving();
    }
}

// The mating posts, part of every option's body. They reach forward through the
// bezel skirt to sit flush against the back of the face ring, so the M3x12s
// pull the whole stack together with no unsupported span. Screw heads stay
// proud on the bezel face — four of them on a radar bezel is the right look,
// and it saves counterboring a 3 mm plate.
module body_posts(z_back) {
    for (a = post_angles)
        rotate([0, 0, a])
            translate([bolt_circle_d / 2, 0, bezel_face_t])
                cylinder(d = boss_od, h = z_back - bezel_face_t);
}

module body_post_bores() {
    for (a = post_angles)
        rotate([0, 0, a])
            translate([bolt_circle_d / 2, 0, bezel_face_t - eps])
                cylinder(d = insert_hole_d, h = insert_depth + eps);
}

// ---------------------------------------------------------------------------
// Body-side helpers. Every option's body starts at z = body_z0 and is open
// toward the bezel, so the dev board drops in from the front.
// ---------------------------------------------------------------------------

// A solid boss the full depth of the head, which the option bodies union in and
// then hollow out. Building the can this way rather than as a bare tube is what
// keeps it fused to the shell: a tube starting at z = skirt_depth only ever
// meets the surrounding body along a circle, and a line of contact is not a
// join — CGAL reports it as a second volume and the slicer prints it loose.
sleeve_od = head_od + 2 * wall;

module head_socket(h = head_depth) { cylinder(d = sleeve_od, h = h); }

module head_socket_void() {
    translate([0, 0, -3])                          // seat for the bezel skirt
        cylinder(d = head_od, h = skirt_depth + 3);
    translate([0, 0, skirt_depth])                 // room for panel and board
        cylinder(d = inner_d,
                 h = head_depth - floor_t - skirt_depth + eps);
}

// Hollow cylinder, outer od1 down to bore od2.
module tube(od1, od2, h) {
    difference() {
        cylinder(d = od1, h = h);
        translate([0, 0, -eps]) cylinder(d = od2, h = h + 2 * eps);
    }
}

// ------------------------------------------------------- dev-board mounting
// Snap-finger mount, lifted from the wall clock's housing rather than invented
// again. The board is held by its 1.60 mm EDGE and nothing else: the DevKitC-1
// carries pad rows to within 0.42 mm of both long edges, so a pocket that grips
// the faces is gripping copper. Rails locate it, two fingers hold it down, and
// an end wall at the far end takes the push when you plug the lead in.
//
// PRINT ORIENTATION IS PART OF THE DESIGN. With the rear plate on the bed, a
// finger is a wall: its 18 mm length and its 1 mm of deflection both lie in the
// XY plane. A finger standing up in Z would bend across the layer bonds, which
// is exactly where printed snaps break.
//
//   strain  e = 1.5 * Y * t / L^2 = 1.5 * 1.00 * 1.50 / 18^2 = 0.69 %
//   PLA takes about 1.5 %, and L/t = 12:1 against a floor of 8:1.
board_x_off     = 0.0;
board_stand     = 2.5;    // posts: PCB rear face off the inside of the rear wall
board_slop      = 0.20;   // total across the rails — they touch the edge only
board_finger_l  = 18.0;
board_finger_t  =  1.50;
board_finger_y  =  1.00;  // outward deflection to clear the lip
board_lip       =  0.90;  // how far the lip reaches over the board
board_copper    =  7.15;  // copper starts this far along; land the lip before it
rail_t          =  1.80;
end_wall_t      =  2.00;

function board_pcb_front(z_rear) = z_rear - board_stand - board_pcb_t;

// y of the rail faces that touch the board's edge
function board_edge_y() = board_w / 2 + board_slop / 2;

// rot = 0 lays the board across the case (connector toward local -X); rot = 90
// stands it on end so the connector faces local -Y and the lead drops straight
// down inside the body — the wall clock's 6 o'clock arrangement.
module board_snap_mount(z_rear, rot = 0) {
    ye  = board_edge_y();
    x0  = -board_l / 2;                       // connector end
    zb  = z_rear - board_stand;               // board's rear face
    zf  = zb - board_pcb_t;                   // board's front face
    ztop = zf - 0.80;                         // rails stand this proud
    zlip = zf - 1.20;

    rail_x0 = x0 + board_finger_l + 1.5;      // rails start past the finger root

    rotate([0, 0, rot]) translate([board_x_off, 0, 0]) {
        // posts, only where the board is bare
        for (px = [x0 + 3.5, 0], sy = [-1, 1])
            translate([px, sy * 8, zb]) cylinder(d = 5, h = board_stand + 0.8);

        // end wall: this is what the plug pushes against
        translate([board_l / 2 + 0.3, -(ye + rail_t), ztop])
            cube([end_wall_t, 2 * (ye + rail_t), z_rear - ztop + 0.8]);

        // one side, then mirrored — keeps every offset unsigned
        for (m = [0, 1]) mirror([0, m, 0]) {
            // rail: touches the 1.60 mm edge, never laps over the face
            translate([rail_x0, ye, ztop])
                cube([board_l / 2 - rail_x0, rail_t, z_rear - ztop + 0.8]);

            // snap finger: 18 mm cantilever lying in the XY plane
            translate([x0 + 1, ye, zlip])
                cube([board_finger_l, board_finger_t, z_rear - zlip + 0.8]);

            // its lip, landing 1-5 mm along the board, clear of the copper
            translate([x0 + 1, ye - board_lip, zlip])
                cube([4, board_lip + board_finger_t, zf - zlip]);

            // corner stop — locates the end without crossing the port
            translate([x0 - 2.3, ye - 1.0, ztop])
                cube([2.3, rail_t + 1.0, z_rear - ztop + 0.8]);
        }
    }
}

// rot = 0 lays the board across the case (USB toward local +X); rot = 90 stands
// it on end (USB toward local -Y). The options that sit on a base use 90 so the
// lead drops straight down inside the body and out the back.

// Where the USB-C lead leaves the can, given the same rot as the snap mount. The
// lead stays plugged in for good: it is both the supply and the only way to
// reflash without taking the bezel off.
module cable_slot(z_rear, rot = 0, r_out = 60) {
    zc = board_pcb_front(z_rear) - board_usb_z - board_usb_h / 2;
    rotate([0, 0, rot + 180])
        translate([board_l / 2 - 2, 0, zc])
            rotate([0, 90, 0])
                hull() {
                    translate([ (board_usb_h + 3) / 2, 0, 0])
                        cylinder(d = board_usb_w + 4, h = r_out);
                    translate([-(board_usb_h + 3) / 2, 0, 0])
                        cylinder(d = board_usb_w + 4, h = r_out);
                }
}

// Non-printed stand-in for the glass, so assembly renders read as a radar and
// not as an empty hole. Never appears in an exported part.
module mock_panel(sweep = 42) {
    b = bezel_face_t + 0.05;      // everything sits behind the bezel plane, so
                                  // the aperture clips it the way glass would
    color("#0b1a12") translate([0, 0, b + 1.4])
        cylinder(d = panel_active_d, h = 0.8);
    for (d = [17, 33, 49])
        color("#1e7a3a") translate([0, 0, b + 0.8]) tube(d, d - 1.1, 0.5);
    for (a = [0 : 45 : 315])
        color("#186632") translate([0, 0, b + 0.8]) rotate([0, 0, a])
            translate([-0.35, 0, 0]) cube([0.7, panel_active_d / 2 - 1, 0.5]);
    color("#3ae07a") translate([0, 0, b + 0.25])
        rotate([0, 0, -sweep])
            linear_extrude(0.5)
                polygon([[0, 0], [24.5, 0], [22, 11]]);
    for (p = [[9, 14], [-16, 7], [4, -19]])
        color("#8dffc0") translate([p[0], p[1], b + 0.15])
            cylinder(d = 1.8, h = 0.4);
}

// Mock M3 screw heads for assembly renders only.
module mock_screws() {
    for (a = post_angles)
        rotate([0, 0, a])
            translate([bolt_circle_d / 2, 0, -1.6])
                color("#3a3a3a") cylinder(d = 5.6, h = 1.7);
}

// Cooling slots — a fan of radial louvres, cut through whatever they meet.
module vent_fan(z, r_in, r_out, count = 9, w = 2.2, span = 120, at = 0) {
    for (i = [0 : count - 1]) {
        a = at - span / 2 + span * i / (count - 1);
        rotate([0, 0, a])
            translate([(r_in + r_out) / 2, 0, z])
                cube([r_out - r_in, w, 40], center = true);
    }
}

// Stick-on rubber foot recess.
module foot_recess() {
    translate([0, 0, -eps]) cylinder(d = foot_d, h = foot_h + eps);
}
