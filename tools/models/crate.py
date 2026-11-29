"""Supply crate (the pick-up crates of skirmish / multiplayer and the maps' special crates; World::crates()).

Our own design (no original art): a sturdy, sand-painted steel supply container on a plinth of rails, dark steel
corner caps, two brass-edged cross straps over the lid, a lid panel in the HOUSE colour (the game tints it with the
crate's art colour: teal / red / green / purple, the original's four crate images), a brass diamond emblem plate on
the front and a small amber beacon on the lid so it reads on sand. Footprint 0.56 x 0.56 tile (the original crate
sprite is ~18 px wide), 0.40 tile (13 px) high. Origin on the ground at the centre; the front (the side the default
camera sees) is -Y. The beacon is the only emissive part (the game pulses it).

Build:  blender -b --factory-startup --python tools/models/build_models.py -- --only CRATE [--preview DIR]
        -> assets/models/prop/CRATE.glb  (tracked, built in; an art pack may override it with models/prop/CRATE.glb)
Sprite for Graphics: Enhanced (art pack frames 102..105): tools/models/crate_sprites.py.
"""

import math

import d2klib as L

for _k, _v in {
    "crate_paint": ((0.80, 0.70, 0.48), 0.35, 0.55, 0),   # sand-painted steel
    "crate_edge":  ((0.24, 0.23, 0.22), 0.80, 0.45, 0),   # dark corner caps / rails
    "crate_strap": ((0.86, 0.68, 0.36), 0.90, 0.30, 0),   # brass straps and emblem
}.items():
    L.PALETTE.setdefault(_k, _v)

W, D, H = 0.56, 0.56, 0.36   # body (tiles); the plinth under it adds 0.04
PL = 0.04


def build():
    root = L.empty("CRATE")
    parts = []
    # plinth: two skids under the body
    for x in (-0.19, 0.19):
        parts.append(L.box("skid", (0.10, D + 0.04, PL), (x, 0, PL / 2), material="crate_edge", bevel=0.008))
    body = L.box("body", (W, D, H), (0, 0, PL + H / 2), material="crate_paint", bevel=0.018)
    parts.append(body)
    # vertical corner posts + top / bottom frames (dark steel, a hair proud of the walls)
    p = 0.05
    for sx in (-1, 1):
        for sy in (-1, 1):
            parts.append(L.box("post", (p, p, H + 0.01), (sx * (W / 2 - p / 2 + 0.006), sy * (D / 2 - p / 2 + 0.006), PL + H / 2),
                               material="crate_edge", bevel=0.008))
    for z in (PL + 0.02, PL + H - 0.02):
        for sy in (-1, 1):
            parts.append(L.box("rail_x", (W + 0.012, 0.035, 0.035), (0, sy * (D / 2 + 0.002), z), material="crate_edge", bevel=0.006))
        for sx in (-1, 1):
            parts.append(L.box("rail_y", (0.035, D + 0.012, 0.035), (sx * (W / 2 + 0.002), 0, z), material="crate_edge", bevel=0.006))
    # lid panel (house colour), raised
    parts.append(L.box("lid", (W - 0.16, D - 0.16, 0.025), (0, 0, PL + H + 0.0105), material="HOUSE", bevel=0.008))
    # two cross straps over the lid and down the front / back and the sides
    sw = 0.06
    for x in (-0.14, 0.14):
        parts.append(L.box("strap_top", (sw, D + 0.012, 0.016), (x, 0, PL + H + 0.004), material="crate_strap", bevel=0.004))
        for sy in (-1, 1):
            parts.append(L.box("strap_side", (sw, 0.014, H - 0.02), (x, sy * (D / 2 + 0.004), PL + H / 2), material="crate_strap", bevel=0.004))
    # emblem plate on the front: a brass diamond in a dark plate
    parts.append(L.box("plate", (0.15, 0.012, 0.15), (0, -(D / 2) - 0.004, PL + H / 2 - 0.005), material="crate_edge", bevel=0.006))
    r = 0.055
    parts.append(L.prism("diamond", [(r, 0), (0, r), (-r, 0), (0, -r)], 0.014, axis="Y",
                         center=(0, -(D / 2) - 0.010, PL + H / 2 - 0.005), material="crate_strap"))
    # the same on the east / west faces (the camera can turn): smaller brass studs
    for sx in (-1, 1):
        parts.append(L.box("stud", (0.012, 0.07, 0.07), (sx * (W / 2 + 0.004), 0, PL + H / 2), material="crate_strap", bevel=0.004))
    # amber beacon on the lid's back-left corner, with a dark socket
    parts.append(L.cyl("beacon_base", 0.032, 0.012, center=(-0.19, 0.17, PL + H + 0.026), segs=10, material="crate_edge"))
    parts.append(L.cyl("beacon", 0.024, 0.026, center=(-0.19, 0.17, PL + H + 0.045), segs=10, material="glow_amber", r2=0.018))
    m = L.join(parts, "crate")
    L.node(m, "crate", (0, 0, 0), root)
    return root


MODELS = {"prop/CRATE": dict(build=build, view=dict(dist=1.9, target_z=0.2))}
