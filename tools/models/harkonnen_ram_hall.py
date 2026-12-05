"""Armored troop hall, recessed south gate and powered ventilation. Dimensions in game pixels.

Round 2 (reimagined_harkonnen_ram.py tells the whole story) added, without moving anything of the hall:
  * two iron fire BRAZIERS on stone pads in front of the gate, either side of the soldiers' way out: a forged bowl
    on three legs, glowing embers under dark coals (effect points fx_brazier_0 / fx_brazier_1 at the bowls' mouths);
  * a SEARCHLIGHT on the service hall's ridge: its head on a swivel is the node searchlight_0 (the swivel axis is
    the node's local +Z here = local +Y in the glb, the lamp looks along its local +X), the effect point fx_beam_0
    sits on its lens and looks along the beam;
  * the hall's lights that are not baked (the gate lamp, the embers) are one still node, "glow";
  * slim(): bevels narrower than a fifth of a pixel and faces lying on the ground are left out (the bake rounds every
    edge in the normal map anyway): about 3,000 triangles nobody could see;
  * DAMAGED (--damaged): the gate lamp is broken (its effect point kept, tiny; sparks: fx_spark_0), an armour plate
    is torn off the troop hall's south-west bay (the casting and its cables show, the plate lies at the wall's foot;
    sparks: fx_spark_1), rubble.
"""

import math

import bmesh
import bpy
from mathutils import Matrix, Vector

import building_common as BC
import factory_v2_common as FC
import ho_common as HC
import ordos_serpent as HS  # (its helpers are house-neutral: a ring about any axis)

K = BC.K
KEEP = FC.FootKeep(
    [
        ("infantry passage", FC.rect(4.0, 10.0, -30.0, 2.0), 0.3, 22.5),
    ]
)
KEEP.bounds = (-30.0, 30.0, -15.0, 45.0)
DAMAGED = False                      # set by reimagined_harkonnen_ram.py (--damaged) before the build
# Effect points that look somewhere: name -> the direction (model px axes) their local +Z (the glb's local +Y) is
# turned to (reimagined_harkonnen_ram.build does it)
AIM = {}
GATE = dict(x=7.0, front=-6.5)       # the soldiers' gate: its centre line, its front plane
# The braziers: on the ground in front of the gate's two jambs, 9.7 px either side of the soldiers' way (they walk
# straight south out of the gate along x = 7: the way between the bowls is 14 px wide - 7 px either side, the other
# barracks keep 6.8 clear (factory_v2_common.barracks_keep) - and the gate's opening is 13.6), inside the building's
# own cells. Their effect points are BRAZIER_FX_<K>.
BRAZIERS = ((-2.7, -11.3), (16.7, -11.3))
# The braziers' effect points are fx_brazier_K, not fx_fire_K: the engine puts a damaged building's fires on its
# model's fx_fire* points (render/effects_fire.cpp burnPlace), and a burning barracks must not burn only at them.
BRAZIER_FX = "fx_brazier"
SEARCHLIGHT = dict(at=(18.9, 20.6), yaw=-64.0, tilt=-8.0)   # on the service hall's ridge; where it looks at rest (deg), its dip
TORN_BAY = 2                         # the damaged model: the troop hall's wall plate of this bay is torn off


def loft(name, rings, material, bevel=0.0):
    mesh = bmesh.new()
    K.rings_solid(mesh, rings)
    return K.new_obj(name, mesh, material, bevel)


def shoulder_roof(out, name, perimeter, mid, inward, rise, h):
    """Concentric courses of formed sheet climb from the wall head to an offset crown."""
    n = len(perimeter)
    # The outer seam follows the wall bays; the inner seam converges on the neck.
    courses = (
        (1.00, 1.00, 0.00, -0.51),
        (0.95, 0.98, 0.08, 0.12),
        (0.77, 0.89, 0.23, rise * 0.43),
        (0.53, 0.76, 0.52, rise * 0.78),
        (0.28, 0.61, 0.78, rise * 0.95),
        (0.13, 0.49, 1.00, rise),
    )

    def point(i, course, dz):
        k, f = math.floor(i), i % 1.0
        a, b = perimeter[k % n], perimeter[(k + 1) % n]
        x, y = (u + (v - u) * f for u, v in zip(a, b))
        sx, sy, drift, z = course
        return (mid[0] + (x - mid[0]) * sx + inward * drift, mid[1] + (y - mid[1]) * sy, h + z + dz)

    out.append(loft(name + "_roof_skin", [[point(i, c, -0.19) for i in range(n)] for c in courses], "hk_shell"))
    for i in range(0, n, 2):
        rings = []
        for c in courses:
            # One removable plate spans two bays, with a folded return on each edge.
            stops = (i + 0.027, i + 1.0, i + 1.973)
            rings.append([point(j, c, 0.07) for j in stops] + [point(j, c, -0.07) for j in reversed(stops)])
        material = ("ram_iron", "hk_shell", "ram_iron", "roof")[i // 2 % 4]
        out.append(loft(f"{name}_roof_panel_{i}", rings, material))
    # A narrow, crowned ridge closes the inner ends of the radial seams.
    top = courses[-1]
    cap = (0.085, 0.46, 1.00, rise + 0.30)
    out.append(
        loft(
            name + "_ridge",
            [[point(i, c, dz) for i in range(n)] for c, dz in ((top, 0.10), (cap, 0.14))],
            "ram_iron",
        )
    )


def hall_wing(out, name, x, south, north, width, nose, stern, h, team_bays, rub_rails, inward, rise):
    """A long hall with rounded end bays. The shared cast base flares beneath separate armor panels."""
    arc_bays, straight_bays = 8, 4
    outline = []

    def arc(y, radius, start):
        for i in range(arc_bays):
            a = math.radians(start + 180.0 * i / arc_bays)
            outline.append((width * math.cos(a), y, radius * math.sin(a)))

    def side(dx, y0, y1):
        for i in range(straight_bays):
            outline.append((dx, y0 + (y1 - y0) * i / straight_bays, 0.0))

    arc(south, nose, -180.0)
    side(width, south, north)
    arc(north, stern, 0.0)
    side(-width, north, south)

    def point(q, scale, z):
        dx, y, dy = q
        return (x + dx * scale, y + dy * scale, z)

    def ring(scale, z):
        return [point(q, scale, z) for q in outline]

    def panel(i, layers, mat, tag):
        # The narrow folds along a plate's edges cast a flute down its full height.
        a, b = outline[i], outline[(i + 1) % len(outline)]
        rings = []
        for z, scale in layers:
            section = []
            for t, rise in (
                (0.025, -0.02),
                (0.025, 0.004),
                (0.13, 0.028),
                (0.84, 0.028),
                (0.975, 0.004),
                (0.975, -0.02),
            ):
                q = tuple(u + (v - u) * t for u, v in zip(a, b))
                section.append(point(q, scale + rise, z))
            rings.append(section)
        return loft(f"{name}_{tag}_{i}", rings, mat)

    out.append(
        loft(name + "_sole", [ring(0.98, 0), ring(1.0, 0.65), ring(1.0, 1.65), ring(0.965, 2.15)], "ram_shadow")
    )
    out.append(loft(name + "_foot", [ring(0.966, 2.04), ring(0.966, 2.75), ring(0.92, 3.45)], "hk_shell"))
    wall = [(3.30, 0.925), (h * 0.35, 0.835), (h * 0.58, 0.742), (h * 0.76, 0.745)]
    shoulder = [(h * 0.76 + 0.24, 0.753), (h * 0.84, 0.783), (h * 0.90, 0.763), (h - 0.65, 0.645)]
    out.append(
        loft(
            name + "_casting",
            [ring(s - 0.013, z) for z, s in wall + shoulder] + [ring(0.638, h - 0.60)],
            "ram_shadow",
        )
    )
    for i in range(len(outline)):
        out.append(panel(i, wall, "ram_iron" if i % 4 != 1 else "hk_shell", "flute"))
        is_team = i in team_bays
        armor = panel(i, shoulder, "hk_shell" if is_team else "ram_iron", "shoulder")
        out.append(K.house(armor, 0.41) if is_team else armor)

    # Short replaceable rub strips follow the battered face between structural joints.
    def strip(i, f0, f1, lift, tag, material):
        def layer(f):
            return (h * f, 0.835 - (f - 0.35) * (0.835 - 0.742) / (0.58 - 0.35) + lift)

        return panel(i, [layer(f0), layer(f1)], material, tag)

    for i in rub_rails:
        out.append(strip(i, 0.414, 0.521, 0.029, "rub_rail", "ram_shadow"))
        out.append(K.house(strip(i, 0.439, 0.502, 0.045, "rub_insert", "ram_iron"), 0.36))
    out.append(loft(name + "_eave", [ring(0.768, h * 0.753), ring(0.768, h * 0.76 + 0.12)], "rib"))
    shoulder_roof(
        out, name, [point(q, 0.655, 0)[:2] for q in outline], (x, (south + north) / 2), inward, rise, h
    )


def inspection_hatch(out, probe):
    # The removable casting has a raised keel and turns down into a gasket on the curved roof.
    # Station widths taper to the hinge and the narrower forward lip.
    cx = -14.9
    stations = (
        (-8.58, 0.82, 0.42),
        (-7.68, 3.14, 0.94),
        (-6.14, 4.65, 1.65),
        (-3.72, 5.12, 2.45),
        (-1.10, 4.88, 2.65),
        (1.16, 3.95, 1.91),
        (2.92, 2.62, 0.80),
    )

    full_width = (-1.0, -0.82, -0.45, 0.0, 0.45, 0.82, 1.0)

    def cap(tag, rim, base, extra, material, stops=full_width):
        sections = []
        for y, width, crown in stations:
            y += rim * 0.09 * (y + 2.83)
            edge = width + rim
            centre_z = probe.top(cx, y)
            section = []
            for t in stops:
                x = cx + edge * t
                bed = probe.top(x, y)
                # The outer edge follows the existing shell, the crown is a convex casting.
                blend = 1.0 - t * t
                z = bed + base + blend * ((centre_z - bed) + extra * crown)
                section.append((x, y, z))
            section.extend((x, y, probe.top(x, y) + base - 0.72) for x, y, _ in reversed(section[:]))
            sections.append(section)
        return loft(tag, sections, material)

    out.append(cap("hatch_coaming", 0.48, 0.42, 0.10, "ram_shadow"))
    out.append(cap("hatch_seal_ring", 0.32, 0.55, 0.18, "horn_dark"))
    # The narrower access leaf can open separately. The offset joint has a deep dark reveal.
    left_lid = cap("hatch_access_leaf", 0.0, 0.72, 0.93, "horn", (-1.0, -0.82, -0.59, -0.35))
    lid = cap("hatch_lid", 0.0, 0.68, 1.0, "horn", (-0.19, 0.0, 0.45, 0.82, 1.0))
    out.extend((left_lid, lid))
    # A forged yoke bridges the split. Both legs run down to the clamp pins,
    # leaving a raised central handhold visible from the sides as well as above.
    plate = HC.Probe([left_lid, lid])
    yoke = []
    for dx, y, lift in (
        (-4.57, -3.75, 0.13),
        (-4.12, -4.33, 0.40),
        (-3.50, -5.08, 1.05),
        (-2.62, -5.51, 1.57),
        (-0.40, -5.55, 1.53),
        (2.54, -5.47, 1.56),
        (3.47, -5.03, 1.03),
        (4.11, -4.38, 0.42),
        (4.57, -3.75, 0.13),
    ):
        x = cx + dx
        z = plate.top(x, y) + lift
        yoke.append(
            [
                (x, y - 0.64, z),
                (x, y - 0.64, z + 0.38),
                (x, y - 0.43, z + 0.64),
                (x, y + 0.39, z + 0.64),
                (x, y + 0.62, z + 0.38),
                (x, y + 0.62, z),
            ]
        )
    out.append(loft("hatch_yoke", yoke, "ram_iron"))
    for i, side in enumerate((-1, 1)):
        x, y = cx + side * 4.50, -3.75
        z = plate.top(x, y)
        out.append(K.cyl(f"hatch_yoke_pin_{i}", (x, y), 0.41, z + 0.37, z + 0.75, "ram_alloy", 10))
    # Hinge knuckles share a pin at the high end. Separate toggles grip the two lower flanges.
    hinge_y = 2.94
    hinge_z = probe.top(cx, hinge_y) + 1.05
    out.append(
        BC.tube(
            "hatch_hinge_pin",
            (cx - 3.52, hinge_y, hinge_z),
            (cx + 3.52, hinge_y, hinge_z),
            0.26,
            "ram_alloy",
            12,
        )
    )
    for k, (a, b) in enumerate(((-3.20, -2.14), (-1.63, 1.63), (2.14, 3.20))):
        out.append(
            BC.tube(
                f"hatch_hinge_{k}",
                (cx + a, hinge_y, hinge_z),
                (cx + b, hinge_y, hinge_z),
                0.54,
                "horn_dark" if k == 1 else "ram_alloy",
                12,
            )
        )
    for i, side in enumerate((-1, 1)):
        y = -4.22
        outer, inner = cx + side * 5.56, cx + side * 4.22
        z0, z1 = probe.top(outer, y), probe.top(inner, y) + 1.4
        out.append(
            K.box(
                f"hatch_clamp_base_{i}",
                outer - 0.42,
                outer + 0.42,
                y - 0.67,
                y + 0.67,
                z0 - 0.26,
                z0 + 0.75,
                "ram_iron",
                0.10,
            )
        )
        out.append(
            BC.beam(f"hatch_toggle_{i}", (outer, y, z0 + 0.56), (inner, y, z1), 0.67, 0.44, "ram_alloy", 0.07)
        )


def hatch_buttresses(out, probe):
    # The two forward ribs widen into impact shoes at the foot of the cast wall.
    for i, angle in enumerate((-118.0, -65.0)):
        nx, ny = BC.unit(angle)
        centre = (-14.6 + 12.0 * nx, 3.0 + 12.0 * ny)

        def course(z, half, depth, width=1.0, inset=0.0):
            reach = probe.wall(centre, angle, z, reach=9.0)
            x, y = centre[0] + reach * nx, centre[1] + reach * ny
            profile = ((-1, -0.65), (1, -0.65), (1, 0.28), (0.52, depth), (-0.48, depth), (-1, 0.45))
            return [
                (x + nx * (r + inset) - ny * t * half * width, y + ny * (r + inset) + nx * t * half * width, z)
                for t, r in profile
            ]

        out.append(
            loft(
                f"prow_shoe_{i}",
                [
                    course(1.62, 1.38, 0.68),
                    course(2.18, 1.41, 1.19),
                    course(3.55, 1.35, 1.12),
                    course(4.62, 0.99, 0.78),
                ],
                "ram_alloy",
            )
        )
        ribs = (
            (3.83, 0.98, 0.90),
            (5.15, 0.97, 1.05),
            (8.85, 0.83, 0.96),
            (12.82, 0.76, 0.88),
            (14.79, 0.94, 1.04),
            (16.52, 0.78, 0.81),
            (17.12, 0.56, 0.41),
        )
        out.append(loft(f"prow_rib_{i}", [course(z, w, d) for z, w, d in ribs], "ram_iron"))
        facing = ((4.44, 0.93, 0.97),) + ribs[1:-1]
        out.append(loft(f"prow_wear_face_{i}", [course(z, w, d, 0.66, 0.16) for z, w, d in facing], "ram_edge"))


def service_intake(out, probe):
    """The hinged filter grille stands forward of the lower service wall, under its alloy rain hood."""
    cx = 20.48

    def wall_y(x, z):
        return -4.0 - probe.wall((x, -4.0), -90.0, z)

    def course(z, half, depth, return_depth):
        xx = [cx + t * half for t in (-1.0, -0.68, 0.0, 0.68, 1.0)]
        return [(x, wall_y(x, z) - depth, z) for x in xx] + [
            (x, wall_y(x, z) - return_depth, z) for x in reversed(xx)
        ]

    grille = (
        (3.85, 2.96, 0.46, -0.45),
        (4.39, 3.62, 0.70, -0.45),
        (9.97, 3.62, 0.70, -0.40),
        (10.91, 2.99, 0.48, -0.42),
    )
    bed = (
        (4.39, 2.79, 0.87, 0.42),
        (4.80, 3.15, 0.99, 0.42),
        (9.17, 3.15, 0.99, 0.42),
        (10.13, 2.62, 0.87, 0.42),
    )
    out.append(loft("filter_frame", [course(*r) for r in grille], "ram_alloy"))
    out.append(loft("filter_cavity", [course(*r) for r in bed], "ram_shadow"))
    for i, z in enumerate((5.15, 6.52, 7.89, 9.26)):
        width = 2.74 if i == 3 else 2.95
        out.append(
            loft(
                f"filter_vane_{i}",
                [course(z, width, 1.56, 1.23), course(z + 0.50, width, 1.04, 0.78)],
                "ram_iron",
            )
        )
    hood = (
        (10.39, 3.72, 1.45, -0.43),
        (10.84, 3.92, 1.79, -0.40),
        (11.57, 3.55, 1.43, -0.39),
        (12.50, 2.40, 0.46, -0.42),
    )
    out.append(loft("filter_hood", [course(*r) for r in hood], "ram_ivory"))


def gate_return(out, i, sx, side, front):
    cx, cy = sx + side * 1.35, front - 0.70
    # The actuator and its polished ram sit outboard of the training signal.
    out.append(
        K.box(
            f"actuator_heel_{i}",
            cx - 0.86,
            cx + 0.86,
            cy - 0.78,
            front + 0.27,
            1.18,
            3.78,
            "ram_iron",
            0.11,
            0.85,
        )
    )
    out.append(
        K.lathe(
            f"actuator_barrel_{i}",
            (cx, cy),
            [
                (0.51, 3.08),
                (0.80, 3.58),
                (0.80, 4.14),
                (0.62, 4.42),
                (0.62, 9.65),
                (0.78, 9.83),
                (0.78, 10.64),
                (0.52, 10.92),
            ],
            "horn_dark",
            12,
        )
    )
    out.append(K.cyl(f"actuator_gland_{i}", (cx, cy), 0.70, 10.55, 10.92, "ram_alloy", 12))
    out.append(K.cyl(f"actuator_rod_{i}", (cx, cy), 0.35, 10.83, 18.64, "ram_alloy", 12))
    out.append(
        K.box(
            f"actuator_clevis_{i}",
            cx - 0.68,
            cx + 0.68,
            cy - 0.63,
            front + 0.28,
            18.21,
            19.86,
            "ram_iron",
            0.12,
        )
    )
    out.append(
        BC.tube(f"actuator_pin_{i}", (cx, cy - 0.53, 19.03), (cx, cy - 0.88, 19.03), 0.41, "horn_rim", 10)
    )
    # A chamfered wear rail runs down the inner return into the depth of the passage.
    rx = 7.0 + side * 6.62
    out.append(
        BC.beam(f"guide_shoe_{i}", (rx, front + 0.03, 4.67), (rx, 14.2, 4.67), 0.78, 1.10, "ram_shadow", 0.11)
    )
    out.append(
        BC.beam(
            f"guide_rail_{i}",
            (rx - side * 0.34, front + 0.12, 4.76),
            (rx - side * 0.34, 14.1, 4.76),
            0.32,
            0.55,
            "ram_alloy",
            0.09,
        )
    )


def portal(out, glow, anchors):
    # The roof, both wall returns and their underside are a single open-bottom extrusion.
    # Its jambs stay parallel up to soldier shoulder height. The corners splay outwards above.
    x, front, back = 7.0, -6.5, 16.8
    interior = [(-6.8, 0.0), (-6.8, 20.25), (-4.2, 23.55), (4.2, 23.55), (6.8, 20.25), (6.8, 0.0)]

    def casing(tag, opening, outside, y0, y1, mat):
        profile = opening + list(reversed(outside))
        return loft(tag, [[(x + dx, y, z) for dx, z in profile] for y in (y0, y1)], mat)

    outer = [(-10.0, 0), (-9.8, 20.8), (-4.95, 25.55), (4.95, 25.55), (9.8, 20.8), (10.0, 0)]
    face = [(-8.35, 0), (-8.35, 20.42), (-4.6, 24.7), (4.6, 24.7), (8.35, 20.42), (8.35, 0)]
    trim = [(-7.23, 0), (-7.23, 20.38), (-4.4, 23.98), (4.4, 23.98), (7.23, 20.38), (7.23, 0)]
    out.append(casing("gate_casting", interior, outer, front + 1.0, back, "ram_shadow"))
    out.append(casing("gate_face", interior, outer, front, front + 1.05, "ram_iron"))
    out.append(casing("gate_face_bevel", trim, face, front - 0.38, front + 0.05, "hk_shell"))
    out.append(casing("gate_lip", interior, trim, front - 0.48, front + 0.1, "rib"))
    for i, y in enumerate((front + 4.3, front + 11.6)):
        inner_rib = [(-6.5, 0), (-6.5, 20.2), (-4.05, 23.15), (4.05, 23.15), (6.5, 20.2), (6.5, 0)]
        out.append(casing(f"gate_rib_{i}", inner_rib, trim, y, y + 0.56, "hk_shell"))
    for i, side in enumerate((-1, 1)):
        sx = x + side * 7.72
        out.append(
            K.box(
                f"gate_boot_{i}",
                sx - 1.1,
                sx + 1.1,
                front - 0.75,
                front + 2.2,
                0.0,
                3.8,
                "ram_iron",
                0.12,
                0.86,
            )
        )
        out.append(
            K.box(
                f"signal_case_{i}",
                sx - 0.69,
                sx + 0.69,
                front - 0.81,
                front - 0.22,
                12.35,
                15.4,
                "ram_shadow",
                0.11,
            )
        )
        out.append(
            K.box(
                f"signal_lens_{i}",
                sx - 0.38,
                sx + 0.38,
                front - 0.92,
                front - 0.79,
                12.86,
                14.91,
                "hk_redglass",
                0.05,
            )
        )
        gate_return(out, i, sx, side, front)
        anchors.append((f"fx_work_{i}", (sx, front - 1.0, 13.9), 0.7))

    # Shutter packs disappear into the return walls; the black aisle recedes behind them.
    out.append(K.box("gate_back", x - 7.5, x + 7.5, back, back + 0.9, 0, 23.6, "ram_shadow"))
    for side in (-1, 1):
        sx = x + side * 4.85
        out.append(
            K.box(
                f"gate_shutter_{side}", sx - 1.7, sx + 1.7, back - 0.55, back + 0.1, 0.1, 20.0, "hk_shell", 0.10
            )
        )
        for i in range(5):
            z = 2.4 + i * 3.4
            out.append(
                K.box(
                    f"gate_shutter_fold_{side}_{i}",
                    sx - 1.67,
                    sx + 1.67,
                    back - 0.68,
                    back - 0.5,
                    z,
                    z + 0.27,
                    "ram_iron",
                )
            )
    # Keep the fixed lamp's glass independent of the baked armor, including in the low-detail mesh.
    import heavy_factory_kit as HF

    if DAMAGED:
        # The lamp is broken: half of its glass is left, dark, in the bent housing; its effect point stays (tiny),
        # the bared wires spark now and then.
        out.append(K.box("gate_lamp_case", x - 2.95, x + 2.95, front - 0.50, front + 0.35, 23.74, 24.30, "ram_shadow"))
        out.append(K.box("gate_lamp_shard", x - 2.85, x - 0.60, front - 0.57, front - 0.45, 23.81, 24.23, "hk_broken"))
        out.append(BC.beam("gate_lamp_wire", (x + 0.9, front - 0.52, 23.9), (x + 1.7, front - 0.95, 22.7), 0.12, 0.12, "cable"))
        anchors.append(("fx_light_0", (x, front - 0.66, 23.94), 0.05))
        anchors.append(("fx_spark_0", (x + 1.3, front - 0.80, 23.5), 0.8))
        return
    lamp = K.box("glow_gate_lamp", x - 2.85, x + 2.85, front - 0.57, front + 0.35, 23.81, 24.23, "lamp")
    lamp.data.materials.clear()
    lamp.data.materials.append(HF.glow_material("GLOW_gate", (1.0, 0.57, 0.22), 1.35))
    glow.append(lamp)
    anchors.append(("fx_light_0", (x, front - 0.66, 23.94), 0.82))


def braziers(out, glow, anchors):
    """Two iron fire bowls on stone pads in front of the gate's jambs: a forged bowl with a rolled lip on three
    splayed legs, a bed of embers (not baked: it glows by itself) under dark coals. Effect points fx_brazier_K at the
    bowls' mouths (flame and smoke; size 1)."""
    import heavy_factory_kit as HF

    hot = HF.glow_material("GLOW_ember", (1.0, 0.36, 0.07), 1.6)
    dim = HF.glow_material("GLOW_ember_dk", (0.62, 0.11, 0.03), 1.0)
    for i, c in enumerate(BRAZIERS):
        x, y = c
        out.append(K.box(f"brazier_pad_{i}", x - 2.15, x + 2.15, y - 2.15, y + 2.15, 0.0, 0.6, "hk_pad", 0.0, 0.86))
        for k in range(3):
            a = 90.0 + 120.0 * k + 60.0 * i
            out.append(BC.beam(f"brazier_leg_{i}_{k}", BC.polar(c, 1.85, a, 0.55), BC.polar(c, 0.95, a, 4.25), 0.4, 0.4, "ram_shadow"))
            sx, sy = BC.polar(c, 2.0, a)
            out.append(K.box(f"brazier_shoe_{i}_{k}", sx - 0.36, sx + 0.36, sy - 0.36, sy + 0.36, 0.55, 0.85, "ram_iron"))
        out.append(K.lathe_loop(f"brazier_tie_{i}", c, [(1.2, 2.25), (1.5, 2.25), (1.5, 2.55), (1.2, 2.55)], "ram_shadow", 12))
        # the bowl: up its outside to the rolled lip, down its inside to the bottom
        out.append(K.lathe(f"brazier_bowl_{i}", c, [(0.45, 3.75), (1.35, 3.88), (2.08, 4.55), (2.42, 5.55), (2.47, 6.25), (2.70, 6.42),
                                                    (2.70, 6.68), (2.36, 6.70), (2.16, 6.22), (1.92, 5.45), (1.30, 4.85), (0.05, 4.72)],
                           "hk_brazier", 18))
        out.append(K.lathe_loop(f"brazier_band_{i}", c, [(2.28, 4.95), (2.40, 4.95), (2.47, 5.3), (2.35, 5.3)], "ram_edge", 18))
        # the embers: a dull red rim, a bright bed; dark coals on it leave the glow between them
        embers = (K.lathe_loop(f"glow_ember_rim_{i}", c, [(2.10, 5.60), (2.10, 5.72), (1.72, 5.90), (1.30, 5.98), (1.30, 5.60)], "lamp", 12),
                  K.lathe(f"glow_ember_bed_{i}", c, [(1.36, 5.90), (1.0, 6.08), (0.5, 6.16), (0.05, 6.18)], "lamp", 12))
        for e, m in zip(embers, (dim, hot)):
            e.data.materials.clear()
            e.data.materials.append(m)
            glow.append(e)
        for k, (r, a, s, h) in enumerate(((1.45, 20.0, 0.52, 0.42), (1.30, 95.0, 0.44, 0.50), (1.52, 160.0, 0.50, 0.36), (1.25, 235.0, 0.56, 0.46),
                                           (1.50, 300.0, 0.42, 0.40), (0.42, 140.0, 0.40, 0.40), (0.60, 330.0, 0.36, 0.34))):
            q = BC.polar(c, r, a + 40.0 * i)
            z = 5.86 + 0.22 * (1.0 - r / 1.6)
            out.append(BC.obox(f"brazier_coal_{i}_{k}", q, a * 1.7 + 25.0 * k, s, s * 0.72, z - 0.1, z + h, "hk_coal", 0.0, 0.62))
        anchors.append((f"{BRAZIER_FX}_{i}", (x, y, 6.6), 1.0))


def searchlight(out, moving, anchors, probe):
    """A searchlight on the service hall's ridge. The mount and its post stand still; the head - a turntable, a
    yoke and the lamp's drum with a hooded lens - is the node searchlight_0, built about the swivel axis (its local
    +Z; the glb's local +Y), the lamp looking along its local +X, dipped by SEARCHLIGHT["tilt"]. Its rest pose is
    turned by SEARCHLIGHT["yaw"] about that axis. fx_beam_0 (a child of the node) sits on the lens and looks along
    the beam."""
    x, y = SEARCHLIGHT["at"]
    around = [probe.top(x + 1.5 * math.cos(a), y + 1.5 * math.sin(a)) for a in [i * math.pi / 4 for i in range(8)]]
    z = probe.top(x, y)
    out.append(K.cyl("searchlight_mount", (x, y), 1.7, min(around) - 0.25, z + 0.5, "ram_shadow", 14, 1.45))
    out.append(K.cyl("searchlight_post", (x, y), 0.6, z + 0.45, z + 1.75, "ram_iron", 10))
    out.append(K.cyl("searchlight_bearing", (x, y), 0.95, z + 1.6, z + 1.95, "ram_alloy", 12))
    origin = (x, y, z + 1.95)
    tilt = math.radians(SEARCHLIGHT["tilt"])
    ax = Vector((math.cos(tilt), 0.0, math.sin(tilt)))
    pivot = Vector((0.0, 0.0, 2.0))
    back, front = pivot - ax * 1.3, pivot + ax * 1.35
    parts = [K.cyl("sl_turntable", (0.0, 0.0), 1.0, 0.0, 0.32, "ram_iron", 12),
             K.box("sl_yoke_foot", -0.36, 0.36, -1.62, 1.62, 0.28, 0.56, "ram_iron")]
    for s in (-1, 1):
        parts.append(K.box(f"sl_yoke_arm_{s}", -0.3, 0.3, s * 1.46 - 0.17, s * 1.46 + 0.17, 0.5, 2.4, "ram_iron"))
        parts.append(BC.tube(f"sl_trunnion_{s}", tuple(pivot + Vector((0.0, s * 1.2, 0.0))), tuple(pivot + Vector((0.0, s * 1.75, 0.0))), 0.3, "ram_alloy", 8))
    parts.append(BC.tube("sl_drum", tuple(back), tuple(front), 1.2, "ram_shadow", 16))
    parts.append(BC.tube("sl_cap", tuple(back - ax * 0.5), tuple(back), 0.7, "ram_iron", 16, 1.2))
    parts.append(HS.revolve("sl_hood", front - ax * 0.12, ax, [(1.10, 0.0), (1.36, 0.0), (1.42, 0.62), (1.14, 0.62)], "ram_alloy", 16))
    parts.append(BC.tube("sl_lens", tuple(front - ax * 0.05), tuple(front + ax * 0.2), 1.12, "hk_lens", 16))
    for k, a in enumerate((0.0, 90.0)):                    # the guard's two bars across the lens
        d = Vector((0.0, math.cos(math.radians(a)), math.sin(math.radians(a))))
        d = (d - ax * d.dot(ax)).normalized()
        parts.append(BC.beam(f"sl_guard_{k}", tuple(front + ax * 0.5 - d * 1.2), tuple(front + ax * 0.5 + d * 1.2), 0.12, 0.12, "ram_iron"))
    KEEP(parts, "searchlight_0", origin)
    moving.append((parts, "searchlight_0", origin, (0.0, 0.0, 1.0), {"yaw": SEARCHLIGHT["yaw"]}))
    turn = Matrix.Rotation(math.radians(SEARCHLIGHT["yaw"]), 3, "Z")
    lens = Vector(origin) + turn @ (front + ax * 0.25)
    anchors.append(("fx_beam_0", tuple(lens), 1.0, "searchlight_0"))
    AIM["fx_beam_0"] = tuple(turn @ ax)


def wreck(out, anchors):
    """The damaged model's hall: the wall plate of bay TORN_BAY of the troop hall is torn off - the dark casting
    shows with three cables across the gap -, the plate lies bent at the wall's foot among rubble; the cables spark
    (fx_spark_1). (The broken gate lamp: portal().)"""
    gone = [o for o in out if o.name in (f"troop_hall_flute_{TORN_BAY}", f"troop_hall_rub_rail_{TORN_BAY}", f"troop_hall_rub_insert_{TORN_BAY}")]
    if not gone:
        raise SystemExit(f"wreck: no wall plate of bay {TORN_BAY}")
    plate = next(o for o in gone if "flute" in o.name)
    vs = [v.co.copy() for v in plate.data.vertices]
    c = sum(vs, Vector()) / len(vs)
    for o in gone:
        out.remove(o)
        bpy.data.objects.remove(o)
    n = Vector((c.x + 14.6, c.y - 3.0, 0.0)).normalized()     # out of the hall, across the gap
    t = Vector((-n.y, n.x, 0.0))
    for k, (dz, sag) in enumerate(((2.6, 0.5), (0.2, 0.9), (-2.4, 0.4))):
        a, b, m = c + t * 2.3 + Vector((0, 0, dz)), c - t * 2.3 + Vector((0, 0, dz + 0.6)), c - n * 0.25 + Vector((0, 0, dz - sag))
        out.extend(K.pipe(f"torn_cable_{k}", [tuple(a - n * 0.35), tuple(m), tuple(b - n * 0.35)], 0.17, "cable", 6))
    foot = Vector((c.x, c.y, 0.0)) + n * 3.6
    bm = bmesh.new()                                         # the plate on the ground: bent along its middle
    K.rings_solid(bm, [[tuple(foot + t * (s * 2.2) + n * u + Vector((0, 0, z))) for (u, z) in ((-1.9, 0.12), (0.2, 1.25), (2.3, 0.2), (2.3, 0.05), (0.2, 1.05), (-1.9, 0.0))]
                       for s in (-1.0, 1.0)])
    out.append(K.new_obj("torn_plate", bm, "ram_iron"))
    for k, (du, dv, s, mt) in enumerate(((1.4, 2.9, 0.75, "ram_shadow"), (-0.6, -3.0, 0.6, "ram_iron"), (2.9, -1.4, 0.5, "hk_shell"), (0.2, 3.9, 0.42, "ram_shadow"))):
        q = foot + n * du + t * dv
        out.append(BC.obox(f"torn_rubble_{k}", (q.x, q.y), 31.0 * k + 12.0, s, s * 0.7, 0.0, s * 0.8, mt, 0.0, 0.7))
    anchors.append(("fx_spark_1", tuple(c - n * 0.2 + Vector((0, 0, 0.4))), 0.8))


def slim(objs, width=0.2):
    """Leave out what nobody sees: bevels narrower than `width` px (a fifth of a screen pixel at the game's 1x; the
    bake rounds every edge in the normal map) and faces lying on the ground. -> the triangles saved."""
    deps = bpy.context.evaluated_depsgraph_get()

    def tris(o):
        return sum(len(p.vertices) - 2 for p in o.evaluated_get(deps).data.polygons)
    before = sum(tris(o) for o in objs)
    for o in objs:
        for m in list(o.modifiers):
            if m.type == "BEVEL" and m.width <= width:
                o.modifiers.remove(m)
        bm = bmesh.new()
        bm.from_mesh(o.data)
        down = [f for f in bm.faces if all(v.co.z < 0.02 for v in f.verts) and f.normal.z < -0.9]
        if down:
            bmesh.ops.delete(bm, geom=down, context="FACES")
            bm.to_mesh(o.data)
        bm.free()
    bpy.context.view_layer.update()
    deps = bpy.context.evaluated_depsgraph_get()
    return before - sum(tris(o) for o in objs)


def neck_support(out):
    def oval(cx, cy, rx, ry, z):
        return [
            (cx + rx * math.cos(i * math.tau / 24), cy + ry * math.sin(i * math.tau / 24), z) for i in range(24)
        ]

    # Two spreading feet under the collar project from the west shoulder and gate casting.
    out.append(
        loft(
            "neck_haunch",
            [
                oval(-7.3, 15.2, 8.0, 14.4, 2.4),
                oval(-7.6, 15, 8.4, 16.3, 11.0),
                oval(-7.5, 15, 8.9, 14.6, 17.4),
                oval(-6, 15, 8.3, 12.8, 21.5),
                oval(-3.5, 15.4, 8.3, 10.4, 24.5),
            ],
            "ram_iron",
        )
    )
    out.append(
        loft(
            "neck_saddle",
            [
                oval(-3.8, 15.7, 9.0, 11.1, 23.70),
                oval(-3.5, 15.8, 9.2, 11.1, 24.2),
                oval(-3.3, 15.9, 8.5, 10.5, 25.25),
            ],
            "hk_shell",
        )
    )
    for i, y in enumerate((5.5, 11.6, 18.1, 24.7)):
        # Cast ribs climb out of the west roof and tuck beneath the neck armor.
        z = 17.65 if i in (0, 3) else 18.50
        pts = [(-19.1, y + 0.7, z), (-14.4, y + 1.2, 22.35), (-10.9, y + 1.3, 24.6), (-8.0, y + 1.3, 25.15)]
        rings = []
        for x, yy, zz in pts:
            rings.append(
                [
                    (x, yy - 1.0, zz - 0.8),
                    (x, yy - 0.85, zz + 0.2),
                    (x, yy - 0.52, zz + 0.55),
                    (x, yy + 0.58, zz + 0.55),
                    (x, yy + 0.86, zz + 0.18),
                    (x, yy + 1.0, zz - 0.8),
                ]
            )
        out.append(loft(f"neck_spreader_{i}", rings, "hk_shell"))


def rear_shop(out, anchors):
    # The central bay steps back between two projecting jambs. Its roof drains
    # to the lower rear edge; three raised seams follow the fall.
    outline = [
        (-12.2, 17.4),
        (15.8, 17.4),
        (15.8, 32.2),
        (9.5, 39.4),
        (5.0, 39.4),
        (5.0, 37.9),
        (-3.4, 37.9),
        (-3.4, 39.4),
        (-5.9, 39.4),
        (-12.2, 33.3),
    ]

    def roof(y):
        return 15.65 + (39.4 - y) * 0.39

    out.append(
        loft("workshop", [[(x, y, 0.0) for x, y in outline], [(x, y, roof(y)) for x, y in outline]], "hk_shell")
    )
    cap = outline[:4] + outline[8:]
    out.append(
        loft(
            "workshop_roof",
            [[(x, y, roof(y) - 0.07) for x, y in cap], [(x, y, roof(y) + 0.43) for x, y in cap]],
            "ram_iron",
        )
    )
    for i, (rear_x, front_x) in enumerate(((-5.4, -7.0), (1.2, -2.5), (7.9, 5.6))):
        out.append(
            BC.beam(
                f"shop_roof_seam_{i}",
                (rear_x, 39.1, roof(39.1) + 0.5),
                (front_x, 19.5, roof(19.5) + 0.5),
                0.34,
                0.24,
                "hk_shell",
            )
        )
    for i, x in enumerate((-4.55, 6.15)):

        def pier(width, yf, z):
            return [
                (x - width, 37.9, z),
                (x + width, 37.9, z),
                (x + width, yf - 0.4, z),
                (x + width - 0.25, yf, z),
                (x - width + 0.25, yf, z),
                (x - width, yf - 0.4, z),
            ]

        out.append(
            loft(
                f"shop_pier_{i}",
                [
                    pier(1.02, 41.4, 0.0),
                    pier(1.02, 41.4, 1.3),
                    pier(0.75, 40.5, 4.0),
                    pier(0.68, 40.3, 11.8),
                    pier(1.05, 40.6, 13.3),
                    pier(1.05, 40.6, 15.4),
                ],
                "ram_iron",
                0.07,
            )
        )
    lp = BC.door(out, "service_door", (0.8, 37.9), 90.0, 0.1, 4.8, 10.15)
    anchors.append(("fx_light_1", lp, 0.48))
    out.append(K.box("shop_lintel", -5.15, 6.85, 37.8, 40.15, 11.7, 12.65, "ram_iron", 0.15))
    out.append(K.box("shop_intake_well", -3.25, 4.85, 37.72, 38.2, 12.45, 15.45, "ram_shadow"))
    for i, z in enumerate((12.89, 13.78, 14.67)):
        out.append(K.box(f"shop_intake_blade_{i}", -3.04, 4.64, 38.1, 38.74, z, z + 0.32, "hk_shell", 0.08))
    out.append(K.box("shop_cornice", -5.4, 7.0, 38.9, 40.5, 15.08, 15.67, "rib", 0.11))


def hall(main, moving, anchors):
    out = []
    hall_wing(
        out,
        "troop_hall",
        -14.6,
        3.0,
        26.3,
        14.0,
        15.8,
        15.4,
        18.6,
        {3, 4, 15, 21},
        (1, 2, 20, 21),
        inward=4.2,
        rise=5.1,
    )
    hall_wing(
        out, "service_hall", 20.5, 5.2, 27.1, 8.95, 13.1, 11.0, 14.8, {4, 9, 15}, (6, 7), inward=-1.9, rise=3.0
    )
    shell = HC.Probe(out)
    inspection_hatch(out, shell)
    hatch_buttresses(out, shell)
    service_intake(out, shell)
    glow = []                                              # what glows by itself (never baked): one still node
    portal(out, glow, anchors)
    neck_support(out)
    rear_shop(out, anchors)
    braziers(out, glow, anchors)
    searchlight(out, moving, anchors, shell)
    moving.append((glow, "glow", (0.0, 0.0, 0.0), None))

    # The circular mounting is bedded into the convex service roof.
    mount = (21.9, 5.1)
    out.append(K.cyl("fan_casting", mount, 4.49, 15.32, 17.61, "ram_iron", 20, 4.1))
    HC.fan(
        out,
        moving,
        anchors,
        "supply_fan",
        mount,
        17.58,
        "fan_0",
        0,
        KEEP,
        r=3.25,
        n=5,
        blade="hk_plate",
        tip_mat="hk_brass",
        guard="h_strap",
        cowl="hk_shell",
    )
    # The flat chord at each blade tip sweeps a slightly larger radius than its
    # centreline. Give the tips clearance at the flat sides of the cowl.
    fan_parts, _, _, _ = moving[-1]
    for part in fan_parts:
        for v in part.data.vertices:
            radius = math.hypot(v.co.x, v.co.y)
            if radius > 3.30:
                v.co.x *= 3.30 / radius
                v.co.y *= 3.30 / radius
    if DAMAGED:
        wreck(out, anchors)
    BC.log(f"hall: slim() left out {slim(out)} triangles (bevels under 0.2 px, faces on the ground)")
    main.extend(KEEP(out, "infantry hall"))
