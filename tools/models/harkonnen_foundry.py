"""Harkonnen Palace with a working launch annex.

Run twice from Blender with -- --out DIR --work WORK --lod .36 --tris,
using --damaged and its own work directory for the second bake. Keep the
variant node files for both the 3D reader and the Enhanced render.
"""
import math
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from palace_craft import BC, DAMAGED, K, Wall, breach, outcrop, run
from harkonnen_palace import KEY, P

PALETTE = {
    # The upper tubes get different alloys, also readable at strategy zoom.
    "cast": ((.265, .25, .258), .57, .64, "steel"),
    "iron": ((.224, .198, .177), .6, .58, "steel"),
    "rolled": ((.499, .471, .434), .61, .49, "steel"),
    "plate": ((.699, .64, .548), .59, .41, "steel"),
    "obsidian": ((.158, .146, .133), .24, .69, "dark"),
    "belt": ((.715, .441, .168), .64, .40, "steel"),
    "firebrick": ((.44, .208, .103), .1, .74, "paint"),
    "ember": ((.947, .351, .072), .04, .26, "glass"),
    "hot": ((.99, .642, .19), .04, .21, "glass"),
    "rocket": ((.38, .386, .399), .18, .49, "paint"),
    "fairing": ((.732, .728, .718), .14, .43, "paint"),
    "skirt": ((.318, .325, .338), .32, .54, "paint"),
}

EMIT = {"ember": (.71, .141, .041), "hot": (.99, .51, .09)}
BARREL = tuple(P[k] for k in ("pa", "pb", "pc", "pd"))
BLOCK = (-.5, -4.5)
# South-east annex. The model's companion marker is the handover from
# the twenty-one launch poses to the moving Death Hand unit.
SILO = (28., -47.7)
RIM = 21.25
HINGE = 10.36


def guard(w, i, start, end):
    """Cold hammered steel crown on a stack of three conducting rings."""
    x, y = P["bast"][i]
    if i == 1:
        x = 4.8  # Ease the east cheek away from the launch ring.
    p = (x, y)
    lit, ruined = i < 2, i == 1 and DAMAGED
    w.drum("buttress", x, y, [(12.93, 0), (12.93, 1.65), (12.35, 2.67),
                                 (11.32, 21.7), (10.68, 22.72), (10.68, 34.93)], "cast", 24)
    w.drum("shoe", x, y, [(13.2, 0), (13.2, .73), (12.7, 1.65)], "iron", 24)
    for k in range(start, end, 16):
        # Paired stone and dark steel strakes protect the foundations.
        a, b = K.polar(p, 12.66, k, 1.65), K.polar(p, 11.46, k, 20.37)
        w.add(K.beam("clamp", K.polar(p, 12.62, k, 1.7), K.polar(p, 12.48, k, 4.12), 1.89, 1.83, "iron"))
        if ruined and -118 < k < -53:
            w.add(K.beam("stub", a, K.polar(p, 12.35, k, 5.5 + (k % 7)), 1.41, 1.28, "shale"))
            continue
        w.add(K.beam("strake", a, b, 1.41, 1.28, "travertine" if lit else "rolled"))
        w.add(K.beam("lug", K.polar(p, 11.59, k, 18.1), K.polar(p, 11.47, k, 20.51), 1.33, 1.68, "bronze"))
    w.drum("collar", x, y, [(11.17, 20.), (12., 20.81), (12., 22.43), (11.4, 22.85)], "iron", 24)
    w.drum("embrasure", x, y, [(10.99, 22.36), (11.51, 22.69), (11.48, 24.9)], "obsidian", 24)
    for k in range(start, end, 32):
        w.add(K.arc("window", p, 11.41, 11.61, k - 8, k + 5, 23.1, 23.92,
                    "amber_glass" if not ruined else "night_glass", 3))
    # Ventilated base, with a cast boss on the lee side.
    for k in range(start, end, 48):
        w.add(K.arc("mortar", p, 11.84, 12.02, k, k + 13, 13.41, 14.22, "bronze", 3))
    for j in range(3):
        z, r = 24.34 + 3.28 * j, 13.02 - j * .31
        w.drum("brass", x, y, [(11.34, z), (r, z + .59), (r, z + 1.87),
                                (r - .7, z + 2.35), (10.31, z + 2.35)], "brass" if j == 2 else "belt", 24)
        w.add(K.lathe_loop("rub", p, [(r - .17, z + .85), (r + .14, z + .94),
                                      (r + .14, z + 1.22), (r - .17, z + 1.23)], "gilt", 24))
    w.drum("neck", x, y, [(11.46, 33.02), (11.53, 33.84), (10.64, 34.98)], "obsidian", 24)
    top = w.drum("guard", x, y, [(11., 34.5), (11., 35.64), (10.28, 36.88), (8.55, 37.99),
                                 (5.24, 38.86), (2.12, 39.21)], "cast", 24)
    w.drum("plug", x, y, [(2.63, 39.1), (2.85, 39.29), (2.54, 39.64)], "graphite", 12)
    w.drum("bolt", x, y, [(1.26, 39.58), (1.32, 39.8)], "bronze", 8)
    for k in range(0, 360, 60):
        if ruined and k in (240, 300):
            continue
        for a, b in zip(((2.55, 39.24), (8.55, 38.04)), ((8.55, 38.04), (10.31, 36.83))):
            w.add(K.tube("weld", K.polar(p, a[0], k, a[1]), K.polar(p, b[0], k, b[1]), .13, "graphite", 5))
    if ruined:
        K.hole(w.parts, [top], (x + .42, y - 5.46), 4.17, 38.34, 18, depth=2.86,
               panel=("iron", "bronze"), rib="rolled", cut_up=3.)


def gate(w, anchors):
    w.platform("landing", 0, -.84, 6.32, 3.28, .96, 0, .66, "cast", .11)
    w.relief("shadow", [(-4.4, .58), (4.4, .58), (4.4, 9.48), (3.44, 11.33),
                        (-3.44, 11.33), (-4.4, 9.48)], -1.06, 1., "obsidian")
    for s in (-1, 1):
        w.box("gate", s * 1.73, -1.17, 1.62, .18, .64, 9.15, "iron", .16)
        w.box("slot", s * .72, -1.42, .13, .11, 3.51, 6.37, "lamp_glass")
        w.box("pier", s * 4.62, -1.03, .76, 1.42, .64, 11.95, "rolled", .21)
        w.box("red", s * 4.62, -2.51, .66, .32, 5.24, 10.35, "HOUSE", .08, shade=.52)
        w.beam("gusset", (s * 4.68, -1.24, 9.13), (s * 4.68, -3.08, 12.57), .74, .94, "bronze")
    w.platform("lintel", 0., -1.3, 5.61, 2.09, .99, 11.47, 12.47, "iron", .17)
    w.box("hot", 0, -2.64, 2.18, .24, 10.97, 11.77, "hot")
    w.box("shroud", 0., 1.72, 4.78, .96, 12.12, 31.52, "obsidian", .23)
    for i in range(-2, 3):
        x = i * 1.8
        w.box("bar", x, .82, .58, .54, 13.21, 16.71, "rolled")
        w.box("slot", x, .35, .29, .16, 13.63, 16.31, "obsidian")
    w.box("header", 0., .83, 4.36, .86, 16.55, 17.76, "cast", .21)
    # Bronze horns over the lintel.
    w.platform("crest", 0., .84, 1.36, 1.03, .4, 21.02, 25.69, "belt", .17, -.23)
    for s in (-1, 1):
        w.beam("horn", (s, .12, 23.45), (s * 3.04, .12, 25.59), .92, .91, "brass")
        w.tube("tip", (s * 3., .12, 25.42), (s * 3.26, .12, 27.89), .61, "brass", 6, .06)
        w.box("spar", s * 4.57, .81, .34, .72, 17.2, 32.76, "bronze")
    anchors.append(("fx_light_0", w.xyz(0, -2.85, 10.83), .89))


def keep(main, moving, anchors):
    w = Wall(main, P["c"], -45.)
    # Deep fluted walls of the power house, stepped back into the buttresses.
    plinth = w.platform("plinth", 0, 0, 29.7, 29.65, 3.5, 0., 2.92, "iron", .26, .72)
    fortress = w.platform("fortress", 0., 0., 27.68, 27.64, 2.62, 1.43, 34.21, "cast", .23, 2.42)
    soffit = w.platform("soffit", 0., 0., 25.96, 26.02, 2.34, 32.07, 33.81, "obsidian", .16)
    deck = w.platform("deck", 0., 0., 25.61, 25.67, 2.46, 33.69, 34.52, "iron", .18)
    # Recess the east side around the annex, including the upper cornice.
    recess = K.cyl("shaft", SILO, 11.97, -1., 36., "iron", 32)
    recess.hide_render = True
    K._CUTTERS.append(recess)
    for block in (plinth, fortress, soffit, deck):
        cut = block.modifiers.new("shaft", "BOOLEAN")
        cut.operation = "DIFFERENCE"
        cut.object = recess
        cut.solver = "EXACT"
    for k in range(4):
        face = w.at(0., 0., k * 90)
        for i in range(-5, 6):
            if k == 0 and i in (-2, -1, 0) or (k == 1 and -4 <= i <= 2):
                continue
            if DAMAGED and k == 0 and i in (1, 2, 3):
                continue
            x = i * 4.18
            face.beam("rib", (x, -27.82, 2.33), (.91 * x, -25.49, 32.46), 1.63, 1.43,
                      "rolled" if k == 0 and i % 2 == 0 else "iron")
            face.beam("chamfer", (x, -28.15, 2.44), (.96 * x, -26.86, 13.56), 2.52, 1.63, "cast")
            face.box("slot", x * .91, -25.82, 1.25, .37, 26.24, 30.33, "obsidian")
            face.box("brace", x * .91, -26.23, .79, .37, 27., 27.69, "bronze")
    gate(w.at(-4.12, -28.18), anchors)
    # A heavier substructure runs under both rear pipes, supporting the
    # exchange to the west and the recessed operations room to the north.
    upper = Wall(main, BLOCK, -45.)
    upper.platform("base", 0, 0, 27.73, 13.69, 2.82, 0., 42., "iron", .26)
    upper.platform("apron", 0, .32, 29.43, 15.26, 3.47, 0., 4.62, "cast", .19, 1.)
    upper.platform("header", 0., 0., 25.9, 12.48, 3.82, 33.4, 50.07, "obsidian", .22)
    upper.platform("ridge", 0., 0., 24.8, 11.66, 3.23, 49.44, 50.34, "iron", .24)
    world = Wall(main, (0., 0.), 0.)
    for i, angles in enumerate(((-228, -28), (-198, 29), (-77, 84), (9, 189))):
        guard(world, i, *angles)
    for u in (-26., -13., -1., 11., 24.):
        upper.box("pier", u, 13.52, .99, .64, 4., 39.15, "rolled", .19)
    for x in (-17.64, -11.92, 3.4):
        w.box("badge", x, -27.37, 2.41, .98, 13.84, 17.12, "obsidian", .17)
        w.box("red", x, -28.43, 2.07, .21, 14.19, 16.83, "HOUSE", shade=.48)
    if DAMAGED:
        breach(w.at(8.42, -27.32), 14.61, 6.96, 9.45, 54, [fortress])
    for i, (x, y, a, b, h) in enumerate(((-8., -54., 5.84, 6.8, 4.3),
                                         (40.4, -35., 6., 6.3, 5.4), (-42., -21., 4.7, 5., 3.45))):
        outcrop(main, (x, y), (a, b), 127 + i, h, count=7)


def flank(main, moving, anchors):
    """Pressure pipes under the western flues, service gallery at the back."""
    upper = Wall(main, BLOCK, -45.)
    end = upper.at(-27.8, 0., -90.)
    # The tall ducts sit on two heavy saddles. A knee in each saddle lets the
    # feed enter the building above the plinth.
    for t in (-8.21, 8.21):
        end.platform("pad", t, -.9, 3.13, 1.57, .58, 1.46, 5.65, "cast", .11)
        end.box("cradle", t, -.6, 2.44, 1.36, 5.63, 26.38, "graphite", .12)
        end.tube("pipe", (t, -2.4, 6.), (t, -2.4, 28.96), 1.51, "bronze", 12)
        end.tube("shoe", (t, -.36, 5.), (t, -2.4, 7.31), 1.49, "iron", 12)
        for k in (7.21, 19.13, 26.99):
            end.tube("brace", (t, -2.4, k), (t, -2.4, k + .86), 1.92, "rolled", 12)
        end.beam("yoke", (t, -1.3, 19.28), (t, -3.64, 29.8), 3., 1.12, "cast")
    end.box("shadow", 0., -.77, 4.86, .96, 7.61, 25.32, "obsidian")
    for x in (-5.05, 5.05):
        end.box("corner", x, -1.16, .69, 1.19, 4.25, 30.13, "cast")
    for i in range(10):
        z = 8.44 + i * 1.73
        end.box("slat", 0., -1.81, 4.42, .55, z, z + .59,
                "rolled" if i % 2 == 0 else "iron")
        if i in (0, 3, 7):
            end.box("coil", 0., -1.74, 3.42, .08, z + .67, z + 1.09,
                    "lamp_glass" if not DAMAGED else "sooted")
    end.platform("sill", 0, -.54, 6.26, 2.14, 1.22, 25.02, 26.3, "iron", .16)
    rear = upper.at(0., 13.41, 180.)
    rear.platform("sill", .31, -.61, 25., 2.18, 1.21, 36., 37., "rolled", .17)
    rear.platform("sill", .31, -.61, 25., 2.29, 1.31, 40.76, 41.84, "iron", .17)
    for i in range(-4, 5):
        x = i * 4.72 + .52
        rear.box("screen", x, -.8, 2., .92, 37.22, 40.62, "obsidian")
        rear.box("visor", x, -1.77, 1.58, .12, 38.32, 39.17,
                 "ember" if i % 3 == 0 else "amber_glass")
        rear.box("cover", x, -1.9, .18, .18, 37.45, 40.25, "cast")
    # Inspection ring at the upper end of the launch shaft. Break the arc
    # where the silo has no supporting wall.
    east = Wall(main, SILO, 0)
    for z, mat in ((22.54, "iron"), (27.62, "cast"), (32.64, "rolled")):
        east.add(K.arc("lip", SILO, 11.46, 12.52, 79., 189., z, z + .86, mat, 14))
    for k in range(88, 189, 14):
        east.add(K.arc("slit", SILO, 11.89, 12.23, k - 4., k + 4.,
                       28.72, 32.6, "obsidian", 4))
        east.add(K.arc("slit", SILO, 11.71, 12.02, k - 4., k + 4.,
                       29.94, 30.63, "firebrick" if k % 3 else "ember", 4))
    # Keep the actuator housings closed on the exposed side.
    east.box("door", 14.19, 0., .24, 5.69, 3.4, 15.58, "iron")
    for t in (-5., 5.):
        east.box("rib", 14.49, t, .34, .57, 2.35, 18.88, "rolled")
    for j in range(5):
        z = 11.32 + j * 1.35
        east.box("slot", 14.41, 0., .21, 3.72, z, z + .69, "obsidian")
    east.box("pilot", 14.56, 1.89, .19, 1.41, 9.18, 9.96, "amber_glass")
def chimney(w, p, i):
    x, y = p
    z = P["pipe_z"]
    # Seam-welded risers. A hot inner ring is visible deep inside each flue.
    w.drum("bell", x, y, [(8.32, 29.), (8.4, 33.67), (7.2, 36.1), (7.3, z - 5.2)],
           "tombac" if i % 2 == 0 else "bronze", 24)
    w.add(K.lathe_loop("liner", p, [(7., z - 7.4), (7.32, z - 5.37), (7.46, z - 1.83),
                                    (4.71, z - 1.73), (4.71, z - 6.56), (6.6, z - 7.4)], "bronze", 24))
    w.add(K.lathe_loop("lip", p, [(7.29, z - 2.19), (7.81, z - 1.42), (7.81, z + .59),
                                  (7.39, z + 1.44), (4.99, z + 1.44), (4.75, z + .81),
                                  (4.75, z - 1.94)], "brass", 24))
    w.add(K.house(K.lathe_loop("rim", p, [(7.89, z - .43), (7.89, z + .77), (7.56, z + 1.59),
                                           (6.11, z + 1.59), (6.11, z + 1.13), (7.48, z - .42)],
                               "HOUSE", 24), .35))
    w.drum("well", x, y, [(4.8, z - 5.6), (4.8, z - 4.93)], "obsidian", 24)
    w.add(K.lathe_loop("core", p, [(4.76, z - 5.14), (4.76, z - 3.84),
                                   (3.97, z - 3.84), (3.97, z - 4.94)],
                       "ember" if not (DAMAGED and i == 2) else "sooted", 18))
    for j in range(2):
        t = 37.44 + j * 7.83
        w.drum("brace", x, y, [(7.41, t), (7.83, t + .33), (7.83, t + 1.79), (7.29, t + 2.06)],
               "iron", 24)
        w.drum("riser", x, y, [(7.88, t + .71), (7.88, t + 1.19)], "rolled", 24)
    for k in range(0, 360, 60):
        w.add(K.tube("tie", K.polar(p, 7.26, k, 34.11), K.polar(p, 7.26, k, 54.45),
                     .21, "bronze" if i % 2 else "belt", 6))
        w.add(K.cyl("bolt", K.polar(p, 6.92, k), .25, z + 1.48, z + 1.81, "iron", 6))


def turbines(main, moving, anchors):
    world = Wall(main, (0., 0.), 0.)
    for i, p in enumerate(BARREL):
        chimney(world, p, i)
    upper = Wall(main, BLOCK, -45.)
    # Parallel pressure ducts with expansion bellows and external controls.
    for i in range(2):
        a, b = [(*p, 52.32) for p in (BARREL[i], BARREL[i+2])]
        start, end = a, b

        def at(t):
            return tuple(x + t * (y - x) for x, y in zip(start, end))
        a, b = at(.119), at(.881)
        r = 5.59 if i == 0 else 4.87
        world.add(K.tank("duct", a, b, r, "plate" if i == 0 else "cast", 20, .2))
        for t in (.14, .29, .49, .69, .86):
            world.add(K.hoop("band", a, b, t - .019, t + .019, r + .31, "iron", 14))
            world.add(K.hoop("seal", a, b, t - .011, t + .011, r + .51,
                             "brass" if i == 0 else "rolled", 14))
        for j in (-1, 1):
            t = (.195 if j == -1 else .755)
            for k in range(3):
                u = t + .016 * k
                world.add(K.hoop("corrugation", a, b, u, u + .009, r + .23, "bronze", 16))
    for i in range(9):
        x = i * 4. - 16.
        upper.box("fin", x, -12.98, 1.3, 1.23, 36., 47.89, "graphite", .16)
        upper.box("vent", x, -14.15, .81, .3, 37.36, 45.37, "iron", .16)
        upper.box("fire", x, -14.47, .58, .12, 38.02, 39.47, "ember" if i % 2 == 0 else "bronze")
    for j in range(2):
        v = -15.36 - j * .87
        upper.tube("return", (-17., v, 46.74 - j), (16., v, 46.74 - j), .71, "bronze" if j else "tombac")
        for t in range(-15, 17, 7):
            upper.tube("fitting", (t - .49, v, 46.74 - j), (t + .49, v, 46.74 - j), .96, "iron")
    # The painted V is let into the roof forward of the inspection hatch.
    for s in (-1, 1):
        upper.beam("trim", (3., 0, 50.88), (16.6, s * 4.2, 50.88), 1.64, .77, "HOUSE", shade=.45)
    upper.platform("hatch", -4.25, 0, 5.33, 3.75, 1.1, 50.3, 50.73, "cast", .07)
    for x in range(-8, 0):
        upper.box("slot", x, 0, .28, 2.88, 50.68, 51., "obsidian")
    x, y, h = P["spire"]
    w = Wall(main, (x, y), -45.)
    w.platform("periscope", 0., 0., 6., 6., 1.5, 49.41, h, "iron", .12, 1.02)
    w.platform("hood", 0., 0., 5.41, 5.41, .83, h - .8, h + 1.34, "cast", .21)
    for i in range(4):
        side = w.at(0., 0., i * 90)
        side.box("visor", 0, -5.16, 3.81, .22, h - 2.36, h - .73, "obsidian")
        side.box("sensor", 0., -5.46, 2.62, .13, h - 1.99, h - 1.54,
                 "ember" if i != 2 else "night_glass")
    w.platform("tile", 0., 0., 3.74, 3.72, .62, h + 1.28, h + 1.48, "graphite")
    for i in range(-2, 3):
        w.box("vent", i * 1.35, 0., .41, 2.68, h + 1.42, h + 1.71, "iron")
    if DAMAGED:
        K.hole(main, [], upper.xy(-6., 0), 4.83, 51.08, 36, depth=2.28,
               panel=("bronze", "cast"), rib="iron")
        K.scorch(main, upper.xy(2.42, 0), 3.28, 50.9, 24)


def banner(main, moving, anchors):
    # The ribbed canopy over the entry. Its lower edge sits *outside* the
    # battered wall, so the paint, not the flat upper deck, catches the sun.
    wall = Wall(main, P["c"], -45.)
    w = wall.at(-5., -26.96)
    w.add(K.ramp("incline", [w.xy(-13.1, -2.), w.xy(13.1, -2.)],
                 [w.xy(13.1, 10.51), w.xy(-13.1, 10.51)], 33.65, 34.58, 44.58, "cast", .12))

    def plate(name, left, right, d, mat, shade=None):
        def point(x, t, offset):
            return (x, -2.02 + 12.52 * t - offset, 34.65 + 10.01 * t + 1.25 * offset)
        return w.solid(name, [[point(x, t, lift) for x, t in (
            (left, 0.), (right, 0.), (right, 1.), (left, 1.))] for lift in (d - .44, d)],
            mat, .064, shade)
    plate("base", -13.27, 13.27, .02, "obsidian")
    plate("field", -12.64, 12.64, .36, "HOUSE", .36)
    for i in range(-2, 3):
        x = 5.34 * i
        plate("rib", x - .79, x + .79, .69, "gilt")
        for y, z in ((-1.86, 36.1), (8.56, 44.42)):
            w.tube("bolt", (x, y, z), (x, y - .34, z + .27), .31, "bronze")
    for x in (-13.38, 13.38):
        w.beam("edge", (x, -2.36, 34.46), (x, 10.64, 44.98), 1.14, 1., "cast")
        w.beam("arm", (x, .29, 24.9), (x, -2.17, 34.71), 1.32, 1.21, "bronze")
    w.box("lintel", 0., -1.32, 13.86, 1.76, 32.32, 34.48, "iron", .13)
    for i in range(9):
        w.box("vent", 3.03 * (i - 4), -3.09, 1.21, .26, 32.86, 33.91,
              "hot" if i in (0, 2, 4, 6, 8) and not DAMAGED else "obsidian")


def silo(main, moving, anchors):
    w = Wall(main, SILO, 0)
    # A lined, open shaft. No cap underneath the moving leaves to show
    # through them when they slide into the pressure doors on either side.
    w.add(K.lathe_loop("silo", SILO, [(13.62, 0), (12.68, 16.66), (12.51, 20.25),
                                      (9.74, 20.28), (9.74, 0.)], "iron", 24))
    w.add(K.lathe_loop("lip", SILO, [(12.13, 19.44), (12.91, 20.73), (12.24, 21.22),
                                     (9.92, 21.22), (9.66, 20.8), (9.66, 19.36)], "rolled", 24))
    for h in (6., 12., 17.9):
        w.add(K.lathe_loop("halo", SILO, [(9.44, h), (10.02, h),
                                           (10.02, h + 1.24), (9.44, h + 1.24)], "firebrick", 18))
    w.drum("pit", 0., 0., [(10.45, .04), (10.55, .55)], "obsidian", 24)
    for i in range(-175, 181, 30):
        w.add(K.beam("strut", K.polar(SILO, 13.46, i, 1.), K.polar(SILO, 12.31, i, 19.72),
                     1.74, 1.36, "cast", .21))
        w.add(K.arc("flare", SILO, 10.91, 11.76, i, i + 13., 21.17, 21.42, "belt", 3))
    for k, s in enumerate((-1, 1)):
        w.platform("cassette", s * 12.26, 0, 1.93, 7.72, .96, .14, 21.75, "cast", .24)
        w.box("piston", s * 11.87, .04, 1.26, 6.77, 21.21, 22.56, "graphite", .12)
        for t in (-1, 1):
            w.box("stop", s * 11.87, 5.52*t, .46, .71, 22.34, 22.67, "ember")
        # Doors telescope into their side cassettes. Motion is local X
        # scale around a pivot along the outside edge of each leaf.
        piece = []
        leaf = Wall(piece, SILO, 0.)
        points = [(.09 * s, -10.14)] + [(s * 10.17 * math.cos(a * math.pi / 12),
                                         10.17 * math.sin(a * math.pi / 12)) for a in range(-5, 6)]
        points.append((.09 * s, 10.14))
        leaf.add(K.prism("lid", [leaf.xy(x, y) for x, y in points], RIM, RIM + .57, "iron", .065))
        for j in range(-2, 3):
            y = j * 3.64
            d = math.sqrt(10.03 ** 2 - (abs(y) + 1.56) ** 2) - .4
            leaf.box("flange", s * (d / 2 + .26), y, d / 2, 1.65, RIM + .45, RIM + .84, "cast", .08)
            leaf.box("paint", .77 * s, y, .43, 1.42, RIM + .78, RIM + .93, "HOUSE", shade=.39)
        moving.append((piece, f"shutter_{k}", w.xyz(s * HINGE, 0, RIM), "fixed"))
    anchors.append(("fx_launch_hatch", (*SILO, RIM + .92), 1.))
    # A coolant accumulator slung below the pressure doors.
    w.platform("machine", 3.4, -12.98, 7.63, 3.61, 1.06, 0., 5.68, "rolled", .32, .64)
    w.tube("vessel", (-2.32, -13.27, 6.19), (9.36, -13.27, 6.19), 2.98, "plate", 14)
    for x in (-2.03, .14, 7.38, 9.18):
        w.tube("strap", (x - .27, -13.27, 6.19), (x + .27, -13.27, 6.19), 3.19, "bronze", 14)
    for i, t in enumerate((-3., 10.)):
        w.parts.extend(K.pipe("hose", [w.xyz(t, -13.23, 6.16), w.xyz(t + 2*i - 1., -13., 6.16),
                                      w.xyz(t + 2*i - 1., -11.6, 8.32), w.xyz(t, -11.32, 8.32)], .68, "bronze", 8))
    # Continuous over the whole occupancy, even when the silo is caught
    # at an angle from the east.
    w.box("bridge", 0, 13.9, 7.05, 2.71, 1., 16.72, "iron", .24)
    w.box("visor", 0, 14.03, 7.05, 2.94, 16.36, 17., "rolled", .08)
    for i in range(-2, 3):
        w.box("slat", 2.54 * i, 14.03, .84, 2.21, 16.87, 17.21, "obsidian")
    for s in (-1, 1):
        w.tube("rail", (6.51 * s, 11., 18.6), (6.51 * s, 17., 18.6), .25, "brass", 6)
        for t in (11., 14., 17.):
            w.tube("leg", (6.51 * s, t, 16.94), (6.51 * s, t, 18.6), .17, "rolled", 5)
    for i in range(5):
        w.box("step", 8.84 + i * .92, 10., .71, 1.64, .62, 9.14 - i * .87, "cast")


def launch_round(main, moving, anchors):
    """Match the flight model through the last pose. The three sections extend
    inside the lined shaft so the 2D bakes have no pixels under the ground."""
    # The moving geometry bakes away from the static occlusion of the well.
    z = 106.
    def part(name):
        pieces = []
        moving.append((pieces, name, (*SILO, z), "fixed"))
        return Wall(pieces, SILO, 0.)

    nose, aft, engines = part("launch_round"), part("launch_tail"), part("launch_engines")
    nose.drum("round", 0, 0, [(3.3, z), (3.3, z + 1.), (3., z + 19.5),
                                (1.86, z + 22.1), (1.2, z + 22.8)], "rocket", 16)
    nose.drum("tip", 0, 0, [(1.58, z + 22.48), (.41, z + 24.)], "HOUSE", 12, .86)
    for u in (1., 3., 11., 19.1):
        nose.drum("strap", 0, 0, [(3.24, z + u - .3), (3.24, z + u + .3)], "skirt", 16)
    nose.box("spine", 0, -3.17, .45, .32, z, z + 18.5, "skirt", .11)
    aft.drum("tail", 0, 0, [(6.60, z - 11.5), (3.6, z - 4.), (3.3, z + .16)], "skirt", 16)
    aft.box("spine", 0., -3.35, .45, .27, z - 3.2, z + .05, "skirt", .08)
    for i in (-1, 1):
        nose.relief("fin", [(i * 2.74, z + 13.51), (i * 9., z + 10.), (i * 9., z + 12.21),
                            (i * 2.74, z + 20.)], -.37, .37, "fairing", .06)
        nose.beam("trim", (i * 2.61, 0., z + 19.7), (i * 8.86, 0., z + 12.1), .51, .84, "fairing")
        for u in (7., 15.):
            nose.box("sensor", i * 3.08, 0, .28, .5, z + u - .48, z + u + .48, "HOUSE", shade=.53)
        x = i * 5.6
        engines.drum("pod", x, 0, [(1.52, z - 22.5), (1.9, z - 20.5), (1.9, z - 13.),
                                    (.95, z - 9.5)], "fairing", 14)
        engines.drum("bore", x, 0, [(1.14, z - 22.53), (1.14, z - 22.2)], "obsidian", 12)
        engines.relief("skeg", [(i * 5.6, z - 19.5), (i * 8.5, z - 21.5),
                                (i * 8.5, z - 18.5), (i * 5.6, z - 8.5)], -.35, .35, "iron")
    engines.drum("jet", 0., 0, [(3., z - 13.1), (2.6, z - 10.9)], "cast", 12)
    engines.drum("exhaust", 0., 0, [(.27, z - 22.5), (2.3, z - 17.25), (2.7, z - 11.4)], "ember", 12)
    engines.drum("core", 0., -1.2, [(.2, z - 17.5), (1.89, z - 15.2), (2.16, z - 11.5)], "hot", 12)


def launch_pose(k):
    def pose(nodes):
        def smooth(x):
            x = max(0., min(1., x))
            return x * x * (3. - 2. * x)
        # Clear the wing tips before the nose moves. Both engine bells
        # are above the seal when the shutters start to return.
        travel = smooth(k / 5.) * (1. - smooth((k - 17.) / 3.))
        for i in range(2):
            nodes[f"shutter_{i}"].scale.x = 1. - .985 * travel
        # Nothing crosses the ground plane. Extend each section to full length
        # while it is below the rim and still occluded by the shaft.
        centre = 44.88 + 4.77 * (k - 17) if k >= 8 else 1.35 + 24.6 * (k / 8.) ** 1.55 - 24.
        for name, lo, hi in (("launch_round", 0., 24.), ("launch_tail", -11.5, 0.),
                             ("launch_engines", -22.53, -8.5)):
            part = nodes[name]
            scale = min(1., (centre + hi - .69) / (hi - lo))
            if scale <= .018 or k == 0:
                part.scale = (.001,) * 3
                part.location.z = BC.PX * 1.8
            else:
                part.scale = (1., 1., scale)
                part.location.z = BC.PX * (centre + hi * (1. - scale))
    return pose


def rest(nodes):
    launch_pose(0)(nodes)


if __name__ == "__main__":
    run(KEY, [("Keep", keep), ("Flues", turbines), ("Canopy", banner),
              ("Launch annex", silo), ("Service gallery", flank), ("Round", launch_round)],
        nodes={"main": "palace", "shutter_0": "west hatch", "shutter_1": "east hatch",
               "launch_round": "guidance section", "launch_tail": "collar", "launch_engines": "boosters"},
        anchors={"fx_light_0": "gate", "fx_launch_hatch": "launch shaft, flame and flight origin"},
        palette=PALETTE, glow=EMIT, flues=[(*p, P["pipe_z"]) for p in BARREL],
        # Pose 21 only supplies the fractional step from tick 20 to free flight.
        # The 2D sheet and the simulation both keep the 21 ticks from k=0 to k=20.
        rest=rest, poses=[launch_pose(k) for k in range(1, 22)],
        animation=[-1] + list(range(20)))
