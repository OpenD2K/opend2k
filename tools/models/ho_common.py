"""Fittings shared by the Harkonnen / Ordos refinery and construction yard redesigns v2 (docs/3d-models.md "Harkonnen
and Ordos refinery / construction yard v2"): the Atreides v2 generators' helpers (reimagined_refinery_v2.py,
reimagined_construction_yard_v2.py) gathered in one place and made house-neutral, so the four new files hold only
their house's palette, their part builders and what the weathering has to know about them.

    import building_common as BC          # first: the fittings' palette, the surface pass, build / run
    import harkonnen_kit                  # (or ordos_kit) then: the house palette on the shared material names
    import ho_common as HC

What is here (everything in ORIGINAL SPRITE PIXELS: x east, y north of the art's centre, z up):
  * Probe            ray casts on the approved model's parts: where a wall / a roof really is;
  * dock_keep_out    the refinery check: nothing new in the cylinder the 1.25x harvester sweeps on the dock;
  * CraneKeep        the yard check: nothing new in the crane's swing (boom, hook, load) or outside the plan;
  * wall_door / wall_ladder / round_ladder / fan / weather_mast / barrel / crate / Flat (stencils on a flat wall) /
    pad_studs / rungs.
Nothing is copied from the original art.
"""
import math

from mathutils import Vector

import building_common as BC
import refinery_dock as RDK

K = BC.K
beam, tube, obox, polar = BC.beam, BC.tube, BC.obox, BC.polar


# ------------------------------------------------------------------------------------------------
# Where the approved model's surfaces are


class Probe:
    """The approved model's surfaces (its parts' base meshes, px)."""

    def __init__(self, objs):
        import reimagined_detail as RD
        self.bvh, _ = RD._bvh([o for o in objs if o.type == "MESH"])

    def wall(self, c, out_ang, z, reach=6.0):
        """How far (px) the surface stands out of the point c (x, y) along out_ang at height z; None = nothing."""
        ox, oy = BC.unit(out_ang)
        hit = self.bvh.ray_cast(Vector((c[0] + ox * reach, c[1] + oy * reach, z)), Vector((-ox, -oy, 0.0)), reach + 3.0)
        return None if hit[0] is None else reach - hit[3]

    def snap(self, c, out_ang, zs, half=0.0):
        """The furthest the wall stands out of c over the heights zs and +-half px along it."""
        ax, ay = BC.unit(out_ang + 90.0)
        ds = [self.wall((c[0] + ax * a, c[1] + ay * a), out_ang, z) for z in zs for a in ((-half, 0.0, half) if half else (0.0,))]
        ds = [d for d in ds if d is not None and d < 3.0]
        return max(ds) if ds else 0.0

    def top(self, x, y, z=90.0):
        hit = self.bvh.ray_cast(Vector((x, y, z)), Vector((0.0, 0.0, -1.0)), z + 1.0)
        return 0.0 if hit[0] is None else hit[0].z

    def spot(self, cands, r, label, tol=0.2):
        """The first candidate point whose roof is level under a disc of r: (point, height)."""
        for c in cands:
            zs = [self.top(c[0] + r * math.cos(a), c[1] + r * math.sin(a)) for a in [i * math.pi / 6 for i in range(12)]] + [self.top(*c)]
            if max(zs) - min(zs) <= tol:
                return c, max(zs)
        raise SystemExit(f"{label}: no free roof among the candidates")


# ------------------------------------------------------------------------------------------------
# Keep-outs


# the refinery: the 1.25x harvester turning on the dock centre sweeps a cylinder of 29.5 px below 8 px of its own
# height, 26.7 px above, 37.8 px high (refinery_dock_check.py); what is added keeps out of it with air - unless it is
# no higher than the pad's rims (the deck) - and stays inside the 96 px box
KEEP_LOW, KEEP_HIGH, KEEP_TOP, KEEP_SPLIT = 30.0, 27.5, 40.5, 12.5


def dock_keep_out(objs, label, deck, origin=(0.0, 0.0, 0.0)):
    bad = []
    for o in objs:
        for v in o.data.vertices:
            x, y, z = v.co.x + origin[0], v.co.y + origin[1], v.co.z + origin[2]
            if max(abs(x), abs(y)) > RDK.BOX - 0.1:
                bad.append((o.name, "outside the cells", round(x, 1), round(y, 1), round(z, 1)))
            d = RDK.dist((x, y), RDK.DOCK)
            if z > deck + 1e-3 and ((z < KEEP_SPLIT and d < KEEP_LOW) or (z < KEEP_TOP and d < KEEP_HIGH)):
                bad.append((o.name, "in the harvester's reach", round(x, 1), round(y, 1), round(z, 1)))
    if bad:
        raise SystemExit(f"{label}: {len(bad)} vertices misplaced, e.g. {bad[:4]}")
    return objs


class CraneKeep:
    """A construction yard's crane: the boom turns about `pivot` (x, y) between the absolute angles sweep (deg,
    the whole swing incl. the head's width); its underside is z_post px high at the post and z_tip at the tip, `reach`
    px out; the hook and the load travel in the ring reach - ring .. reach + 2 (anything there stays under `ring_top`).
    Everything new keeps under the boom with `air`, out of that ring, and inside the approved model's plan."""

    def __init__(self, pivot, sweep, z_post, z_tip, reach, ring=8.0, ring_top=4.0, air=1.5, trim=(10.0, 0.0, 3.0)):
        self.pivot, self.sweep, self.z_post, self.z_tip, self.reach = pivot, sweep, z_post, z_tip, reach
        self.trim = trim                                   # above trim[0] px only the boom's head: the sweep narrower by
        #                                                    trim[1] / trim[2] deg at its low / high end
        self.ring, self.ring_top, self.air = ring, ring_top, air
        self.bounds = None                                 # x0, x1, y0, y1 (set from the approved model)

    def __call__(self, objs, label, origin=(0.0, 0.0, 0.0)):
        cp = self.pivot
        bad = []
        for o in objs:
            for v in o.data.vertices:
                x, y, z = v.co.x + origin[0], v.co.y + origin[1], v.co.z + origin[2]
                b = self.bounds
                if b and not (b[0] <= x <= b[1] and b[2] <= y <= b[3]):
                    bad.append((o.name, "outside the plan", round(x, 1), round(y, 1), round(z, 1)))
                r = math.hypot(x - cp[0], y - cp[1])
                a = math.degrees(math.atan2(y - cp[1], x - cp[0]))
                lo, hi = self.sweep
                if z >= self.trim[0]:
                    lo, hi = lo + self.trim[1], hi - self.trim[2]
                inside = lo < a < hi or lo < a + 360.0 < hi or lo < a - 360.0 < hi
                if r < self.reach + 4.9 and inside:
                    top = self.z_post + (self.z_tip - self.z_post) * min(r, self.reach) / self.reach - self.air
                    if r > self.reach - self.ring:
                        top = min(top, self.ring_top)
                    if z > top:
                        bad.append((o.name, "in the crane's way", round(x, 1), round(y, 1), round(z, 1)))
        if bad:
            raise SystemExit(f"{label}: {len(bad)} vertices misplaced, e.g. {bad[:4]}")
        return objs


def plan_bounds(objs):
    xs = [v.co.x for o in objs for v in o.data.vertices]
    ys = [v.co.y for o in objs for v in o.data.vertices]
    return [min(xs), max(xs), min(ys), max(ys)]


def triangles(nodes):
    """The evaluated triangle count of the parts (with their modifiers, as the joined nodes will have them)."""
    import bpy
    bpy.context.view_layer.update()
    deps = bpy.context.evaluated_depsgraph_get()
    return sum(len(p.vertices) - 2 for parts in nodes for o in parts for p in o.evaluated_get(deps).data.polygons)


# ------------------------------------------------------------------------------------------------
# Fittings


def wall_door(out, probe, name, c, out_ang, z0, material, w=2.6, h=4.9, lamp=True):
    """A service door (building_common.door) on a wall of the approved model with a plain surround over what the wall
    carries. c = (x, y) on (or just inside) the wall's face. Returns the lamp's point."""
    d = probe.snap(c, out_ang, (z0 + 1.0, z0 + 2.6, z0 + 4.4, z0 + 5.5), w / 2 + 0.7) + 0.12
    ox, oy = BC.unit(out_ang)
    out.append(obox(f"{name}_surround", (c[0] + ox * (d - 0.9), c[1] + oy * (d - 0.9)), out_ang + 90.0, w / 2 + 0.95, 0.9, z0, z0 + h + 0.85, material))
    return BC.door(out, name, (c[0] + ox * d, c[1] + oy * d), out_ang, z0, w, h, lamp=lamp)


def wall_ladder(out, probe, name, c, out_ang, z0, z1, grab_in=1.4, half=0.75, material="rail"):
    """A ladder up a wall from z0 to just over its top edge z1, grab rails bent over the edge onto the roof."""
    d = probe.snap(c, out_ang, [z0 + (z1 - z0) * k / 6 for k in range(1, 6)], half) + 0.9
    ox, oy = BC.unit(out_ang)
    ax, ay = BC.unit(out_ang + 90.0)

    def q(s, dd, z):
        return (c[0] + ox * dd + ax * s * half, c[1] + oy * dd + ay * s * half, z)
    BC.ladder(out, name, [q(-1, d, z0), q(-1, d, z1 + 0.35)], [q(1, d, z0), q(1, d, z1 + 0.35)], material)
    for s in (-1, 1):
        pts = [q(s, d, z1 + 0.35), q(s, d, z1 + 2.0), q(s, -grab_in, z1 + 2.0), q(s, -grab_in, z1 + 0.05)]
        for k, (p0, p1) in enumerate(zip(pts[:-1], pts[1:])):
            out.append(beam(f"{name}_grab{s}_{k}", p0, p1, 0.24, 0.24, material))


def round_ladder(out, name, c, az, prof, half_deg=2.4, material="rail", stand=None):
    """A ladder up a round wall about c at the azimuth az (deg): prof = [(r, z)] (the stiles' path), stand-offs
    `stand` = [(r_wall, r_ladder, z)]."""
    pa = [polar(c, r, az - half_deg, z) for (r, z) in prof]
    pb = [polar(c, r, az + half_deg, z) for (r, z) in prof]
    BC.ladder(out, name, pa, pb, material)
    for k, (rw, rl, z) in enumerate(stand or ()):
        for s in (-1, 1):
            out.append(beam(f"{name}_st{k}{s}", polar(c, rw, az + s * half_deg, z), polar(c, rl, az + s * half_deg, z), 0.2, 0.2, material))


def fan(out, moving, anchors, tag, p, z, node, vent, keep, r=1.8, base_r=None, cowl="steel", guard="door_fr", base="steel_dk",
        blade="blade", tip_mat="hz_y", n=5, foot=0.0):
    """An extractor fan: a low cowl with a guard on a roof at height z (`foot` px of plinth below it for a sloping
    roof), the rotor a node of its own (vertical axis)."""
    br = base_r or r + 0.9
    out.append(K.cyl(f"{tag}_base", p, br, z - 0.2 - foot, z + 0.3, base, 16))
    out.append(K.lathe_loop(f"{tag}_cowl", p, [(r + 0.15, z + 0.25), (r + 0.6, z + 0.25), (r + 0.6, z + 1.5), (r + 0.15, z + 1.5)], cowl, 16))
    out.append(K.cyl(f"{tag}_well", p, r + 0.15, z + 0.25, z + 0.38, "duct_dk", 16))
    for k, a in enumerate((45.0, 135.0)):
        out.append(beam(f"{tag}_guard{k}", polar(p, r + 0.4, a, z + 1.5), polar(p, r + 0.4, a + 180.0, z + 1.5), 0.2, 0.16, guard))
    parts = BC.rotor(node, n, 0.35, r, 0.7 * r / 1.8, 1.15 * r / 1.8, 0.12, 24.0, blade, hub=(0.42, -0.08, 0.12, 0.3), tips=0.25 * r, tip_mat=tip_mat)
    origin = (p[0], p[1], z + 0.9)
    keep(parts, node, origin)
    moving.append((parts, node, origin, (0, 0, 1)))
    anchors.append((f"fx_vent_{vent}", (p[0], p[1], z + 1.9), 0.4 if r < 2.2 else 0.5))


def weather_mast(out, moving, anchors, base, zt, e, beacon="fx_beacon_0", fin="red_p", mast="rail"):
    """A weather mast on base (x, y, z): arm along e (unit x, y), beacon, whip antenna; the vane and the cup anemometer
    are nodes of their own (the Atreides v2 buildings' mast)."""
    mx, my, z0 = base
    out.append(K.cyl("mast_foot", (mx, my), 0.7, z0 - 0.2, z0 + 0.5, "door_fr", 8))
    out.append(tube("mast", (mx, my, z0), (mx, my, zt), 0.3, mast, 8, 0.2))
    arm0, arm1 = (mx - e[0] * 2.3, my - e[1] * 2.3, zt - 2.4), (mx + e[0] * 2.3, my + e[1] * 2.3, zt - 2.4)
    out.append(beam("mast_arm", arm0, arm1, 0.22, 0.22, mast))
    out.append(beam("mast_brace", (mx, my, zt - 4.2), (mx + e[0] * 1.5, my + e[1] * 1.5, zt - 2.5), 0.16, 0.16, mast))
    out.append(tube("mast_whip", (mx - e[0] * 1.2, my - e[1] * 1.2, zt - 2.4), (mx - e[0] * 1.2, my - e[1] * 1.2, zt + 4.4), 0.1, "steel_dk", 5, 0.05))
    bp = (arm0[0], arm0[1], zt - 2.05)
    out.append(K.cyl("beacon_s", bp[:2], 0.36, zt - 2.3, zt - 2.05, "steel_dk", 8))
    out.append(K.ball("beacon", (bp[0], bp[1], bp[2] + 0.2), 0.42, "red", 8))
    anchors.append((beacon, (bp[0], bp[1], bp[2] + 0.2), 0.5))
    vparts = [beam("vane_bar", (-1.7, 0.0, 0.0), (1.5, 0.0, 0.0), 0.16, 0.16, mast),
              obox("vane_fin", (-1.45, 0.0), 0.0, 0.62, 0.06, -0.55, 0.55, fin),
              K.ball("vane_nose", (1.6, 0.0, 0.0), 0.26, fin, 6),
              tube("vane_hub", (0.0, 0.0, -0.45), (0.0, 0.0, 0.2), 0.22, "door_fr", 6)]
    moving.append((vparts, "vane", (mx, my, zt + 0.45), (0, 0, 1)))
    aparts = [tube("anem_hub", (0.0, 0.0, -0.3), (0.0, 0.0, 0.2), 0.2, "door_fr", 6)]
    for k in range(3):
        a = 120.0 * k
        aparts.append(beam(f"anem_arm{k}", (0.0, 0.0, 0.05), polar((0.0, 0.0), 1.0, a, 0.05), 0.1, 0.1, mast))
        aparts.append(K.ball(f"anem_cup{k}", polar((0.0, 0.0), 1.05, a, 0.05), 0.34, "steel_dk", 6))
    moving.append((aparts, "anemometer", (arm1[0], arm1[1], zt - 1.95), (0, 0, 1)))


def barrel(out, name, p, material, z0=0.0, hoop="steel_dk"):
    out.append(K.cyl(name, p, 1.0, z0, z0 + 2.7, material, 10))
    out.append(K.cyl(f"{name}_lid", p, 0.8, z0 + 2.7, z0 + 2.78, hoop, 10))
    for z in (0.9, 1.8):
        out.append(K.cyl(f"{name}_hoop{int(z * 10)}", p, 1.06, z0 + z, z0 + z + 0.16, hoop, 10))


def crate(out, name, c, ang, hl, hw, h, z0=0.0, body="crate", band="crate_dk"):
    out.append(obox(name, c, ang, hl, hw, z0, z0 + h, body, 0.08))
    for k, t in enumerate((-0.62, 0.62)):
        ux, uy = BC.unit(ang)
        out.append(obox(f"{name}_b{k}", (c[0] + ux * hl * t, c[1] + uy * hl * t), ang, 0.18, hw + 0.08, z0 + 0.05, z0 + h + 0.08, band))


def lamp_post(out, anchors, name, p, z0, h, anchor, material="rail"):
    """A lamp post standing on z0 at p, the lamp at z0 + h."""
    lp = (p[0], p[1], z0 + h)
    out.append(K.cyl(f"{name}_foot", p, 0.55, z0, z0 + 0.7, "steel_dk", 8))
    out.append(tube(f"{name}_post", (p[0], p[1], z0), (p[0], p[1], lp[2] - 0.4), 0.24, material, 6))
    out.append(K.cyl(f"{name}_cap", p, 0.42, lp[2] + 0.72, lp[2] + 0.95, "steel_dk", 8, 0.2))
    out.extend(K.lamp(f"{name}_lamp", lp, 0.6))
    anchors.append((anchor, (lp[0], lp[1], lp[2] + 0.25), 0.6))


def rungs(out, name, c, r, az, z0, z1, step=1.5, half=0.65, material="rail"):
    """Rungs up a round pipe (centre c, radius r) on the side az (deg)."""
    n = int((z1 - z0) / step) + 1
    ux, uy = BC.unit(az)
    tx, ty = -uy, ux
    for k in range(n):
        z = z0 + step * k
        p = (c[0] + ux * (r + 0.12), c[1] + uy * (r + 0.12))
        out.append(beam(f"{name}{k}", (p[0] - tx * half, p[1] - ty * half, z), (p[0] + tx * half, p[1] + ty * half, z), 0.18, 0.18, material))


def hazard_edge(out, name, x0, x1, y, z0, z1, n=8):
    for k in range(n):
        xa = x0 + (x1 - x0) * k / n
        xb = x0 + (x1 - x0) * (k + 1) / n
        out.append(K.box(f"{name}{k}", xa, xb, y - 0.1, y + 0.05, z0, z1, "hz_y" if k % 2 else "hz_k"))


class Flat:
    """A flat wall for building_common.stencil: the text starts at p0 (x, y) and runs along run_ang, read from the
    side out_ang; z0 = the text's top."""
    D = 1.0

    def __init__(self, p0, run_ang, out_ang, z0):
        self.p0, self.run, self.out, self.z0 = p0, BC.unit(run_ang), BC.unit(out_ang), z0

    def S(self, t, ang, lift=0.0):
        return Vector((self.p0[0] - self.run[0] * t + self.out[0] * lift, self.p0[1] - self.run[1] * t + self.out[1] * lift, self.z0 - ang))


class Round:
    """A wall of revolution round c seen from the direction az (deg), radius r (constant), z0 = the text's top."""
    D = 1.0

    def __init__(self, c, az, r, z0):
        self.c, self.az, self.r, self.z0 = c, az, r, z0

    def S(self, t, ang, lift=0.0):
        a = math.radians(self.az) - t / self.r
        return Vector((self.c[0] + (self.r + lift) * math.cos(a), self.c[1] + (self.r + lift) * math.sin(a), self.z0 - ang))


def number(out, name, shell, text, w=1.35, h=2.2, lift=0.16, material="stencil_lt"):
    """A stencilled unit number centred on the shell's t = 0."""
    BC.stencil(out, name, shell, text, w * (1.45 * (len(text) - 1) + 1.0) / 2, 0.0, w, h, lift, material)


def pad_studs(out, c, deck, light="lamp", socket="door_fr"):
    """Eight small lit studs in a refinery pad's floor just inside the rims: their tops stay below the rims (the
    deck), so the harvester's ground and the dock check's numbers are as before."""
    s = math.sqrt(0.5)
    for k, (dx, dy) in enumerate(((13.5, 0.0), (-13.5, 0.0), (0.0, 13.5), (0.0, -13.5), (14.3 * s, 14.3 * s), (-14.3 * s, -14.3 * s),
                                  (-12.4 * s, 12.4 * s), (12.4 * s, -12.4 * s))):
        p = (c[0] + dx, c[1] + dy)
        out.append(K.cyl(f"pad_stud{k}_s", p, 0.5, 0.9, 1.5, socket, 6))
        out.append(K.lathe(f"pad_stud{k}", p, [(0.36, 1.45), (0.36, 1.66), (0.24, 1.86), (0.02, 1.94)], light, 6))
    top = max(v.co.z for o in out for v in o.data.vertices if o.name.startswith("pad_stud"))
    if top > deck - 0.02:
        raise SystemExit(f"pad studs: {top:.2f} px, above the rims ({deck} px)")


def slab(out, name, x0, x1, y0, y1, h=0.9, material="concrete"):
    out.append(K.box(name, x0, x1, y0, y1, 0.0, h, material, 0.2))


def plate_on_wall(name, c, out_ang, hl, z0, z1, d=0.3, material="h_plate"):
    """A flat armour plate on a vertical wall (c on the face; d px proud)."""
    ox, oy = BC.unit(out_ang)
    return obox(name, (c[0] + ox * d / 2, c[1] + oy * d / 2), out_ang + 90.0, hl, d / 2, z0, z1, material, 0.05)


# ------------------------------------------------------------------------------------------------
# The refinery's own stain (reimagined_refinery_v2.spice, house-neutral): spice dust round the dock and down the wall
# under the inlet socket


def spice_extra(inlet, weights, kinds, spice=(0.740, 0.400, 0.150), spice_dk=(0.500, 0.250, 0.100), skip=()):
    """A SURFACE_EXTRA: cinnamon spice dust in patches on the pad round the plate and towards the inlet (only what
    lies low), and streaks down the wall below the inlet socket. inlet = the socket's mouth (x, y, z) px; weights /
    kinds = how much of it a material takes by name / by kind; skip = name prefixes that take none."""
    PX = BC.PX

    def extra(T, name, kind, ctx, cur, rough_s, metal_s, W):
        if name.startswith(skip):
            return cur, rough_s, metal_s
        k = weights.get(name, kinds.get(kind, 0.0))
        if not k:
            return cur, rough_s, metal_s
        nodes, links = T.nodes, T.links
        z = ctx["pos"].outputs["Z"]

        def fall(p, r_out, r_in, zs=1.0):
            mp = nodes.new("ShaderNodeMapping")
            mp.inputs["Scale"].default_value = (1.0, 1.0, zs)
            links.new(T.geo.outputs["Position"], mp.inputs["Vector"])
            d = nodes.new("ShaderNodeVectorMath")
            d.operation = "DISTANCE"
            links.new(mp.outputs[0], d.inputs[0])
            d.inputs[1].default_value = (p[0] * PX, p[1] * PX, p[2] * PX * zs)
            return T.remap(d.outputs["Value"], r_out * PX, r_in * PX, 0.0, 1.0)
        mid = ((RDK.DOCK[0] + inlet[0]) / 2, (RDK.DOCK[1] + inlet[1]) / 2, 1.5)
        dock = T.op("MAXIMUM", fall((*RDK.DOCK, 1.5), 15.5, 5.0), fall(mid, 11.0, 3.0))
        low = T.remap(z, 4.0 * PX, 2.4 * PX, 0.0, 1.0)
        patch = T.mul(T.remap(T.noise(6.5, 4.0, offset=51.0), 0.30, 0.58, 0.0, 1.0), T.remap(T.noise(21.0, 3.0, offset=53.0), 0.30, 0.70, 0.55, 1.0))
        f_dock = T.mul(T.mul(dock, low), T.op("MAXIMUM", patch, T.mul(dock, 0.45)))
        streak = T.remap(T.noise(28.0, 2.0, mapping=(1.0, 1.0, 0.06), offset=57.0), 0.36, 0.66, 0.25, 1.0)
        blot = T.remap(T.noise(9.0, 3.0, offset=59.0), 0.30, 0.68, 0.30, 1.0)
        under = T.remap(z, (inlet[2] - 0.4) * PX, (inlet[2] - 3.4) * PX, 0.25, 1.0)
        f_in = T.mul(T.mul(fall((inlet[0], inlet[1], inlet[2] - 3.5), 11.5, 3.0, 0.5), T.mixf(ctx["upright"], blot, streak)),
                     T.mul(under, T.remap(z, (inlet[2] + 3.4) * PX, (inlet[2] + 1.0) * PX, 0.0, 1.0)))
        f = T.mul(T.op("MAXIMUM", f_dock, f_in), min(0.9, k * W))
        cur = T.mix(f, cur, T.rgb(spice))
        cur = T.mix(T.mul(T.mul(f, f), 0.5), cur, T.rgb(spice_dk))
        return cur, T.mixf(f, rough_s, 0.9), T.mixf(f, metal_s, 0.0)
    return extra
