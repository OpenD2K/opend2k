"""Ordos Palace. An exchange above a vaulted treasury.

Run from Blender with -- --out DIR --work WORK --lod .36 --tris. Repeat
with --damaged in a fresh work directory for the breached palace. The
older designs remain available in ordos_palace and reimagined_palace_ordos.
"""
import math
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from palace_craft import BC, DAMAGED, K, Wall, breach, outcrop, run, stains

KEY = "ORDOS_PALACE"
CENTRE = (-2., -10.)
ANGLE = -40.
GOLD = {
    "limestone": ((.946, .835, .562), .09, .69, "paint"),
    "amber": ((.639, .440, .281), .22, .71, "paint"),
    "umber": ((.492, .365, .252), .18, .77, "paint"),
    "fireclay": ((.626, .313, .13), .07, .81, "paint"),
    "goldleaf": ((.964, .834, .539), .61, .38, "steel"),
    "aged": ((.51, .305, .123), .62, .60, "steel"),
    "malachite": ((.16, .361, .288), .40, .49, "steel"),
    "oiled": ((.214, .162, .119), .41, .61, "dark"),
    "obsidian": ((.052, .111, .126), .45, .16, "glass"),
    "lens": ((.064, .75, .698), .23, .19, "glass"),
    "focus": ((.58, .965, .835), .11, .13, "glass"),
    "coral": ((.904, .397, .09), .05, .32, "glass"),
}
LIGHTS = {"focus": (.37, .88, .75), "lens": (.01, .38, .32), "coral": (.81, .248, .047)}
CORNERS = ((-33.46, -21.16), (34., -21.4), (35.62, 20.67), (-34.4, 21.3))


def patina(tree, name, kind, ctx, color, rough, metal, amount):
    """Sun-bleached salt on the stone and verdigris where the copper holds rain."""
    color, rough, metal = stains(tree, name, kind, ctx, color, rough, metal, amount)
    k = min(1., amount / 1.65)
    if name in ("amber", "umber", "fireclay", "limestone", "rock", "rock_dk"):
        bedrock = name in ("rock", "rock_dk")
        # Mottling crosses the masonry blocks. The denser bedding planes
        # run across the stone outcrop beneath the south tower.
        sand = tree.noise(8.7, 5., mapping=(1., .85, 5.46 if bedrock else 1.12), offset=57.)
        wear = tree.remap(sand, .49, .62, 0., .49 * k if bedrock else .26 * k)
        color = tree.mix(wear, color, tree.rgb((.79, .55, .316) if bedrock else (.935, .788, .527)))
        run = tree.noise(13., 3., mapping=(1., .94, .17), offset=72.)
        patch = tree.remap(run, .53, .68, 0., .48 * k)
        color = tree.mix(tree.mul(patch, ctx["upright"]), color, tree.rgb((.171, .134, .105)))
        stain = tree.remap(tree.noise(9.7, 5., offset=46.), .42, .53, .64*k, 0.)
        color = tree.mix(stain, color, tree.rgb((.42, .24, .12) if bedrock else (.32, .23, .14)))
        rough = tree.mixf(wear, rough, .88)
        if bedrock:
            bed = tree.opf("DIVIDE", ctx["pos"].outputs["Z"], 1.7 * BC.PX)
            ring = tree.opf("ADD", bed, tree.mul(sand, .63))
            seam = tree.remap(tree.opf("FRACT", ring), .19, .37, .66*k, .0)
            color = tree.mix(seam, color, tree.rgb((.271, .116, .053)))
    if name in ("aged", "goldleaf", "bronze", "brass", "malachite"):
        patina = tree.remap(tree.noise(10.2, 5., mapping=(1., 1., .54), offset=61.), .51, .64, 0., .63*k)
        dull = tree.remap(ctx["near"], .02, .72, .46, .96)
        oxide = tree.mul(patina, dull)
        color = tree.mix(oxide, color, tree.rgb((.178, .297, .254)))
        bright = tree.remap(tree.noise(17.31, 4., offset=32.), .60, .65, .0, .6*k)
        color = tree.mix(bright, color, tree.rgb((.874, .657, .304)))
        metal = tree.mixf(oxide, metal, .04)
        rough = tree.mixf(oxide, rough, .91)
    return color, rough, metal


def palace(parts):
    return Wall(parts, CENTRE, ANGLE)


def corner(w, index):
    """The stone shoe curves around the corner. Painted panels sit under the eaves."""
    t, s = CORNERS[index]
    r = (6.72, 7.81, 6.14, 5.84)[index]
    w.drum("foot", t, s, [(r+.22, 0), (r+.22, 1.54), (r-.43, 3.21), (r-.43, 4.)], "umber", 20)
    w.drum("tower", t, s, [(r-.66, 3.9), (r-1.6, 20.25), (r-1.77, 28.7)], "amber", 20)
    w.drum("band", t, s, [(r-1.59, 18.21), (r-.86, 18.53), (r-.86, 19.89),
                          (r-1.32, 20.28)], "bronze", 20)
    w.drum("screen", t, s, [(r-1.34, 20.22), (r-1.29, 23.83)], "HOUSE", 20, .32)
    w.drum("collar", t, s, [(r-1.25, 23.63), (r-.72, 24.44), (r-.87, 25.11)], "gilt", 20)
    w.drum("crown", t, s, [(r-1.16, 25.1), (r-.47, 28.9), (r-.18, 30.23), (r-.16, 31.7)],
           "tombac", 20)
    w.drum("cornice", t, s, [(r-.21, 31.6), (r+.06, 32.2), (r-.39, 32.73)], "goldleaf", 20)
    p = w.xy(t, s)
    outside = ANGLE - 135. + index * 90
    for j in range(-3, 4):
        a = outside + 18. * j
        w.add(K.beam("reed", K.polar(p, r-.55, a, 3.48), K.polar(p, r-1.57, a, 18.6),
                     .94, 1.08, "umber" if j % 2 else "bronze"))
        w.add(K.beam("reed", K.polar(p, r-1.3, a, 19.51), K.polar(p, r-.75, a, 24.11),
                     .47, .67, "aged"))
        w.add(K.arc("slit", p, r-1.22, r-.55, a-5., a+5., 26.1, 28.46, "oiled", 2))
    if index in (2, 3):
        w.drum("lantern", t, s, [(r-.81, 32.6), (r-.81, 33.25), (r-2., 33.78)], "bronze", 20)
        w.drum("skylight", t, s, [(r-2.11, 33.61), (r-2.64, 34.93), (1.07, 35.6)], "malachite", 16)
        w.drum("stud", t, s, [(1.26, 35.34), (.67, 36.2)], "brass", 10)


def reeds(w, half, count, windows=False, skip=()):
    """Flared footings carry a continuous horizontal ledge above a row of tapered slits."""
    w.box("frieze", 0., -.19, half + .78, .68, 23.81, 29.81, "bronze")
    w.box("rail", 0., -.81, half + .66, .72, 28.91, 30.31, "brass", .12)
    w.box("course", 0., -.72, half, .56, 23.76, 24.51, "aged")
    w.box("ribbon", 0., -.93, half, .21, 25.12, 28.46, "HOUSE", shade=.39)
    step = (half * 2 - 1.) / (count - 1)
    for i in range(count):
        x = -.5 * step * (count - 1) + i * step
        if i in skip:
            continue
        w.beam("shadow", (x, -1.32, .19), (x, -.12, 25.01), 3.4, 2.73, "basalt")
        w.beam("pilaster", (x, -3.08, 2.14), (x, -1.01, 24.19), 2.06, 1.59, "umber", .14)
        w.platform("shoe", x, -2.04, 2.01, 2.04, .91, 0, 3.68, "fireclay", .14, .39)
        w.box("bracket", x, -1.17, 1.42, 1.1, 21.26, 24.71, "aged")
        if i == count - 1 or i + 1 in skip:
            continue
        u = x + step / 2.
        w.box("channel", u, .13, 1.48, .54, 4.77, 23.72, "oiled")
        tint = windows or i in (0, 2, 7, 9)
        w.box("lining", u, -.83, 1.01, .38, 6.72, 22.88, "HOUSE" if tint else "bronze",
              shade=.47 if tint else None)
        w.box("lamp", u, -1.32, .71, .16, 20.13, 20.86, "amber_glass")
        if windows:
            w.box("crossbar", u, -1.23, 1.15, .16, 10.68, 11.28, "aged")


def entrance(w, anchors):
    w.platform("landing", 0, -3.04, 7.8, 3.22, 1.85, 0, .74, "amber", .13)
    for i in range(3):
        w.box("step", 0., -3.85 + .59 * i, 4.6 - i * .29, 1.3, .67, 1.05 + i * .35, "limestone")
    w.relief("vault", [(-5.4, .67), (5.4, .67), (5.4, 11.36), (2.47, 15.07),
                       (-2.47, 15.07), (-5.4, 11.36)], -1.78, .52, "oiled")
    for s in (-1, 1):
        w.box("gate", s * 1.7, -1.81, 1.59, .31, 1.36, 11.55, "bronze", .18)
        w.box("rivet", s * .32, -2.18, .15, .11, 1.62, 10.78, "brass")
        w.relief("port", [(s*.74, 7.97), (s*2.88, 8.86), (s*2.88, 9.73), (s*.74, 9.32)],
                 -2.32, -2.07, "lens")
        w.beam("pier", (s*5.49, -2.57, .81), (s*4.63, -1.89, 15.1), 2.23, 3.54, "amber", .19)
        w.beam("fin", (s*5.49, -4.25, 1.27), (s*4.63, -3.62, 14.93), .86, .59, "brass")
        w.beam("arc", (s*4.41, -2.95, 11.31), (s*1.72, -2.95, 15.58), 1.17, 1.53, "gilt")
        w.box("lantern", s*5.33, -4.31, .62, .54, 7.23, 9.57, "lamp_glass")
    w.platform("beam", 0., -1.78, 6.46, 2.27, .86, 15.14, 16.19, "brass", .16)
    # A bronze serpent winds around the stone lintel. The neck is
    # narrower than the coils. Its raised head overhangs the inlay.
    w.platform("plaque", 0, -.62, 3.81, 1.23, .44, 16., 22.7, "malachite", .14)
    points = [(-2.01, 16.65), (.52, 16.98), (1.84, 17.44), (2., 18.21), (1.69, 18.78),
              (.07, 19.34), (-1.6, 19.72), (-2.05, 20.49), (-1.79, 21.17), (-.74, 21.64),
              (.87, 21.58)]
    for i, ((x0, z0), (x1, z1)) in enumerate(zip(points, points[1:])):
        r0, r1 = (.08, .39) if i == 0 else (.43, .418) if i < 7 else (.37, .361)
        w.tube("snake", (x0, -1.96, z0), (x1, -1.96, z1), r0, "goldleaf", 8, r1)
        if i:
            w.add(K.ball("joint", w.xyz(x0, -1.96, z0), r0, "goldleaf", 8))
    w.relief("head", [(.69, 20.97), (2.71, 21.58), (1.07, 22.36), (.28, 22.23)],
             -2.54, -1.81, "goldleaf", .09)
    w.box("eye", 1.29, -2.53, .16, .07, 21.69, 21.98, "focus")
    anchors.append(("fx_light_0", w.xyz(0., -5., 9.1), .92))


def foundation(main, moving, anchors):
    w = palace(main)
    w.platform("toe", 0., 0., 37.76, 25.71, 3.97, 0., 3.48, "umber", .26, .64)
    treasury = w.platform("treasury", 0., 0., 36.72, 24.44, 3.58, 2.98, 30.26, "basalt", .23, .79)
    w.platform("plinth", 0., 0., 36.84, 24.99, 2.8, 29.97, 31.21, "aged", .18)
    w.platform("court", 0., 0., 36.2, 24.22, 3.78, 31., 31.76, "umber", .13)
    for i in range(4):
        corner(w, i)
    gate = w.at(0., -23.76)
    reeds(gate, 28.1, 11, skip=(4, 5, 6))
    entrance(gate, anchors)
    reeds(w.at(35.92, 0, 90), 16.91, 8, True, (2, 3, 4) if DAMAGED else ())
    reeds(w.at(0., 23.88, 180), 28.1, 11, True)
    reeds(w.at(-35.83, 0., 270), 16.91, 7)
    if DAMAGED:
        breach(w.at(36.59, -2.96, 90), 11.92, 6.55, 9.02, 78, [treasury])
    # The amber sandstone under the lower walls is rougher than the dressed
    # stone above it. Keep the centre of the approach clear from every view.
    stone = [((-38., -17.), (7.57, 8.44), 5.97), ((-32.14, -24.), (5.38, 5.52), 4.65),
             ((-7.45, -45.64), (8.32, 8.63), 6.76), ((32.3, -34.), (11.85, 13.42), 11.61),
             ((40.06, -29.91), (5.16, 11.73), 8.16), ((21.45, -41.46), (6.49, 6.73), 6.81),
             ((-21.3, 20.25), (4.72, 10.1), 4.24), ((38.91, -47.46), (7.53, 9.02), 6.76),
             ((-1.11, -50.22), (8.53, 6.32), 5.02), ((19.04, -48.27), (7.44, 8.), 6.09),
             ((29.51, -45.54), (8.15, 7.28), 5.19), ((-30.1, -30.22), (3.99, 4.52), 2.27)]
    for i, (p, wh, h) in enumerate(stone):
        outcrop(main, p, wh, 137 + i, h, count=10 if i in (0, 3) else 7)


def gallery(main, moving, anchors):
    """Sun gallery. Open framed light wells read as separate bays from overhead."""
    w = palace(main)
    front = w.at(-.62, -24.24)
    floor = front.platform("entablature", 0., 0., 34.6, 6.99, 1.64, 29.62, 33.25,
                           "limestone", .21)
    panel = front.box("panel", 0., -.32, 31.5, 5.74, 33.1, 33.42, "oiled")
    for s in (-1, 1):
        front.box("rail", -.5, s * 5.71, 32.7, 1.65, 33.12, 35.24, "limestone", .24)
        front.box("channel", -.5, s * 5.74, 32.42, .42, 35.12, 35.39, "goldleaf", .09)
    front.box("edge", -.5, -7.01, 31.97, .43, 30.27, 31.52, "aged")
    front.box("frieze", -.5, 6.79, 30.2, .75, 32.13, 34.18, "HOUSE", shade=.44)
    for i in range(10):
        x = i * 6.81 - 30.64
        if DAMAGED and i in (5, 6):
            continue
        front.box("beam", x, 0., 1.22, 5.12, 33.21, 34.99, "quartz", .12)
        front.box("ridge", x, 0., .27, 5.27, 34.94, 35.19, "goldleaf")
        front.box("cap", x, -6.86, 1.16, .36, 31.14, 34.29, "limestone")
        front.box("facet", x, -7.23, .44, .24, 31.49, 33.8, "brass")
        if i < 9 and not (DAMAGED and i in (4, 5)):
            for j in range(3):
                y = -2.73 + 2.68 * j
                front.box("baffle", x + 3.35, y, 2.17, .27, 33.39, 33.82, "bronze")
            front.box("vent", x+3.46, -7., 1.86, .28, 32.44, 33.09, "amber_glass")
    if DAMAGED:
        K.hole(main, [floor, panel], front.xy(6.39, .03), 4.86, 33.57, 8, depth=2.28,
               panel=("bronze", "ashlar"), rib="aged", cut_up=3.24)
    west = w.at(-33.34, -10.19, 90.)
    west.platform("bridge", 0., 0., 12.46, 3.41, 1.2, 31.13, 34.67, "limestone", .13)
    west.box("cavity", .76, .13, 9.33, 1.65, 34.65, 34.87, "oiled")
    for j in (-1, 0, 1):
        west.box("baffle", .6 + 5.15 * j, 0., .68, 1.89, 34.84, 35.04, "goldleaf")
    # A continuous enamel band carries the house colour through the
    # gallery. It is set back from the limestone coping.
    front.box("enamel", 0., 8.19, 29.79, 1.18, 31.65, 33.46, "HOUSE", .08, .95, .44)
    front.box("cornice", 0., 9.44, 29.78, .23, 31.66, 33.18, "aged")
    # The tall wedge on the south tower carries two sheltered light strips.
    p = w.at(31.44, -24.37, 40.)
    p.platform("foot", 0., 0., 4.23, 3.68, 1., 31.36, 34.66, "goldleaf", .18, .64)
    p.platform("pier", 0., 0., 3.6, 2.78, 1.26, 34.34, 46.74, "quartz", .16, 1.88)
    for s in (-1, 1):
        p.beam("stud", (s*2.39, -2.19, 34.35), (s*.84, -.83, 46.61), .89, .78, "brass")
        p.beam("lamp", (s*.87, -2.94, 35.21), (s*.34, -1.19, 45.4), .49, .49, "lamp_glass")
    p.platform("finial", 0., 0., 1.95, 1.36, .44, 46.52, 48.16, "goldleaf", .11, .26)
    anchors.append(("fx_light_1", p.xyz(0., -1.88, 44.37), .51))


def orb(w, z, j, anchors):
    """Black glass with a cyan lens and a separate brass gimbal."""
    # Each instrument is supported from below. At the corners the pedestal
    # runs round the cut face, with a continuous stone foot on the court.
    foot = z-5.73
    w.drum("foot", 0., 0., [(3.14, 31.52), (3.17, 32.87), (2.43, 33.43)], "amber")
    w.drum("plinth", 0., 0., [(2.41, 33.34), (2.04, foot), (2.31, foot+.32)], "aged")
    w.drum("bead", 0., 0., [(2.17, foot-.47), (2.36, foot), (2.33, foot+.34)], "brass")
    if j != 1:
        w.drum("screen", 0., 0., [(2.38, 34.28), (2.21, 40.55)], "HOUSE", 16, .43)
        for k in (-1, 0, 1):
            t = w.at(0., 0., 56.*k)
            t.beam("pilaster", (0., -2.37, 33.25), (0., -2.14, 41.92),
                   .57, .41, "brass", .07)
    w.drum("collar", 0., 0., [(1.26, z-6.02), (1.63, z-5.3), (2.31, z-3.78),
                             (2.98, z-3.32), (3.17, z-2.25)], "bronze", 12)
    w.drum("rim", 0., 0., [(3.27, z-2.63), (3.34, z-2.46), (3.28, z-1.86)], "gilt", 16)
    w.drum("orb", 0., 0., [(2.63, z-2.17), (3.26, z-1.42), (3.54, z-.04),
                          (3.28, z+1.36), (2.4, z+2.35), (1.22, z+3.03), (.42, z+3.22)],
           "obsidian", 16)
    w.drum("stud", 0., 0., [(.62, z+3.07), (.29, z+3.53)], "aged", 8)
    for s in (-1, 1):
        w.beam("gimbal", (s*2.39, .03, z-3.44), (s*3.59, .03, z+.04), .46, .71, "aged")
        w.tube("trunnion", (s*3.36, 0., z), (s*3.91, 0., z), .71, "gilt")
    w.tube("oculus", (0., -2.52, z+.69), (0., -3.32, z+1.1), 1.48, "malachite", 12)
    w.tube("iris", (0., -3., z+1.04), (0., -3.59, z+1.3), 1.2, "lens", 12, .94)
    w.tube("pupil", (0., -3.51, z+1.28), (0., -3.73, z+1.44), .63, "focus", 10)
    if j >= 0:
        anchors.append((f"fx_work_{j}", w.xyz(0., -3.64, z+1.35), .76))


def windows(w, length, count, face):
    """Each floor has a different rhythm. Narrow mullions carry the bronze lintels."""
    w.box("ledge", 0., -.85, length+.93, 1.09, 35.6, 36.87, "brass", .17)
    w.box("shadow", 0., -.19, length+.17, .41, 36.42, 49.08, "oiled")
    pitch = 2.*length / count
    for i in range(count+1):
        t = -length + i * pitch
        if DAMAGED and face == 0 and i in (4, 5):
            w.box("broken", t, -.64, .83, 1.24, 36.01, 37.89 + .42*i, "basalt")
            continue
        w.box("blade", t, -.92, .92, 1.38, 36.4, 49.98, "aged", .16)
        w.box("glint", t, -2.18, .46, .27, 38.23, 48.21, "brass")
        w.box("base", t, -1.02, 1.31, 1.61, 36.62, 38.22, "amber")
        w.box("fin", t, -1.31, 1.34, 1.28, 48.2, 50.07, "goldleaf")
        if i >= count or (DAMAGED and face == 0 and i == 3):
            continue
        c = t + pitch*.5
        a = pitch*.5 - .92
        w.box("shade", c, -.71, a, .31, 38.04, 42.07,
              "HOUSE" if face in (0, 3) else "malachite", shade=.32 if face in (0, 3) else None)
        w.box("screen", c, -.78, a, .33, 43.65, 48.45, "HOUSE", shade=.41 if i % 2 else .34)
        w.box("light", c, -1.07, a*.88, .22, 42.53, 43.45,
              "amber_glass" if (i + face) % 4 else "lamp_glass")
        if face in (2, 3):
            w.box("rib", c, -1.06, .23, .23, 43.66, 48.48, "bronze")


def exchange(main, moving, anchors):
    w = palace(main)
    hall = w.at(-7.71, 13.38)
    hall.platform("dais", 0., 0., 26.48, 13.72, 3.27, 31.03, 34.11, "amber", .21, .68)
    block = hall.platform("exchange", 0., 0., 24.7, 12.21, 2.63, 34., 51., "umber", .26, .4)
    for i, (x, y, l, n) in enumerate(((0., -11.92, 20.86, 7), (24.44, 0., 8.56, 3),
                                     (0., 12., 20.86, 7), (-24.42, 0., 8.56, 3))):
        windows(hall.at(x, y, i*90), l, n, i)
    if DAMAGED:
        breach(hall.at(5.52, -12.64), 43.58, 6.36, 5.86, 93, [block])
    hall.platform("serration", 0., 0., 25.82, 13.4, 3.22, 49.84, 50.54, "brass", .11)
    hall.platform("cornice", 0., 0., 26.73, 14.19, 3.26, 50.5, 51.62, "aged", .12, -.18)
    hall.platform("rim", 0., 0., 26.9, 14.24, 3.36, 51.54, 52.17, "goldleaf", .11, .13)
    hall.platform("pavement", 0., 0., 25.99, 13.25, 2.72, 52.12, 52.45, "bronze")
    for x, y, z, yaw, j in ((-24.76, -12.66, 47.93, -23, 0), (0., -14.21, 40.37, 0., 1),
                             (24.73, -12.28, 47.91, 22., 2), (24.73, 12.54, 47.91, 95., -1),
                             (-24.79, 12.14, 47.91, 179., -1)):
        orb(hall.at(x, y, yaw), z, j, anchors)
    # The rear two instruments overhang the gallery. Carry their feet
    # down to the tower and outer wall on canted sandstone corbels.
    for t, offset in ((-32.5, 25.52), (17.02, 25.92)):
        behind = w.at(t, offset, 180.)
        behind.platform("foot", 0., 0., 3.08, 3.17, 1.24, 30.32, 31.98, "aged", .12)
        for i in (-1, 1):
            behind.beam("cantilever", (i*1.52, -.96, 30.78), (i*1.52, 2.67, 23.27),
                        1.85, 2.21, "amber", .13)
        behind.box("dentil", 0., -1.78, 2.16, .69, 28.77, 30.66, "goldleaf", .09)
    # Water runs through two narrow channels under the glass instruments.
    # A row of inlaid stones leads to the gallery. No exposed gaps remain.
    w.platform("well", 1.3, -7.76, 25.91, 5.41, 1.42, 31.61, 32.12, "bronze")
    for s in (-1, 1):
        w.box("channel", 1.3, -7.76 + 4.12*s, 24.97, .65, 32.06, 32.32, "malachite")
        w.box("curb", 1.3, -7.76 + 4.97*s, 24.86, .33, 32.09, 32.43, "goldleaf")
    for i in range(-4, 5):
        x = i * 5.68 + 1.3
        w.platform("tile", x, -7.76, 2.71, 3.44, .47, 32.07, 32.44, "umber" if i%2 else "aged")
        if i % 2:
            diamond = w.at(x, -7.76, 45.)
            diamond.box("inlay", 0., 0., 1.34, 1.34, 32.32, 32.54, "brass")
            diamond.box("glass", 0., 0., .75, .75, 32.41, 32.59, "malachite")
    deck = w.at(26.29, 6.02, 90)
    deck.platform("dias", 0., 0., 16., 6.71, 2.97, 31.57, 32.49, "amber", .2)
    deck.box("rail", 0., -6.31, 13.93, .93, 32., 33.26, "brass", .14)
    deck.box("paint", 0., -7.22, 12.86, .23, 31.68, 32.98, "HOUSE", shade=.47)
    for i in range(3):
        deck.platform("grille", i*8.74 - 9., -.33, 3.6, 4.56, .98, 32.42, 32.79, "bronze")
        for k in range(6):
            deck.box("slit", i*8.74 - 9., -.33 + (k-2.5)*1.23, 2.86, .37, 32.71, 32.9, "oiled")


def pavilion(w, z, hit):
    """Jade shutters on a shallow hipped roof, with a cross-brace and individual ribs."""
    body = w.platform("pavilion", 0., 0., 5.34, 6.62, 1.33, 60.38, z, "umber", .19, .43)
    w.platform("foot", 0., 0., 5.66, 6.82, 1.59, 60.43, 61.93, "brass", .13, .32)
    for k in range(4):
        front = w.at(0., 0., 90.*k).at(0., -5.97 if k % 2 == 0 else -4.87)
        for i in (-1, 1):
            t = i * (1.87 if k % 2 == 0 else 2.58)
            front.box("screen", t, -.06, 1.46, .45, 62.02, z-1.08, "HOUSE", shade=.32)
            front.box("glow", t, -.45, 1.36, .12, z-2.37, z-1.83,
                      "oiled" if hit else "amber_glass")
            front.box("edge", t, -.47, .24, .21, 61.73, z-1.26, "aged")
        front.box("column", 0., -.21, .54, .71, 61.44, z-.91, "aged")
    w.platform("fascia", 0., 0., 5.79, 6.96, 1.04, z-1.33, z-.13, "aged", .18)
    roof = w.platform("roof", 0., 0., 5.69, 6.77, .98, z-.18, z+.32, "brass", .09)
    glass = w.box("crown", 0., 0., 4.63, 5.89, z+.17, z+1.15, "HOUSE", .14, .88, .19)
    for s in (-1, 1):
        w.box("edge", s*4.85, 0., .39, 6.44, z+.11, z+.77, "goldleaf")
        w.box("edge", 0., s*6.13, 5.07, .39, z+.11, z+.77, "goldleaf")
        tip = s*3.47, 4.32, z+1.17
        if not hit:
            w.beam("brace", (-s*4.85, -6.13, z+.75), (0., 0., z+1.85), .81, .61, "aged")
            w.beam("brace", (s*4.85, 6.13, z+.75), (0., 0., z+1.85), .89, .65, "goldleaf")
        else:
            w.beam("brace", (s*4.85, 6.13, z+.75), tip, .86, .65, "aged")
    if hit:
        K.hole(w.parts, [body, roof, glass], w.xy(.57, -.17), 3.73, z+.99, 121,
               depth=3.56, panel=("aged", "brass"), rib="bronze", cut_up=3.1)
    else:
        w.drum("seal", 0., 0., [(1.07, z+1.37), (1.12, z+1.88), (.52, z+2.49)], "brass", 10)


def crown(main, moving, anchors):
    w = palace(main).at(-12.29, 14.14)
    w.platform("base", 0., .19, 15.43, 10.36, 1.43, 52.33, 53.73, "aged", .16)
    w.platform("arcade", 0., 0., 14.11, 8.92, 1.71, 53.42, 60.62, "bronze", .21, .34)
    for k in range(4):
        s = 4.07 if k%2 else 4.34
        front = w.at(0., 0., k*90).at(0., -13.69 if k%2 else -8.67)
        for j in range(2 if k%2 else 3):
            x = (2*j - (1 if k%2 else 2))*s
            front.box("port", x, -.07, s-.46, .37, 54., 59.72, "oiled")
            front.box("glazed", x-1.87, -.36, 1.16, .33, 54.45, 58.77, "HOUSE", shade=.37)
            front.box("slit", x+2.63, -.32, .33, .24, 55.06, 57.76, "coral")
            front.beam("console", (x+2.26, -1.02, 53.62), (x-2.37, -1.02, 59.93),
                       1.79, .93, "goldleaf" if k == 0 else "brass", .14)
    w.platform("cornice", 0., 0., 14.96, 10.06, 1.73, 59.81, 60.77, "aged", .18)
    w.platform("ledge", 0., 0., 14.53, 9.84, 1.79, 60.57, 61.23, "brass", .13)
    for i, t in enumerate((-6.18, 6.31)):
        pavilion(w.at(t, -.74), 69.63 - 2.24*i, DAMAGED and i == 1)
    # A cluster of thin conductors on the high side of the roof.
    for i, (x, y, z) in enumerate(((-11.51, 7.72, 80.67), (-6.89, 8.34, 73.41),
                                    (-16.94, -1.6, 74.2))):
        post = w.at(x, y)
        post.drum("collar", 0., 0., [(1.62, 52.36), (1.47, 56.9), (1.11, 63.44)], "aged", 10)
        post.drum("mast", 0., 0., [(1.04, 63.32), (.49, z-.82)], "bronze", 8)
        post.drum("ring", 0., 0., [(.91, z-3.31), (.88, z-2.68)], "brass", 8)
        post.platform("pickup", 0., 0., 1.46, 1.46, .46, z-1.4, z+.48, "oiled", .09, .12)
        post.box("light", 0., -1.49, .56, .13, z-.85, z-.43, "coral")
    # Low parapet with a cut stone coping along the windward face.
    edge = w.at(3.71, 11.93)
    edge.platform("wall", 0., 0., 23.88, 1.24, .52, 52.13, 54.41, "umber", .12, .23)
    edge.platform("cap", 0., 0., 24.14, 1.37, .81, 54.27, 55.33, "aged", .1, .13)
    for t in (19.87, 22.37):
        edge.box("pier", t, -.12, .92, 1.67, 52.34, 56.8, "brass", .08)
    for x, y, turn in ((20.45, 1.62, 0), (-17.59, -8.19, 90)):
        slot = w.at(x, y, turn)
        slot.platform("skylight", 0., 0., 3.72, 4.27, .71, 52.41, 52.87, "aged")
        for i in range(-2, 3):
            slot.box("slit", 0., i*1.41, 2.86, .48, 52.84, 53.14, "oiled")


if __name__ == "__main__":
    # A regular palace has more than ten thousand projected faces.
    # Grouping with a 2.6 texel margin at 2048 keeps the small stones and
    # the light housings legible. The common projection is otherwise intact.
    project = BC.V3.uv_unwrap
    BC.V3.uv_unwrap = lambda objs, margin=.003: project(objs, margin=min(margin, .00126))
    BC.V3.UV_SCALE.update(amber=1.14, umber=1.14, bronze=1.11, aged=1.13, brass=.82,
                          basalt=.50, goldleaf=.73, obsidian=.74, fireclay=.88)
    BC.DETAIL.update(dent=.23, bevel_r=.011, ao_distance=.32)
    run(KEY, [("Treasury", foundation), ("Gallery", gallery),
              ("Exchange", exchange), ("Pavilions", crown)],
        nodes={"main": "palace"},
        anchors={"fx_light_0": "gate", "fx_light_1": "pylon",
                 "fx_work_0": "west orb", "fx_work_1": "central orb", "fx_work_2": "east orb"},
        palette=GOLD, glow=LIGHTS, dust=1.87, mottle=1.97, surface=patina)
