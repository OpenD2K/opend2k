"""Reimagined Harkonnen heavy factory, redesign v2 - the wind trap recipe in the Harkonnen dress (docs/3d-models.md "Harkonnen
and Ordos barracks, light factory, heavy factory v2"): the approved model EXACTLY as it is, plus small human-scale
detail, real materials and lived-in dirt.

    blender -b --factory-startup --python tools/models/reimagined_heavy_factory_harkonnen.py -- --out DIR [--work DIR] [--lod 0.36]
        [--no-bake] [--bake-size 2048] [--weathering 1.6] [--mottle 1.8] [--preview DIR] [--tris]
    install: tools/models/wind_trap_check/install.sh DIR artpacks/models-reimagined HARKONNEN_HEAVY_FACTORY

Everything is in ORIGINAL SPRITE PIXELS (1 px = 1/32 tile; x east, y north of the model's origin, z up).
Nothing is copied from the original art.
"""
import math
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import building_common as BC  # noqa: E402  (first: the fittings' palette, the surface pass)
import harkonnen_kit as HK  # noqa: E402,F401  (the house palette on the shared material names)
import factory_v2_common as FC  # noqa: E402
import ho_common as HC  # noqa: E402
import heavy_factory_kit as HF  # noqa: E402
import harkonnen_heavy_factory as M  # noqa: E402  (the approved model)

K, PX = BC.K, BC.PX
beam, tube, obox, polar = BC.beam, BC.tube, BC.obox, BC.polar
P = M.P
KEY = "HARKONNEN_HEAVY_FACTORY"
HOUSE = "HARKONNEN"
FIT_S = 0.0                                        # Graphics: 3D shows the model this many px south (fitToFootprint)
KEEP = FC.heavy_factory_keep(HF.derive(M.P))
A = FC.Approved(M, KEEP, drop=FC.free_cell_drop(), expect_main=15640, prepare=None)
TOPS = []


def keep(objs, label, origin=(0.0, 0.0, 0.0)):
    return KEEP(objs, label, origin)


PD = HF.derive(M.P)


def dress(main, moving, anchors):
    """factory_v2_common.heavy_factory_dress: the caged ladder, number, roof railing, extractor, weather mast on the roof,
    rungs and a red lamp up the taller chimney, black spikes on the roof rim's corners, the terrace's drums / crates /
    lamp post."""
    h0, h1, hs0, hs1 = PD["hall"]
    FC.heavy_factory_dress(PD, A, keep, main, moving, anchors, stack=(h1 - 10.0, hs1 - 3.4, 2.6, PD["hall_h"] + 21.0), rail_to=7.5,
                           cowl="hk_shell", base="h_strap", spikes=True)


# ------------------------------------------------------------------------------------------------

PREVIEW_VIEWS = ((-60, 30, 4.0, (0.0, 0.5, 0.45)), (-120, 30, 4.0, (-0.3, 0.6, 0.45)), (-90, 85, 4.2, (0.0, 0.7, 0.3)),
                 (30, 30, 4.0, (0.3, 0.9, 0.45)), (130, 30, 4.0, (-0.3, 1.0, 0.45)))
REVIEW = dict(dist=6.5, target=(0.0, 0.3, 0.35),
              closeups=[("closeup_front", -70, 28, 4.0, 70, (0.0, 0.1, 0.3)), ("closeup_flank", -125, 26, 3.6, 70, (-0.5, 0.3, 0.3)),
                        ("closeup_game", -90, 50, 5.4, 60, (0.0, 0.3, 0.3))])
NODES = dict(main="everything that does not move", base="garage floor, apron, the bay's inner walls (2D: under units)",
             glow="the bay's lights and the lit windows (not baked: real emission)", fan_0="the roof extractor",
             vane="the wind vane on the roof's mast", anemometer="its cup anemometer")
ANCHOR_DOC = dict(fx_flue_0="..1: the chimney tops, unchanged", fx_light_0="..1: the bay's ceiling strips, unchanged",
                  fx_light_2="the terrace's lamp post", fx_vent_0="the roof extractor", fx_beacon_0="the mast's beacon",
                  fx_beacon_1="the red lamp on the taller chimney")

FC.setup(KEY, [("the approved model", A), ("dress", dress)], house=HOUSE,
         spec=dict(hk_plate=(0.15, 0.50, "paint"), HOUSE=(0.0, 0.22, "paint")),     # (glossy house paint: the domes' highlight)
         # the dark plated base as dark as the main pack's: almost no top dust / blown sand on the steel kind (its podium
         # and terrace face up), and a darker foot grime than the Harkonnen pale-tan LOW
         #          mottle film  soft  cavity wear chips grime streak dust  sand
         wear=dict(steel=(0.090, 0.02, 0.35, 0.60, 0.45, 0.00, 0.28, 0.14, 0.02, 0.06)), LOW=(0.300, 0.255, 0.215),
         # and the plated stone itself a shade darker: the kit's 0.42 / 0.31 grey reads mid grey in the PBR light, where the
         # main pack's bake shows the podium charcoal (as the lead's review asked: "as dark as before")
         col=dict(stone=(0.300, 0.275, 0.255), stone_dk=(0.225, 0.208, 0.198)),
         # the two house-colour domes read clean like the main pack's (the shared house weathering at WEATHERING 1.6 /
         # MOTTLE 1.8 made them blotchy): little film, blotch and grime on the house paint here
         #             film  blotch cavity soft  grime streak chip  low dust
         HOUSE_CLEAN=(0.18, 0.03, 0.45, 0.18, 0.08, 0.06, 0.10, 0.12),
         HOUSE_DIRT=(0.03, 0.01, 0.05, 0.03, 0.04, 0.03, 0.04, 0.03),
         NODES=NODES, ANCHOR_DOC=ANCHOR_DOC, FLUE_TOP=TOPS, SURFACE_EXTRA=FC.floor_stains(grit=FC.STYLES[HOUSE]["grit"]),
         REVIEW=REVIEW, PREVIEW_VIEWS=PREVIEW_VIEWS, PREVIEW_DIST=6.0)

if __name__ == "__main__":
    BC.main()
