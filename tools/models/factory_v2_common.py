"""Shared code of the Atreides barracks / light factory / heavy factory redesigns v2 (docs/3d-models.md "Atreides
barracks, light factory, heavy factory v2"): the wind trap recipe on the next three buildings - the approved model
EXACTLY as it is (built by its own generator with the round-2 detail pass of the Reimagined pack, the same triangles
at the same places), plus human-scale detail, real materials and lived-in dirt at the Atreides yard v2's level.

    import building_common as BC          # first: the fittings' palette, the surface pass, build / run
    import factory_v2_common as FC        # the Atreides v2 palette, approved(), FootKeep, the floor stains
    import ho_common as HC                # doors, ladders, fans, barrels, crates, stencils, Probe

What is here (everything in ORIGINAL SPRITE PIXELS: x east, y north of the model's origin, z up):
  * the palette and dirt of the Atreides yard v2 (COL / SPEC / KIND / WEAR / GRIME_W / STAIN / RUNOFF / LOW);
  * approved(mod, expect): the approved model's nodes with the round-2 detail pass, as reimagined_build.build makes
    the pack's model - and a stop if its triangle count is not the pack's;
  * FootKeep: what is added keeps inside the approved plan (so fitToFootprint places the model as before) and out of
    the cells units use (walkable rows, free cells, the exit paths), each a polygon in model px with a height below
    which a part may lie there (paving, kerbs);
  * floor_stains(...): SURFACE_EXTRA - fine grit everywhere, oil and tyre grime where vehicles stand or drive.
Nothing is copied from the original art.
"""
import math

import building_common as BC

K, PX = BC.K, BC.PX

# ------------------------------------------------------------------------------------------------
# Palette and dirt: the Atreides yard v2's (reimagined_construction_yard_v2.py: the reasons are there)

COL = dict(
    stencil_lt=(0.860, 0.810, 0.690), barrel=(0.300, 0.340, 0.360), crate=(0.560, 0.470, 0.330), crate_dk=(0.330, 0.270, 0.190),
    grating=(0.600, 0.580, 0.540), rail=(0.760, 0.730, 0.650), rd_rail=(0.760, 0.730, 0.650),
    concrete=(0.620, 0.590, 0.530), h_plate=(0.520, 0.470, 0.400), cable=(0.090, 0.085, 0.080),
)
SPEC = dict(stencil_lt=(0.0, 0.55, "paint"), barrel=(0.0, 0.5, "paint"), crate=(0.0, 0.75, "paint"), crate_dk=(0.0, 0.8, "paint"),
            grating=(0.3, 0.55, "paint"), rail=(0.1, 0.5, "rail"), rd_rail=(0.1, 0.5, "rail"), concrete=(0.0, 0.85, "paint"),
            h_plate=(0.4, 0.5, "steel"), cable=(0.0, 0.85, "rubber"))
KIND = dict(roof="cream", roof2="cream", glow_dk="glass")
#            mottle film  soft  cavity wear chips grime streak dust  sand
WEAR = dict(cream=(0.120, 0.26, 0.40, 0.65, 0.40, 0.26, 0.40, 0.34, 0.20, 0.45),
            paint=(0.120, 0.24, 0.36, 0.60, 0.35, 0.20, 0.30, 0.26, 0.20, 0.45),
            steel=(0.100, 0.05, 0.35, 0.60, 0.50, 0.00, 0.28, 0.14, 0.05, 0.30),
            rail=(0.030, 0.10, 0.06, 0.08, 0.20, 0.10, 0.10, 0.00, 0.10, 0.30))
#               blotch run-off low  soot  rust  recess sand
GRIME_W = dict(cream=(0.90, 0.65, 0.60, 0.85, 0.75, 0.30), paint=(0.85, 0.55, 0.55, 0.80, 0.75, 0.25),
               steel=(0.75, 0.32, 0.45, 0.80, 0.00, 0.10), rail=(0.20, 0.00, 0.25, 0.50, 0.00, 0.00))
MAT_GRIME = dict(white=0.85, hf_apron=0.6)
STAIN = (0.220, 0.165, 0.100)
GRIT = (0.250, 0.185, 0.115)
RUNOFF = (0.380, 0.290, 0.190)
LOW = (0.300, 0.235, 0.160)
OIL = (0.110, 0.095, 0.080)
DETAIL = dict(panel_keep=0.0, rivet_keep=0.0, bevel_r=0.016, house_uv=0.6, ao_distance=0.3, dent=0.16, wear=0.4)


# ---- The Harkonnen and Ordos dress: their construction yards v2's palettes and grime (reimagined_construction_yard_
# harkonnen.py / _ordos.py: the reasons are there). Harkonnen: dark steel kept dark (low dust film), oil-dark stains,
# pale dusty run-off, black spikes; Ordos: lacquered brass (kind "brass": polished worn edges), teal doors, verdigris
# streaks, a warm dust.
#                mottle film  soft  cavity wear chips grime streak dust  sand
_H_WEAR = dict(paint=(0.100, 0.10, 0.36, 0.60, 0.35, 0.20, 0.30, 0.26, 0.10, 0.28),
               steel=(0.090, 0.05, 0.35, 0.60, 0.50, 0.00, 0.28, 0.14, 0.05, 0.22),
               dark=(0.040, 0.00, 0.10, 0.40, 0.00, 0.00, 0.00, 0.00, 0.06, 0.12),
               rail=(0.030, 0.10, 0.06, 0.08, 0.20, 0.10, 0.10, 0.00, 0.10, 0.30))
STYLES = dict(
    ATREIDES=dict(col=COL, spec=SPEC, kind=KIND, wear=WEAR, grime_w=GRIME_W, uv_scale={},
                  settings=dict(MAT_GRIME=MAT_GRIME, STAIN=STAIN, RUNOFF=RUNOFF, LOW=LOW), grit=GRIT),
    HARKONNEN=dict(
        col=dict(door=(0.250, 0.235, 0.230), door_fr=(0.520, 0.500, 0.470), rail=(0.560, 0.540, 0.500), rd_rail=(0.560, 0.540, 0.500),
                 stencil_lt=(0.760, 0.720, 0.640), red_p=(0.850, 0.640, 0.130), h_bunker=(0.420, 0.385, 0.360),
                 h_bunker_dk=(0.310, 0.285, 0.270), h_strap=(0.215, 0.200, 0.195), barrel=(0.280, 0.270, 0.260),
                 crate=(0.420, 0.360, 0.290), crate_dk=(0.250, 0.210, 0.170), grating=(0.450, 0.440, 0.420),
                 concrete=(0.500, 0.480, 0.450), cable=(0.090, 0.085, 0.080)),
        spec=dict(door=(0.1, 0.5, "paint"), door_fr=(0.7, 0.38, "steel"), rail=(0.1, 0.5, "rail"), rd_rail=(0.1, 0.5, "rail"),
                  stencil_lt=(0.0, 0.55, "paint"), red_p=(0.0, 0.45, "paint"), h_bunker=(0.0, 0.60, "paint"),
                  h_bunker_dk=(0.0, 0.62, "paint"), h_strap=(0.3, 0.6, "dark"), barrel=(0.0, 0.5, "paint"), crate=(0.0, 0.75, "paint"),
                  crate_dk=(0.0, 0.8, "paint"), grating=(0.3, 0.55, "paint"), concrete=(0.0, 0.85, "paint"), cable=(0.0, 0.85, "rubber"),
                  # the armour at metallic 0.25 (the Harkonnen wind trap / yard v2: higher reads pale grey in the PBR light)
                  hk_shell=(0.25, 0.46, "paint"), hk_plate=(0.25, 0.45, "paint"), roof=(0.25, 0.46, "paint"),
                  roof2=(0.25, 0.50, "paint"),
                  # the plated stone as the Harkonnen kit has it (metallic "steel": its low dust film) - as "paint" it
                  # dusted the factories' and star port's dark bases pale beside the main pack (0.0.4 follow-up)
                  stone=(0.3, 0.5, "steel"), stone_dk=(0.3, 0.55, "steel")),
        kind=dict(glow_dk="glass"), wear=_H_WEAR,
        #                  blotch run-off low  soot  rust  recess sand
        grime_w=dict(paint=(0.85, 0.55, 0.55, 0.80, 0.75, 0.18), steel=(0.75, 0.32, 0.45, 0.80, 0.00, 0.10),
                     rail=(0.20, 0.00, 0.25, 0.50, 0.00, 0.00)),
        uv_scale=dict(h_strap=0.6),
        settings=dict(MAT_GRIME=dict(white=0.85, concrete=0.9, hf_apron=0.6), STAIN=(0.200, 0.168, 0.140), RUNOFF=(0.470, 0.400, 0.315),
                      LOW=(0.420, 0.355, 0.280), CAVITY=(0.085, 0.072, 0.062)),
        grit=(0.250, 0.200, 0.160)),
    ORDOS=dict(
        col=dict(door=(0.150, 0.300, 0.270), door_fr=(0.780, 0.640, 0.400), rail=(0.640, 0.520, 0.320), rd_rail=(0.640, 0.520, 0.320),
                 stencil_lt=(0.230, 0.160, 0.090), blade=(0.990, 0.850, 0.500), o_pale=(0.990, 0.890, 0.580), o_tip=(0.060, 0.330, 0.330),
                 o_ring=(0.045, 0.250, 0.260), o_plinth=(0.300, 0.215, 0.125), o_kiosk=(0.820, 0.555, 0.240), barrel=(0.150, 0.300, 0.270),
                 crate=(0.560, 0.470, 0.330), crate_dk=(0.150, 0.300, 0.270), grating=(0.520, 0.400, 0.240), concrete=(0.600, 0.540, 0.440),
                 cable=(0.090, 0.085, 0.080)),
        spec=dict(door=(0.2, 0.42, "paint"), door_fr=(0.6, 0.36, "steel"), rail=(0.1, 0.5, "rail"), rd_rail=(0.1, 0.5, "rail"),
                  stencil_lt=(0.0, 0.55, "paint"), blade=(0.45, 0.28, "steel"), o_pale=(0.30, 0.34, "steel"), o_tip=(0.0, 0.14, "glass"),
                  o_ring=(0.0, 0.2, "glass"), o_plinth=(0.0, 0.80, "paint"), o_kiosk=(0.2, 0.44, "paint"), barrel=(0.2, 0.45, "paint"),
                  crate=(0.0, 0.75, "paint"), crate_dk=(0.2, 0.45, "paint"), grating=(0.3, 0.55, "paint"), concrete=(0.0, 0.85, "paint"),
                  cable=(0.0, 0.85, "rubber")),
        emit=dict(o_tip=(0.04, 0.26, 0.26), o_ring=(0.022, 0.15, 0.15)),
        kind=dict({k: "brass" for k in ("roof", "roof2", "wall", "o_kiosk")}, glow_dk="glass"),
        # (the yard's brass rows had dust film 0.38 / top dust 0.38 / sand 0.5: right for its pale gold, but they turned
        # these buildings' dark bronze and brown stone pale grey-brown - first build; here dust and sand are low, as the
        # Harkonnen dark rows, and the dirt is stains, run-off and grime)
        #          mottle film  soft  cavity wear chips grime streak dust  sand
        wear=dict(brass=(0.050, 0.18, 0.34, 0.60, 0.45, 0.06, 0.28, 0.22, 0.16, 0.28),
                  paint=(0.090, 0.14, 0.36, 0.60, 0.35, 0.18, 0.28, 0.24, 0.14, 0.28),
                  steel=(0.080, 0.06, 0.35, 0.60, 0.45, 0.00, 0.26, 0.14, 0.06, 0.20),
                  rail=(0.030, 0.10, 0.06, 0.08, 0.20, 0.10, 0.10, 0.00, 0.10, 0.30)),
        #            blotch run-off low  soot  rust  recess sand
        grime_w=dict(brass=(0.80, 0.55, 0.50, 0.80, 0.75, 0.22), paint=(0.80, 0.50, 0.50, 0.80, 0.70, 0.20),
                     steel=(0.70, 0.30, 0.45, 0.80, 0.00, 0.10), rail=(0.20, 0.00, 0.25, 0.50, 0.00, 0.00)),
        uv_scale=dict(o_tip=0.6, o_ring=0.5, o_plinth=0.7),
        settings=dict(MAT_GRIME=dict(white=0.7, gold=0.7, hf_apron=0.6), STAIN=(0.215, 0.165, 0.100), RUNOFF=(0.300, 0.220, 0.130),
                      RUST=(0.350, 0.650, 0.550), RUST_DK=(0.250, 0.330, 0.270), LOW=(0.430, 0.350, 0.250), SOOT=(0.130, 0.105, 0.080),
                      CAVITY=(0.105, 0.078, 0.050), DUST=(0.800, 0.670, 0.440), SAND=(0.700, 0.585, 0.400), POLISH=("steel", "brass")),
        grit=(0.260, 0.190, 0.110)),
)


def setup(key, parts, house="ATREIDES", **kw):
    """BC.setup with a house's v2 palette and dirt (STYLES); kw adds to / overrides it (col=, spec=, kind=, ... and BC
    settings)."""
    st = STYLES[house]
    col = dict(st["col"], **kw.pop("col", {}))
    spec = dict(st["spec"], **kw.pop("spec", {}))
    kind = dict(st["kind"], **kw.pop("kind", {}))
    wear = dict(st["wear"], **kw.pop("wear", {}))
    grime_w = dict(st["grime_w"], **kw.pop("grime_w", {}))
    uv = dict(st.get("uv_scale", {}), **kw.pop("uv_scale", {}))
    emit = dict(st.get("emit", {}), **kw.pop("emit", {}))
    settings = dict(DETAIL=DETAIL, SHELL_MATS=(), SHELL_STREAKS=None)
    settings.update(st["settings"])
    settings.update(kw)
    BC.setup(key, parts, col=col, spec=spec, kind=kind, wear=wear, grime_w=grime_w, uv_scale=uv, emit=emit, **settings)
    BC.WEATHERING, BC.MOTTLE = 1.6, 1.8             # the Atreides yard v2's level ("we need to add dirt for sure")


# ------------------------------------------------------------------------------------------------
# The approved model with the round-2 detail pass


def approved(mod, expect=None, prepare=None, skip=("glow",), expect_main=None, drop=None, over=None):
    """mod.build(False)'s nodes with reimagined_detail on every node but `skip` - what reimagined_build.build makes
    for the Reimagined pack (its detail pass runs per node in the order atreides_kit.assemble joins them). Stops if
    the evaluated triangle count is not `expect` (the pack's round-2 model). -> the build() dict (nodes: parts)."""
    import reimagined_detail as RD
    import ho_common as HC
    RD.tag_helpers(K)
    RD.install("building", 34000, skip_nodes=tuple(skip), **(over or {}))      # (over: reimagined_build.OVER of the key)
    if prepare:
        prepare()
    built = mod.build(False)
    nodes = built["nodes"]
    if expect_main is not None:                     # the main pack's model (no round-2 model of this key): before the detail
        n0 = HC.triangles([p for p in nodes.values()])
        if n0 != expect_main:
            raise SystemExit(f"the approved model: {n0} triangles, not the main pack's {expect_main:,} - its generator changed")
        BC.log(f"the approved model: {n0} triangles (as the main pack's)")
    plan = None
    if expect_main is not None:                     # the detail may not widen the plan (fitToFootprint would place it anew)
        plan = HC.plan_bounds([o for n, ps in nodes.items() if n != "glow" for o in ps])
    for name, parts in nodes.items():
        if not parts or name in skip:
            continue
        added, tris = RD.detail(parts, RD.STATE["profile"], RD.STATE["budget"] - RD.STATE["used"], name)
        RD.STATE["used"] += tris
        if plan:
            import bpy
            out = [o for o in added if o.type == "MESH" and (not all(plan[0] - 0.02 <= v.co.x <= plan[1] + 0.02 and
                                                                     plan[2] - 0.02 <= v.co.y <= plan[3] + 0.02 for v in o.data.vertices)
                                                             or (drop is not None and drop(o)))]
            for o in out:
                added.remove(o)
                bpy.data.objects.remove(o)
            if out:
                BC.log(f"  detail {name}: {len(out)} parts dropped (outside the approved plan / in a free cell)")
        parts += added
    RD.uninstall()
    n = HC.triangles([p for p in nodes.values()])
    if expect is not None and n != expect:
        raise SystemExit(f"the approved model: {n} triangles, not the pack's {expect:,} - its generator or the detail pass changed")
    BC.log(f"the approved model with the round-2 detail: {n} triangles" + (" (as the pack's)" if expect else ""))
    return built


# ------------------------------------------------------------------------------------------------
# The cells: plan bounds, walkable / free cells, exit paths


def inside(poly, x, y):
    c = False
    j = len(poly) - 1
    for i in range(len(poly)):
        (xi, yi), (xj, yj) = poly[i], poly[j]
        if (yi > y) != (yj > y) and x < (xj - xi) * (y - yi) / (yj - yi) + xi:
            c = not c
        j = i
    return c


def corridor(a, b, half):
    """The rectangle of half-width `half` round the segment a -> b (a polygon)."""
    dx, dy = b[0] - a[0], b[1] - a[1]
    ln = math.hypot(dx, dy)
    nx, ny = -dy / ln * half, dx / ln * half
    return [(a[0] + nx, a[1] + ny), (b[0] + nx, b[1] + ny), (b[0] - nx, b[1] - ny), (a[0] - nx, a[1] - ny)]


def rect(x0, x1, y0, y1):
    return [(x0, y0), (x1, y0), (x1, y1), (x0, y1)]


class FootKeep:
    """bounds = the approved plan (x0, x1, y0, y1; set by the building from its parts); zones = [(label, polygon,
    z_max[, z_top])]: no vertex of a new part above z_max (and below z_top: a passage under a roof) inside the
    polygon."""

    def __init__(self, zones=()):
        self.zones = list(zones)
        self.bounds = None

    def __call__(self, objs, label, origin=(0.0, 0.0, 0.0)):
        bad = []
        b = self.bounds
        for o in objs:
            for v in o.data.vertices:
                x, y, z = v.co.x + origin[0], v.co.y + origin[1], v.co.z + origin[2]
                if b and not (b[0] <= x <= b[1] and b[2] <= y <= b[3]):
                    bad.append((o.name, "outside the plan", round(x, 1), round(y, 1), round(z, 1)))
                for zone in self.zones:
                    zl, poly, zmax = zone[:3]
                    ztop = zone[3] if len(zone) > 3 else 1e9
                    if zmax < z < ztop and inside(poly, x, y):
                        bad.append((o.name, zl, round(x, 1), round(y, 1), round(z, 1)))
        if bad:
            raise SystemExit(f"{label}: {len(bad)} vertices misplaced, e.g. {bad[:4]}")
        return objs


# ------------------------------------------------------------------------------------------------
# Stains


def floor_stains(drives=(), drive_r=6.0, z_floor=1.6, grit=GRIT):
    """SURFACE_EXTRA: fine brown grit over everything (the yard v2's), and oil / tyre grime on the floors along the
    segments `drives` [((x0, y0), (x1, y1))] px - where the units stand and drive out."""

    def extra(T, name, kind, ctx, cur, rough_s, metal_s, W):
        if kind in ("glass", "rail") or name.startswith("HOUSE"):
            return cur, rough_s, metal_s
        g = T.mul(T.remap(T.noise(38.0, 3.0, offset=71.0), 0.50, 0.64, 0.0, 1.0), T.remap(T.noise(6.0, 3.0, offset=73.0), 0.30, 0.70, 0.30, 1.0))
        cur = T.mix(T.mul(g, min(0.55, 0.30 * W * BC.MAT_GRIME.get(name, 1.0))), cur, T.rgb(grit))
        if not drives:
            return cur, rough_s, metal_s
        nodes, links = T.nodes, T.links
        z = ctx["pos"].outputs["Z"]
        low = T.remap(z, z_floor * PX, (z_floor - 1.2) * PX, 0.0, 1.0)
        near = None
        for (a, b) in drives:
            # distance to the segment: |p - a - clamp(t) (b - a)| with t = (p - a).(b - a) / |b - a|^2 (vector nodes)
            sub = nodes.new("ShaderNodeVectorMath")
            sub.operation = "SUBTRACT"
            mp = nodes.new("ShaderNodeMapping")
            mp.inputs["Scale"].default_value = (1.0, 1.0, 0.0)
            links.new(T.geo.outputs["Position"], mp.inputs["Vector"])
            links.new(mp.outputs[0], sub.inputs[0])
            sub.inputs[1].default_value = (a[0] * PX, a[1] * PX, 0.0)
            ab = ((b[0] - a[0]) * PX, (b[1] - a[1]) * PX, 0.0)
            ll = ab[0] ** 2 + ab[1] ** 2
            dot = nodes.new("ShaderNodeVectorMath")
            dot.operation = "DOT_PRODUCT"
            links.new(sub.outputs[0], dot.inputs[0])
            dot.inputs[1].default_value = (ab[0] / ll, ab[1] / ll, 0.0)
            t = T.op("MINIMUM", T.op("MAXIMUM", dot.outputs["Value"], 0.0), 1.0)
            sc = nodes.new("ShaderNodeVectorMath")
            sc.operation = "SCALE"
            sc.inputs[0].default_value = ab
            links.new(t, sc.inputs["Scale"])
            d = nodes.new("ShaderNodeVectorMath")
            d.operation = "DISTANCE"
            links.new(sub.outputs[0], d.inputs[0])
            links.new(sc.outputs[0], d.inputs[1])
            f = T.remap(d.outputs["Value"], drive_r * PX, drive_r * 0.35 * PX, 0.0, 1.0)
            near = f if near is None else T.op("MAXIMUM", near, f)
        oil = T.mul(T.remap(T.noise(7.5, 4.0, offset=61.0), 0.40, 0.62, 0.15, 1.0), T.remap(T.noise(23.0, 3.0, offset=63.0), 0.30, 0.70, 0.5, 1.0))
        f_oil = T.mul(T.mul(T.mul(near, low), oil), min(0.7, 0.40 * W))
        cur = T.mix(f_oil, cur, T.rgb(OIL))
        return cur, T.mixf(f_oil, rough_s, 0.6), T.mixf(f_oil, metal_s, 0.0)
    return extra


# ------------------------------------------------------------------------------------------------
# Per building type: the keep-outs (model px; fit_s = how far fitToFootprint shows the model south of its authored
# place, so a cell edge at game y lies at model y + fit_s) and the approved part as a part builder


def barracks_keep(fit_s):
    """The soldiers walk from the hall (barracks_door.SPAWN, shown fit_s south) straight south out of the cells; the
    front row (cells y < -16) is walkable."""
    sx = 7.0
    return FootKeep([("on the soldiers' path", corridor((sx, 7.0 + fit_s), (sx, -40.0), 6.8), 0.3, 22.5),   # (a soldier: 22 px)
                     ("on the walkable row", rect(-60.0, 60.0, -80.0, -16.0 + fit_s), 0.45)])


def light_factory_keep(fit_s, floors):
    """The walkable front row (cells y < -16) and the exit floor (rectangles of the base node's floor parts)."""
    return FootKeep([("on the walkable row", rect(-80.0, 80.0, -80.0, -16.0 + fit_s), 0.45)] +
                    [("on the exit floor", rect(*b), 1.6) for b in floors])


def heavy_factory_keep(P, fit_s=0.0):
    """heavy_factory_kit: the unit's way out (exit point 1 -> bay door -> apron -> exit cell) below the bay's ceiling,
    the two free top corner cells (above 2 px), the walkable front row."""
    import heavy_factory_kit as HF
    return FootKeep([("in the unit's way out", corridor((HF.SPAWN[0], HF.SPAWN[1] + fit_s), (-40.0, -14.4 + fit_s), 13.0), 0.6, P["bay_h"] + 0.6),
                     ("on a free cell", rect(-80.0, P["free_w"][0], P["free_w"][1] + fit_s, 120.0), 2.0),
                     ("on a free cell", rect(P["free_e"][0], 80.0, P["free_e"][1] + fit_s, 120.0), 2.0),
                     ("on the walkable row", rect(-80.0, 80.0, -80.0, -22.4 + fit_s), 0.6)])


def obj_box(objs):
    xs = [v.co.x for o in objs for v in o.data.vertices]
    ys = [v.co.y for o in objs for v in o.data.vertices]
    return (min(xs), max(xs), min(ys), max(ys))


class Approved:
    """The approved model as the first part builder: Approved(mod, expect_main=N, prepare=fn)(main, moving, anchors) -
    the main node into main, the other nodes (base, glow) as still nodes; sets .probe, .keep.bounds, .anchors, .nodes."""

    def __init__(self, mod, keep, expect=None, expect_main=None, prepare=None, drop=None, skip=("glow",), over=None):
        self.mod, self.keep, self.expect, self.expect_main, self.prepare, self.drop = mod, keep, expect, expect_main, prepare, drop
        self.skip, self.over = skip, over
        self.probe, self.nodes, self.anchors = None, None, []

    def __call__(self, main, moving, anchors):
        import ho_common as HC
        built = approved(self.mod, self.expect, self.prepare, expect_main=self.expect_main, drop=self.drop, skip=self.skip, over=self.over)
        nodes = self.nodes = built["nodes"]
        solid = [o for n in ("base", "main") for o in nodes.get(n, ())]
        self.probe = HC.Probe(solid)
        self.keep.bounds = HC.plan_bounds(solid)
        BC.log(f"plan bounds {[round(v, 1) for v in self.keep.bounds]}")
        main.extend(nodes["main"])
        origins = built.get("origins", {})
        for n, parts in nodes.items():                  # base, glow, a pose node (silo fill, outpost dish): at its origin
            if n != "main" and parts:
                moving.append((parts, n, origins.get(n, (0.0, 0.0, 0.0)), "fixed"))
        ap = built.get("anchor_parent", {})            # (a turret's muzzle anchor: on the turret node)
        got = [(n, p, sz, ap[n]) if n in ap else (n, p, sz) for (n, p, sz) in built.get("anchors", [])]
        anchors.extend(got)
        self.anchors = got


def heavy_factory_dress(P, A, keep, main, moving, anchors, mast=None, stack=None, rail_to=8.0, rail_from=2.5, number="03",
                        cowl="wall", base="steel_dk", lamp_mat="rail", spikes=False):
    """The fittings of a heavy factory v2 (heavy_factory_kit layout, P = HF.derive(the house's P)) in the Atreides
    heavy factory v2's places: a caged ladder up the hall's south-east wall at its south corner (the house panels fill
    the rest of the wall), the unit number above the middle panel, a railing along the roof's south-east edge (from
    hs0 + rail_from to hs1 - rail_to: clear of the stacks / tower), a roof extractor (fan_0), the weather mast on
    `mast` ((t, s): a tower's cap) or on a free roof spot, rungs and a red lamp up `stack` ((t, s, r, top z)), drums,
    crates and a lamp post on the terrace; `spikes`: black spikes on the roof rim's corners (Harkonnen)."""
    import heavy_factory_kit as HF
    import ho_common as HC
    cx = HF.Ctx(K, P, False, {})
    pr = A.probe
    h0, h1, hs0, hs1 = P["hall"]
    ph, H = P["ph"], P["hall_h"]
    se = P["ang"]
    out = []
    zr = pr.top(*cx.R(h1 - 4.0, (hs0 + hs1) / 2))
    sl = hs0 + 1.3                                       # the ladder, with a safety cage over its upper part
    HC.wall_ladder(out, pr, "hall_ladder", cx.R(h1, sl), se, ph + 0.1, zr, grab_in=1.4)
    for k, z in enumerate(range(int(ph + 7), int(zr) - 1, 3)):
        a, b = cx.R(h1 + 0.9, sl - 1.0, z), cx.R(h1 + 0.9, sl + 1.0, z)
        c, d = cx.R(h1 + 2.6, sl - 1.0, z), cx.R(h1 + 2.6, sl + 1.0, z)
        for i, (p0, p1) in enumerate(((a, c), (c, d), (d, b))):
            out.append(BC.beam(f"hall_cage{k}_{i}", p0, p1, 0.16, 0.16, "rail"))
    for i, ss in enumerate((-1.0, 1.0)):
        out.append(BC.beam(f"hall_cage_v{i}", cx.R(h1 + 2.6, sl + ss, ph + 7), cx.R(h1 + 2.6, sl + ss, zr - 0.5), 0.16, 0.16, "rail"))
    sn = hs0 + 21.0
    lift = pr.snap(cx.R(h1, sn), se, (H - 3.0, H - 2.4, H - 1.8), 1.6) + 0.12
    HC.number(out, "hall_num", HC.Flat(cx.R(h1, sn), se + 90.0, se, H - 1.6), number, w=1.2, h=2.0, lift=lift)
    BC.railing(out, "roof_rail", [cx.R(h1 - 1.0, hs0 + rail_from, zr), cx.R(h1 - 1.0, hs1 - rail_to, zr)], 2.0)
    cands = [cx.R(t, s_) for t in (h1 - 6.0, h1 - 9.0, h1 - 12.0, h1 - 15.0, h0 + 20.0) for s_ in (hs0 + 4.0, hs0 + 8.0, (hs0 + hs1) / 2, hs0 + 14.0, hs0 + 18.0)]
    fp, zf = pr.spot(cands, 2.6, "extractor")
    HC.fan(out, moving, anchors, "roof_fan", fp, zf, "fan_0", 0, keep, r=1.8, cowl=cowl, base=base)
    if mast:
        tp = cx.R(*mast)
        zt = pr.top(*tp)
    else:
        tp, zt = pr.spot([q for q in cands if math.hypot(q[0] - fp[0], q[1] - fp[1]) > 6.0], 0.8, "weather mast")
    HC.weather_mast(out, moving, anchors, (tp[0], tp[1], zt - 0.3), zt + 7.5, BC.unit(se), fin="h_strap" if spikes else "red_p")
    if stack:
        t, s_, r, top = stack
        sp = cx.R(t, s_)
        HC.rungs(out, "stack_rung", sp, r, -100.0, zr + 7.0, top - 2.0)
        bq = BC.polar(sp, r + 1.1, se, top - 1.0)
        out.append(BC.beam("stack_beacon_arm", BC.polar(sp, r, se, top - 1.4), (bq[0], bq[1], top - 1.4), 0.3, 0.25, "steel_dk"))
        out.append(K.cyl("stack_beacon_s", bq[:2], 0.36, top - 1.5, top - 1.15, "steel_dk", 8))
        out.append(K.ball("stack_beacon", bq, 0.42, "red", 8))
        anchors.append(("fx_beacon_1", bq, 0.4))
    if spikes:
        for k, (t, s_) in enumerate(((h1 - 0.4, hs0 + 0.4), (h0 + 0.6, hs0 + 0.4), (h1 - 0.4, hs1 - 0.6))):
            q = cx.R(t, s_)
            z0 = pr.top(*q)
            out.append(K.cyl(f"rim_spike{k}_s", q, 0.6, z0 - 0.05, z0 + 0.4, "hk_brass", 8))
            out.append(K.cyl(f"rim_spike{k}", q, 0.48, z0 + 0.4, z0 + 2.6, "h_strap", 6, 0.05))
    main.extend(keep(out, "hall"))
    out = []                                             # the terrace (local t, s as on the Atreides heavy factory v2)
    for k, ((t, s_), mt) in enumerate((((32.0, -0.4), "barrel"), ((33.6, -2.0), "rust"), ((30.6, 1.6), "barrel"))):
        q = cx.R(t, s_)
        HC.barrel(out, f"barrel{k}", q, mt, pr.top(*q))
    for k, (t, s_, a, hl, hw, h) in enumerate(((29.2, 21.2, 0.0, 1.4, 1.2, 2.4), (27.4, 19.4, 12.0, 1.0, 0.9, 1.6))):
        q = cx.R(t, s_)
        HC.crate(out, f"crate{k}", q, se + a, hl, hw, h, z0=pr.top(*q))
    q = cx.R(33.6, 13.7)
    HC.lamp_post(out, anchors, "post", q, pr.top(*q), 7.0, "fx_light_2", material=lamp_mat)
    main.extend(keep(out, "terrace"))


def free_cell_drop(fit_s=0.0, depth=0.8):
    """A detail part to drop from a heavy factory: a vertex above 2 px more than `depth` px inside one of the two free
    top corner cells (model x < -16 or x > 16, y > 41.6 + fit_s) - fitToFootprint would shrink the model (its kTol 1 px)."""
    y0 = 41.6 + fit_s

    def bad(o):
        for v in o.data.vertices:
            x, y, z = v.co
            if z > 2.0 and y > y0 + depth and abs(x) > 16.0 + depth:
                return True
        return False
    return bad


# ------------------------------------------------------------------------------------------------
# The palaces, research centres and high-tech factories: keep-outs from the template's cells, automatic placement


def cells_keep(occ, solid, move=(0.0, 0.0), extra=()):
    """FootKeep from a template's occupied / solid masks (Templates.bin tilesOccupiedAll / Solid, bit y * 4 + x):
    nothing above 0.45 px on a walkable cell (occupied, not solid), nothing above 2 px on a free cell of the box.
    move = (east, south) px fitToFootprint shows the model by: a cell at game px (gx east, gs south of the occupied cells'
    centroid) is the authored point (gx - move[0], move[1] - gs)."""
    cells = [(k % 4, k // 4) for k in range(16) if occ & (1 << k)]
    cx = sum(c[0] for c in cells) / len(cells) * 32 + 16
    cy = sum(c[1] for c in cells) / len(cells) * 32 + 16
    x1, y1 = max(c[0] for c in cells), max(c[1] for c in cells)
    zones = []
    for y in range(y1 + 1):
        for x in range(x1 + 1):
            k = y * 4 + x
            gx0, gx1 = x * 32 - cx - move[0], (x + 1) * 32 - cx - move[0]
            n0, n1 = move[1] - ((y + 1) * 32 - cy), move[1] - (y * 32 - cy)
            if occ & (1 << k) and not solid & (1 << k):
                zones.append(("on a walkable cell", rect(gx0 - 0.5, gx1 + 0.5, n0 - 0.5, n1 + 0.5), 0.45))
            elif not occ & (1 << k):
                zones.append(("on a free cell", rect(gx0 + 0.8, gx1 - 0.8, n0 + 0.8, n1 - 0.8), 2.0))
    return FootKeep(zones + list(extra))


def auto_dress(A, keep, main, moving, anchors, style="ATREIDES", mast=True, fan=True, ladder=True, clutter=True, lamp=True,
               fan_r=1.7, light0=2):
    """Small fittings placed from the approved model's surfaces (Probe), each checked by `keep`:
    a weather mast on the highest level roof spot, an extractor (fan_0) on another level roof, a ladder from open
    ground up a wall to a roof, drums / a crate / a lamp post on open ground beside the building (fx_light_<light0>)."""
    import ho_common as HC
    pr = A.probe
    b = keep.bounds
    kw = dict(ATREIDES=dict(mast=dict(), fan=dict(cowl="wall", base="steel_dk"), lamp="rail"),
              HARKONNEN=dict(mast=dict(fin="h_strap"), fan=dict(cowl="hk_shell", base="h_strap"), lamp="rail"),
              ORDOS=dict(mast=dict(fin="o_tip", mast="door_fr"), fan=dict(cowl="o_kiosk", guard="door_fr", base="o_plinth", tip_mat="o_tip"),
                         lamp="door_fr"))[style]
    grid = [(x, y) for y in [b[2] + 2.0 + 2.5 * j for j in range(int((b[3] - b[2] - 4) / 2.5) + 1)]
            for x in [b[0] + 2.0 + 2.5 * i for i in range(int((b[1] - b[0] - 4) / 2.5) + 1)]]
    tops = {q: pr.top(*q) for q in grid}

    def blocked(q, z, r):
        for zone in keep.zones:
            zl, poly, zmax = zone[:3]
            ztop = zone[3] if len(zone) > 3 else 1e9
            if z + 12.0 > zmax and z < ztop and any(inside(poly, q[0] + dx, q[1] + dy) for dx in (-r, 0, r) for dy in (-r, 0, r)):
                return True
        return False

    def try_place(fn, label):
        out = []
        try:
            fn(out)
            keep(out, label)
        except SystemExit as e:
            BC.log(f"  auto {label}: skipped ({str(e)[:90]})")
            import bpy
            for o in out:
                bpy.data.objects.remove(o)
            return False
        main.extend(out)
        return True
    placed = {}
    if mast:
        cands = sorted([q for q in grid if tops[q] > 6.0], key=lambda q: -tops[q])
        for q in cands:
            nm, na = len(moving), len(anchors)
            try:
                m, zm = pr.spot([q], 0.8, "mast", tol=0.25)
            except SystemExit:
                continue
            if blocked(m, zm, 1.0):
                continue

            def f(out, m=m, zm=zm):
                HC.weather_mast(out, moving, anchors, (m[0], m[1], zm), zm + 8.5, BC.unit(0.0), **kw["mast"])
            if try_place(f, "weather mast"):
                placed["mast"] = m
                break
            del moving[nm:]
            del anchors[na:]
    if fan:
        cands = sorted([q for q in grid if tops[q] > 5.0 and (not placed.get("mast") or math.hypot(q[0] - placed["mast"][0], q[1] - placed["mast"][1]) > 6.0)],
                       key=lambda q: -tops[q])
        for q in cands:
            try:
                fp, zf = pr.spot([q], fan_r + 0.9, "fan", tol=0.2)
            except SystemExit:
                continue
            if blocked(fp, zf, fan_r + 1.0):
                continue
            nm, na = len(moving), len(anchors)

            def f(out, fp=fp, zf=zf):
                HC.fan(out, moving, anchors, "roof_fan", fp, zf, "fan_0", 0, keep, r=fan_r, **kw["fan"])
            if try_place(f, "extractor"):
                placed["fan"] = fp
                break
            del moving[nm:]
            del anchors[na:]
    open_ground = [q for q in grid if tops[q] < 0.3 and not blocked(q, 0.0, 1.6)]
    if ladder:
        done = False
        for side, (dx, dy, ang) in (("south", (0.0, 2.5, -90.0)), ("west", (2.5, 0.0, 180.0)), ("east", (-2.5, 0.0, 0.0))):
            for q in open_ground:
                w = (q[0] + dx, q[1] + dy)              # the wall just behind the ground point (towards the building)
                zw = pr.top(w[0] + dx * 0.8, w[1] + dy * 0.8)
                if not 4.5 < zw < 18.0:
                    continue

                def f(out, w=w, zw=zw, ang=ang, dx=dx, dy=dy):
                    HC.wall_ladder(out, pr, "wall_ladder", w, ang, 0.15, zw, grab_in=1.2, half=0.65)
                if try_place(f, "ladder"):
                    done = True
                    break
            if done:
                break
    if clutter or lamp:
        near = [q for q in open_ground if any(tops.get((q[0] + ddx, q[1] + ddy), 0.0) > 2.0
                                              for ddx in (-2.5, 0.0, 2.5) for ddy in (-2.5, 0.0, 2.5))]
        near.sort(key=lambda q: q[1])                   # the southern (camera) side first
        got = []
        for q in near:
            if all(math.hypot(q[0] - g[0], q[1] - g[1]) > 2.6 for g in got):
                got.append(q)
            if len(got) >= 5:
                break
        items = []
        if clutter:
            items += [("barrel", "barrel"), ("barrel", "rust"), ("crate", None)]
        if lamp:
            items.append(("lamp", None))
        for (kind, mat), q in zip(items, got):
            if kind == "barrel":
                try_place(lambda out, q=q, mat=mat: HC.barrel(out, f"barrel_{int(q[0])}_{int(q[1])}", q, mat, 0.0), "drum")
            elif kind == "crate":
                try_place(lambda out, q=q: HC.crate(out, f"crate_{int(q[0])}_{int(q[1])}", q, 15.0, 1.2, 1.0, 2.0), "crate")
            else:
                na = len(anchors)
                if not try_place(lambda out, q=q: HC.lamp_post(out, anchors, "post", q, 0.0, 6.8, f"fx_light_{light0}", material=kw["lamp"]), "lamp post"):
                    del anchors[na:]
    names = [o.name for o in main]
    BC.log(f"  auto dress: {sorted(placed)}; ladder {any(n.startswith('wall_ladder') for n in names)}, "
           f"drums {sum(1 for n in names if n.startswith('barrel_') and n.count('_') == 2)}, "
           f"crates {sum(1 for n in names if n.startswith('crate_') and n.count('_') == 2)}, lamp {any(n.startswith('post_') for n in names)}")


def extra_dress(A, keep, main, moving, anchors, style="ATREIDES", beacons=3, fan2=True, clutter2=True, fan_r=1.4):
    """Hand-picked extras for busy roofs (palaces, research centres; after auto_dress): small red beacon lamps on the
    highest points of the tallest features (fx_beacon_1..), a second extractor (fan_1) on another level roof, a
    second group of drums / a crate on open ground on the far side. Each checked by `keep`; nothing new in silhouette."""
    import ho_common as HC
    import bpy
    pr = A.probe
    b = keep.bounds
    step = 2.0
    grid = [(x, y) for y in [b[2] + 1.5 + step * j for j in range(int((b[3] - b[2] - 3) / step) + 1)]
            for x in [b[0] + 1.5 + step * i for i in range(int((b[1] - b[0] - 3) / step) + 1)]]
    tops = {q: pr.top(*q) for q in grid}

    def put(fn, label):
        out = []
        try:
            fn(out)
            keep(out, label)
        except SystemExit as e:
            BC.log(f"  extra {label}: skipped ({str(e)[:80]})")
            for o in out:
                bpy.data.objects.remove(o)
            return False
        main.extend(out)
        return True
    got = []
    for q in sorted(grid, key=lambda q: -tops[q]):            # beacons: local maxima, 10 px apart
        if len(got) >= beacons or tops[q] < 8.0:
            break
        if any(math.hypot(q[0] - g[0], q[1] - g[1]) < 10.0 for g in got):
            continue
        if any(tops.get((q[0] + dx, q[1] + dy), 0.0) > tops[q] + 0.05 for dx in (-step, 0, step) for dy in (-step, 0, step)):
            continue
        z = tops[q]
        k = len(got) + 1
        na = len(anchors)

        def f(out, q=q, z=z, k=k):
            out.append(K.cyl(f"beacon{k}_s", q, 0.34, z - 0.15, z + 0.3, "steel_dk", 8))
            out.append(K.ball(f"beacon{k}", (q[0], q[1], z + 0.62), 0.36, "red", 8))
            anchors.append((f"fx_beacon_{k}", (q[0], q[1], z + 0.62), 0.35))
        if put(f, f"beacon {k}"):
            got.append(q)
        else:
            del anchors[na:]
    fan_done = False
    if fan2:
        used = [o for o in main if o.name.startswith(("roof_fan", "mast"))]
        taken = [(sum(v.co.x for v in o.data.vertices) / len(o.data.vertices), sum(v.co.y for v in o.data.vertices) / len(o.data.vertices))
                 for o in used if o.data.vertices]
        for q in sorted([q for q in grid if tops[q] > 4.0], key=lambda q: -tops[q]):
            if any(math.hypot(q[0] - t[0], q[1] - t[1]) < 7.0 for t in taken + got):
                continue
            try:
                fp, zf = pr.spot([q], fan_r + 0.9, "fan", tol=0.2)
            except SystemExit:
                continue
            nm, na = len(moving), len(anchors)
            kw = dict(ATREIDES=dict(cowl="wall", base="steel_dk"), HARKONNEN=dict(cowl="hk_shell", base="h_strap"),
                      ORDOS=dict(cowl="o_kiosk", guard="door_fr", base="o_plinth", tip_mat="o_tip"))[style]
            if put(lambda out, fp=fp, zf=zf: HC.fan(out, moving, anchors, "roof_fan2", fp, zf, "fan_1", 1, keep, r=fan_r, **kw), "extractor 2"):
                fan_done = True
                break
            del moving[nm:]
            del anchors[na:]
    n_cl = 0
    if clutter2:
        ground = [q for q in grid if tops[q] < 0.3 and any(tops.get((q[0] + dx, q[1] + dy), 0.0) > 2.0
                                                          for dx in (-step, 0, step) for dy in (-step, 0, step))]
        ground.sort(key=lambda q: -q[1])                        # the far (north) side this time
        olds = [o for o in main if o.name.startswith(("barrel_", "crate_", "post_"))]
        oc = [(sum(v.co.x for v in o.data.vertices) / len(o.data.vertices), sum(v.co.y for v in o.data.vertices) / len(o.data.vertices)) for o in olds]
        picks = []
        for q in ground:
            if all(math.hypot(q[0] - p[0], q[1] - p[1]) > 2.6 for p in picks) and all(math.hypot(q[0] - c[0], q[1] - c[1]) > 8.0 for c in oc):
                picks.append(q)
            if len(picks) >= 3:
                break
        for i, q in enumerate(picks):
            if i < 2:
                ok = put(lambda out, q=q, i=i: HC.barrel(out, f"xbarrel{i}", q, "barrel" if i else "rust", 0.0), "drum")
            else:
                ok = put(lambda out, q=q: HC.crate(out, "xcrate", q, 25.0, 1.1, 0.9, 1.8), "crate")
            n_cl += ok
    BC.log(f"  extra dress: beacons {len(got)}, second extractor {fan_done}, clutter {n_cl}")
