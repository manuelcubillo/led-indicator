"""
LED Indicator enclosure - parametric generator for Autodesk Fusion 360.

What it builds (all bodies in the root component of a NEW design):
    Shell        Front plate + side walls. LED chimneys, icon windows, engraved
                 name, button hole, switch pocket, XIAO cradle, USB-C opening,
                 screw bosses, battery rib and separator posts.
    Lid          Back plate that faces the door: 4 magnet pockets, 2 bottom
                 tabs, 2 countersunk M3 holes and battery stops.
    Separator    1 mm plate between the battery and the electronics.
    Button       Printed plunger that presses the 6x6 tactile switch.
    DoorBase     Plate stuck to the door: 4 magnets and a locating lip.
    TestCoupon   22x22 mm piece with one icon and one chimney to tune the
                 white-skin thickness before printing the full shell.
    REF *        Reference bodies (battery, XIAO, LEDs, switch). Do NOT print.

Coordinate system:
    X = width, Y = height, Z = depth. The front face is at Z = case_t (top),
    the door side is at Z = 0, so the model reads correctly from the Top view.
    In the slicer, lay the Shell and the TestCoupon on their front face.

Parametric behaviour:
    Every value lives in Fusion's User Parameters (Modify > Change Parameters).
    Sketch geometry is fully dimensioned with expressions that reference those
    parameters, so editing a parameter updates the timeline. The exceptions
    are the icon artwork and the engraved text, which are generated from
    icon_size / text_h when the script runs (re-run the script to regenerate
    them at a different size).

Two-colour print (white + black, single extruder, no AMS):
    Shell and TestCoupon print face-down. Add a pause/filament change at the
    layer where Z = skin_t (0.6 mm): first layers in white, the rest in black.
    The icon windows and the engraved text then show through as intended.
"""

import traceback

import adsk.core
import adsk.fusion


# ============================================================================
# 1. PARAMETERS  (name, expression, comment) - order matters: a parameter can
#    only reference parameters defined above it.
# ============================================================================
PARAMS = [
    # --- Battery (1200 mAh LiPo, 60 x 39.7 x 4.2 mm) ------------------------
    ("batt_w", "60 mm", "Battery length (X)"),
    ("batt_h", "39.7 mm", "Battery width (Y)"),
    ("batt_t", "4.2 mm", "Battery thickness"),
    ("batt_clear", "0.5 mm", "Clearance around the battery"),
    ("batt_gap", "0.4 mm", "Space over the battery for a thin foam pad"),
    ("batt_wire_gap", "3 mm", "Extra room at the cable end of the battery (left)"),

    # --- Case ---------------------------------------------------------------
    ("wall", "2 mm", "Side wall thickness"),
    ("front_t", "1.6 mm", "Front plate thickness"),
    ("skin_t", "0.6 mm", "White skin printed first (light diffuser)"),
    ("lid_t", "3 mm", "Lid (back plate) thickness"),
    ("lid_fit", "0.2 mm", "Lid clearance per side inside the walls"),
    ("corner_r", "4 mm", "Outer corner radius"),
    ("front_chamfer", "0.6 mm", "Chamfer on the front edge"),
    ("rib_t", "1 mm", "Lid rib between battery and LED strip (top long side)"),
    ("ledge_t", "1.5 mm", "Room for the lid battery stops (bottom long side)"),
    ("strip_h", "13.8 mm", "Height (Y) of the LED strip above the battery"),
    ("case_t", "17 mm", "Total thickness"),
    ("case_w", "batt_w + 2*batt_clear + batt_wire_gap + 2*wall", "Total width"),
    ("case_h", "batt_h + 2*batt_clear + ledge_t + rib_t + strip_h + 2*wall", "Total height"),
    ("inner_w", "case_w - 2*wall", "Cavity width"),
    ("inner_h", "case_h - 2*wall", "Cavity height"),
    ("inner_r", "corner_r - wall", "Cavity corner radius"),
    ("pocket_top", "-inner_h/2 + ledge_t + batt_h + 2*batt_clear", "Y of the battery pocket top"),
    ("batt_cx", "-inner_w/2 + batt_wire_gap + batt_clear + batt_w/2", "Battery centre X"),
    ("batt_cy", "-inner_h/2 + ledge_t + batt_clear + batt_h/2", "Battery centre Y"),
    ("stop_h", "batt_t - 0.5 mm", "Height of the lid battery stops"),

    # --- Separator ------------------------------------------------------------
    ("sep_t", "1 mm", "Separator thickness"),
    ("sep_clear", "0.3 mm", "Separator clearance to the walls"),
    ("sep_z0", "lid_t + batt_t + batt_gap", "Separator bottom Z"),
    ("sep_z1", "sep_z0 + sep_t", "Separator top Z"),
    ("sep_notch_w", "6 mm", "Battery cable notch width (X)"),
    ("sep_notch_h", "16 mm", "Battery cable notch height (Y)"),
    ("post_d", "3 mm", "Posts that clamp the separator"),

    # --- LEDs (5 mm, 8.5 mm tall) and icon windows ----------------------------
    ("led_pitch", "16 mm", "Distance between LEDs"),
    ("led_y", "pocket_top + rib_t + strip_h/2", "LED row Y"),
    ("led_d", "5 mm", "LED body diameter"),
    ("led_hole_d", "5.1 mm", "Collar hole (snug fit on the LED body)"),
    ("led_flange_d", "5.8 mm", "LED flange diameter"),
    ("led_flange_t", "1 mm", "LED flange thickness"),
    ("led_h", "8.5 mm", "LED height from flange bottom to dome tip"),
    ("led_leg_space", "1.5 mm", "Room under the LED for bent legs"),
    ("cell_in", "10.5 mm", "Chimney inner size"),
    ("cell_wall", "1 mm", "Chimney wall thickness"),
    ("collar_t", "1 mm", "Collar that holds the LED flange"),
    ("collar_z0", "lid_t + led_leg_space + led_flange_t", "Collar bottom Z"),
    ("icon_size", "9 mm", "Icon artwork size (re-run script to apply)"),
    ("icon_mark_depth", "0 mm", "Optional icon engraving on the front (0 = hidden icons)"),
    ("led_bar_off", "1.9 mm", "Lid bars behind the LED flange: offset from LED centre"),
    ("led_bar_w", "1.2 mm", "Lid bars behind the LED flange: width"),

    # --- Engraved name --------------------------------------------------------
    ("text_y", "-1 mm", "Name text centre Y"),
    ("text_h", "4.5 mm", "Name text height (re-run script to apply)"),
    ("text_depth", "skin_t", "Engraving depth (= skin, shows black below)"),

    # --- Button + 6x6 tactile switch ----------------------------------------
    ("btn_y", "-17 mm", "Button centre Y"),
    ("btn_d", "6 mm", "Plunger shaft diameter"),
    ("btn_hole_d", "6.4 mm", "Front hole for the plunger"),
    ("btn_flange_d", "8.4 mm", "Plunger flange (keeps it inside)"),
    ("btn_flange_t", "0.8 mm", "Plunger flange thickness"),
    ("btn_recess_d", "9 mm", "Front recess diameter around the button"),
    ("btn_recess", "0.5 mm", "Button sits this much below the front"),
    ("sw_size", "6 mm", "Switch body size"),
    ("sw_body_h", "3.5 mm", "Switch body height (without actuator)"),
    ("sw_act_h", "1.5 mm", "Switch actuator height"),
    ("sw_act_d", "3.5 mm", "Switch actuator diameter"),
    ("sw_fit", "0.3 mm", "Clearance around the switch body"),
    ("sw_ring_wall", "1.2 mm", "Switch pocket wall"),
    ("sw_room", "9 mm", "Pocket opening for the plunger flange"),
    ("sw_ring_low_h", "2.5 mm", "Height of the pocket part around the switch"),
    ("sw_top_z", "case_t - front_t - btn_flange_t - sw_act_h", "Switch body top Z"),
    ("sw_base_z", "sw_top_z - sw_body_h", "Switch base Z"),

    # --- Seeed XIAO ESP32-C6 + USB-C ----------------------------------------
    ("xiao_l", "21 mm", "XIAO length (X)"),
    ("xiao_w", "17.8 mm", "XIAO width (Y)"),
    ("xiao_pcb_t", "1 mm", "XIAO PCB thickness"),
    ("xiao_under", "1.6 mm", "Gap under the PCB for the battery wires"),
    ("xiao_y", "-3 mm", "XIAO centre Y"),
    ("xiao_end_gap", "0.2 mm", "Gap between PCB end and the right wall"),
    ("xiao_clip_lip", "0.6 mm", "Snap lip that reaches under the PCB edge"),
    ("xiao_clip_ramp", "1.2 mm", "Snap lip ramp height (insertion side)"),
    ("xiao_clip_len", "3 mm", "Snap lip length (X)"),
    ("xiao_z0", "sep_z1 + xiao_under", "PCB bottom Z"),
    ("xiao_x1", "inner_w/2 - xiao_end_gap", "PCB end X (USB side)"),
    ("xiao_x0", "xiao_x1 - xiao_l", "PCB start X"),
    ("usb_w", "9.4 mm", "USB-C opening width"),
    ("usb_h", "3.6 mm", "USB-C opening height"),
    ("usb_recess_w", "12.5 mm", "Recess for the cable overmold, width"),
    ("usb_recess_h", "6.5 mm", "Recess for the cable overmold, height"),
    ("usb_recess_depth", "wall - 0.6 mm", "Recess depth into the wall"),
    ("usb_zc", "xiao_z0 + xiao_pcb_t + 1.6 mm", "USB-C centre Z"),

    # --- Screws: M3 x 12 countersunk ------------------------------------------
    ("screw_len", "12 mm", "Screw length"),
    ("screw_pilot", "2.5 mm", "Pilot hole (screw taps into PLA)"),
    ("m3_clear", "3.4 mm", "Clearance hole in the lid"),
    ("m3_csk_depth", "1.6 mm", "Countersink depth (90 deg)"),
    ("boss_d", "7 mm", "Screw boss diameter"),
    ("boss_x", "inner_w/2 - boss_d/2 - 1 mm", "Screw X (both sides)"),

    # --- Lid tabs (bottom edge) -----------------------------------------------
    ("tab_w", "12 mm", "Tab width"),
    ("tab_x", "15 mm", "Tab X (both sides)"),
    ("tab_len", "0.8 mm", "How far the tab enters the wall"),
    ("tab_t", "1.2 mm", "Tab thickness"),
    ("groove_d", "1 mm", "Slot depth in the bottom wall"),

    # --- Ring magnets 13.5 x 5.3 x 2.3 mm -----------------------------------
    ("mag_d", "13.5 mm", "Magnet outer diameter"),
    ("mag_id", "5.3 mm", "Magnet hole diameter"),
    ("mag_h", "2.3 mm", "Magnet thickness"),
    ("mag_fit", "0.2 mm", "Magnet pocket clearance (diameter)"),
    ("mag_pocket_d", "mag_h + 0.1 mm", "Magnet pocket depth"),
    ("mag_x", "16 mm", "Magnet X (both sides)"),
    ("mag_dy", "10 mm", "Magnet Y offset from the battery centre"),

    # --- Door base --------------------------------------------------------------
    ("base_t", "3 mm", "Door base thickness under the device"),
    ("base_lip_h", "1.5 mm", "Locating lip height"),
    ("base_lip_wall", "1.6 mm", "Locating lip wall"),
    ("base_fit", "0.3 mm", "Clearance between device and lip"),

    # --- Test coupon ----------------------------------------------------------
    ("coupon_size", "22 mm", "Test coupon size"),
    ("coupon_dx", "case_w/2 + 25 mm", "Test coupon X position"),
]

NAME_TEXT = "led indicator"
NAME_FONT = "Arial"

# Separator clamp posts (X, Y), hanging from the front plate.
POSTS = [("-14 mm", "-22 mm"), ("-14 mm", "9 mm"), ("2 mm", "9 mm"), ("24 mm", "-20 mm")]

# LED X positions, left to right, and the icon shown on each.
LEDS = [("camera", "-led_pitch"), ("mic", "0 mm"), ("info", "led_pitch")]

# Icon artwork in a 40-unit box, Y pointing DOWN (same as the approved mock-up).
# Shapes:  annulus(cx, cy, r_out, r_in) | disc(cx, cy, r) | rect(x0, y0, x1, y1)
#          poly([(x, y), ...]) | stadium_ring(cx, y_top, y_bot, r_out, r_in)
#          half_ring_down(cx, cy, r_out, r_in)
ICONS = {
    "camera": [
        ("annulus", 0, -7, 14.25, 9.75),
        ("disc", 0, -7, 4.0),
        ("poly", [(-12, 21), (12, 21), (0, 5)]),
    ],
    "mic": [
        ("stadium_ring", 0, -12.5, -4.5, 8.75, 4.25),
        ("half_ring_down", 0, -3, 14, 10),
        ("rect", -2, 9, 2, 17),
        ("rect", -10, 15.5, 10, 19.5),
    ],
    "info": [
        ("disc", 0, -13, 4.5),
        ("rect", -3.5, -5, 3.5, 18),
    ],
}

NEW = adsk.fusion.FeatureOperations.NewBodyFeatureOperation
JOIN = adsk.fusion.FeatureOperations.JoinFeatureOperation
CUT = adsk.fusion.FeatureOperations.CutFeatureOperation
H_DIM = adsk.fusion.DimensionOrientations.HorizontalDimensionOrientation
V_DIM = adsk.fusion.DimensionOrientations.VerticalDimensionOrientation

TOL = 1e-3  # cm (0.01 mm), used to match edges by position

WARNINGS = []


# ============================================================================
# 2. SMALL UTILITIES
# ============================================================================
def vi(expr):
    """Turn an expression string (or a float in cm) into a ValueInput."""
    if isinstance(expr, str):
        return adsk.core.ValueInput.createByString(expr)
    return adsk.core.ValueInput.createByReal(expr)


def neg(expr):
    """Negate an expression string."""
    return "-({})".format(expr)


def signed(sign, expr):
    """Return expr or -(expr) depending on sign (+1 / -1)."""
    return expr if sign > 0 else neg(expr)


def warn(msg):
    """Collect a non-fatal problem to report at the end."""
    WARNINGS.append(msg)


# ============================================================================
# 3. BUILDER: design context + reusable modelling operations
# ============================================================================
class Builder:
    """Wraps the design and exposes parametric sketch/feature helpers."""

    def __init__(self, design):
        self.design = design
        self.root = design.rootComponent
        self.units = design.unitsManager
        self._planes = {}

    # --- Parameters ------------------------------------------------------------
    def create_params(self, params):
        """Create (or update) the user parameters."""
        user_params = self.design.userParameters
        for name, expr, comment in params:
            existing = user_params.itemByName(name)
            if existing:
                existing.expression = expr
            else:
                user_params.add(name, vi(expr), "mm", comment)

    def ev(self, expr):
        """Evaluate an expression to internal units (cm)."""
        return self.units.evaluateExpression(expr, "mm")

    # --- Planes and sketches ---------------------------------------------------
    def plane_z(self, z_expr):
        """XY-parallel construction plane at Z = z_expr (cached, parametric)."""
        if z_expr in ("0 mm", "0"):
            return self.root.xYConstructionPlane
        if z_expr not in self._planes:
            planes = self.root.constructionPlanes
            plane_input = planes.createInput()
            plane_input.setByOffset(self.root.xYConstructionPlane, vi(z_expr))
            plane = planes.add(plane_input)
            plane.name = "Z = {}".format(z_expr)
            plane.isLightBulbOn = False
            self._planes[z_expr] = plane
        return self._planes[z_expr]

    def sketch_z(self, z_expr, name):
        """New sketch on the XY-parallel plane at Z = z_expr."""
        sketch = self.root.sketches.add(self.plane_z(z_expr))
        sketch.name = name
        return sketch

    def sketch_x(self, x_expr, name):
        """New sketch on a YZ-parallel plane at X = x_expr (extrudes along +X)."""
        key = "X:" + x_expr
        if key not in self._planes:
            planes = self.root.constructionPlanes
            plane_input = planes.createInput()
            plane_input.setByOffset(self.root.yZConstructionPlane, vi(x_expr))
            plane = planes.add(plane_input)
            plane.name = "X = {}".format(x_expr)
            plane.isLightBulbOn = False
            self._planes[key] = plane
        sketch = self.root.sketches.add(self._planes[key])
        sketch.name = name
        return sketch

    @staticmethod
    def sp3(sketch, x, y, z):
        """Model XYZ (cm) -> sketch-space point (any sketch plane)."""
        pt = sketch.modelToSketchSpace(adsk.core.Point3D.create(x, y, z))
        pt.z = 0
        return pt

    def raw_poly3(self, sketch, pts):
        """Closed polygon from model-space XYZ points lying on the sketch plane."""
        lines = sketch.sketchCurves.sketchLines
        first, prev, n = None, None, len(pts)
        for i in range(n):
            start = prev.endSketchPoint if prev else self.sp3(sketch, *pts[i])
            end = first.startSketchPoint if i == n - 1 else self.sp3(sketch, *pts[(i + 1) % n])
            prev = lines.addByTwoPoints(start, end)
            first = first or prev

    @staticmethod
    def sp(sketch, x, y):
        """Model XY (cm) -> sketch-space point."""
        pt = sketch.modelToSketchSpace(adsk.core.Point3D.create(x, y, 0))
        pt.z = 0
        return pt

    # --- Dimension-driven primitives ------------------------------------------
    def drive_point(self, sketch, point, x_expr, y_expr):
        """Fix a sketch point to (x_expr, y_expr) with expression dimensions."""
        dims = sketch.sketchDimensions
        cons = sketch.geometricConstraints
        origin = sketch.originPoint
        geo = point.geometry
        for axis, expr in (("x", x_expr), ("y", y_expr)):
            try:
                value = self.ev(expr)
                if abs(value) < 1e-7:
                    # On the axis: align with the origin instead of a 0 dimension.
                    if axis == "x":
                        cons.addVerticalPoints(origin, point)
                    else:
                        cons.addHorizontalPoints(origin, point)
                    continue
                text_pt = adsk.core.Point3D.create(geo.x + 0.3, geo.y + 0.3, 0)
                orientation = H_DIM if axis == "x" else V_DIM
                dim = dims.addDistanceDimension(origin, point, orientation, text_pt)
                dim.parameter.expression = "abs({})".format(expr)
            except Exception as exc:  # keep geometry, just report
                if "OVER_CONSTRAINTS" in str(exc):
                    # Fusion already tied this point to an aligned, driven point
                    # (shared centre or inferred alignment): nothing to add.
                    continue
                warn("{}: point {} '{}' not driven ({})".format(sketch.name, axis, expr, exc))

    def rect(self, sketch, cx, cy, w, h):
        """Centre rectangle fully driven by expressions. Returns the 4 lines."""
        vcx, vcy, vw, vh = (self.ev(e) for e in (cx, cy, w, h))
        lines = sketch.sketchCurves.sketchLines.addTwoPointRectangle(
            self.sp(sketch, vcx - vw / 2, vcy - vh / 2),
            self.sp(sketch, vcx + vw / 2, vcy + vh / 2))
        cons = sketch.geometricConstraints
        dims = sketch.sketchDimensions

        horizontal, vertical = None, None
        for i in range(lines.count):
            line = lines.item(i)
            s, e = line.startSketchPoint.geometry, line.endSketchPoint.geometry
            is_h = abs(s.y - e.y) < 1e-9
            try:  # may already be constrained by addTwoPointRectangle
                if is_h:
                    cons.addHorizontal(line)
                else:
                    cons.addVertical(line)
            except Exception:
                pass
            if is_h and horizontal is None:
                horizontal = line
            if not is_h and vertical is None:
                vertical = line

        # Centre point on a construction diagonal, then dimension everything.
        corners = [lines.item(i).startSketchPoint for i in range(lines.count)]
        p_min = min(corners, key=lambda p: p.geometry.x + p.geometry.y)
        p_max = max(corners, key=lambda p: p.geometry.x + p.geometry.y)
        try:
            diag = sketch.sketchCurves.sketchLines.addByTwoPoints(p_min, p_max)
            diag.isConstruction = True
            centre = sketch.sketchPoints.add(self.sp(sketch, vcx, vcy))
            cons.addMidPoint(centre, diag)
            for line, expr, orient in ((horizontal, w, H_DIM), (vertical, h, V_DIM)):
                g = line.startSketchPoint.geometry
                dim = dims.addDistanceDimension(
                    line.startSketchPoint, line.endSketchPoint, orient,
                    adsk.core.Point3D.create(g.x + 0.2, g.y + 0.2, 0))
                dim.parameter.expression = expr
            self.drive_point(sketch, centre, cx, cy)
        except Exception as exc:
            warn("{}: rectangle not fully driven ({})".format(sketch.name, exc))
        return lines

    def circle(self, sketch, cx, cy, d):
        """Circle fully driven by expressions."""
        vcx, vcy, vd = (self.ev(e) for e in (cx, cy, d))
        circ = sketch.sketchCurves.sketchCircles.addByCenterRadius(
            self.sp(sketch, vcx, vcy), vd / 2)
        try:
            dim = sketch.sketchDimensions.addDiameterDimension(
                circ, self.sp(sketch, vcx + vd, vcy + vd))
            dim.parameter.expression = d
        except Exception as exc:
            warn("{}: circle diameter not driven ({})".format(sketch.name, exc))
        self.drive_point(sketch, circ.centerSketchPoint, cx, cy)
        return circ

    # --- Raw (not driven) primitives, used for icon artwork -------------------
    @staticmethod
    def _nearest(curve, target):
        """Start/end sketch point of a curve closest to a sketch-space point."""
        s, e = curve.startSketchPoint, curve.endSketchPoint
        return s if s.geometry.distanceTo(target) <= e.geometry.distanceTo(target) else e

    def raw_circle(self, sketch, c, r):
        sketch.sketchCurves.sketchCircles.addByCenterRadius(self.sp(sketch, *c), r)

    def raw_rect(self, sketch, p0, p1):
        sketch.sketchCurves.sketchLines.addTwoPointRectangle(
            self.sp(sketch, *p0), self.sp(sketch, *p1))

    def raw_poly(self, sketch, pts):
        lines = sketch.sketchCurves.sketchLines
        first, prev, n = None, None, len(pts)
        for i in range(n):
            start = prev.endSketchPoint if prev else self.sp(sketch, *pts[i])
            end = first.startSketchPoint if i == n - 1 else self.sp(sketch, *pts[(i + 1) % n])
            prev = lines.addByTwoPoints(start, end)
            first = first or prev

    def raw_stadium(self, sketch, top_c, bot_c, r):
        """Vertical stadium (capsule) from top and bottom arc centres."""
        arcs, lines = sketch.sketchCurves.sketchArcs, sketch.sketchCurves.sketchLines
        (tx, ty), (bx, by) = top_c, bot_c
        sp = lambda x, y: self.sp(sketch, x, y)
        top = arcs.addByThreePoints(sp(tx + r, ty), sp(tx, ty + r), sp(tx - r, ty))
        bot = arcs.addByThreePoints(sp(bx - r, by), sp(bx, by - r), sp(bx + r, by))
        for dx in (r, -r):
            lines.addByTwoPoints(self._nearest(top, sp(tx + dx, ty)),
                                 self._nearest(bot, sp(bx + dx, by)))

    def raw_half_ring_down(self, sketch, c, r_out, r_in):
        """Lower half of an annulus (the 'U' of the microphone)."""
        arcs, lines = sketch.sketchCurves.sketchArcs, sketch.sketchCurves.sketchLines
        x, y = c
        sp = lambda px, py: self.sp(sketch, px, py)
        outer = arcs.addByThreePoints(sp(x - r_out, y), sp(x, y - r_out), sp(x + r_out, y))
        inner = arcs.addByThreePoints(sp(x - r_in, y), sp(x, y - r_in), sp(x + r_in, y))
        for sx in (-1, 1):
            lines.addByTwoPoints(self._nearest(outer, sp(x + sx * r_out, y)),
                                 self._nearest(inner, sp(x + sx * r_in, y)))

    # --- Profiles and features --------------------------------------------------
    @staticmethod
    def profiles(sketch, loops=None):
        """All profiles of a sketch, optionally only those with N loops."""
        coll = adsk.core.ObjectCollection.create()
        for prof in sketch.profiles:
            if loops is None or prof.profileLoops.count == loops:
                coll.add(prof)
        return coll

    def extrude(self, profiles, dist, op, target=None, name=None):
        """One-side extrude along +Z (sketch normal) by an expression."""
        if isinstance(profiles, adsk.core.ObjectCollection) and profiles.count == 0:
            warn("{}: no profiles to extrude".format(name))
            return None
        feats = self.root.features.extrudeFeatures
        ext_input = feats.createInput(profiles, op)
        ext_input.setDistanceExtent(False, vi(dist))
        if target is not None and op != NEW:
            ext_input.participantBodies = [target]
        feat = feats.add(ext_input)
        if name:
            feat.name = name
        return feat

    def new_body(self, profiles, dist, name):
        """Extrude a new body and name it."""
        feat = self.extrude(profiles, dist, NEW, name=name)
        body = feat.bodies.item(0)
        body.name = name
        return body

    def vertical_edges(self, body, xy_exprs):
        """Straight edges parallel to Z located at the given (x, y) expressions."""
        targets = [(self.ev(x), self.ev(y)) for x, y in xy_exprs]
        found = adsk.core.ObjectCollection.create()
        for edge in body.edges:
            if edge.geometry.objectType != adsk.core.Line3D.classType():
                continue
            s, e = edge.startVertex.geometry, edge.endVertex.geometry
            if abs(s.x - e.x) > TOL or abs(s.y - e.y) > TOL:
                continue
            if any(abs(s.x - x) < TOL and abs(s.y - y) < TOL for x, y in targets):
                found.add(edge)
        return found

    @staticmethod
    def corners(half_w, half_h):
        """The four (x, y) corner expressions of a centred rectangle."""
        return [(signed(sx, half_w), signed(sy, half_h)) for sx in (-1, 1) for sy in (-1, 1)]

    def top_face_outer_edges(self, body, z_expr):
        """Outer-loop edges of the planar face facing +Z at Z = z_expr."""
        z = self.ev(z_expr)
        found = adsk.core.ObjectCollection.create()
        for face in body.faces:
            if face.geometry.objectType != adsk.core.Plane.classType():
                continue
            if abs(face.pointOnFace.z - z) > TOL:
                continue
            ok, normal = face.evaluator.getNormalAtPoint(face.pointOnFace)
            if not ok or normal.z < 0.99:
                continue
            for loop in face.loops:
                if loop.isOuter:
                    for edge in loop.edges:
                        found.add(edge)
        return found

    def circle_edges(self, body, z_expr, r_expr):
        """Circular edges centred at Z = z_expr with radius r_expr."""
        z, r = self.ev(z_expr), self.ev(r_expr)
        found = adsk.core.ObjectCollection.create()
        for edge in body.edges:
            geo = edge.geometry
            if geo.objectType != adsk.core.Circle3D.classType():
                continue
            if abs(geo.center.z - z) < TOL and abs(geo.radius - r) < TOL:
                found.add(edge)
        return found

    def fillet(self, edges, radius, name):
        """Constant-radius fillet (works with old and new API styles)."""
        if edges.count == 0:
            warn("{}: no edges found".format(name))
            return None
        feats = self.root.features.filletFeatures
        fil_input = feats.createInput()
        try:
            fil_input.edgeSetInputs.addConstantRadiusEdgeSet(edges, vi(radius), True)
        except AttributeError:
            fil_input.addConstantRadiusEdgeSet(edges, vi(radius), True)
        feat = feats.add(fil_input)
        feat.name = name
        return feat

    def chamfer(self, edges, dist, name):
        """Equal-distance chamfer (works with old and new API styles)."""
        if edges.count == 0:
            warn("{}: no edges found".format(name))
            return None
        feats = self.root.features.chamferFeatures
        try:
            ch_input = feats.createInput2()
            ch_input.chamferEdgeSets.addEqualDistanceChamferEdgeSet(edges, vi(dist), True)
        except AttributeError:
            ch_input = feats.createInput(edges, True)
            ch_input.setToEqualDistance(vi(dist))
        feat = feats.add(ch_input)
        feat.name = name
        return feat

    def combine_cut(self, target, tool, name):
        """Subtract a tool body from a target body (tool is consumed)."""
        tools = adsk.core.ObjectCollection.create()
        tools.add(tool)
        comb_input = self.root.features.combineFeatures.createInput(target, tools)
        comb_input.operation = CUT
        comb_input.isKeepToolBodies = False
        feat = self.root.features.combineFeatures.add(comb_input)
        feat.name = name
        return feat

    # --- Composite operations shared by several parts --------------------------
    def led_cell(self, target, cx, cy, tag):
        """Chimney (light baffle) + collar that holds one LED."""
        outer = "cell_in + 2*cell_wall"
        sk = self.sketch_z("collar_z0", "{} chimney".format(tag))
        self.rect(sk, cx, cy, outer, outer)
        self.rect(sk, cx, cy, "cell_in", "cell_in")
        self.extrude(self.profiles(sk, loops=2), "case_t - front_t - collar_z0",
                     JOIN, target, "{} chimney".format(tag))

        sk = self.sketch_z("collar_z0", "{} collar".format(tag))
        self.rect(sk, cx, cy, "cell_in", "cell_in")
        self.circle(sk, cx, cy, "led_hole_d")
        self.extrude(self.profiles(sk, loops=2), "collar_t", JOIN, target,
                     "{} collar".format(tag))

    def cut_icon(self, target, kind, cx_expr, cy_expr,
                 plane_expr="case_t - front_t", depth_expr="front_t - skin_t"):
        """Cut an icon upwards from plane_expr by depth_expr.

        Default: icon window through the black layer, leaving the white skin
        intact (invisible from outside until the LED lights it up).
        """
        scale = self.ev("icon_size") / 40.0  # cm per artwork unit
        cx, cy = self.ev(cx_expr), self.ev(cy_expr)

        def P(px, py):  # artwork units (Y down) -> model cm (Y up)
            return (cx + px * scale, cy - py * scale)

        for i, shape in enumerate(ICONS[kind]):
            sk = self.sketch_z(plane_expr, "Icon {} {}".format(kind, i + 1))
            loops = None
            kind_shape = shape[0]
            if kind_shape == "annulus":
                _, x, y, r_out, r_in = shape
                self.raw_circle(sk, P(x, y), r_out * scale)
                self.raw_circle(sk, P(x, y), r_in * scale)
                loops = 2
            elif kind_shape == "disc":
                _, x, y, r = shape
                self.raw_circle(sk, P(x, y), r * scale)
            elif kind_shape == "rect":
                _, x0, y0, x1, y1 = shape
                self.raw_rect(sk, P(x0, y0), P(x1, y1))
            elif kind_shape == "poly":
                self.raw_poly(sk, [P(x, y) for x, y in shape[1]])
            elif kind_shape == "stadium_ring":
                _, x, y_top, y_bot, r_out, r_in = shape
                self.raw_stadium(sk, P(x, y_top), P(x, y_bot), r_out * scale)
                self.raw_stadium(sk, P(x, y_top), P(x, y_bot), r_in * scale)
                loops = 2
            elif kind_shape == "half_ring_down":
                _, x, y, r_out, r_in = shape
                self.raw_half_ring_down(sk, P(x, y), r_out * scale, r_in * scale)
            self.extrude(self.profiles(sk, loops), depth_expr, CUT, target,
                         "Icon {}".format(kind))

    def magnet_pockets(self, target, z_expr, tag):
        """Four ring-magnet pockets with a centring pin, cut upwards from z_expr."""
        sk = self.sketch_z(z_expr, "{} magnet pockets".format(tag))
        for sx in (-1, 1):
            for sy in ("+", "-"):
                x = signed(sx, "mag_x")
                y = "batt_cy {} mag_dy".format(sy)
                self.circle(sk, x, y, "mag_d + mag_fit")
                self.circle(sk, x, y, "mag_id - 0.3 mm")
        self.extrude(self.profiles(sk, loops=2), "mag_pocket_d + 0.5 mm", CUT, target,
                     "{} magnet pockets".format(tag))


# ============================================================================
# 4. PARTS
# ============================================================================
def build_shell(b):
    """Front plate + walls with every internal holding feature."""
    # Solid block with rounded corners and a chamfered front edge.
    sk = b.sketch_z("0 mm", "Shell outline")
    b.rect(sk, "0 mm", "0 mm", "case_w", "case_h")
    body = b.new_body(b.profiles(sk), "case_t", "Shell")
    b.fillet(b.vertical_edges(body, b.corners("case_w/2", "case_h/2")), "corner_r",
             "Shell outer corners")
    b.chamfer(b.top_face_outer_edges(body, "case_t"), "front_chamfer", "Front chamfer")

    # Cavity open to the back (the lid closes it).
    sk = b.sketch_z("0 mm", "Shell cavity")
    b.rect(sk, "0 mm", "0 mm", "inner_w", "inner_h")
    b.extrude(b.profiles(sk), "case_t - front_t", CUT, body, "Cavity")
    b.fillet(b.vertical_edges(body, b.corners("inner_w/2", "inner_h/2")), "inner_r",
             "Cavity corners")

    # Screw bosses in the LED strip, each tied to the side wall by a web.
    sk = b.sketch_z("lid_t", "Screw bosses")
    web_len = "inner_w/2 + 0.5 mm - boss_x"
    for s in (-1, 1):
        b.circle(sk, signed(s, "boss_x"), "led_y", "boss_d")
        b.rect(sk, signed(s, "boss_x + ({})/2".format(web_len)), "led_y", web_len, "boss_d")
    b.extrude(b.profiles(sk), "case_t - front_t - lid_t", JOIN, body, "Screw bosses")

    sk = b.sketch_z("lid_t", "Pilot holes")
    for s in (-1, 1):
        b.circle(sk, signed(s, "boss_x"), "led_y", "screw_pilot")
    b.extrude(b.profiles(sk), "screw_len - lid_t + 1 mm", CUT, body, "Pilot holes")

    # LED chimneys, collars and icon windows (cut from inside: the icons stay
    # hidden behind the white skin until the LED lights them).
    for kind, x in LEDS:
        b.led_cell(body, x, "led_y", "LED {}".format(kind))
    for kind, x in LEDS:
        b.cut_icon(body, kind, x, "led_y")

    # Optional: also engrave the icons slightly on the front so they are
    # visible when the LEDs are off (icon_mark_depth > 0).
    if b.ev("icon_mark_depth") > 1e-6:
        for kind, x in LEDS:
            b.cut_icon(body, kind, x, "led_y", "case_t - icon_mark_depth",
                       "icon_mark_depth + 0.5 mm")

    # Engraved product name (depth = white skin, so it shows black).
    sk = b.sketch_z("case_t - text_depth", "Name text")
    height = b.ev("text_h")
    y = b.ev("text_y")
    texts = sk.sketchTexts
    try:
        txt_input = texts.createInput2(NAME_TEXT, height)
        txt_input.setAsMultiLine(
            b.sp(sk, -3.0, y - height), b.sp(sk, 3.0, y + height),
            adsk.core.HorizontalAlignments.CenterHorizontalAlignment,
            adsk.core.VerticalAlignments.MiddleVerticalAlignment, 0)
    except AttributeError:
        txt_input = texts.createInput(NAME_TEXT, height, b.sp(sk, -1.8, y - height / 2))
    txt_input.fontName = NAME_FONT
    try:
        txt_input.textStyle = adsk.fusion.TextStyles.TextStyleBold
    except Exception:
        pass
    text = texts.add(txt_input)
    b.extrude(text, "text_depth + 0.5 mm", CUT, body, "Name engraving")

    # Button: front recess + through hole.
    sk = b.sketch_z("case_t - btn_recess", "Button recess")
    b.circle(sk, "0 mm", "btn_y", "btn_recess_d")
    b.extrude(b.profiles(sk), "btn_recess + 0.5 mm", CUT, body, "Button recess")

    sk = b.sketch_z("case_t - front_t - 0.5 mm", "Button hole")
    b.circle(sk, "0 mm", "btn_y", "btn_hole_d")
    b.extrude(b.profiles(sk), "front_t + 1 mm", CUT, body, "Button hole")

    # Switch pocket: wide upper part (plunger flange), tight lower part (switch).
    ring_outer = "sw_room + 2*sw_ring_wall"
    sk = b.sketch_z("sw_top_z", "Switch pocket upper")
    b.rect(sk, "0 mm", "btn_y", ring_outer, ring_outer)
    b.rect(sk, "0 mm", "btn_y", "sw_room", "sw_room")
    b.extrude(b.profiles(sk, loops=2), "case_t - front_t - sw_top_z", JOIN, body,
              "Switch pocket upper")

    sk = b.sketch_z("sw_top_z - sw_ring_low_h", "Switch pocket lower")
    b.rect(sk, "0 mm", "btn_y", ring_outer, ring_outer)
    b.rect(sk, "0 mm", "btn_y", "sw_size + sw_fit", "sw_size + sw_fit")
    b.extrude(b.profiles(sk, loops=2), "sw_ring_low_h", JOIN, body, "Switch pocket lower")

    # XIAO cradle: rails on the PCB top, side guides and an end stop that takes
    # the USB plugging force.
    sk = b.sketch_z("xiao_z0 + xiao_pcb_t", "XIAO rails")
    for sy in ("+", "-"):
        b.rect(sk, "xiao_x0 + 1 mm + (xiao_l - 7 mm)/2",
               "xiao_y {} (xiao_w/2 - 0.6 mm)".format(sy), "xiao_l - 7 mm", "1.2 mm")
    b.extrude(b.profiles(sk), "case_t - front_t - xiao_z0 - xiao_pcb_t", JOIN, body,
              "XIAO rails")

    # Guides and stop reach below the PCB so the snap lips can hang from them.
    guide_z = "xiao_z0 - 0.1 mm - xiao_clip_ramp"
    sk = b.sketch_z(guide_z, "XIAO guides and stop")
    for sy in ("+", "-"):
        b.rect(sk, "xiao_x0 + (xiao_l - 1 mm)/2",
               "xiao_y {} (xiao_w/2 + 0.8 mm)".format(sy), "xiao_l - 1 mm", "1.2 mm")
    b.rect(sk, "xiao_x0 - 0.95 mm", "xiao_y", "1.5 mm", "xiao_w + 2.8 mm")
    b.extrude(b.profiles(sk), "case_t - front_t - ({})".format(guide_z), JOIN, body,
              "XIAO guides and stop")

    # Snap lips under both long PCB edges: ramp on the insertion side, flat
    # face holding the PCB against the rails. Two per side.
    z_top = b.ev("xiao_z0 - 0.1 mm")
    ramp, lip = b.ev("xiao_clip_ramp"), b.ev("xiao_clip_lip")
    for i, x0 in enumerate(("xiao_x0 + 4 mm", "xiao_x0 + 13 mm")):
        sk = b.sketch_x(x0, "XIAO snap lips {}".format(i + 1))
        x = b.ev(x0)
        for sy in (1, -1):
            y_face = b.ev("xiao_y {} (xiao_w/2 + 0.2 mm)".format("+" if sy > 0 else "-"))
            b.raw_poly3(sk, [(x, y_face, z_top),
                             (x, y_face - sy * lip, z_top),
                             (x, y_face, z_top - ramp)])
        b.extrude(b.profiles(sk), "xiao_clip_len", JOIN, body,
                  "XIAO snap lips {}".format(i + 1))

    # USB-C opening and recess for the cable overmold (right wall).
    sk = b.sketch_z("usb_zc - usb_h/2", "USB-C opening")
    b.rect(sk, "case_w/2", "xiao_y", "2*wall + 2 mm", "usb_w")
    b.extrude(b.profiles(sk), "usb_h", CUT, body, "USB-C opening")

    sk = b.sketch_z("usb_zc - usb_recess_h/2", "USB-C recess")
    b.rect(sk, "case_w/2 + (1 mm - usb_recess_depth)/2", "xiao_y",
           "usb_recess_depth + 1 mm", "usb_recess_w")
    b.extrude(b.profiles(sk), "usb_recess_h", CUT, body, "USB-C recess")

    # Slots in the bottom wall for the lid tabs.
    sk = b.sketch_z("lid_t - tab_t - 0.2 mm", "Lid tab slots")
    for s in (-1, 1):
        b.rect(sk, signed(s, "tab_x"), "-inner_h/2 - groove_d/2 + 0.05 mm",
               "tab_w + 0.6 mm", "groove_d + 0.1 mm")
    b.extrude(b.profiles(sk), "tab_t + 0.4 mm", CUT, body, "Lid tab slots")

    # Posts that press the separator down onto the battery foam.
    sk = b.sketch_z("sep_z1", "Separator posts")
    for x, y in POSTS:
        b.circle(sk, x, y, "post_d")
    b.extrude(b.profiles(sk), "case_t - front_t - sep_z1", JOIN, body, "Separator posts")
    return body


def build_lid(b):
    """Back plate: magnets, tabs, countersunk screw holes, battery stops."""
    sk = b.sketch_z("0 mm", "Lid plate")
    b.rect(sk, "0 mm", "0 mm", "inner_w - 2*lid_fit", "inner_h - 2*lid_fit")
    body = b.new_body(b.profiles(sk), "lid_t", "Lid")
    b.fillet(b.vertical_edges(body, b.corners("inner_w/2 - lid_fit", "inner_h/2 - lid_fit")),
             "inner_r - lid_fit", "Lid corners")

    sk = b.sketch_z("lid_t - tab_t", "Lid tabs")
    for s in (-1, 1):
        b.rect(sk, signed(s, "tab_x"), "-inner_h/2 + lid_fit - tab_len/2 + 0.25 mm",
               "tab_w", "tab_len + 0.5 mm")
    b.extrude(b.profiles(sk), "tab_t", JOIN, body, "Lid tabs")

    # Battery holders, all on the lid:
    #   short side (cable end): two pegs that keep it out of the cable gap
    #   bottom long side:       two pegs in the ledge_t strip
    #   top long side:          full rib, also supports the separator edge
    #   right short side:       the shell wall
    sk = b.sketch_z("lid_t", "Battery stops")
    for sy in ("+", "-"):
        b.rect(sk, "batt_cx - batt_w/2 - batt_clear - 0.5 mm",
               "batt_cy {} 14 mm".format(sy), "1 mm", "6 mm")
    for sx in ("+", "-"):
        b.rect(sk, "batt_cx {} 18 mm".format(sx),
               "-inner_h/2 + lid_fit + (ledge_t - lid_fit)/2", "6 mm", "ledge_t - lid_fit")
    b.extrude(b.profiles(sk), "stop_h", JOIN, body, "Battery stops")

    sk = b.sketch_z("lid_t", "Battery rib")
    b.rect(sk, "0 mm", "pocket_top + rib_t/2", "inner_w - 2*lid_fit", "rib_t")
    b.extrude(b.profiles(sk), "batt_t + batt_gap", JOIN, body, "Battery rib")

    # Bars behind each LED flange (one each side of the legs): together with
    # the collar in the shell they trap the LED front and back.
    sk = b.sketch_z("lid_t", "LED back bars")
    bar_len = "2*led_pitch + led_flange_d + 2 mm"
    for sy in ("+", "-"):
        b.rect(sk, "0 mm", "led_y {} (led_bar_off + led_bar_w/2)".format(sy), bar_len,
               "led_bar_w")
    b.extrude(b.profiles(sk), "led_leg_space", JOIN, body, "LED back bars")

    b.magnet_pockets(body, "lid_t - mag_pocket_d", "Lid")

    sk = b.sketch_z("-0.5 mm", "Lid screw holes")
    for s in (-1, 1):
        b.circle(sk, signed(s, "boss_x"), "led_y", "m3_clear")
    b.extrude(b.profiles(sk), "lid_t + 1 mm", CUT, body, "Lid screw holes")
    b.chamfer(b.circle_edges(body, "0 mm", "m3_clear/2"), "m3_csk_depth", "Countersinks")
    return body


def build_separator(b):
    """Plate over the battery with a cable notch and a post under the switch."""
    y0, y1 = "-inner_h/2 + sep_clear", "pocket_top + rib_t"
    sk = b.sketch_z("sep_z0", "Separator plate")
    b.rect(sk, "0 mm", "(({}) + ({}))/2".format(y0, y1), "inner_w - 2*sep_clear",
           "({}) - ({})".format(y1, y0))
    body = b.new_body(b.profiles(sk), "sep_t", "Separator")
    b.fillet(b.vertical_edges(body, [(signed(s, "inner_w/2 - sep_clear"), neg(
        "inner_h/2 - sep_clear")) for s in (-1, 1)]), "inner_r", "Separator corners")

    sk = b.sketch_z("sep_z0 - 0.5 mm", "Cable notch")
    b.rect(sk, "-inner_w/2 + (sep_notch_w - 0.5 mm)/2", "batt_cy",
           "sep_notch_w + 0.5 mm", "sep_notch_h")
    b.extrude(b.profiles(sk), "sep_t + 1 mm", CUT, body, "Cable notch")

    sk = b.sketch_z("sep_z1", "Switch post")
    b.rect(sk, "0 mm", "btn_y", "3 mm", "3 mm")
    b.extrude(b.profiles(sk), "sw_base_z - sep_z1", JOIN, body, "Switch post")
    return body


def build_button(b):
    """Printed plunger: flange inside the case, shaft through the front."""
    z = "case_t - front_t - btn_flange_t"
    sk = b.sketch_z(z, "Button flange")
    b.circle(sk, "0 mm", "btn_y", "btn_flange_d")
    body = b.new_body(b.profiles(sk), "btn_flange_t", "Button")

    sk = b.sketch_z(z, "Button shaft")
    b.circle(sk, "0 mm", "btn_y", "btn_d")
    b.extrude(b.profiles(sk), "btn_flange_t + front_t - btn_recess", JOIN, body,
              "Button shaft")
    return body


def build_door_base(b):
    """Plate for the door: magnets facing the lid and a locating lip."""
    grow = "base_fit + base_lip_wall"
    sk = b.sketch_z("-base_t", "Door base plate")
    b.rect(sk, "0 mm", "0 mm", "case_w + 2*({})".format(grow), "case_h + 2*({})".format(grow))
    body = b.new_body(b.profiles(sk), "base_t + base_lip_h", "DoorBase")
    b.fillet(b.vertical_edges(body, b.corners("case_w/2 + {}".format(grow),
                                              "case_h/2 + {}".format(grow))),
             "corner_r + {}".format(grow), "Door base corners")

    # The pocket is cut with a rounded tool body: a sharp rectangular cut
    # would break through the lip at the rounded outer corners.
    sk = b.sketch_z("0 mm", "Door base pocket")
    b.rect(sk, "0 mm", "0 mm", "case_w + 2*base_fit", "case_h + 2*base_fit")
    tool = b.new_body(b.profiles(sk), "base_lip_h + 1 mm", "Door base pocket tool")
    b.fillet(b.vertical_edges(tool, b.corners("case_w/2 + base_fit", "case_h/2 + base_fit")),
             "corner_r + base_fit", "Door base pocket corners")
    b.combine_cut(body, tool, "Door base pocket")

    b.magnet_pockets(body, "-base_t - 0.5 mm", "Door base")
    return body


def build_coupon(b):
    """Small test piece: front plate + one chimney + camera icon."""
    sk = b.sketch_z("case_t - front_t", "Coupon plate")
    b.rect(sk, "coupon_dx", "0 mm", "coupon_size", "coupon_size")
    body = b.new_body(b.profiles(sk), "front_t", "TestCoupon")
    b.led_cell(body, "coupon_dx", "0 mm", "Coupon")
    b.cut_icon(body, "camera", "coupon_dx", "0 mm")
    return body


def build_reference(b):
    """Non-printable stand-ins to check fits. Names start with 'REF'."""
    bodies = []
    sk = b.sketch_z("lid_t", "REF battery")
    b.rect(sk, "batt_cx", "batt_cy", "batt_w", "batt_h")
    bodies.append(b.new_body(b.profiles(sk), "batt_t", "REF Battery"))

    sk = b.sketch_z("xiao_z0", "REF XIAO")
    b.rect(sk, "xiao_x0 + xiao_l/2", "xiao_y", "xiao_l", "xiao_w")
    bodies.append(b.new_body(b.profiles(sk), "xiao_pcb_t", "REF XIAO PCB"))

    sk = b.sketch_z("xiao_z0 + xiao_pcb_t", "REF USB-C")
    b.rect(sk, "xiao_x1 - 3.5 mm", "xiao_y", "7.5 mm", "9 mm")
    bodies.append(b.new_body(b.profiles(sk), "3.2 mm", "REF USB-C"))

    sk = b.sketch_z("lid_t + led_leg_space", "REF LED bodies")
    for _, x in LEDS:
        b.circle(sk, x, "led_y", "led_d")
    feat = b.extrude(b.profiles(sk), "led_h", NEW, name="REF LEDs")
    for i in range(feat.bodies.count):
        feat.bodies.item(i).name = "REF LED {}".format(i + 1)
        bodies.append(feat.bodies.item(i))

    sk = b.sketch_z("sw_base_z", "REF switch")
    b.rect(sk, "0 mm", "btn_y", "sw_size", "sw_size")
    bodies.append(b.new_body(b.profiles(sk), "sw_body_h", "REF Switch"))

    sk = b.sketch_z("sw_top_z", "REF switch actuator")
    b.circle(sk, "0 mm", "btn_y", "sw_act_d")
    bodies.append(b.new_body(b.profiles(sk), "sw_act_h", "REF Switch actuator"))

    for body in bodies:  # make them easy to tell apart from printable parts
        try:
            body.opacity = 0.5
        except Exception:
            pass
    return bodies


PARTS = [
    ("Shell", build_shell),
    ("Lid", build_lid),
    ("Separator", build_separator),
    ("Button", build_button),
    ("DoorBase", build_door_base),
    ("TestCoupon", build_coupon),
    ("Reference", build_reference),
]


# ============================================================================
# 5. ENTRY POINT
# ============================================================================
def run(context):
    """Fusion script entry point: builds everything in a new design."""
    ui = None
    try:
        app = adsk.core.Application.get()
        ui = app.userInterface
        WARNINGS.clear()

        app.documents.add(adsk.core.DocumentTypes.FusionDesignDocumentType)
        design = adsk.fusion.Design.cast(app.activeProduct)
        design.designType = adsk.fusion.DesignTypes.ParametricDesignType

        builder = Builder(design)
        builder.create_params(PARAMS)

        failed = []
        for name, build in PARTS:
            try:
                build(builder)
            except Exception:
                failed.append("{}:\n{}".format(name, traceback.format_exc()))

        app.activeViewport.fit()

        report = ["LED Indicator enclosure generated."]
        report.append("Size: {:.1f} x {:.1f} x {:.1f} mm".format(
            builder.ev("case_w") * 10, builder.ev("case_h") * 10, builder.ev("case_t") * 10))
        if failed:
            report.append("\nFAILED PARTS ({}):\n{}".format(len(failed), "\n".join(failed)))
        if WARNINGS:
            report.append("\nWarnings ({}):\n{}".format(
                len(WARNINGS), "\n".join(WARNINGS[:15])))
        ui.messageBox("\n".join(report), "LED Indicator")
    except Exception:
        if ui:
            ui.messageBox("Failed:\n{}".format(traceback.format_exc()), "LED Indicator")
