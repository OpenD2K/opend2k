"""Visible finishes and fabric for the field uniforms' carried props.

Sizes are local to the carry or wrist node. A loft along Y uses Z first and X
second, so the round forms and the little inset panels use one centre line.
"""

import numpy as np

import infantry_kit as K


def band(u, mat, y, z, r, width, bevel=.05, shape=2.0, n=14):
    a, b = y - width/2, y + width/2
    edge = min(bevel, width*.38)
    u.loft(mat, [(a, z, 0, r-edge, r-edge, shape), (a+edge, z, 0, r, r, shape),
                 (b-edge, z, 0, r, r, shape), (b, z, 0, r-edge, r-edge, shape)], "y", n=n)


def trooper(u):
    # Sun-faded graphite, a chipped enamel panel and narrow bright edges. Keep
    # the big round silhouette legible even when the house colour is very dark.
    z = 1.05
    u.on("rifle")
    band(u, "basalt", .81, z, .965, 10.37, .1)
    band(u, "ceramic", -2.29, z, 1.005, 2.64, .095, 2.25)
    band(u, "iron", 1.93, z, 1.023, 5.57, .15, 2.47)
    for a in (-2.97, -2.74, -1.41, -.85, 3.28, 4.29):
        band(u, "seal", a, z, 1.049, .117, n=12)
    for a in (-3.54, -.67, 3.68, 4.78):
        band(u, "burnish" if a == 4.78 else "tarnish", a, z, 1.097, .185)
    for a, end in ((-3.98, -1), (5.54, 1)):
        band(u, "basalt", a, z, 1.235, 1.11, .13, 2.23)
        band(u, "iron", a-end*.27, z, 1.264, .36)
        band(u, "tarnish", a+end*.36, z, 1.242, .143)
        band(u, "burnish", a+end*.542, z, 1.106, .134, .04)
        band(u, "seal", a+end*.591, z, .981, .088)
        # Recessed appearance from a dark concentric face and narrow glints.
        band(u, "iron", a+end*.634, z, .809, .042)
        band(u, "pitch", a+end*.658, z, .735, .022)
    band(u, "ochre", 4.21, z, 1.063, .154)
    band(u, "ochre", 3.99, z, 1.064, .071)
    for s in (-1, 1):
        u.faceplate("ceramic", (s*.974, 1.19, z+.02), (3.53, .32, 1.38), rz=-s*90, n=12)
        u.faceplate(.84, (s*1.133, 1.17, z+.06), (3.08, .162, 1.094), rz=-s*90, n=12)
        u.faceplate("basalt", (s*1.211, .68, z+.06), (1.25, .085, .66), rz=-s*90)
        for k in (-1, 0, 1):
            u.box("ochre", (1.265*s, .68+.32*k, z+.06), (.056, .14, .435), rx=-19)
        u.box("chalk", (1.223*s, 2.03, z-.07), (.045, .58, .094))
        for y in (-2.27, -2.03, -1.79):
            u.faceplate("seal", (.983*s, y, z), (.16, .125, .94), rx=-14, rz=-s*90)
    u.faceplate("ceramic", (0, 1.19, 2.035), (1.04, .27, 4.76), rx=90)
    u.faceplate(.68, (0, .48, 2.179), (.65, .088, 2.19), rx=90)


def beacon(u):
    # A portable sand marker with a flared base and a battered protective cowling.
    u.on("rifle")
    z = .95
    band(u, "iron", .25, z, .81, 8.82, .15, 3.1)
    band(u, "basalt", -4.92, z, 1.51, 2.66, .32, 3.85)
    band(u, "tarnish", -3.69, z, 1.35, .29, .078, 3.7)
    band(u, "iron", -6.09, z, 1.47, .364, .093, 3.7)
    band(u, "seal", -6.27, z, 1.27, .113, .039, 3.55)
    u.faceplate(.93, (0, -6.34, z), (1.87, .17, 1.92), rz=180, n=12)
    for s in (-1, 1):
        u.faceplate("ceramic", (s*1.49, -4.92, z), (1.75, .21, 2.04), rz=-s*90)
        u.box("ochre", (s*1.61, -4.89, z), (.094, .39, 1.38), rx=18)
    for a in (-2.86, .32, 2.72):
        band(u, "binding", a, z, .92, .57, .065, 3.2)
        band(u, "webbing", a, z, .949, .31, .035, 3.18)
    for a in (3.47, 3.81):
        band(u, "ochre", a, z, .859, .158, .033, 3.14)
    u.loft("basalt", [(4.16, z, 0, .79, .79, 3), (4.72, z, 0, 1.54, 1.54, 3.72),
                      (5.17, z, 0, 1.61, 1.61, 3.85)], "y", n=12)
    band(u, "iron", 5.12, z, 1.646, .224, .068, 3.84)
    u.faceplate("seal", (0, 5.24, z), (2.43, .22, 2.43), ry=45)
    for k in (-1, 0, 1):
        u.box("webbing", (.467*k, 5.36, z), (.18, .088, 1.19), ry=17)
    # The indicator on the flash node still blinks on the authored frames.
    u.faceplate("basalt", (0, -1.3, 1.68), (1.36, .35, 1.55), rx=90)
    u.faceplate("tarnish", (0, -1.3, 1.84), (1.168, .17, 1.24), rx=90)
    u.tube("binding", (0, -3.48, -.77), (0, .74, -.77), .306, n=10)
    for y in (-3.38, .68):
        u.tube("iron", (0, y, -.77), (0, y, .49), .173, n=10)
        u.tube("tarnish", (0, y-.095, -.77), (0, y+.095, -.77), .331, n=10)


# Field light infantry, in local pixels from the trigger hand. The hub
# stays on the carried frame so both renderers measure the same tip. The
# rotor inherits it and turns around the line through this point.
ROTARY_TIP = (0., 7.72, .258)


def rotary(u):
    _, end, z = ROTARY_TIP
    u.on("rifle")
    # Short stock with a padded heel and a worn steel spine.
    u.loft("basalt", [(-2.51, -.18, 0, .63, .37, 3.5), (-2.19, -.16, 0, .63, .37, 3.5),
                       (-1.10, .16, 0, .38, .32, 3), (-.18, .24, 0, .43, .37, 3)], "y")
    u.faceplate("seal", (0, -2.54, -.18), (.86, .32, 1.39), rz=180)
    u.faceplate("iron", (0, -1.32, .458), (.56, .19, 1.76), rx=99)
    u.faceplate("binding", (0, -.05, -.74), (.506, .64, 1.46), rx=-11)
    u.faceplate("basalt", (0, -.057, -1.327), (.596, .606, .138))
    # Tapered case with two visible fasteners, a compact sight and a
    # side service hatch. Keep the colour on a single enamel inlay.
    u.loft("basalt", [(-.72, .21, 0, .44, .36, 3), (-.48, .26, 0, .62, .545, 3.5),
                       (1.85, .26, 0, .62, .545, 3.5), (2.43, z, 0, .46, .414, 3)], "y", n=12)
    u.faceplate("seal", (0, .66, .91), (.64, .18, 2.32), rx=90)
    u.faceplate("iron", (0, .34, 1.072), (.51, .28, .96), rx=90)
    u.faceplate("polar", (0, .831, 1.07), (.29, .039, .135))
    for side in (-1, 1):
        u.faceplate("iron", (side*.524, .79, z), (2.25, .143, .714), rz=-90*side)
        u.faceplate("indigo", (side*.59, .66, z), (1.68, .067, .53), rz=-90*side)
        for y in (-.166, 1.7):
            u.tube("seal", (side*.575, y, z), (side*.628, y, z), .089, n=8)
        for k in range(3):
            u.box("ochre", (side*.633, .65+.19*k, z), (.04, .094, .344), rx=-25)
    # A drum beneath the feed. A shallow recess leaves room at both grips.
    u.faceplate("basalt", (0, 1.43, -.41), (.93, .69, .66))
    for r, w, mat in ((.746, 1., "basalt"), (.638, 1.076, "iron"), (.552, 1.12, "seal")):
        u.tube(mat, (-w/2, 1.43, -.941), (w/2, 1.43, -.941), r, n=14)
    # A shutter over the winding mechanism, and a few cartridge ends
    # showing in the crescent beneath it.
    for side in (-1, 1):
        for k in range(-2, 3):
            y, h = 1.43+.409*np.sin(k*.555), -.941-.409*np.cos(k*.555)
            u.tube("tarnish", (side*.53, y, h), (side*.585, y, h), .087, n=8)
        u.faceplate("ceramic", (side*.565, 1.43, -.77), (.841, .13, .664), rz=-side*90)
        u.faceplate("burnish", (side*.637, 1.43, -.88), (.495, .071, .153), rz=-side*90)
        u.faceplate("indigo", (side*.363, -1.676, -.035), (1.092, .081, .454), rx=14, rz=-side*90)
    band(u, "indigo", 3.06, z, .421, 1.819, .07, 2.75, 12)
    for y in (2.52, 2.76, 3.57, 3.81):
        band(u, "basalt", y, z, .434, .091, .022, 2.75, 10)
    # Bell and fixed centre pin. Clear the support glove before widening.
    band(u, "basalt", 4.405, z, .815, .802, .132)
    band(u, "tarnish", 4.154, z, .827, .122, .022)
    band(u, "ceramic", 4.491, z, .845, .532, .072)
    for k in range(10):
        u.put("pitch", box=((0, 4.48, .846), (.161, .306, .046)),
              tm=K.translate((0, 0, z)) @ K.rot_y(k*36))
    band(u, "seal", 4.772, z, .746, .188)
    u.tube("pitch", (0, 4.79, z), (0, end, z), .184, n=10)
    u.on("rotor")
    for k in range(6):
        a = (k+.5)*np.pi/3
        x, h = .485*np.cos(a), z+.485*np.sin(a)
        u.tube("iron", (x, 4.75, h), (x, end-.295, h), .171, n=8)
        u.tube("basalt", (x, end-.32, h), (x, end-.054, h), .181, n=10)
        u.tube("burnish", (x, end-.06, h), (x, end, h), .183, n=10)
        u.tube("pitch", (x, end-.003, h), (x, end+.007, h), .126, n=10)
    band(u, "basalt", 5.09, z, .684, .169, .035)
    band(u, "basalt", 6.944, z, .721, .416, .083)
    band(u, "tarnish", 7.025, z, .738, .145, .022)
    for angle in (0, 120, 240):
        u.put("ochre", box=((0, 6.927, .73), (.207, .263, .042)),
              tm=K.translate((0, 0, z)) @ K.rot_y(angle))

    # A narrow incandescent core through the rotor and three short gas jets.
    # This entire node scales with the rifle recoil in both firing stances.
    u.on("flash")
    u.put("flash_core", fx=True, axis="y", segs=9,
          loft=[(0., 0, 0, .37, .37), (.67, .02, 0, .63, .56),
                (1.66, -.03, 0, .49, .42), (3.92, .05, -.12, .023, .017)])
    for angle, length, radius in ((9, 2.6, 1.33), (145, 3.17, 1.11), (241, 2.02, 1.43)):
        u.put("flash_jet", fx=True, axis="y", segs=7, tm=K.rot_y(angle),
              loft=[(.05, .39, 0, .16, .15), (.84, .54, .02, .38, .32),
                    (1.27, .73, -.05, .22, .19), (length, radius, .18, .017, .015)])


def livery(suit):
    # Faded paint on the worn metal. Three related colourways with a small
    # asymmetric maker's mark, readable on the near side in the walk cycle.
    suit.on("rifle")
    edge = "tarnish" if suit.desert or suit.guard else "iron"
    colour = "leather" if suit.desert else "basalt" if suit.guard else "ceramic"
    for s in (-1, 1):
        suit.faceplate("iron", (s*.412, .91, .195), (2.43, .127, .755), rz=-s*90, n=12)
        suit.faceplate(colour, (s*.475, 1.19, .228), (1.42, .103, .494), rz=-s*90)
        for k in (-1, 0, 1):
            suit.box("tarnish" if suit.desert else "glint" if suit.guard else "ochre",
                     (s*.531, 1.51+.16*k, .233), (.034, .078, .266), rx=20)
        suit.box("seal", (s*.466, .364, .119), (.041, .72, .134))
    for a in (2.34, 4.65):
        band(suit, edge, a, .261, .577, .144, .033, 2.54, 10)
    band(suit, "binding" if suit.desert else .65, 4.38, .259, .574, .237, .03, 2.54, 10)


def dress(suit, retained):
    key = suit.key
    if key == "LIGHT_INF":
        rotary(suit)
    elif key in ("FREMEN", "SARDAUKAR"):
        livery(suit)
    elif key == "TROOPER":
        trooper(suit)
    elif key == "THUMPER":
        beacon(suit)
    elif key == "SABOTEUR":
        suit.on("forearm.L")
        # A compact green signal under glass, set into the forearm cuff.
        suit.faceplate("seal", (-.41, 1.69, .83), (1.11, .33, .91), rx=90, ry=-24)
        suit.put("tarnish", loft=[(0, 0, 0, .456, .438), (.16, 0, 0, .441, .415),
                                 (.21, 0, 0, .395, .392)], axis="z", segs=12,
                 tm=K.translate((-.46, 1.69, .88)) @ K.rot_y(-24))
    for p in retained:
        bone, mat = p["bone"], p["mat"]
        if key == "LIGHT_INF" and (bone == "flash" or (bone == "rifle" and not p.get("fx"))):
            continue
        if bone == "rifle" and key in ("FREMEN", "SARDAUKAR"):
            # Shared proportions at the palm. The previous per-costume
            # exaggeration would pass through the fingers of the new rig.
            p = dict(p, tm=K.translate((0, 0, .11)) @ np.diag((1.351, 1., 1.113, 1.)),
                     mat="indigo" if mat == "gun_blue" else "basalt")
        if key == "SABOTEUR" and mat == "lamp":
            p = dict(p, ball=((0, 0, 0), (.315, .314, .129)), segs=12,
                     tm=K.translate((-.55, 1.69, 1.06)) @ K.rot_y(-24))
        if key == "THUMPER" and mat in ("lamp_off", "lamp"):
            p = dict(p, tm=K.translate((0, 0, .586)))
        if bone == "rifle" and key in ("TROOPER", "THUMPER") and not p.get("fx"):
            if key == "THUMPER":
                if mat != "lamp_off":
                    continue
            elif "box" not in p or mat != "gun" or p["box"][0][2] > 0:
                continue
        if key == "ENGINEER" and mat in ("case", "case_dark"):
            from infantry_actor import wrist_bind
            s = 1 if bone.endswith("R") else -1
            wrist = "wrist"+bone[-2:]
            origin = np.linalg.inv(wrist_bind(s))
            if mat == "case_dark":
                for a in (-.76, .76):
                    suit.on(wrist)
                    suit.put(mat, box=((-.53*s, 3.87, a), (.34, .91, .21)), tm=origin)
                p = dict(p, bone=wrist, box=((-.53*s, 3.46, 0), (.44, .44, 1.71)), tm=origin)
            else:
                p = dict(p, bone=wrist, tm=origin @ K.translate((-.53*s, .61, 0)) @ p.get("tm", np.eye(4)))
        elif key == "GRENADIER" and bone == "forearm.R" and mat == "gren":
            p = dict(p, bone="wrist.R", ball=((0, .85, .72), p["ball"][1]))
        yield p
