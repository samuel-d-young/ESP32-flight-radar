// option3_gimbal_scope.scad — "GIMBAL SCOPE"
//
// The quiet one. The scope hangs in a two-arm yoke on a turned base, the way a
// searchlight or a theodolite does, and you set the viewing angle by hand — the
// two pivot screws are friction, not decoration. Nothing on it is pretending to
// be from 1955; it just shares the bezel with the two that are.
//
// PART = "assembly" | "yoke" | "can" | "bezel"
PART = "assembly";

include <common.scad>

can_inner   = head_depth - floor_t;

base_d      = 112;
base_h      =  16;
base_cham   =   3;
rim_inset   =   8;   // recessed underside, so it sits on a rim

arm_t       =   7;
arm_gap     =   1.6;                       // clearance between can and arm
arm_x       = head_od / 2 + arm_gap + arm_t / 2;
trunnion_z  =  72;                         // pivot height above the desk
trunnion_local = 19;                       // where the pivot sits along the can
pad_d       =  18;                         // friction pad diameter
pad_h       =   1.4;

// glass face sits this far forward of the pivot
head_y      = -trunnion_local;

module head_xf() {
    translate([0, head_y, trunnion_z]) rotate([-90, 0, 0]) rotate([0, 0, 180])
        children();
}

// ---------------------------------------------------------------------------
// The can. Printed rear-face-down: every wall is vertical, and the only
// overhangs are the two chamfered friction pads.
// ---------------------------------------------------------------------------
module scope_can() {
    difference() {
        union() {
            translate([0, 0, skirt_depth])
                tube(head_od, inner_d, head_depth - skirt_depth);
            translate([0, 0, can_inner]) cylinder(d = head_od, h = floor_t);
            board_snap_mount(can_inner, 90);
            body_posts(skirt_depth + 8);
            for (sx = [-1, 1])                       // friction pads
                translate([sx * (head_od / 2 - 0.5), 0, trunnion_local])
                    rotate([0, sx * 90, 0])
                        cylinder(d1 = pad_d + 2, d2 = pad_d, h = pad_h + 0.5);
        }
        body_post_bores();
        cable_slot(can_inner, 90, 26);
        for (sx = [-1, 1])                           // pivot inserts
            translate([sx * (head_od / 2 + pad_h), 0, trunnion_local])
                rotate([0, sx * 90, 0])
                    cylinder(d = insert_hole_d, h = insert_depth + eps);
    }
}

// ---------------------------------------------------------------------------
// Base and yoke, one part, printed base-down. The arms rise vertically so
// nothing overhangs.
// ---------------------------------------------------------------------------
module arm_profile() {
    hull() {
        translate([trunnion_local - head_depth / 2, trunnion_z]) circle(r = 13);
        translate([-19, 6]) circle(r = 7);
        translate([ 21, 6]) circle(r = 7);
    }
}

module base_solid() {
    cylinder(d = base_d - 2 * base_cham, h = base_h);
    cylinder(d1 = base_d, d2 = base_d - 2 * base_cham, h = base_cham);
    translate([0, 0, base_h - base_cham])
        cylinder(d1 = base_d - 2 * base_cham, d2 = base_d - 2 * base_cham - 3,
                 h = base_cham);
}

module yoke() {
    difference() {
        union() {
            base_solid();
            for (sx = [-1, 1])
                translate([sx * arm_x, 0, 0])
                    rotate([90, 0, 90])
                        linear_extrude(arm_t, center = true)
                            arm_profile();
        }
        translate([0, 0, -eps])                       // hollow underside
            cylinder(d = base_d - 2 * rim_inset, h = base_h - 4);
        for (sx = [-1, 1])                            // pivot screws
            translate([sx * (arm_x + arm_t), 0, trunnion_z])
                rotate([0, -sx * 90, 0]) {
                    cylinder(d = screw_free_d, h = arm_t * 2 + 4, center = true);
                    translate([0, 0, -arm_t / 2 - 0.1])
                        cylinder(d = 8.4, h = arm_t);
                }
        translate([0, base_d / 2 - 14, -eps])         // cable exit at the back
            hull() for (sx = [-1, 1])
                translate([sx * 5, 0, 0]) cylinder(d = 9, h = base_h - 3);
        translate([0, -base_d / 2 + 17, base_h - ring_engrave_d])
            linear_extrude(ring_engrave_d + eps)
                text("FLIGHT DECK", size = 5.0, font = legend_font,
                     halign = "center", valign = "center");
        for (a = [30 : 120 : 330])                    // feet
            rotate([0, 0, a]) translate([base_d / 2 - 14, 0, 0]) foot_recess();
    }
}

if      (PART == "yoke")  yoke();
else if (PART == "can")   scope_can();
else if (PART == "bezel") head_front();
else {
    color("#a5aaa0") yoke();
    head_xf() {
        color("#2a2f31") scope_can();
        color("#191d1e") head_front();
        mock_panel();
        mock_screws();
    }
    for (sx = [-1, 1])                                // pivot thumb screws
        translate([sx * (arm_x + arm_t / 2), 0, trunnion_z])
            rotate([0, sx * 90, 0])
                color("#3a3a3a") cylinder(d = 8, h = 2.4);
}
