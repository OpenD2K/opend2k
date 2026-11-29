"""Reimagined Atreides barracks, redesign v2 - the wind trap recipe (docs/3d-models.md "Atreides barracks, light
factory, heavy factory v2"): the approved model EXACTLY as it is, plus human-scale detail, real materials and
lived-in dirt.

Nothing of the approved model is re-formed: its parts are built by its own generator (atreides_barracks.py: the hawk
wing, the stone body with the domes and the leaning mast, the white domed gate tower with the soldiers' lit doorway
and its paved forecourt, the east machinery with the house panels, the small generator) and get the round-2 detail
pass of the Reimagined pack (reimagined_detail.py) - the same 11,392 triangles at the same places. What is new (small,
the silhouette stays the original's):

  * east machinery: a door with a lamp in its south face, the unit number `01` over it, a railing along its roof's
    east edge; an extractor (`fan_0`) on the body's roof;
  * the generator: an exhaust stack (`fx_smoke_0`: it smokes while the barracks trains), drums, crates, a cable to
    the body;
  * the house dome: a weather mast on its crown (vane, cup anemometer, red beacon, whip antenna);
  * nothing on the soldiers' path or on the walkable front row (FootKeep), nothing outside the approved plan (the
    model is placed as before).
Materials and dirt: building_common's surface pass at the Atreides yard v2's level (factory_v2_common).

    blender -b --factory-startup --python tools/models/reimagined_barracks_v2.py -- --out DIR [--work DIR] [--lod 0.36]
        [--no-bake] [--bake-size 2048] [--weathering 1.6] [--mottle 1.8] [--preview DIR] [--tris]
    install: tools/models/wind_trap_check/install.sh DIR artpacks/models-reimagined ATREIDES_BARRACKS

Everything is in ORIGINAL SPRITE PIXELS (1 px = 1/32 tile; x east, y north of the footprint centre, z up).
Nothing is copied from the original art.
"""
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import building_common as BC  # noqa: E402
import factory_v2_common as FC  # noqa: E402
import ho_common as HC  # noqa: E402
import atreides_barracks as B  # noqa: E402  (the approved model)

K, PX = BC.K, BC.PX
beam, tube, obox, polar = BC.beam, BC.tube, BC.obox, BC.polar
P = B.P
KEY = "ATREIDES_BARRACKS"

PROBE = None
# the soldiers walk from the hall (7, 2) straight south out of the cells (barracks_door.SPAWN / EXIT); the front row
# (y < -16) is walkable: nothing new stands there (the model is shown 0.5 px west, scale 0.995: as authored)
KEEP = FC.FootKeep([("on the soldiers' path", FC.corridor((7.0, 7.0), (7.0, -34.0), 6.8), 0.3),
                    ("on the walkable row", FC.rect(-40.0, 40.0, -60.0, -16.0), 0.45)])
EXHAUST = [0.0, 0.0, 0.0]


def keep(objs, label, origin=(0.0, 0.0, 0.0)):
    return KEEP(objs, label, origin)


def approved(main, moving, anchors):
    global PROBE
    built = FC.approved(B, 11392, prepare=lambda: B.BD.install(K, path=(0.900, 0.870, 0.790)))
    nodes = built["nodes"]
    PROBE = HC.Probe(nodes["main"])
    KEEP.bounds = HC.plan_bounds(nodes["main"])
    BC.log(f"plan bounds {[round(v, 1) for v in KEEP.bounds]}")
    main.extend(nodes["main"])
    moving.append((nodes["glow"], "glow", (0.0, 0.0, 0.0), "fixed"))
    anchors.extend(built["anchors"])


# ------------------------------------------------------------------------------------------------
# The east machinery: a door, the unit number, a railing; the body roof's extractor


def machinery(main, moving, anchors):
    out = []
    lamp = HC.wall_door(out, PROBE, "mach_door", (31.4, 0.0), -90.0, 0.0, "skirt", w=2.0, h=4.6)
    anchors.append(("fx_light_3", lamp, 0.6))
    lift = PROBE.snap((31.4, 0.0), -90.0, (6.8, 7.6, 8.4), 1.4) + 0.12
    HC.number(out, "mach_num", HC.Flat((31.4, 0.0), 0.0, -90.0, 8.5), "01", w=1.0, h=1.8, lift=lift)
    zm = PROBE.top(32.0, 9.0)                          # the machinery's top east of the house panel: a railing on its edge
    BC.railing(out, "mach_rail", [(32.6, 0.7, zm), (32.6, 17.3, zm)], 2.0)
    fp, zf = PROBE.spot([(12.0, 12.0), (10.0, 12.0), (14.0, 12.0), (4.0, 12.0)], 2.3, "extractor")
    HC.fan(out, moving, anchors, "roof_fan", fp, zf, "fan_0", 0, keep, r=1.5, cowl="skirt", base="steel_dk")
    main.extend(keep(out, "machinery"))


# ------------------------------------------------------------------------------------------------
# The generator (south-west): an exhaust stack, drums, crates, a cable to the body


def generator(main, moving, anchors):
    out = []
    ux, uy = BC.unit(10.0)
    vx, vy = BC.unit(100.0)

    def g(t, s):
        return (-22.0 + ux * t + vx * s, -10.5 + uy * t + vy * s)
    e = g(-4.4, 2.3)
    ze = PROBE.top(*e)
    EXHAUST[:] = [e[0], e[1], ze + 4.2]
    out.append(K.cyl("genr_stack_foot", e, 0.8, ze - 0.1, ze + 0.5, "steel_dk", 8))
    out.append(tube("genr_stack", (e[0], e[1], ze), (e[0], e[1], ze + 4.0), 0.45, "copper_dk", 8))
    out.append(K.cyl("genr_stack_lip", e, 0.6, ze + 3.8, ze + 4.1, "steel_dk", 8))
    out.append(K.cyl("genr_stack_bore", e, 0.34, ze + 4.1, ze + 4.14, "burnt", 8))
    anchors.append(("fx_smoke_0", tuple(EXHAUST), 0.35))
    HC.barrel(out, "barrel0", g(-8.2, 1.4), "barrel")
    HC.barrel(out, "barrel1", g(-8.0, -1.0), "rust")
    HC.crate(out, "crate0", g(7.6, 2.4), 18.0, 1.3, 1.1, 2.2)
    HC.crate(out, "crate1", g(7.8, 2.6), 4.0, 0.9, 0.8, 1.4, z0=2.2)
    BC.flanged_pipe(out, "genr_cable", [g(5.8, 3.6) + (0.6,), g(5.8, 5.2) + (0.6,), (-4.6, -4.0, 0.6)], 0.32, "cable", flange="steel_dk")
    main.extend(keep(out, "generator"))


# ------------------------------------------------------------------------------------------------
# The house dome: a weather mast on its crown


def dome_mast(main, moving, anchors):
    out = []
    c = P["hdome_c"]
    zt = PROBE.top(*c)
    HC.weather_mast(out, moving, anchors, (c[0], c[1], zt - 0.3), zt + 8.5, BC.unit(0.0))
    main.extend(keep(out, "dome mast"))


# ------------------------------------------------------------------------------------------------

PREVIEW_VIEWS = ((-60, 30, 3.4, (0.0, -0.1, 0.25)), (-120, 30, 3.4, (-0.3, 0.1, 0.25)), (-90, 85, 3.6, (0.0, 0.2, 0.2)),
                 (30, 30, 3.4, (0.3, 0.3, 0.25)), (130, 30, 3.4, (-0.3, 0.5, 0.25)))
REVIEW = dict(dist=6.0, target=(0.0, 0.1, 0.35),
              closeups=[("closeup_front", -70, 28, 3.6, 70, (0.1, -0.2, 0.3)), ("closeup_flank", -125, 26, 3.4, 70, (-0.4, 0.1, 0.3)),
                        ("closeup_game", -90, 50, 5.0, 60, (0.0, 0.0, 0.3))])

FC.setup(KEY, [("the approved model", approved), ("machinery", machinery), ("generator", generator), ("dome mast", dome_mast)],
         NODES=dict(main="everything that does not move", glow="the doorway's lights (not baked: real emission)",
                    fan_0="the extractor on the body's roof", vane="the wind vane on the house dome's mast",
                    anemometer="the cup anemometer on the mast's arm"),
         ANCHOR_DOC=dict(fx_light_0="..1: the gate posts' lamps, unchanged", fx_light_2="the doorway's ceiling strip, unchanged",
                         fx_light_3="over the machinery's door", fx_vent_0="the extractor", fx_smoke_0="the generator's exhaust",
                         fx_beacon_0="the red beacon on the dome's mast"),
         FLUE_TOP=EXHAUST, SURFACE_EXTRA=FC.floor_stains(), REVIEW=REVIEW, PREVIEW_VIEWS=PREVIEW_VIEWS, PREVIEW_DIST=5.0)

if __name__ == "__main__":
    BC.main()
