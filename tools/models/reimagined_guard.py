"""An original Imperial Guard vehicle for OpenD2K.

Generate one articulated GLB and a shared-atlas LOD. Coordinates are model
pixels, +Y forward. The two-piece gun is mounted in a yawing armoured cradle.
"""
import argparse
import math
from pathlib import Path
import sys

import bpy

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
import reimagined_insignia as insignia  # noqa: E402
import reimagined_tracked as fleet  # noqa: E402
from reimagined_industrial import Kit, bilateral, export, inset, plane, rect  # noqa: E402

KEY = "IMPERIAL_GUARD_TANK"
FINISH = {
    **fleet.FINISH,
    "glaze": ("ddcbab", .49, .15, "paint"),
    "ceramic": ("cabda7", .54, .14, "paint"),
    "pale": ("b2a28b", .61, .22, "paint"),
    "obsidian": ("383340", .50, .48, "steel"),
    "electrum": ("e7bd72", .35, .59, "steel"),
    "amber": ("f79d2a", .25, .16, "glass", .62),
    "white": ("f7f7db", .27, .16, "glass", .85),
}


def flank(b):
    # A segmented skirt below a continuous top plate. The arches expose the
    # drive sprocket and idler so that both remain readable in motion.
    skirt = [(-12.72, 4.52), (-10.40, 5.32), (-8.32, 4.07), (-7.16, 1.53),
             (6.48, 1.53), (7.94, 4.28), (10.13, 5.22), (12.07, 4.29),
             (11.52, 5.91), (9.22, 6.72), (-9.20, 6.72), (-12.57, 5.94)]
    b.plate("iron", skirt, 9.10, 9.89, "x", .074)
    armour = [
        [(-9.65, 5.45), (-7.24, 2.19), (-4.46, 2.19), (-3.38, 6.03), (-8.99, 6.03)],
        [(-4.33, 2.19), (1.38, 2.19), (2.54, 6.03), (-3.22, 6.03)],
        [(1.56, 2.19), (6.98, 2.19), (9.07, 5.58), (8.59, 6.03), (2.68, 6.03)],
    ]
    for i, face in enumerate(armour):
        b.loft(["obsidian", ("pale", "enamel", "ceramic")[i]],
               [plane(face, 9.77, 'x'), plane(face, 10.11, 'x'), plane(inset(face, .28), 10.53, 'x')])
    for y in (-7.73, -4.18, -2.72, 1.66, 3.28, 7.59):
        fleet.knuckle(b, (y, 5.21), 10.55, .177, colour="bronze")
    b.box("burnt", 9.73, 10.24, -6.73, 6.38, 1.67, 2.03, .065)
    b.box("brass", 10.47, 10.56, -3.2, 1.34, 3.35, 3.60)
    # Recessed ventilation louvers over the brakes. On the other end a
    # triangular inspection cover picks up the rake of the armour.
    for j in range(3):
        y = -6.73 + j * .68
        b.plate("obsidian", [(y, 3.04), (y+.32, 3.04), (y+.72, 4.68),
                              (y+.40, 4.68)], 10.46, 10.569, "x")
        b.rod("bronze", (10.566, y+.39, 3.16), (10.566, y+.75, 4.72), .065, n=5)
    fleet.badge(b, [(3.12, 2.92), (6.28, 2.92), (7.21, 4.72), (3.61, 4.72)],
                "dust", 10.46, 10.59, "x")
    for y in (3.87, 5.94):
        b.box("bronze", 10.56, 10.69, y-.21, y+.21, 4.38, 4.84)
    b.box("graphite", 10.56, 10.67, 4.64, 5.63, 3.29, 3.64)
    b.box("steel", 10.63, 10.73, 4.78, 5.51, 3.45, 3.64)
    # The outer guard track bends in towards the nose. A bright lower rail
    # carries around the front of the hull and continues under the lamps.
    side = [(5.22, -11.88), (9.15, -12.43), (10.22, -11.2),
            (10.39, 3.63), (9.73, 10.31), (8.73, 11.78), (5.35, 11.78)]
    b.loft(["graphite", "brass", "steel", "ceramic"],
           [plane(side, 5.33), plane(side, 5.84), plane(side, 6.16),
            plane(inset(side, .17), 6.26), plane(inset(side, .61), 7.19)], .052)
    front = [(5.46, 6.61), (9.94, 5.19), (9.66, 10.58), (8.55, 12.02), (5.59, 12.02)]
    b.loft(["iron", "glaze"], [plane(front, 6.07), plane(inset(front, .12), 6.86),
                               plane(inset(front, .51), 7.68)], .063)
    b.plate("enamel", [(6.01, 7.16), (9.20, 6.17), (9.01, 8.75), (6.08, 9.72)], 7.61, 7.706)
    b.plate("electrum", [(6.08, 9.67), (9.01, 8.71), (8.97, 8.93), (6.09, 9.89)], 7.66, 7.74)
    b.box("gasket", 6.00, 8.62, 11.71, 12.10, 5.32, 6.34, .104, .16)
    for x, r in ((6.67, .39), (7.48, .301), (8.11, .16)):
        b.disc("brass", (x, 5.83), r, 12.0, 12.23, 'y', 12, .068)
        b.disc("white" if x < 8 else "amber", (x, 5.83), r * .70, 12.20, 12.25, 'y', 10)
    # Paired stowage bins, a walkable step and a recessed heat exchanger.
    for y in (-4.34, -.22):
        b.box("obsidian", 6.12, 9.57, y, y + 3.94, 6.97, 7.29, .071, .14)
        b.box("sand", 6.30, 9.38, y+.13, y+3.81, 7.09, 7.49, .082, .19)
        for x in (8.02, 8.44):
            b.box("flint", x, x+.12, y+.55, y+3.46, 7.43, 7.53)
        b.box("brass", 9.04, 9.53, y+1.46, y+2.35, 7.12, 7.52, .038)
    b.box("graphite", 6.09, 9.66, -10.87, -4.55, 6.67, 7.33, .061, .31)
    for j in range(10):
        y = -10.43 + j * .543
        b.plate("flint", [(y, 7.27), (y+.32, 7.27), (y+.51, 7.51), (y+.35, 7.57)],
                6.38, 9.32, "x")
    b.rod("bronze", (7.87, -10.71, 7.56), (7.87, -4.67, 7.56), .091)
    b.box("iron", 6.19, 9.04, -12.63, -11.83, 4.74, 6.33, .107, .24)
    b.box("tail", 6.57, 8.84, -12.69, -12.58, 5.57, 6.00, .043)
    # Twin exhaust tips, canted outboard, under the armour.
    b.lathe(["iron", "steel", "bronze", "gasket"], (4.11, 5.01),
            [(-10.62, .83), (-11.76, .99), (-12.22, .86), (-12.24, .69), (-11.77, .57)], "y", 12)


def chassis(kit, b):
    fleet.running_gear(kit, b, True)
    b.loft(["gasket", "iron", "shade", "sand"],
           [plane(rect(-4.73, 4.73, -10.07, 10.21, 1.31), 1.13),
            plane(rect(-5.83, 5.83, -11.11, 11.54, 1.12), 3.17),
            plane(rect(-6.19, 6.19, -11.09, 11.92, 1.33), 4.73),
            plane(rect(-6.05, 6.05, -10.94, 7.15, 1.12), 6.87),
            plane(rect(-5.54, 5.54, -10.33, 5.91, .90), 7.14)], .079)
    b.box("shade", -5.73, 5.73, -11.25, -8.13, 2.14, 6.43, .14, .44)
    fleet.badge(b, rect(-3.65, 3.65, -10.44, -6.03, .46), "iron", 6.94, 7.21)
    for i in range(8):
        y = -9.93 + .48*i
        b.rod("steel", (-3.17, y, 7.25), (3.17, y, 7.25), .118, n=6)
    for s in (-1, 1):
        with b.pose(mirror=s):
            flank(b)
            fleet.rail(b, 4.54, -9.66, -7.24, 7.11, .49)
            # The rear towing bridle slackens towards the central hook.
            b.box("iron", 1.77, 2.78, -11.59, -10.90, 2.40, 3.60, .12)
            b.rod("nickel", (2.24, -11.39, 3.12), (1.36, -11.64, 2.56), .136)
            b.rod("steel", (1.40, -11.64, 2.58), (-.03, -11.65, 2.31), .135)
            b.rod("brass", (2.27, -11.74, 3.09), (2.27, -11.25, 3.09), .249, n=10)
            # Deep fore glacis like a folded shield, with a second skin below.
            panel = [(.065, 6.05), (5.81, 6.05), (5.48, 10.74), (1.24, 12.44), (.065, 12.51)]
            top = lambda x, y: 7.635 - max(y - 6, 0) * .417
            b.plate("ceramic", panel, lambda x, y: top(x, y) - .72, top, bevel=.085)
            b.plate("brass", [(.079, 11.73), (5.56, 10.01), (5.52, 10.47), (1.01, 12.26), (.079, 12.26)],
                    lambda x, y: top(x, y) - .06, lambda x, y: top(x, y) + .08)
            b.box("iron", 2.68, 4.22, 11.61, 12.12, 3.08, 4.10, .135, .12)
            b.rod("steel", (3.42, 11.93, 3.54), (3.42, 12.47, 3.03), .221)
            b.rod("brass", (2.91, 12.49, 3.04), (3.97, 12.49, 3.04), .136)
            b.plate("obsidian", [(1.74, 8.04), (4.72, 8.04), (4.13, 9.15), (1.74, 9.15)],
                    lambda x, y: top(x, y) - .11, lambda x, y: top(x, y) + .33)
            b.box("optic", 1.82, 4.09, 9.03, 9.27, 6.32, 6.60)
            b.box("ice", 1.98, 3.83, 9.23, 9.29, 6.42, 6.50)
            b.box("flint", 2.04, 4.20, 7.96, 8.36, 6.77, 7.24, .043)
            b.rod("bronze", (4.72, 10.36, 5.90), (5.16, 8.12, 6.84), .085)
    b.box("iron", -2.57, 2.57, -11.37, -11.12, 4.12, 5.86, .068, .27)
    for i in range(4):
        z = 4.27 + i * .394
        b.rod("flint", (-2.32, -11.44, z), (2.32, -11.44, z), .104, n=6)
    b.lathe(["obsidian", "steel", "brass", "gasket"], (0, 0), [(6.76, 5.78), (7.35, 5.79),
            (7.68, 5.59), (7.84, 5.36), (8.03, 5.23)], n=24)


def cheeks(t):
    # The outer turret shells step over the breech. There is a black groove
    # beneath each brow where the rangefinder glass sits out of the sun.
    cap = [(2.31, -5.13), (4.38, -5.85), (6.34, -4.37), (7.36, -1.96),
           (7.48, .65), (6.96, 2.92), (5.64, 4.93), (3.86, 6.37), (2.31, 5.34)]
    crown = [(2.72, -3.72), (4.01, -4.29), (5.28, -3.10), (6.16, -1.41),
             (6.24, .38), (5.86, 1.99), (4.83, 3.74), (3.67, 4.69), (2.60, 4.11)]
    t.loft(["obsidian", "brass", "ceramic"], [plane(inset(cap, .68), 8.19),
           plane(cap, 9.42), plane(cap, 9.86), plane(inset(cap, .24), 10.96)], .093)
    t.loft(["iron", "glaze"], [plane(inset(cap, .23), 10.94), plane(inset(cap, .13), 11.34),
           plane(crown, 12.86)], .094, 2)
    # Deep-coloured arced band over the centre of each cheek.
    t.plate("enamel", [(5.20, -3.12), (6.17, -1.51), (6.24, .38), (5.86, 1.95),
                        (4.97, 1.67), (5.29, .21), (5.18, -1.11), (4.51, -2.91)], 12.80, 12.916)
    # Service fasteners and protected forward cameras.
    for y in (-2.67, 2.45):
        fleet.knuckle(t, (3.79, y), 12.89, .231, "z", "brass")
    with t.pose((4.34, 5.39, 10.68), rot=-.657):
        t.box("obsidian", -1.14, 1.14, -.67, .22, -.59, .52, .084, .18)
        t.box("bronze", -.95, .95, .15, .29, -.34, .27, .034, .13)
        t.box("optic", -.81, .81, .24, .33, -.24, .17, .032, .086)
        t.box("ice", -.67, .11, .33, .351, -.082, .041)
    # A passive sight on the sheltered flank beneath the crest.
    with t.pose((7.14, -.31, 10.23), rot=.041):
        t.plate("obsidian", [(-1.32, -.19), (.97, -.19), (1.25, .48), (-1.11, .48)],
                -.91, .39, "x", .047)
        t.box("brass", .23, .49, -.94, .94, -.05, .34)
        t.box("optic", .43, .52, -.80, .81, .02, .25)
    for i in range(3):
        y = -1.32 + .44*i
        t.plate("bronze", [(3.41, y), (4.71, y+.29), (4.71, y+.48), (3.41, y+.21)], 12.77, 12.92)
    # Short countermeasure cups grouped on a rear-facing rack.
    with t.pose((5.19, -4.31, 11.37), rot=.53):
        t.box("obsidian", -1.2, 1.05, -.60, .75, -.64, .31, .092)
        for j in range(3):
            x = -.77 + .71 * j
            with t.pose((x, -.52, .08), rot=.66, axis='X'):
                t.lathe(["iron", "bronze", "gasket"], (0, 0), [(-.29, .351), (.73, .345),
                       (.82, .312), (.82, .211)], n=10)


def crown(t):
    drum = bilateral([(3.7, -6.35), (5.82, -4.23), (5.86, 1.81), (3.5, 5.44), (1.25, 5.9)])
    t.loft(["graphite", "shade", "obsidian", "pale"],
           [plane(inset(drum, .65), 7.944), plane(drum, 8.82), plane(drum, 9.93),
            plane(inset(drum, .37), 11.83), plane(inset(drum, 1.1), 12.41)], .105)
    # A rear bustle, a recessed air intake and a viewer under the hatch rim.
    t.box("obsidian", -3.40, 3.40, -7.34, -4.08, 8.76, 11.60, .116, .42)
    for i in range(-5, 6):
        x = i * .51
        t.box("flint", x-.095, x+.095, -7.56, -7.3, 9.22, 11.10, .032)
    t.box("pale", -3.23, 3.23, -7.31, -3.71, 11.57, 12.23, .102, .42)
    t.box("brass", -2.94, 2.94, -7.19, -6.45, 12.22, 12.31, .035)
    for s in (-1, 1):
        with t.pose(mirror=s):
            cheeks(t)
            t.plate("iron", [(1.55, -5.97), (3.15, -5.84), (3.15, -3.82), (1.45, -3.17)], 11.73, 12.59, bevel=.062)
            fleet.rail(t, 2.44, -5.61, -4.12, 12.55, .46)
            t.box("iron", 1.45, 2.94, -7.46, -7.09, 11.48, 12.19, .035)
            t.rod("brass", (1.75, -7.52, 11.98), (2.72, -7.52, 11.98), .108)
    # A panoramic low hatch and radiused hinge. Its lens can be seen
    # between turret shoulders from the default camera.
    t.lathe(["obsidian", "optic", "brass", "ceramic"], (0, -4.08),
            [(12.13, 1.94), (12.68, 1.91), (13.19, 1.83), (13.3, 1.91), (13.65, 1.68)], n=16)
    t.disc("shade", (0, -4.08), 1.39, 13.62, 13.74, n=16)
    t.disc("pale", (0, -4.08), 1.24, 13.73, 13.85, n=16, bevel=.05)
    t.box("flint", -.94, .94, -5.62, -5.21, 13.64, 13.97, .057)
    t.rod("bronze", (-.66, -4.05, 13.90), (.66, -4.05, 13.90), .112)
    # One whip aerial, clear of the service hatch.
    t.disc("iron", (2.19, -6.06), .38, 12.17, 12.81, n=12, bevel=.08)
    t.rod("graphite", (2.19, -6.06, 12.75), (2.20, -6.60, 16.97), .084, .038)
    t.rod("electrum", (2.20, -6.57, 16.78), (2.20, -6.61, 17.07), .064)
    # Champlevé shield at the centre of the roof.
    face = bilateral([(1.79, -2.18), (2.98, -1.38), (2.92, 3.89), (1.82, 5.05), (.41, 5.39)])
    t.loft(["obsidian", "bronze", "electrum", "enamel"], [plane(face, 11.64),
           plane(face, 12.81), plane(inset(face, .38), 13.46),
           plane(inset(face, .51), 13.57), plane(inset(face, .57), 13.59)], .065)
    with t.pose((0, -.54, .52)):
        insignia.lion(t)


def gun(d):
    # A heavy expanding mantlet, an exposed recoil sleeve and a separate
    # vented muzzle brake. The entire assembly rides in the turret carriage.
    for side in (-1, 1):
        with d.pose(mirror=side):
            d.disc("brass", (4.58, 10.56), 1.71, 1.62, 2.56, "x", 16, .15)
    centre = (0, 10.56)
    d.lathe(["obsidian", "steel", "ceramic", "bronze", "graphite", "nickel", "gasket"], centre,
            [(3.06, 1.78), (5.34, 2.09), (5.93, 2.00), (6.96, 1.77),
             (7.34, 1.77), (7.54, 1.43), (8.69, 1.39), (8.84, 1.25)], "y", 16)
    d.lathe(["obsidian", "brass", "ceramic", "brass", "iron", "tarnish"], centre,
            [(8.38, 1.31), (8.85, 1.69), (9.31, 1.69), (12.45, 1.44), (12.66, 1.43),
             (12.87, 1.11), (14.47, 1.04)], "y", 16)
    for i in range(10):
        with d.pose((0, 0, centre[1]), rot=i * math.tau / 10, axis='Y'):
            d.rod("brass", (0, 9.37, 1.606), (0, 12.28, 1.375), .083)
    d.lathe(["obsidian", "iron", "steel", "brass", "obsidian", "black"], centre,
            [(14.29, 1.06), (14.67, 1.445), (16.56, 1.54), (17.02, 1.50),
             (17.20, 1.33), (17.20, .901), (15.82, .82)], 'y', 12, phase=math.pi / 12)
    for side in (-1, 1):
        with d.pose(mirror=side):
            for i in range(3):
                y = 14.93 + i * .54
                d.box("black", 1.31, 1.50, y-.13, y+.13, 10.19, 10.93, .051)


def design(brand=(.30, .047, .49, 1)):
    kit = Kit(KEY, FINISH, brand)
    chassis(kit, kit.part("body"))
    crown(kit.part("turret", (0, 0, 7.90)))
    gun(kit.part("barrel", (0, 4.58, 10.56), "turret"))
    kit.build()
    fleet.flash_pair(kit, "barrel", 0, (0, 17.20, 10.56), 0)
    kit.exposure = fleet.windwash
    return kit


def main(args):
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("--out", type=Path, required=True, help="directory for the GLBs")
    p.add_argument("--work", type=Path, required=True, help="temporary files and baked images")
    p.add_argument("--size", type=int, default=1536)
    p.add_argument("--samples", type=int, default=64)
    p.add_argument("--lod", type=float, default=.28)
    opt = p.parse_args(args)
    bpy.ops.wm.read_factory_settings(use_empty=True)
    kit = design()
    export(kit, opt.out, opt.work / KEY, size=opt.size, samples=opt.samples, lod=opt.lod)


if __name__ == "__main__":
    main(sys.argv[sys.argv.index("--") + 1:])
