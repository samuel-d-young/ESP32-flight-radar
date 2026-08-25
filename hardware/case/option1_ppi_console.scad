// option1_ppi_console.scad — "PPI CONSOLE"
//
// The heavy one. A canted desk console in the shape of a Cold War plan-position
// indicator: vertical plinth carrying the legend and two control knobs, then a
// 18 deg sloped face with the scope set flush into it. Reads as a piece of
// equipment rather than a gadget, and the mass low down means a poke at the
// touch panel doesn't shift it.
//
// PART = "assembly" | "body" | "bezel" | "card" | "knob"
PART = "assembly";

include <common.scad>

tilt      = 18;
W         = 104;   // width across the console
front_y   = -42;   // plinth face
back_y    =  34;   // rear face
plinth_h  =  22;   // vertical section under the slope
H         = 112;   // overall height
top_h     =  10;   // depth of the flat top slab
corner_r  =   8;
top_front = front_y + (H - plinth_h) * tan(tilt);
top_back  =  26;

// The scope sits at the midpoint of the sloped face, its axis normal to it.
head_ctr  = [0, (front_y + top_front) / 2, (plinth_h + H) / 2];

can_back  = head_depth;          // local z of the outside of the rear wall
can_inner = head_depth - floor_t; // ... and its inside face

knob_d    = 15;
knob_x    = 38;
knob_z    = 11;
knob_shaft_d = 7.2;

// The extra spin about Z keeps the compass card's north pointing up once the
// head is laid back; without it the bezel reads upside down.
module head_xf() {
    translate(head_ctr) rotate([-(90 + tilt), 0, 0]) rotate([0, 0, 180])
        children();
}

// Rounded-corner box: width w in X, depth d in Y, height h in Z, from z = 0.
module rbox(w, d, h, r) {
    hull()
        for (sx = [-1, 1], sy = [-1, 1])
            translate([sx * (w / 2 - r), sy * (d / 2 - r), 0])
                cylinder(r = r, h = h);
}

module console_outer() {
    hull() {
        translate([0, (front_y + back_y) / 2, 0])
            rbox(W, back_y - front_y, plinth_h, corner_r);
        translate([0, (top_front + top_back) / 2, H - top_h])
            rbox(W, top_back - top_front, top_h, corner_r);
    }
}

module console_inner() {
    hull() {
        translate([0, (front_y + back_y) / 2, floor_t])
            rbox(W - 2 * wall, (back_y - front_y) - 2 * wall,
                 plinth_h, corner_r - wall);
        translate([0, (top_front + top_back) / 2, H - top_h])
            rbox(W - 2 * wall, (top_back - top_front) - 2 * wall,
                 top_h - wall, corner_r - wall);
    }
}

// Everything in front of the socket face, cleared away so the bezel drops in
// flush with the slope.
module head_bore() {
    head_xf() translate([0, 0, -70]) cylinder(d = sleeve_od + 4, h = 70);
}

// The board stands on end inside the can with its USB-C port facing down, so
// the lead drops through this slot into the hollow body and leaves at the back.
// One cable does supply and reflashing, and nothing shows from the front.
module cable_run() {
    head_xf() cable_slot(can_inner, 90, 26);
}

module rear_cable_exit() {
    translate([0, back_y - wall - 4, 11])
        rotate([0, 90, 0])
            hull() {
                translate([0, -5, -9]) cylinder(d = 9, h = 18);
                translate([0,  5, -9]) cylinder(d = 9, h = 18);
            }
}

// Louvres across the back, angled so they don't need support.
module rear_vents() {
    for (i = [0 : 6])
        translate([0, back_y - 6, 34 + i * 8])
            rotate([30, 0, 0])
                cube([64, 16, 2.6], center = true);
}

module knob_sockets() {
    for (sx = [-1, 1])
        translate([sx * knob_x, front_y + 6, knob_z])
            rotate([90, 0, 0])
                cylinder(d = knob_shaft_d, h = 12);
}

module plinth_legend() {
    translate([0, front_y + ring_engrave_d, knob_z])
        rotate([90, 0, 0])
            engraved_legend("FLIGHT DECK", 4.2, mirrored = false);
}

module feet() {
    for (sx = [-1, 1], sy = [-1, 1])
        translate([sx * (W / 2 - 16), (front_y + back_y) / 2 + sy * 24, 0])
            foot_recess();
}

module option1_body() {
    difference() {
        union() {
            difference() {
                union() {
                    difference() { console_outer(); console_inner(); }
                    // started 0.8 mm back so its front face never lands exactly
                    // on the console's slope; the framing ring you see round the
                    // bezel is the console's own skin, not this boss.
                    head_xf() translate([0, 0, 0.8])
                        head_socket(head_depth - 0.8);
                }
                head_bore();
                head_xf() head_socket_void();
            }
            head_xf() {
                board_snap_mount(can_inner, 90);
                body_posts(skirt_depth + 8);
            }
        }
        head_xf() body_post_bores();
        cable_run();
        rear_cable_exit();
        rear_vents();
        knob_sockets();
        plinth_legend();
        feet();
    }
}

// Cosmetic control knob. Prints flat-face-down; press onto a 6 mm dowel, or
// onto an EC11 encoder shaft if you ever wire one up.
module knob() {
    difference() {
        union() {
            cylinder(d = knob_d, h = 11);
            translate([0, 0, 11]) cylinder(d1 = knob_d, d2 = knob_d - 4, h = 2.5);
        }
        translate([0, 0, -eps]) cylinder(d = 6.2, h = 9);
        for (i = [0 : 23])                              // knurl
            rotate([0, 0, i * 15])
                translate([knob_d / 2, 0, -eps])
                    cylinder(d = 1.6, h = 11.5);
        translate([-0.8, 0, 11.5]) cube([1.6, knob_d / 2, 2]);   // index line
    }
}

if      (PART == "body")  option1_body();
else if (PART == "bezel") head_front();
else if (PART == "card")  bearing_card();
else if (PART == "knob")  knob();
else {
    color("#a5aaa0") option1_body();
    head_xf() {
        color("#191d1e") head_front();
        color("#e6e9e1") bearing_card();
        mock_panel();
        mock_screws();
    }
    for (sx = [-1, 1])
        translate([sx * knob_x, front_y - 11, knob_z])
            rotate([-90, 0, 0]) color("#191d1e") knob();
}
