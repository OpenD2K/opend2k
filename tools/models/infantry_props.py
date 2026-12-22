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
ROTARY_TIP = (0., 8.15, 0.)
CROSS_GRIP = (-.69, 2.67, 1.995)
GRIP_ANGLE = 74
FEED_IN = (.47, 2.06, -.94)
FEED_OUT = (2.98, -1.34, .18)
LINK_STEP = .63
LINKS = tuple(f"feed{i:02}" for i in range(16))


def rotary(u):
    _, end, z = ROTARY_TIP
    u.on("rifle")
    # The load hangs from a crossbar. A short counterweight and rear
    # handgrip leave the space under the elbow open in profile.
    u.faceplate("binding", (0, -.194, -.59), (.512, .6, 1.94), rx=-11)
    u.faceplate("basalt", (0, -.26, -1.455), (.49, .498, .137))
    u.loft("basalt", [(-.975, .286, 0, .344, .357, 3.2), (-.76, .25, 0, .512, .495, 3.4),
                       (.31, .23, 0, .54, .58, 3.4), (.71, .12, 0, .64, .61, 3)], "y", n=12)
    band(u, "iron", -.638, .28, .562, .173, shape=3.0, n=12)
    band(u, "seal", -.883, .26, .415, .120, shape=3.1, n=12)
    # Two armoured cheeks sit proud of the long, slightly humped body.
    u.loft("iron", [(.27, .02, 0, .66, .56, 3.2), (.89, .04, 0, .91, .682, 4),
                     (2.12, .02, 0, .97, .67, 4), (3.98, 0, 0, .735, .59, 3.3),
                     (4.72, 0, 0, .73, .62, 3.2)], "y", n=12)
    u.loft("basalt", [(.85, .91, .095, .166, .35, 3), (2.03, .951, .095, .193, .442, 3.5),
                      (4.11, .934, .054, .39, .404, 3.5), (4.68, .68, 0, .211, .317, 3)], "y", n=10)
    u.faceplate("iron", (.046, 3.78, 1.244), (.58, .173, .868), rx=95)
    u.faceplate("seal", (.05, 4.227, 1.16), (.45, .138, .191))
    u.faceplate("seal", (0, 1.26, .92), (.84, .19, 1.26), rx=90)
    u.faceplate("basalt", (0, 1.07, 1.03), (.66, .14, .93), rx=90)
    for s in (-1, 1):
        u.faceplate("seal", (s*.655, 1.64, .05), (2.39, .142, 1.27), rz=-s*90, n=12)
        u.faceplate("indigo", (s*.722, 1.64, .09), (2.165, .133, 1.05), rz=-s*90, n=12)
        u.faceplate("iron", (s*.776, 1.77, .12), (1.66, .064, .75), rz=-s*90)
        for k in range(5):
            u.box("pitch", (s*.817, 1.23+.206*k, .127), (.045, .117, .407), rx=-22)
        for y in (.78, 2.46):
            u.tube("tarnish", (s*.758, y, .185), (s*.846, y, .185), .076, n=8)
        u.faceplate("basalt", (s*.61, 3.73, -.13), (1.45, .12, .77), rz=-s*90)
        u.faceplate("tarnish", (s*.661, 3.87, -.17), (.44, .093, .63), rz=-s*90)
        u.box("seal", (s*.715, 3.94, -.17), (.036, .081, .45))
        u.box("tarnish", (s*.574, -.27, .28), (.037, .60, .12))
    grip = K.translate(CROSS_GRIP) @ K.rot_z(-GRIP_ANGLE)
    def handle(x):
        return (grip @ [x, 0, 0, 1])[:3]
    u.tube("binding", handle(-.98), handle(.98), .268, n=10)
    for s in (-1, 1):
        x, y, _ = handle(s*.98)
        u.tube("iron", (-.484, y, .31), (x, y, 2.035), .172, n=8)
        u.tube("tarnish", handle(s*.81), handle(s*1.052), .289, n=10)
    # The throat broadens into the jacket. Narrow slits and worn rings
    # mark its stationary section. Only the recessed flutes and nose turn.
    band(u, "seal", 4.65, z, .815, .56, .082, 2.66)
    band(u, "iron", 5.045, z, .884, .63, .078, 2.44, 16)
    band(u, "tarnish", 4.863, z, .893, .087, .016, 2.4, 16)
    band(u, "basalt", 5.7, z, .824, .98, .075, n=16)
    for i in range(10):
        u.put("pitch", box=((0, 5.756, .818), (.145, .568, .04)), tm=K.rot_y(i*36))
    band(u, "iron", 6.166, z, .851, .189, .036, n=16)
    band(u, "pitch", 6.268, z, .754, .154, .026)
    u.tube("pitch", (0, 6.22, z), (0, end, z), .256, n=10)
    u.on("rotor")
    for k in range(6):
        a = (k+.5)*np.pi/3
        x, h = .517*np.cos(a), z+.517*np.sin(a)
        u.tube("iron", (x, 6.235, h), (x, end-.244, h), .207, n=10)
        u.tube("basalt", (x, end-.38, h), (x, end-.064, h), .213, n=10)
        u.tube("burnish", (x, end-.072, h), (x, end, h), .21, n=10)
        u.tube("pitch", (x, end-.004, h), (x, end+.007, h), .164, n=10)
    band(u, "basalt", 7.535, z, .798, .572, .074, n=16)
    band(u, "tarnish", 7.351, z, .807, .113, .024, n=16)
    band(u, "seal", 7.791, z, .74, .096, .022)
    # Flexible segmented feed from the receiver to a belt cassette. Each
    # link covers the joint beneath it and has a narrow raised outer rib.
    u.on("rifle")
    u.faceplate("basalt", (.32, 2.08, -.8), (1.14, .995, .624), rx=90)
    u.faceplate("iron", FEED_IN, (.94, .36, .86), rx=-90)
    u.on("chest")
    u.faceplate("webbing", (2.1, -1.63, .51), (1.47, 1.44, 1.56), rz=-90)
    u.faceplate("binding", (2.74, -1.59, .66), (1.45, .28, 1.19), rz=-90)
    u.faceplate("basalt", FEED_OUT, (.84, .61, .836))
    u.faceplate("tarnish", (2.90, -1.94, .7), (.28, .075, .35), rz=-90)
    for i, name in enumerate(LINKS):
        u.on(name)
        if i+1 == len(LINKS):
            band(u, "seal", .013, 0, .404, .44, shape=3.32, n=8)
            continue
        u.loft("seal", [(-.126, 0, 0, .404, .318, 4), (.772, 0, 0, .404, .318, 4)], "y", n=8)
        u.loft("iron" if i % 4 else "basalt",
               [(.035, 0, 0, .413, .328, 4), (.12, 0, 0, .467, .443, 4),
                (.459, 0, 0, .467, .443, 4), (.54, 0, 0, .414, .33, 4)], "y", n=8)
        for s in (-1, 1):
            u.box("tarnish", (0, .297, s*.468), (.462, .241, .045))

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
