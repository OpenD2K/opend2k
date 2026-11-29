"""Reimagined Ordos heavy factory, redesign v2 - the wind trap recipe in the Ordos dress (docs/3d-models.md "Harkonnen
and Ordos barracks, light factory, heavy factory v2"): the approved model EXACTLY as it is, plus small human-scale
detail, real materials and lived-in dirt.

    blender -b --factory-startup --python tools/models/reimagined_heavy_factory_ordos.py -- --out DIR [--work DIR] [--lod 0.36]
        [--no-bake] [--bake-size 2048] [--weathering 1.6] [--mottle 1.8] [--preview DIR] [--tris]
    install: tools/models/wind_trap_check/install.sh DIR artpacks/models-reimagined ORDOS_HEAVY_FACTORY

Everything is in ORIGINAL SPRITE PIXELS (1 px = 1/32 tile; x east, y north of the model's origin, z up).
Nothing is copied from the original art.
"""
import math
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import building_common as BC  # noqa: E402  (first: the fittings' palette, the surface pass)
import ordos_kit as HK  # noqa: E402,F401  (the house palette on the shared material names)
import factory_v2_common as FC  # noqa: E402
import ho_common as HC  # noqa: E402
import heavy_factory_kit as HF  # noqa: E402
import ordos_heavy_factory as M  # noqa: E402  (the approved model)

K, PX = BC.K, BC.PX
beam, tube, obox, polar = BC.beam, BC.tube, BC.obox, BC.polar
P = M.P
KEY = "ORDOS_HEAVY_FACTORY"
HOUSE = "ORDOS"
FIT_S = 0.0                                        # Graphics: 3D shows the model this many px south (fitToFootprint)
KEEP = FC.heavy_factory_keep(HF.derive(M.P))
A = FC.Approved(M, KEEP, drop=FC.free_cell_drop(), expect_main=17492, prepare=None)
TOPS = []


def keep(objs, label, origin=(0.0, 0.0, 0.0)):
    return KEEP(objs, label, origin)


PD = HF.derive(M.P)


def dress(main, moving, anchors):
    """factory_v2_common.heavy_factory_dress: the caged ladder, number, roof railing, extractor, weather mast on the
    bronze tower's cap, rungs and a red lamp up the chimney, the terrace's drums / crates / lamp post."""
    h0, h1, hs0, hs1 = PD["hall"]
    FC.heavy_factory_dress(PD, A, keep, main, moving, anchors, mast=(h1 - 12.0, hs1 - 4.6), stack=(h1 - 4.5, hs1 - 2.8, 1.5, PD["hall_h"] + 20.0),
                           rail_from=15.5, rail_to=6.5, cowl="o_kiosk", base="o_plinth", lamp_mat="door_fr")


# ------------------------------------------------------------------------------------------------

PREVIEW_VIEWS = ((-60, 30, 4.0, (0.0, 0.5, 0.45)), (-120, 30, 4.0, (-0.3, 0.6, 0.45)), (-90, 85, 4.2, (0.0, 0.7, 0.3)),
                 (30, 30, 4.0, (0.3, 0.9, 0.45)), (130, 30, 4.0, (-0.3, 1.0, 0.45)))
REVIEW = dict(dist=6.5, target=(0.0, 0.3, 0.35),
              closeups=[("closeup_front", -70, 28, 4.0, 70, (0.0, 0.1, 0.3)), ("closeup_flank", -125, 26, 3.6, 70, (-0.5, 0.3, 0.3)),
                        ("closeup_game", -90, 50, 5.4, 60, (0.0, 0.3, 0.3))])
NODES = dict(main="everything that does not move", base="garage floor, apron, the bay's inner walls (2D: under units)",
             glow="the bay's lights and the lit windows (not baked: real emission)", fan_0="the roof extractor",
             vane="the wind vane on the tower's mast", anemometer="its cup anemometer")
ANCHOR_DOC = dict(fx_flue_0="the chimney's top, unchanged", fx_light_0="..1: the bay's ceiling strips, unchanged",
                  fx_light_2="the terrace's lamp post", fx_vent_0="the roof extractor", fx_beacon_0="the mast's beacon",
                  fx_beacon_1="the red lamp on the chimney")

FC.setup(KEY, [("the approved model", A), ("dress", dress)], house=HOUSE,
         NODES=NODES, ANCHOR_DOC=ANCHOR_DOC, FLUE_TOP=TOPS, SURFACE_EXTRA=FC.floor_stains(grit=FC.STYLES[HOUSE]["grit"]),
         REVIEW=REVIEW, PREVIEW_VIEWS=PREVIEW_VIEWS, PREVIEW_DIST=6.0)

if __name__ == "__main__":
    BC.main()
