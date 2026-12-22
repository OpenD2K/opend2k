"""Masonry, metalwork, textiles and export conventions shared by the Great Houses.

Dimensions are in 1/32 tile units. Each facade is a local coordinate frame.
Along a wall is x, towards the interior is y, height above the sand is z.
"""
import math
import random
from pathlib import Path
import sys
import tempfile

import bmesh

import building_common as BC

K = BC.K
DAMAGED = "--damaged" in sys.argv

# sRGB in the sun, metal fraction, roughness, weathering class. The dark
# stained bronze and the warm, freshly rubbed edges weather differently.
PALETTE = {
    "travertine": ((.83, .78, .68), .00, .72, "paint"),
    "ashlar": ((.65, .60, .54), .00, .79, "paint"),
    "quartz": ((.86, .79, .65), .02, .62, "paint"),
    "basalt": ((.29, .26, .24), .04, .81, "paint"),
    "shale": ((.39, .36, .34), .02, .74, "paint"),
    "graphite": ((.21, .22, .23), .39, .54, "steel"),
    "brass": ((.78, .54, .24), .72, .38, "steel"),
    "bronze": ((.46, .32, .19), .63, .51, "steel"),
    "tombac": ((.63, .38, .20), .68, .39, "steel"),
    "gilt": ((.91, .68, .31), .76, .32, "steel"),
    "night_glass": ((.10, .145, .19), .30, .18, "glass"),
    "amber_glass": ((.42, .30, .16), .17, .24, "glass"),
    "lamp_glass": ((.99, .70, .31), .05, .20, "glass"),
    "sooted": ((.09, .075, .07), .06, .94, "dark"),
}

GLOW = {"lamp_glass": (.98, .51, .13), "amber_glass": (.24, .12, .04)}


class Wall:
    def __init__(self, parts, centre, heading):
        self.parts, self.centre, self.heading = parts, centre, heading
        self.c, self.s = BC.unit(heading)

    def xy(self, x, y):
        return (self.centre[0] + x * self.c - y * self.s,
                self.centre[1] + x * self.s + y * self.c)

    def xyz(self, x, y, z):
        return (*self.xy(x, y), z)

    def at(self, x, y, turn=0):
        return Wall(self.parts, self.xy(x, y), self.heading + turn)

    def add(self, obj, shade=None):
        self.parts.append(K.house(obj, shade) if shade is not None else obj)
        return obj

    def box(self, name, x, y, dx, dy, z0, z1, mat, bevel=0., top=1., shade=None):
        """Half-widths match K.obox."""
        return self.add(K.obox(name, self.xy(x, y), self.heading, dx, dy, z0, z1,
                              mat, bevel, top), shade)

    def beam(self, name, a, b, w, h, mat, bevel=0., shade=None):
        return self.add(K.beam(name, self.xyz(*a), self.xyz(*b), w, h, mat, bevel), shade)

    def tube(self, name, a, b, r, mat, n=8, r1=None):
        return self.add(K.tube(name, self.xyz(*a), self.xyz(*b), r, mat, n, r1))

    def solid(self, name, rings, mat, bevel=0., shade=None):
        bm = bmesh.new()
        K.rings_solid(bm, [[self.xyz(*p) for p in ring] for ring in rings])
        return self.add(K.new_obj(name, bm, mat, bevel, 1), shade)

    def relief(self, name, outline, front, back, mat, bevel=0., shade=None):
        """An upright relief. Each point in outline is an (x, z) pair."""
        return self.solid(name, [[(x, y, z) for x, z in outline] for y in (front, back)],
                          mat, bevel, shade)

    def platform(self, name, x, y, a, b, corner, z0, z1, mat, bevel=0., inset=0.):
        """Clipped corners and parallel battered walls, including on long buildings."""
        def ring(z, d):
            u, v = a - d, b - d
            r = min(corner, .8 * u, .8 * v)
            return [(x + i, y + j, z) for i, j in (
                (-u + r, -v), (u - r, -v), (u, r - v), (u, v - r),
                (u - r, v), (r - u, v), (-u, v - r), (-u, r - v))]
        return self.solid(name, [ring(z0, 0), ring(z1, inset)], mat, bevel)

    def drum(self, name, x, y, profile, mat, n=16, shade=None):
        return self.add(K.lathe(name, self.xy(x, y), profile, mat, n), shade)


def standard(parts, moving, num, p, height, length, drop, yaw, strips=5):
    """The pennant flies from a vertical hinge, one articulated cloth strip per node."""
    x, y, base = p
    z = base + height
    parts.append(K.lathe("staff", (x, y), [(.72, base - .3), (.72, base + .6),
                                         (.26, base + 1), (.15, z + .28)], "bronze", 8))
    parts.append(K.ball("finial", (x, y, z + .36), .43, "gilt", 8))
    parent = None
    for i in range(strips):
        t = i / strips
        a = yaw + 9 * math.cos(5.5 * t)
        width = length / strips
        piece = []
        w = Wall(piece, (x, y), a)
        def edge(u, v):
            return [(u, z - drop * (1 - .63 * v)), (u, z - .25 * drop * v)]
        # A shallow taper keeps the outer edge free of the roof as the wind changes.
        w.relief("silk", edge(-.018, t) + edge(width + .018, (i + 1) / strips)[::-1],
                 -.045, .045, "HOUSE", shade=.65 - .15 * math.sin(t * 3.8))
        name = f"flag_{num}_{i}"
        moving.append((piece, name, (x, y, z), "fixed", {"parent": parent}))
        parent, (x, y) = name, w.xy(width, 0)


def outcrop(parts, centre, radii, seed, height, count=11):
    """Sun-split sandstone. The front layer runs into the foundation."""
    rng = random.Random(seed)
    rx, ry = radii
    w = Wall(parts, centre, (seed * 11) % 29 - 14)
    # Three steeply split slabs sharing a bedding plane, small talus below.
    blocks = [(-.28, .12, .62, .68, 1.), (.34, .27, .53, .59, .77),
              (.23, -.41, .47, .39, .59), (-.46, -.49, .31, .29, .41)]
    for i in range(count):
        a = i * 2.4 + rng.uniform(-.17, .17)
        r = rng.uniform(.07, .24)
        blocks.append((.91 * math.cos(a), .92 * math.sin(a), r, r * rng.uniform(.55, 1.15), r))
    for i, (cx, cy, dx, dy, scale) in enumerate(blocks):
        x, y = rx * cx * (-1 if seed % 4 == 1 else 1), ry * cy
        h = height * scale * rng.uniform(.82, 1.)
        width, depth = dx * rx, dy * ry
        contour = [(a * rng.uniform(.72, 1.), b * rng.uniform(.76, 1.))
                   for a, b in ((-.86, -.65), (.3, -.9), (.99, -.46),
                                (.9, .8), (-.1, 1.), (-.81, .48))]
        levels = ((0., 1.), (.58, .92), (1., .77)) if i < 4 else ((0., 1.), (1., .55))
        for k, ((a, r), (b, s)) in enumerate(zip(levels, levels[1:])):
            rings = []
            for t, d in ((a, r), (b, s)):
                tilt = .25 * scale * height
                rings.append([(x + width * (u * d - .19 * t) + k * scale * .29,
                               y + depth * (v * d + .17 * t),
                               t * (h + tilt * (v - .24 * u)) - k * scale * .03)
                              for u, v in contour])
            w.solid("sandstone", rings, "rock" if (k + i) % 3 else "rock_dk", scale * .086)


def breach(w, z, width, height, seed, masonry):
    """Excavate a soot-blackened cavity behind the fallen piers."""
    rng = random.Random(seed)
    edges = [i * math.tau / 17 + rng.uniform(-.13, .13) for i in range(17)]
    rim = [(width * math.cos(a) * rng.uniform(.72, 1.06),
            z + height * math.sin(a) * rng.uniform(.71, 1.1)) for a in edges]
    cutter = Wall([], w.centre, w.heading).relief("cutter", rim, -3.2, 5.84, "sooted")
    cutter.hide_render = True
    K._CUTTERS.append(cutter)
    for block in masonry:
        modifier = block.modifiers.new("exploded", "BOOLEAN")
        modifier.operation = "DIFFERENCE"
        modifier.object = cutter
        modifier.solver = "EXACT"
    w.box("soot", 0., 5.44, width * 1.08, .73, z - height, z + height, "sooted")
    for x, y, d in ((-1.6, 3.9, 1.7), (0., 4.12, -1.6), (2.54, 4.01, .53)):
        w.beam("stud", (x + .58, y, z - height), (x + d, y, z + height), .57, .51, "graphite")
    for i, (x, y) in enumerate(rim):
        if i % 3 == 2:
            continue
        r = rng.uniform(.45, 1.4)
        w.relief("spall", [(x - r, y), (x + r, y + .24),
                            (x * .9, z + (y - z) * .79)], rng.uniform(-.79, .76), 1.86,
                 ("shale", "ashlar", "basalt", "sooted")[i % 4])
    for i in (-1, 0, 1):
        w.beam("bar", (i * 2, 1.38, z + height), (i * 2.8, -.51, z + height * rng.uniform(-.42, .41)),
               .39, .58, "bronze")
    w.beam("slab", (-width, 1.58, z + 1.65), (width, .5, z - 4.07), 2.33, .71, "basalt")
    for i in range(17):
        x = rng.uniform(-width * .71, width * .71)
        rubble = w.at(x, -rng.uniform(1., 4.67), rng.randint(-80, 80))
        rubble.platform("rubble", 0, 0, rng.uniform(.54, 1.9), rng.uniform(.43, 1.31),
                        .28, 0., rng.uniform(.63, 2.89), ("shale", "ashlar", "basalt")[i % 3], inset=.13)


def stains(tree, name, kind, ctx, color, rough, metal, amount):
    """Limestone bedding planes, green oxide on sheltered copper and bronze."""
    k = min(1., amount / 1.55)
    if name in ("rock", "rock_dk"):
        n = tree.noise(4.2, 5., mapping=(1., 1., 4.75), offset=41.)
        light = tree.remap(n, .29, .70, .0, 1.)
        rock = tree.mix(light, tree.rgb((.32, .15, .076)), tree.rgb((.85, .49, .24)))
        weight = tree.remap(ctx["near"], .05, .83, .74, .44)
        joint = tree.remap(tree.noise(4.2, 3., mapping=(1., .86, 2.8), offset=19.), .49, .60, 0., .61)
        rock = tree.mix(joint, rock, tree.rgb((.28, .122, .06)))
        if name == "rock_dk":
            rock = tree.mix(.42, rock, tree.rgb((.285, .154, .078)))
        return tree.mix(weight, color, rock), tree.value(.91), tree.value(.0)
    if name in ("travertine", "ashlar", "quartz", "basalt", "shale"):
        if name in ("travertine", "quartz"):
            # Sand blasted faces of the pale stone. Keep shadows in carved relief.
            face = tree.remap(ctx["near"], .09, .7, .45, .05)
            color = tree.mix(face, color, tree.rgb((.92, .87, .77)))
        pitch = 4.85 if name in ("ashlar", "shale") else 3.17
        h = tree.opf("DIVIDE", ctx["pos"].outputs["Z"], pitch * BC.PX)
        seam = tree.remap(tree.opf("FRACT", h), .026, .077, .57, 0.)
        color = tree.mix(tree.mul(seam, ctx["upright"]), color, tree.rgb((.12, .087, .069)))
        shade = tree.remap(tree.noise(14., 4., mapping=(1., 1., .17), offset=30.),
                           .47, .61, .0, .34 * k)
        color = tree.mix(tree.mul(shade, ctx["upright"]), color, tree.rgb((.235, .15, .096)))
        grain = tree.noise(4.5, 5., mapping=(.9, .9, 12.), offset=43.)
        vein = tree.remap(grain, .52, .66, 0., min(.31, .135 * amount))
        color = tree.mix(vein, color, tree.rgb((.34, .27, .20)))
        rough = tree.mixf(vein, rough, .90)
    if name in ("deck", "slate_roof", "bronze", "graphite", "tombac"):
        # Aged roof metal. Patchy changes of hue and gloss survive the dust
        # film at normal zoom. Pale grains catch on oxide in the sheet joints.
        c1, c2 = {
            "deck": ((.142, .098, .075), (.405, .244, .125)),
            "slate_roof": ((.164, .122, .089), (.445, .29, .164)),
            "graphite": ((.133, .127, .127), (.311, .285, .26)),
            "bronze": ((.194, .118, .068), (.504, .29, .144)),
            "tombac": ((.383, .164, .075), (.815, .426, .167)),
        }[name]
        drift = tree.remap(tree.noise(6., 4., mapping=(1., 1., .44), offset=56.),
                           .32, .64, .04, 1.)
        sheet = tree.mix(drift, tree.rgb(c1), tree.rgb(c2))
        color = tree.mix(.84 if name in ("deck", "slate_roof") else .72, color, sheet)
        speck = tree.remap(tree.noise(12., 3., offset=87.), .538, .598, 0., .51 * k)
        light = tree.remap(tree.noise(3., 3., offset=5.), .41, .57, .17, .91)
        color = tree.mix(tree.mul(speck, light), color, tree.rgb((.787, .577, .322)))
        rough = tree.mixf(drift, rough, .52)
    if name in ("iron", "cast", "rolled", "plate", "belt"):
        # The foundry has vertical heat streaks and a dry film where sand
        # stays on horizontal ledges. Keep machined bronze legible underneath.
        crust = tree.remap(tree.noise(6.7, 5., mapping=(1.1, 1., .50), offset=116.),
                           .41, .64, .02, .44 * k)
        shade = tree.remap(tree.noise(16., 3., mapping=(1.13, .94, .12), offset=84.),
                           .48, .6, .0, .51 * k)
        burn = tree.mul(shade, ctx["upright"])
        pale = (.73, .63, .48) if name in ("plate", "rolled") else (.51, .42, .326)
        color = tree.mix(crust, color, tree.rgb(pale))
        color = tree.mix(burn, color, tree.rgb((.104, .082, .070)))
        rough = tree.mixf(burn, rough, .62)
        rough = tree.mixf(crust, rough, .87)
        metal = tree.mixf(crust, metal, .21)
        mottling = tree.remap(tree.noise(11., 4., offset=76.), .54, .62, 0., .45 * k)
        color = tree.mix(tree.mul(mottling, tree.remap(ctx["near"], .02, .95, .53, 1.)),
                         color, tree.rgb((.645, .423, .208)))
    if name in ("tombac", "bronze", "brass"):
        blotch = tree.noise(7.5, 4., mapping=(1., 1., .52), offset=51.)
        wet = tree.remap(blotch, .52, .63, 0., min(.80, .35 * amount))
        wear = tree.remap(ctx["near"], .0, .9, .3, 1.)
        oxide = tree.mul(wear, wet)
        color = tree.mix(oxide, color, tree.rgb((.22, .34, .30)))
        metal = tree.mixf(oxide, metal, .04)
        rough = tree.mixf(oxide, rough, .85)
    return color, rough, metal


def pin_edges(nodes):
    # The renderer uses the bounds for fitToFootprint. A collapsed bevel on a
    # corner can shift both the low-detail model and the shadow under it.
    obj = nodes["main"]
    xyz = [v.co for v in obj.data.vertices]
    limits = [(min(col), max(col)) for col in zip(*xyz)]
    boundary = [i for i, v in enumerate(xyz)
                if any(c < lo + 1.4 * BC.PX or c > hi - 1.4 * BC.PX
                       for c, (lo, hi) in zip(v[:2], limits))]
    group = obj.vertex_groups.new(name="lod_pins")
    group.add(boundary, 1., "REPLACE")


def run(key, parts, *, nodes, anchors, palette=None, glow=None, flues=None, dust=1.6, mottle=1.58,
        rest=None, poses=(), animation=(), surface=stains):
    def ready(objects):
        pin_edges(objects)
        if rest:
            rest(objects)

    mats = {**PALETTE, **(palette or {})}
    BC.setup(key, parts, col={k: v[0] for k, v in mats.items()},
             spec={k: v[1:] for k, v in mats.items()}, emit={**GLOW, **(glow or {})},
             NODES=nodes, ANCHOR_DOC=anchors, REST=ready, FLUE_TOP=flues,
             POSES=() if DAMAGED else poses, POSE_SPEC={"anim_frames": animation} if animation else None,
             SURFACE_EXTRA=surface, SHELL_STREAKS=None,
             MAT_GRIME={"gilt": .43, "quartz": .8, "basalt": .8, "graphite": .5},
             uv_scale={"deck": 1.40, "slate_roof": 1.48, "lamp_glass": 1.36, "sooted": .57,
                       "night_glass": .46, "gilt": .7, "amber_glass": .76, "rock": 1.42, "rock_dk": 1.33},
             SAND=(.64, .48, .32), DUST=(.67, .53, .34), LOW=(.34, .20, .09),
             PREVIEW_DIST=8.6)
    BC.WEATHERING, BC.MOTTLE = dust, mottle
    if not DAMAGED:
        BC.main()
        return
    sys.argv.remove("--damaged")
    if "--out" not in sys.argv:
        BC.main()
        return
    # Keep both GLBs' root and bone names identical. Bake the variant in
    # isolation and move only finished files to the destination.
    index = sys.argv.index("--out") + 1
    dest = Path(sys.argv[index])
    dest.mkdir(exist_ok=True, parents=True)
    with tempfile.TemporaryDirectory(dir=dest) as tmp:
        sys.argv[index] = tmp
        BC.main()
        for sub, ext in (("models/building", ".glb"), ("models/building", "_lod1.glb"),
                         ("stats", ".json")):
            src = Path(tmp) / sub / (key + ext)
            if src.is_file():
                (dest / sub).mkdir(exist_ok=True, parents=True)
                src.replace(dest / sub / (key + "_damaged" + ext))
