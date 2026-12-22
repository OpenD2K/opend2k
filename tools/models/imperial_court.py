"""Stone galleries and the ceremonial entrance of the Imperial palace.

The courses turn with the foundations. Each lantern bay is built in the
sloping wall's coordinates so its sill, jambs and sun hood keep the same
reveal all the way up. Dimensions use 32 model units per tile.
"""
import math

import imperial_starship as S
from export_house_marks import Face
import reimagined_insignia as insignia


def wall(face):
    p = S.PALACE
    angle = math.radians(p["ang"] + 90 * face)
    c, s = math.cos(angle), math.sin(angle)
    x, y = p["c"]

    def point(u, r, z):
        return x + u * c + r * s, y + u * s - r * c, z

    return point


def entrance(out):
    south = wall(0)
    centre = 5.

    def block(name, x, r0, r1, width, lo, hi, mat, taper=1., shade=None):
        def ring(z, k):
            return [south(x + centre + u * width * k / 2, r, z)
                    for u, r in ((-1, r0), (-1, r1), (1, r1), (1, r0))]
        out.append(S.loft("gate_" + name, [ring(lo, 1.), ring(hi, taper)], mat, house=shade))

    # A short processional stair. The dark edge between the leaves lets the
    # entrance read at distance even in the darkest player colours.
    for j in range(5):
        rt = 44.6 - j * .9
        block("step%d" % j, 0, rt - 1.8, rt, 10.1 - j * .36, .12, .46 + .42 * j, "hk_sand")
        block("runner%d" % j, 0, rt - 1.08, rt + .02, 4.2, .38 + .42 * j, .54 + .42 * j, "HOUSE", shade=.4)
    block("vestibule", 0, 32., 39.9, 12., .9, 9.2, "ip_bronze", .87)
    block("shadow", 0, 39.7, 40.1, 7.6, 2., 8.6, "ip_hall")
    for suffix, side in (("l", -1), ("r", 1)):
        block("leaf_" + suffix, side * 1.56, 39.9, 40.22, 2.92, 2.12, 7.35, "HOUSE", shade=.60)
        block("leaf_stile_" + suffix, side * .33, 40.2, 40.4, .18, 2.2, 7.35, "ip_gold_dk")
        block("buttress_" + suffix, side * 5.26, 32.5, 40.9, 2.8, .26, 9.72, "hk_sand_dk", .7)
        block("foot_" + suffix, side * 5.26, 38., 41.15, 3.2, .65, 2., "hk_sand", .95)
        block("standard_" + suffix, side * 5.26, 40.81, 41.07, 1.61, 2., 9., "HOUSE", .74, .82)
        block("cap_" + suffix, side * 5.26, 40.4, 41.15, 1.88, 8.6, 9.3, "ip_trim", .85)
    block("lintel", 0, 33., 41.5, 13., 8.36, 9.94, "hk_sand", .89)
    block("lintel_shadow", 0, 39.4, 41.54, 9.9, 8.7, 9.45, "ip_bronze")
    block("lintel_gilt", 0, 39.5, 41.63, 12., 9.68, 9.96, "ip_trim")
    block("fanlight", 0, 40., 40.34, 5.9, 7.56, 7.96, "ip_window")
    for j in range(-2, 3):
        block("mullion%d" % j, j * 1.17, 40.19, 40.38, .14, 7.52, 8.17, "ip_gold_dk")
    # Bronze plaque with the same lion relief used on the Imperial tank.
    block("pediment", 0, 38., 41.76, 5.88, 8.42, 12.22, "ip_gold_dk", .7)
    block("seal", 0, 41.65, 41.87, 5.3, 8.69, 12., "ip_lacq_c", .72)
    block("crest", 0, 37.6, 42.12, 4.85, 12.01, 12.58, "hk_sand")
    lion = Face()
    insignia.lion(lion)
    for i, (z, colour, path) in enumerate(lion.layers):
        plate = [south(centre + x * .91, 41.84 + z * 2.4, 10.35 - y * .93) for x, y in path]
        material = {"straw": "ip_trim", "ivory": "hk_sand", "indigo": "ip_lacq_a"}[colour]
        out.append(S.prism(f"gate_relief_{i}", plate, S.sub(south(0, .15, 0), south(0, 0, 0)), material))
    for j in (-1, 1):
        block("sconces%d" % j, j * 5.26, 40.98, 41.4, .94, 6.56, 8.3, "ip_lantern", .74)
        block("shield%d" % j, j * 5.26, 40.96, 41.54, 1.23, 8.3, 8.68, "ip_gold_dk")
    return south(centre, 40.88, 7.63)


def galleries(damage):
    out = []
    p = S.PALACE
    for face in range(4):
        point = wall(face)
        hw, r = (p["half"], p["depth"]) if face % 2 == 0 else (p["depth"], p["half"])
        for tier, count in enumerate([9, 7, 5]):
            lo = p["h"] * tier / 3.
            height = p["h"] / 3.
            base = 1. - (1. - p["top"]) * tier / 3.
            delta = (1. - p["top"]) / 3. - .035
            pitch = 2 * hw * (base - delta * .67) / count
            tag = f"court_{face}_{tier}_"

            def ledge(name, centre, width, z, end, depth, mat, shade=None, inset=.03, taper=1.):
                def corners(h, k):
                    mid = r * (base - delta * h / height)
                    return [point(centre + sign * .5 * width * k, mid + offset, lo + h)
                            for sign, offset in [(-1, inset), (-1, depth), (1, depth), (1, inset)]]
                out.append(S.loft(tag + name, [corners(z, 1.), corners(end, taper)], mat, house=shade))

            # Each belt caps the window row and throws a narrow shadow.
            ledge("reveal", 0, hw * (base - delta) * 1.94, 10.57, 11.14, .35, "ip_bronze", inset=-.54)
            ledge("crown", 0, hw * (base - delta) * 2.02, 11.15, 11.62, .76, "hk_sand", inset=-.42)
            for i in range(count):
                x = (i - count // 2) * pitch
                if face == 0:
                    if tier == 0 and abs(x - 5) < 8.4:
                        continue
                    if any(tier == n and abs(x - u) < radius + 1 for n, u, _, _, radius, _ in damage):
                        continue
                # Each run of three alternates one tall recessed lantern with
                # shallow carved panels. The sunlit side has fewer open bays.
                narrow = (i - count // 2 + tier) % 3 != 0
                blind = (face & 1 and narrow) or (face == 0 and tier == 0 and i in (0, count - 1))
                lit = (7 * i + 2 * face + tier) % 5 in (1, 2) and (not damage or i % 2 == 0)
                w = min(3.64, pitch * .56) * (.86 if narrow else 1.15)
                ledge(f"frame_{i}", x, w + 1.15, 2.45, 10.02, .44, "hk_sand_dk", inset=-.28, taper=.71)
                if blind:
                    ledge(f"stela_{i}", x, w + .37, 2.98, 9.79, .78, "hk_sand", inset=.4, taper=.72)
                    ledge(f"slot_{i}", x, w * .26, 4.29, 8.86, .87, "ip_bronze", inset=.46, taper=.88)
                else:
                    ledge(f"recess_{i}", x, w, 3.08, 9.78, .62, "ip_hall", inset=.26, taper=.72)
                    ledge(f"glass_{i}", x, w * .66, 3.3, 8.94, .68, "ip_lantern" if lit else "ip_bronze",
                          inset=.42, taper=.72)
                    ledge(f"transom_{i}", x, w * .83, 7.72, 8.16, .78, "ip_gold_dk", inset=.45)
                    ledge(f"sill_{i}", x, w + 1.33, 2.27, 3.52, .98, "hk_sand", inset=-.16, taper=.82)
                    if not narrow:
                        ledge(f"baffle_{i}", x, .38, 3.26, 8.86, .81, "ip_lacq_a", inset=.55)
                        ledge(f"grate_{i}", x, w * .65, 4.9, 5.24, .81, "ip_gold_dk", inset=.48)
                ledge(f"hood_{i}", x, w + .42, 9.37, 10.23, 1.18, "hk_sand", inset=-.12, taper=1.12)
            # Flanking ribs and diagonal jambs show how the wall carries the
            # terrace above. The open slots break up the gold on the lit face.
            for j in range(count - 1):
                u = (j + .5 - count // 2) * pitch
                if face == 0:
                    if tier == 0 and abs(u - 5) < 7.4:
                        continue
                    if any(tier == n and abs(u - centre) < radius for n, centre, _, _, radius, _ in damage):
                        continue
                ledge(f"rib_{j}", u, 1.76, 1.8, 10.34, 1.04, "hk_sand", inset=-.36, taper=.50)
                ledge(f"shoe_{j}", u, 2.21, 1.56, 2.65, 1.22, "hk_sand_dk", inset=-.35, taper=.87)
                if (tier + j) % 2:
                    ledge(f"inlay_{j}", u, .61, 4.55, 9.76, 1.20, "ip_gold_dk", inset=.89, taper=.66)
            # Deep bed for the sun-worn lintel. Its dark band sits below the
            # brighter projecting course and continues around all four corners.
            ledge("lip", 0, hw * (base - delta) * 2.071, 10.5, 11., 1.08, "ip_bronze", inset=-.72)
            ledge("sun", 0, hw * (base - delta) * 2.08, 11., 11.46, 1.27, "ip_gold_c", inset=-.58)
            # Narrow sandstone piers hold the cornices up at the corners.
            for sign in (-1, 1):
                def pier(piece, width, reach, low, high, mat):
                    def row(z):
                        k = base - delta * z / height
                        return [point(sign * (hw * k - offset), r * k + d, lo + z)
                                for offset, d in ((width, -.33), (width, reach), (.32, reach), (.32, -.33))]
                    out.append(S.loft(f"{tag}{piece}_{sign}", [row(low), row(high)], mat))
                pier("corner", 2.5, .88, .38, 10.6, "hk_sand")
                if tier != 2:
                    pier("pylon", 2.24, 1.64, .70, 9.46, "hk_sand_dk")
                    pier("stripe", 2.42, 1.81, 2.48, 3.07, "ip_gold_c")
                pier("cap", 2.86, 1.01, 9.34, 10.8, "hk_sand_dk")
                pier("gilt", 2.85, 1.11, 9.55, 9.92, "ip_trim")
    lamp = entrance(out)
    return out, lamp
