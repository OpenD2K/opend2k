"""The Atreides Palace. The council hall, cliff gallery and public terrace.

Run from Blender with -- --out DIR --work WORK --lod .36 --tris. Repeat
with --damaged and its own work directory for the breached palace. The
first two designs remain in atreides_palace and reimagined_palace_v2.
"""
import math
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from palace_craft import DAMAGED, K, Wall, breach, outcrop, run, standard
from atreides_palace import KEY, P

SLATE = {
    "slate_roof": ((.285, .243, .224), .36, .51, "steel"),
    "deck": ((.382, .286, .201), .24, .69, "paint"),
    "sea_glass": ((.12, .245, .291), .61, .22, "glass"),
}


def arch(w, x, y, bottom, crown, half, rise, mat, depth):
    outline = [(-half, bottom), (half, bottom), (half, crown - rise)]
    for i in range(1, 7):
        a = i * math.pi / 6
        outline.append((half * math.cos(a), crown - rise + rise * math.sin(a)))
    return w.relief("vault", [(x + d, z) for d, z in outline], y - depth, y, mat)


def arcade(w, length, lo, hi, count, deep=False, break_at=()):
    """Fluted stone piers and clerestory bays. Long windows sit in deep shade."""
    pitch = length / count
    r = .55 if deep else .44
    for i in range(count + 1):
        x = i * pitch - length * .5
        if DAMAGED and i in break_at:
            w.drum("fracture", x, -.72, [(1., lo), (.7, lo + 1.4), (.48, lo + 3.9)], "basalt", 7)
            w.box("lintel_end", x, -.38, 1, .7, hi - .72, hi, "shale")
            continue
        w.drum("shaft", x, -.62, [(r + .35, lo), (r + .35, lo + .75),
                                   (r + .1, lo + 1.32), (r, hi - 1.3),
                                   (r + .32, hi - .63), (r + .32, hi)], "travertine", 8)
        w.box("capital", x, -.5, pitch * .32, .94, hi - .67, hi, "ashlar")
        if i == count or (DAMAGED and i + 1 in break_at):
            continue
        p = x + pitch / 2
        # The voussoirs are part of the continuous cornice. Recess each
        # window well behind the piers, with a slim bronze transom.
        arch(w, p, .14, lo + .3, hi - .23, .435 * pitch, 1.5, "graphite", .34)
        top = hi - 1.58
        w.box("light", p, -.24, pitch * .242, .074, lo + .93, top,
              "amber_glass" if (i * 13 + count) % 7 in (1, 2, 4) else "night_glass")
        w.box("transom", p, -.34, pitch * .39, .14, top - 1.68, top - 1.39, "brass")
        if deep:
            w.box("sill", p, -.38, pitch * .41, .5, lo + 1.1, lo + 1.86, "ashlar")
            w.box("divider", p, -.28, .12, .19, lo + 1.76, top, "graphite")


def banner(w, x, top, width, length, shade):
    w.tube("bracket", (x - width - .42, -.14, top), (x + width + .42, -.14, top),
           .24, "gilt", 8)
    for i in (-1, 1):
        w.box("anchor", x + i * width, .86, .16, 1.18, top - .29, top + .22, "bronze")
    base = top - length
    w.relief("standard", [(x - width, top), (x + width, top), (x + width, base + 1.0),
                          (x, base), (x - width, base + 1.0)], -.16, .08, "HOUSE", shade=shade)
    for i in (-1, 1):
        w.beam("embroidery", (x, -.23, base + 1.4), (x + i * width, -.23, base + 2.4),
               .13, .33, "gilt")


def gate(w, anchors):
    # The stair ends at the rear of a covered, two-storey portico. The cut
    # beneath the balcony is deep enough to keep the lamps sheltered.
    for i in range(5):
        w.platform("tread", 0, -3.2 + i * .57, 6.8 - i * .23, 3.38 - i * .57, .81,
                   i * .46, .52 + i * .46, "ashlar" if i == 0 else "travertine", .063)
    arch(w, 0, .45, 2.25, 16.4, 5.3, 5., "basalt", .99)
    arch(w, 0, -.54, 2.25, 14.8, 4.65, 4.7, "night_glass", .27)
    for side in (-1, 1):
        w.box("oak", side * 1.75, -.86, 1.64, .22, 2.34, 10.1, "bronze", .14)
        w.box("inset", side * 1.76, -1.08, 1.2, .07, 3.1, 9.56, "graphite")
        w.box("latch", side * .53, -1.24, .1, .12, 4.25, 7.72, "gilt")
        w.box("jamb", side * 4.36, -1.02, .7, .91, 2.33, 12.02, "ashlar", .16)
        p = side * 5.9
        w.drum("pillar", p, -3.3, [(1.26, 1.2), (1.21, 3.25), (.81, 4.14),
                                   (.74, 14.74), (1.44, 16.21)], "quartz", 8)
        w.drum("collar", p, -3.3, [(1.08, 3.7), (1.08, 4.4)], "brass", 8)
        w.box("sconce", side * 4.4, -2.05, .34, .32, 6.28, 9.65, "lamp_glass")
        w.beam("corbel", (p, -.5, 11.6), (p, -3.77, 16.4), 1.13, 1.3, "travertine")
    w.box("fanlight", 0, -.86, 2.67, .21, 10.9, 12.4, "amber_glass", .18)
    w.platform("balcony", 0, -2.29, 7.82, 3.23, 1.53, 15.9, 17.27, "quartz", .14)
    w.platform("rail", 0, -2.45, 7.45, 3.02, 1.42, 17.26, 19.96, "travertine", .19)
    w.platform("cap", 0, -2.45, 7.64, 3.07, 1.42, 19.9, 20.31, "quartz", .09)
    w.platform("walk", 0, -2.1, 6.62, 2.6, 1.12, 20.13, 20.37, "deck")
    for x in (-5.35, -3.97, -2.59, 2.59, 3.97, 5.35):
        w.box("flute", x, -5.48, .29, .15, 17.2, 19.91, "quartz")
    w.relief("shield", [(-1.88, 20.26), (1.88, 20.26), (1.62, 17.65), (0, 16.19),
                        (-1.62, 17.65)], -5.88, -5.29, "HOUSE", .06, .48)
    # The falcon relief on the ivory balcony.
    for s in (-1, 1):
        w.relief("pinion", [(0, 18.21), (s * .56, 18.18), (s * 1.51, 19.54),
                            (s * .68, 19.38), (0, 18.85)], -6., -5.84, "gilt")
    w.box("crest", 0, -5.94, .22, .17, 17.54, 19.38, "gilt")
    arch(w, 0, .06, 20.35, 27.1, 4.66, 3., "night_glass", .48)
    for x in (-3.07, 0., 3.07):
        w.box("mullion", x, -.52, .23, .25, 20.25, 26.88, "brass")
    anchors.append(("fx_light_0", w.xyz(0, -4.46, 10.48), 1.18))
    for k, side in enumerate((-1, 1)):
        anchors.append((f"fx_work_{k}", w.xyz(side * 4.4, -2.45, 7.96), .72))


def bastion(w, x, y, z, start, end, cap=True, ruined=False):
    """Octagonal pilasters on a circular curtain wall. The two copper
    cupolas face the desert. The east tower carries the open sun deck."""
    p = w.xy(x, y)
    w.drum("skirt", x, y, [(9.62, 0), (9.55, 1.53), (8.67, 3.82)], "shale", 24)
    w.drum("tower", x, y, [(8.58, 2), (8.56, z - 7), (8.35, z - 1.76)], "ashlar", 24)
    w.drum("slot", x, y, [(8.74, z - 9.44), (8.74, z - 4.98)], "night_glass", 24)
    w.drum("band", x, y, [(8.82, z - 8.84), (8.82, z - 6.45)], "HOUSE", 24, .6)
    w.drum("ledge", x, y, [(8.92, z - 4.41), (9.46, z - 3.6), (9.46, z - 2.87)],
           "bronze", 24)
    w.drum("eaves", x, y, [(9.27, z - 3.06), (9.85, z - 1.33), (9.79, z - .36),
                            (9.3, z)], "travertine", 24)
    for i in range(start, end, 18):
        if ruined and -110 < i < -69:
            continue
        a = math.radians(i)
        u, v = x + 8.78 * math.cos(a), y + 8.78 * math.sin(a)
        w.drum("flute", u, v, [(.88, 1.67), (.87, 4.28), (.58, 5.36),
                                (.5, z - 5.66), (.85, z - 3.41)], "travertine", 7)
    w.drum("oculus", x, y, [(8.09, z - .2), (7.77, z + .59)], "graphite", 24)
    w.add(K.lathe_loop("moulding", p, [(8.67, z - 11.36), (8.96, z - 11.26),
                                       (8.96, z - 10.8), (8.43, z - 10.72)], "brass", 24))
    if not cap:
        w.add(K.lathe_loop("terrace", p, [(6.33, z + .48), (7.42, z + .46),
                                          (7.28, z + 1.22), (6.42, z + 1.22)], "brass", 24))
        # Eight shutter leaves over the ventilated stairwell.
        for i in range(8):
            w.add(K.arc("shutter", p, 1.31, 6.22, i * 45. + 1.5, (i + 1) * 45. - 1.5,
                        z + .51, z + .82, "bronze" if i % 2 else "deck", 4))
        w.drum("hub", x, y, [(1.37, z + .53), (1.07, z + 1.22)], "brass", 10)
        return
    crown = w.drum("crown", x, y, [(7.21, z + .37), (7.06, z + 1.73), (6.18, z + 2.92),
                                    (4.72, z + 3.93), (2.54, z + 4.65), (.84, z + 4.91)],
                   "tombac", 24)
    for i in range(0, 360, 45):
        if ruined and i in (0, 45, 315):
            continue
        line = [(7.15, .95), (6.34, 2.9), (4.67, 4.09), (.94, 5.)]
        for (r, a), (q, b) in zip(line, line[1:]):
            w.add(K.tube("seam", K.polar(p, r, i, z + a), K.polar(p, q, i, z + b),
                         .16, "brass", 5))
    w.drum("cup", x, y, [(1.74, z + 4.49), (1.23, z + 5.42)], "bronze", 10)
    w.drum("eye", x, y, [(1.08, z + 5.14), (1.13, z + 5.86), (.57, z + 6.39)],
           "lamp_glass" if not ruined else "sooted", 12)
    if ruined:
        K.hole(w.parts, [crown], (p[0] + 3.92, p[1] - .8), 3.15, z + 3.72, 81, depth=3.12,
               panel=("bronze", "tombac"), rib="bronze", cut_up=3.)


def shell(main, moving, anchors):
    c = Wall(main, P["c"], P["ang"])
    z = P["h1"]
    c.platform("foot", 0, .1, 37.4, 22.95, 4., 0, 2.91, "basalt", .23, .28)
    shell_wall = c.platform("wall", 0, .2, 36., 21.67, 4.4, 1.2, z - .84, "shale", .34)
    c.platform("shadow", 0, .1, 36.88, 22.18, 3.96, z - 3.44, z - 2.22, "bronze")
    c.platform("frieze", 0, .16, 37.12, 22.64, 4.6, z - 2.22, z + .64, "travertine", .16)
    front = c.at(0, -21.52)
    gate(front.at(-10., 0), anchors)
    for centre, length, n in ((-21.42, 8.25, 2), (12.52, 30.7, 7)):
        arcade(front.at(centre, 0), length, 2.7, z - 3., n, True, (3, 4) if n > 3 else ())
    arcade(c.at(36., -6.73, 90), 17.8, 2.7, z - 3., 4, True)
    for x in (-20.1, -.62, 6.42):
        if DAMAGED and x > 0:
            continue
        banner(front.at(0, -1.86), x, 26., 1.49, 21.64, .49)
    for x in (-10.9, -4., 2.55):
        banner(c.at(37.8, 0, 90), x, 26., 1.34, 6.25, .48)
    bastion(c, -34.31, -16.12, z + 1.08, -216, 0)
    bastion(c, 35., -22.96, z - .22, -178, 57, ruined=DAMAGED)
    # The eastern gallery rounds the corner into the sun deck.
    wing = c.at(27.5, 15.14)
    wing.platform("gallery", 0, 1, 11.53, 11.48, 3.7, 0., 31.7, "shale", .34)
    wing.platform("rim", 0, 1, 12.22, 12.05, 3.7, 30., 32.65, "travertine", .19)
    wing.platform("paving", 0, 1, 10.77, 10.59, 3.9, 32.6, 32.89, "deck")
    bastion(wing, 9.36, -8.34, 32.4, -126, 48, False)
    arcade(wing.at(11.45, 4.75, 90), 8.19, 2.4, 30., 3)
    arcade(wing.at(1., 12.55, 180), 13.79, 2.4, 30., 3)
    # The limestone foundation behind the public hall supports the gallery above.
    c.platform("north", -9., 12.52, 34.52, 13.95, 4.73, 0., 32.2, "ashlar", .37)
    # Thick stone roll at the west stair. Its lantern crowns the return wall.
    west = c.at(-40.87, -4.25)
    west.drum("round", 0, 0, [(6.12, 0), (5.66, 3.12), (5.23, 40.1)], "ashlar", 16)
    west.drum("lantern", 0, 0, [(5.48, 37.04), (5.57, 41.92)], "night_glass", 16)
    west.drum("rim", 0, 0, [(5.39, 41.78), (6.11, 42.24), (6.11, 43.26)], "travertine", 16)
    west.drum("cover", 0, 0, [(5.45, 43.22), (4.72, 44.65), (2.4, 45.92), (.74, 46.)], "bronze", 16)
    for i in range(-228, -21, 28):
        x, y = K.polar((0, 0), 5.52, i)
        west.drum("flute", x, y, [(.44, 1.7), (.38, 41.97)], "travertine", 7)
    arcade(c.at(-9., 26.47, 180), 57., 1.1, 28.7, 11)
    arcade(c.at(-43.51, 12.37, -90), 18.45, 1.1, 28.7, 4)
    if DAMAGED:
        breach(front.at(10.68, -.42), 13., 6.62, 9.84, 37, [shell_wall])
    for p, r, h, seed in (((-12.02, -48.89), (8.39, 11.46), 5.94, 23),
                           ((37.24, -45.17), (8.34, 13.89), 5.7, 67),
                           ((-36., -24.8), (2.65, 3.5), 1.85, 95),
                           ((29.48, -44.13), (6.12, 8.67), 4.04, 69)):
        outcrop(main, p, r, seed, h)


def terrace(main, moving, anchors):
    w = Wall(main, P["c"], P["ang"])
    z = P["h1"] + 1.15
    parts = [w.platform("walk", 0, -.33, 35.74, 20.86, 5., z - .57, z, "deck", .10)]
    for i in range(-4, 5):
        parts.append(w.box("join", i * 6.26, -10.14, .094, 9.71, z - .12, z + .08, "bronze"))
    for v in (-17.91, -5.68):
        parts.append(w.box("border", -1.32, v, 27.01, .19, z - .09, z + .12, "brass"))
    w.box("inlay", -.9, -19.58, 25.71, 1.08, z - .13, z + .22, "HOUSE", shade=.8)
    w.box("coping", 0., -21.49, 26.44, .53, z - .66, z + .38, "quartz", .12)
    w.box("rail", -.33, -21.49, 25.88, .22, z + 1.68, z + 2.03, "bronze")
    for i in range(9):
        x = i * 6.37 - 25.81
        w.box("post", x, -21.49, .24, .24, z + .26, z + 1.75, "brass")
    for i in range(7):
        x = -26.96 + i * 7.64
        y = -14.27
        if DAMAGED and i in (4, 5):
            continue
        w.drum("socket", x, y, [(1.49, z - .31), (1.4, z + .48), (.71, z + .94),
                                 (.66, z + 1.95), (1.07, z + 2.37)], "brass", 8)
        w.drum("lantern", x, y, [(.79, z + 2.32), (.83, z + 3.64), (.55, z + 3.81)],
               "lamp_glass", 8)
        w.drum("cap", x, y, [(1.07, z + 3.66), (.35, z + 4.24)], "gilt", 8)
    # A shallow light well above the library.
    w.platform("light_well", -10.2, -8., 8.37, 3.26, 1.75, z, z + .88, "bronze", .12)
    w.platform("skylight", -10.2, -8., 7.98, 2.82, 1.53, z + .86, z + 1.36, "sea_glass", .09, .69)
    for i in range(5):
        w.box("bar", -15.68 + i * 2.75, -8., .108, 2.74, z + .95, z + 1.5, "brass")
    if DAMAGED:
        K.hole(main, parts, w.xy(6.6, -10.32), 6.49, z, 7, depth=.43,
               panel=("bronze", "basalt"), rib="graphite", cut_up=3.0)
        K.scorch(main, w.xy(15.8, -8.97), 5.57, z + .06, 51, 5)
    anchors.append(("fx_light_1", w.xyz(-11.68, -14.27, z + 3.), .53))


def seal(w, z):
    """A low gilded roof in the shape of swept wings above the council chamber."""
    w.platform("cornice", 0, 0, 16.23, 8.29, 2.4, z, z + 4.13, "travertine", .26, .85)
    w.platform("weatherstrip", 0, 0, 14.78, 7., 2.75, z + 4.03, z + 4.55, "graphite", .14)
    w.platform("brasswork", 0, 0, 13.89, 6.44, 2.66, z + 4.2, z + 5.53, "brass", .21, .5)
    w.platform("lantern", -3.2, 0, 7.64, 4.01, 2.38, z + 5.4, z + 7.36, "tombac", .19, 1.42)
    w.platform("keel", -3.46, 0, 6.78, .68, .47, z + 7., z + 7.66, "gilt", .14)
    for x in (-7.36, -4.18, -.95):
        for s in (-1, 1):
            w.beam("brass_leaf", (x, .71 * s, z + 7.36),
                   (x - 1.3, 3.98 * s, z + 5.67), .55, .28, "brass")
    for s in (-1, 1):
        for i in range(4):
            w.box("flashing", -8.23 + i * 3.43, s * 4.63, .21, 1.35,
                  z + 5.47, z + 5.78, "bronze")
        w.add(K.prism("wing", [w.xy(x, s * y) for x, y in (
            (12.74, -.12), (7.94, -.12), (2.31, 5.56), (7.77, 4.54))],
            z + 5.47, z + 5.99, "HOUSE"), .57)
    w.box("head", 10.1, 0., 1.71, .46, z + 5.97, z + 6.36, "gilt", .11)


def roof(main, moving, anchors):
    w = Wall(main, P["c"], P["ang"])
    hall = w.at(*P["up"])
    z = P["h1"] + P["h2"]
    hall.platform("upper", 0, 0, 34.68, 13.96, 3.27, 30., z - .61, "shale", .12)
    hall.platform("gutter", 0, 0, 35.35, 14.62, 3.1, z - 2.1, z - 1.36, "graphite")
    hall.platform("frieze", 0, 0, 35.8, 14.87, 3.6, z - 1.37, z + .51, "travertine", .24)
    hall.platform("top", 0, 0, 34.36, 13.5, 3.57, z + .42, z + 1.11, "slate_roof", .21)
    for face, size, n in ((hall.at(0, -13.91), 62., 13), (hall.at(0, 13.9, 180), 61., 12),
                          (hall.at(34.62, 0, 90), 21., 4), (hall.at(-34.61, 0, -90), 21., 4)):
        arcade(face, size, 31.32, z - 1.92, n)
    seal(hall.at(6., -4.34), z + 1.0)
    # Dressed bronze expansion joints run under the peak to the roof drains.
    for x in (-30.3, -23.5, -16.7, -9.9, 22.25, 30.44):
        hall.box("bead", x, -.28, .12, 12.56, z + 1., z + 1.24, "bronze")
    for v in (-12.3, 12.3):
        hall.box("edging", -.36, v, 30.2, .14, z + 1., z + 1.31, "brass")
    # Ridge with a bonded hip at either end. Narrow seams pick up grazing light.
    rear = hall.at(-10.1, 10.06)
    rear.platform("buttress", 0, 0, 16.77, 8.78, 2.14, 30.44, 50.1, "basalt", .23)
    rear.platform("window", 0, 0, 17.12, 9.31, 1.88, 46.13, 49.42, "night_glass")
    rear.platform("drip", 0, 0, 17.75, 9.63, 1.32, 49.19, 50.36, "bronze", .14)
    for i in range(7):
        rear.box("mullion", -14.76 + i * 4.92, -9.4, .38, .32, 46., 49.29, "gilt")
    for side in (-1, 1):
        for i in (-6.14, -2.05, 2.05, 6.14):
            rear.box("mullion", side * 17.15, i, .39, .29, 45.94, 49.23, "brass")
    # Bronze rain breaks step down the shallow slopes above the clerestory.
    for i in range(1, 6):
        f = i / 6
        dx, dy, dz = 17.41 - 13.30 * f, 9.56 - 9.05 * f, 51. + 14.33 * f
        for sign in (-1, 1):
            if not (DAMAGED and sign == 1):
                rear.beam("tile", (-dx, sign * dy, dz), (dx, sign * dy, dz), .18, .19, "bronze")
            rear.beam("tile", (sign * dx, -dy, dz), (sign * dx, dy, dz), .18, .19, "bronze")
    # The eaves meet the long stone wall at the north of the court.
    rear.platform("foot", 0, 5.8, 16.54, 2.9, 2.21, 0., 45.8, "shale", .3)
    rear.platform("sill", 0, 5.8, 16.76, 3.14, 2.05, 31.2, 33.3, "travertine", .32)
    arcade(rear.at(0, 8.7, 180), 26.94, 2.4, 31.35, 6)
    # The north gallery is visible when rotating the 3D camera. Two
    # balconies flank the falcon overlooking the rear of the council hall.
    north = rear.at(0., 8.8, 180)
    for s in (-1, 1):
        wing = north.at(9.28 * s, 0)
        arcade(wing, 9.94, 33.4, 45.26, 3)
        wing.platform("ledge", 0, -1.02, 5.53, 1.65, .71, 33.11, 33.95, "travertine", .14)
        wing.box("balustrade", 0., -2.44, 4.96, .24, 35., 35.32, "brass")
        for i in range(-2, 3):
            wing.box("post", i * 2.38, -2.44, .14, .14, 33.91, 35.2, "bronze")
        north.relief("wing", [(0, 38.72), (s * .94, 38.14), (s * 4.11, 42.07),
                              (s * 1.55, 41.36), (0, 40.12)], -1.64, -1.27, "gilt", .06)
    north.relief("shield", [(-4.1, 44.), (4.1, 44.), (3.34, 37.09), (0., 34.21),
                            (-3.34, 37.09)], -1.42, .48, "HOUSE", .08, .42)
    north.box("head", 0, -1.53, .42, .25, 37.16, 41.24, "gilt")
    north.box("architrave", 0., -.61, 15.26, .71, 45.18, 46.14, "travertine", .12)
    peak = 65.33
    canopy = rear.solid("hip", [[(u * x, v * y, h) for u, v in (
        (-1, -1), (1, -1), (1, 1), (-1, 1))]
        for x, y, h in ((17.88, 9.82, 50.33), (17.41, 9.56, 51.), (4.11, .51, peak))],
                        "slate_roof", .13)
    for side in (-1, 1):
        for i in range(-3, 4):
            if DAMAGED and side > 0 and i in (-1, 0, 1):
                continue
            edge = "gilt" if abs(i) == 3 else "bronze"
            rear.beam("standing_seam", (i * 5.79, side * 9.62, 50.98),
                      (i * 1.37, side * .51, peak + .07), .41, .47, edge)
        rear.beam("flashing", (side * 17.47, 0., 51.), (side * 4.13, 0., peak + .12),
                  .32, .36, "bronze")
    rear.box("ridge", 0, 0, 4.67, .91, peak - .48, peak + .71, "brass", .25)
    if DAMAGED:
        def slope(x, y):
            v = (y - rear.centre[1]) * rear.c - (x - rear.centre[0]) * rear.s
            return peak - (v - .51) * (peak - 51) / 9.05
        K.hole(main, [canopy], rear.xy(.2, 5.4), 3.48, slope, 23, depth=6.9,
               panel=("slate_roof", "bronze"), rib="gilt")
    # Clear all roofs even if the wind blows the pennant back towards the hall.
    p = hall.xyz(28.84, 5.43, z + 1.02)
    standard(main, moving, 0, p, 10.44, 7.95, 4.17, 7.)
    hall.drum("foot", 28.84, 5.43, [(1.55, z + 1.), (.67, z + 2.62)], "brass", 10)
    hall.platform("grille", 27., -6., 4.02, 4.26, 1.2, z + .84, z + 1.37, "bronze")
    for i in range(5):
        hall.box("louvre", 27., -9.2 + i * 1.59, 3.43, .48, z + 1.3, z + 1.71, "graphite")


if __name__ == "__main__":
    run(KEY, [("Cliff gallery", shell), ("Terrace", terrace), ("Council chamber", roof)],
        nodes={"main": "palace", "flag_0_0": "through flag_0_4, the terrace pennant"},
        anchors={"fx_light_0": "gate", "fx_light_1": "lanterns",
                 "fx_work_0": "gate sconces as the palace charges"}, palette=SLATE)
