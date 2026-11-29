"""Reimagined harkonnen palace, redesign v2 - the wind trap recipe (docs/3d-models.md "Palaces, research centres and high-tech
factories v2"): the approved model EXACTLY as it is (the main pack's, its count checked), the detail
pass, small human-scale fittings placed from its surfaces (factory_v2_common.auto_dress), real materials and dirt.
The launch point (models.ini fx_launch_0: the Death Hand rising out of its silo) keeps a clear column above it.

    blender -b --factory-startup --python tools/models/reimagined_palace_harkonnen.py -- --out DIR [--work DIR] [--lod 0.36]
        [--no-bake] [--bake-size 2048] [--weathering 1.6] [--mottle 1.8] [--preview DIR] [--tris]
    install: tools/models/wind_trap_check/install.sh DIR artpacks/models-reimagined HARKONNEN_PALACE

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
import harkonnen_palace as M  # noqa: E402  (the approved model)

K, PX = BC.K, BC.PX
polar = BC.polar
KEY = "HARKONNEN_PALACE"
STYLE = "HARKONNEN"
# the template's cells (Templates.bin occupied 0x0777, solid 0x673); fitToFootprint shows the model 0 px east, -14 px south
KEEP = FC.cells_keep(0x0777, 0x673, move=(0.0, -14.0), extra=[("over the Death Hand silo", [polar((26.2, 5.1), 7.0, 11.25 * k) for k in range(32)], 22.0)])
A = FC.Approved(M, KEEP, expect_main=20074)


def dress(main, moving, anchors):
    FC.auto_dress(A, KEEP, main, moving, anchors, style=STYLE, light0=3)
    FC.extra_dress(A, KEEP, main, moving, anchors, style=STYLE)        # (the busy roofs: beacons, a 2nd extractor, more clutter)


PREVIEW_VIEWS = ((-60, 30, 4.0, (0.0, 0.3, 0.35)), (-120, 30, 4.0, (-0.3, 0.4, 0.35)), (-90, 85, 4.2, (0.0, 0.4, 0.2)),
                 (30, 30, 4.0, (0.3, 0.6, 0.35)), (130, 30, 4.0, (-0.3, 0.7, 0.35)))
REVIEW = dict(dist=6.5, target=(0.0, 0.3, 0.4),
              closeups=[("closeup_front", -70, 28, 4.0, 70, (0.0, 0.1, 0.35)), ("closeup_game", -90, 50, 5.4, 60, (0.0, 0.3, 0.35))])
NODES = dict(main="everything that does not move", fan_0="the roof extractor (if placed)", fan_1="the second extractor (if placed)", vane="the weather mast's vane",
             anemometer="its cup anemometer")
ANCHOR_DOC = dict(fx_vent_0="..1: the extractors", fx_beacon_1="..3: the red lamps on the highest points", fx_beacon_0="the mast's beacon", fx_light_3="the lamp post")

FC.setup(KEY, [("the approved model", A), ("dress", dress)], house=STYLE,
         NODES=NODES, ANCHOR_DOC=ANCHOR_DOC, FLUE_TOP=None, SURFACE_EXTRA=FC.floor_stains(grit=FC.STYLES[STYLE]["grit"]),
         REVIEW=REVIEW, PREVIEW_VIEWS=PREVIEW_VIEWS, PREVIEW_DIST=6.0)

if __name__ == "__main__":
    BC.main()
