"""Reimagined EMPEROR barracks (House Corrino: the Sardaukar's hall) - a new building, designed from scratch on the
wind trap recipe (docs/3d-models.md "Wind trap redesigns"; its sisters: reimagined_barracks_ordos_v3.py,
reimagined_harkonnen_ram.py, reimagined_barracks_atreides_v3.py). The game has no Emperor barracks of its own: the
Emperor's side trains at the Harkonnen barracks type, so this model is built to THAT building's cells and rules
(below) and exported under a key of its own, EMPEROR_BARRACKS, for the engine to map. There is no reference model
and no original art behind it: the idea of a lion came from a player (darthskarr8975, YouTube); the design is ours.

ROUND 2 (the owner on round 1: "looks cheap, not so majestic"): one monumental, symmetric hall for both variants -

  * the GATE: a portal 20.6 px wide and 27 px high between two battered PYLONS 42 px tall with gold friezes and
    gold finials on their heads; a gold band with studs round the opening, a gold cornice over the lintel, the warm lamp in its
    keystone; the hall behind it lit;
  * the APPROACH: a paved processional way at ground level (the soldiers' way) between two wings of six
    broad ceremonial STEPS with gold nosings, cheek walls with a gold line along their copings, a gold BRAZIER on a newel either side of the
    way (effect points fx_brazier_0 / fx_brazier_1);
  * the HALL: a podium and three terraces stepping up behind the pylons (the statue's: to a low pyramid roof with
    gold hips), a gold-capped OBELISK at each corner of the podium;
  * polished green-black marble with pale veins and real joints, gold inlay lines round the pylons, gilded corners;
  * the house's colour: a LONG BANNER down the face of each pylon (a gold rod, a swallow tail, gold weights), two
    FLAGS on the pylons' heads (chains of strips: nodes flag_K_N, waved by the engine), an enamel field on the
    crown's pedestal, bands on the lion;
  * LIGHT: over sixty slit windows that glow (emission) on the pylons and along the terraces, the lit gate hall
    with its lit inner door, the braziers, two small fire bowls at the crown's feet (fx_brazier_2 / fx_brazier_3:
    their light is on the crown), lamp posts: at night it stands like a palace;
  * human scale, kept to the west side: a gatekeeper's lodge with the service door, its lamp and the stencilled
    number, an extractor (fan_0) and a hatch on its roof, stores, a conduit, louvred vents on the pylons' flanks.

THE CROWN - the two variants for the community's poll (--variant):

  statue   a lion SEJANT in aged gold, seated upright on a stepped pedestal over the gate, between the pylons and
           higher than them: the chest out, the head raised in a roar, a heavy mane of large parted locks, ruby eyes
           (nodes eye_0 / eye_1), the house's colour in bands round its forelegs.
  skull    a great lion's SKULL of old bone, a trophy over the gate - turned to the SIDE as the other houses'
           emblems are (39 deg east of the gate's axis, as the Harkonnen ram's head), its snout raised, leaning: the
           player sees it in three-quarter profile - its flank, the jaws and the long fangs from the side, one eye.
           It lies on a gilded SUNBURST: a great rayed disc (28 rays, a ring of the house's enamel) on the
           pylons' heads and on two gilded beams between them. Gilded chocks under the jaw, gilded pikes in the jaws, gold ferrules on the
           fangs, a red stone in each eye socket (eye_0 / eye_1), a gold boss on the brow, a house-colour band over
           the muzzle, a small fire bowl on the disc either side of it.

Both: a ROAR point fx_roar_0 in the mouth whose local +Y in the glb (Blender's local +Z) looks out of it - the
direction convention of the Harkonnen barracks' effect points; desert dirt at the Ordos barracks' level
(WEATHERING 3 / MOTTLE 3, sand lying in drifts on every ledge and banked against the walls). The sculpts are made
with distance fields (sdf_sculpt.py, emperor_lion.py): no mesh is imported, the numbers there are all there is.

The DAMAGED variant (--damaged; the game swaps it in below half health): the same nodes, origins and effect points -
scorched and cracked stone with ash round the burns, slabs sprung and missing, rubble, the gate lamp broken, the
east flag's pole bent and its flag torn, the east banner burnt off half way down; the skull has a fang broken off and its band torn, the statue a fang gone
and its gold chipped to the dark core.

Game constraints - the HARKONNEN BARRACKS' (tools/models/harkonnen_ram_hall.py KEEP, barracks_door.py,
factory_v2_common.barracks_keep): the building occupies 2 x 3 cells, the two northern rows solid, the southern row
walkable. A trained soldier appears at px (7, 2) from the cells' centre and walks straight south to (7, -30). The plan
of everything that stands (above 0.45 px) lies inside x -30..30, y -15..45 as the Harkonnen hall's does, so
Graphics: 3D shows the model where it is authored (fit = contain: no move); south of y = -16 only the paved way
lies, 0.25 px thin. The soldiers' way is at ground level all the way: the steps flank it. The portal's opening
holds the Harkonnen gate's clear section (13.6 px wide to 20.25 px about x = 7, splayed in to 8.4 px at 23.55 px)
with room to spare - the composition's axis is x = 3.5, so that the opening (x -6.8..13.8) takes the soldiers' line
in and the hall stands symmetric about it. The Harkonnen generator's test volume (x 4..10, y -30..2, below 22.5 px)
and the soldiers' corridor (6.5 px either side of x = 7, below 20 px) hold no vertex. check_plan() stops the build
otherwise.

    blender -b --factory-startup --python tools/models/reimagined_barracks_emperor.py -- --variant skull|statue
        --out DIR [--work DIR] [--no-bake] [--bake-size 2048] [--lod 0.36] [--weathering 3.0] [--mottle 3.0]
        [--preview DIR] [--tris] [--damaged]
    writes DIR/models/building/EMPEROR_BARRACKS.glb, ..._lod1.glb, DIR/stats/EMPEROR_BARRACKS.json; with --damaged
    (a second run into the same DIR) EMPEROR_BARRACKS_damaged.glb and ..._damaged_lod1.glb.
    review sheets: tools/models/wind_trap_check/shots_emperor_barracks.sh WORK OUT

Everything is in ORIGINAL SPRITE PIXELS (1 px = 1/32 tile; x east, y north of the cells' centre, z up).
Nothing is copied from the original art or from any film, game or book artwork.
"""
import math
import os
import random
import sys

import bmesh
import bpy
from mathutils import Matrix, Vector

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import building_common as BC  # noqa: E402  (the helpers, the surface / weathering pass, build, run, the command line)
import ordos_serpent as HS  # noqa: E402  (revolve, cut gems, ballast, catmull)
import sdf_sculpt as SD  # noqa: E402
import emperor_lion as EL  # noqa: E402

K, PX = BC.K, BC.PX
V2, V3 = BC.V2, BC.V3
beam, tube, obox, polar = BC.beam, BC.tube, BC.obox, BC.polar
new_obj, rings_solid, unit = BC.new_obj, BC.rings_solid, BC.unit
log = BC.log

KEY = "EMPEROR_BARRACKS"
PLAIN = "--no-bake" in sys.argv or "--preview" in sys.argv     # no atlas: the materials carry their emission themselves
DAMAGED = "--damaged" in sys.argv
if DAMAGED:
    sys.argv.remove("--damaged")
VARIANT = "statue"
if "--variant" in sys.argv:
    _i = sys.argv.index("--variant")
    VARIANT = sys.argv[_i + 1]
    del sys.argv[_i:_i + 2]
if VARIANT not in ("skull", "statue"):
    raise SystemExit("--variant skull|statue")
SKULL = VARIANT == "skull"

# ------------------------------------------------------------------------------------------------
# The game's numbers (the Harkonnen barracks': harkonnen_ram_hall.KEEP, barracks_door.py) and the layout

CELLS = (-32.0, 32.0, -48.0, 48.0)   # the 2 x 3 cells in model px: x0, x1, y0, y1
PLAN = (-30.0, 30.0, -15.0, 45.0)    # what stands keeps inside this (the Harkonnen hall's plan): no fit move
WALK_Y = -16.0                       # south of it: the walkable front row
SPAWN, EXIT = (7.0, 2.0), (7.0, -30.0)
PASSAGE = (4.0, 10.0, -30.0, 2.0, 0.3, 22.5)     # the Harkonnen KEEP's test volume: x0, x1, y0, y1, z0, z1 - empty
# the Harkonnen gate's clear section (harkonnen_ram_hall.portal), about the soldiers' line x = 7: (px, height)
SECTION = [(-6.8, 0.0), (-6.8, 20.25), (-4.2, 23.55), (4.2, 23.55), (6.8, 20.25), (6.8, 0.0)]
AX = 3.5                             # the composition's axis: the portal's middle (the soldiers' line runs 3.5 px east of it)
# the portal's opening about AX, from its west foot over to its east foot: 20.6 px wide, 27 px high, its corners splayed
OPEN = [(-10.3, 0.0), (-10.3, 22.5), (-7.3, 27.0), (7.3, 27.0), (10.3, 22.5), (10.3, 0.0)]
GATE = dict(x=AX, front=-5.0, hall_back=9.5, back=18.0, path_to=-30.0, trim=1.0, lintel=31.0, half=11.6)   # (half: the bridge between the pylons)
PYLON = dict(x_in=11.6, x_out=21.6, y0=-5.0, y1=10.0, z0=8.0, top=42.0, lean=0.06)     # about AX: its face to the gate, its outer foot; depth; heights
PODIUM = dict(half=26.2, y0=-6.0, y1=44.6, z=8.0, lean=0.03)                           # about AX
STAIR = dict(y0=-14.8, n=6, x_in=11.9, x_out=24.8, cheek=1.4)                          # the two wings of steps, about AX
TIERS = dict(b=(21.6, 8.6, 40.0, 8.0, 19.0), c=(15.5, 14.0, 36.0, 19.0, 29.0), d=(10.0, 18.2, 32.0, 29.0, 36.0))   # half width about AX, y0, y1, z0, z1
NOTCH = (AX - GATE["half"], AX + GATE["half"], GATE["back"])                           # the gate's bridge in the blocks round it
OBELISKS = ((AX - 23.9, -3.0), (AX + 23.9, -3.0), (AX - 23.9, 42.4), (AX + 23.9, 42.4))
BANNER = dict(x=15.8, w=4.6, top=35.6, bot=12.4)                                       # the pylons' banners: about AX; heights
WIND = math.degrees(math.atan2(6.0, 13.0))   # the engine's wind (13, -6) px/s, east-north-east: the flags' rest pose
FLAG = dict(h=5.6, strip=1.5, n=4 if SKULL else 5, wave=(7.0, -11.0, -9.0, 8.0, 11.0), rise=3.0)   # (the skull's muzzle is near: its flags are a strip shorter)   # rise: the flag's foot over the pylon's head
TORN = (0.80, 0.68, 0.55, 0.40, 0.24, 0.10)   # the damaged model's torn flag: how much of its height is left at each strip's edge
BENT_POLE = 1
VOXEL = float(os.environ.get("D2K_LION_VOXEL", 0.30))            # the sculpts' voxel (px)


def _inside(poly, x, z):
    c = False
    j = len(poly) - 1
    for i in range(len(poly)):
        (xi, zi), (xj, zj) = poly[i], poly[j]
        if (zi > z) != (zj > z) and x < (xj - xi) * (z - zi) / (zj - zi) + xi:
            c = not c
        j = i
    return c


# (the Harkonnen gate's clear section about x = 7 must lie inside the portal's opening about AX)
if not all(_inside([(AX + x, z) for (x, z) in OPEN], SPAWN[0] + x * 0.999, z * 0.999 + 0.005) for (x, z) in SECTION):
    raise SystemExit("the portal's opening does not hold the Harkonnen gate's clear section")

NODES = dict(
    main="everything that does not move",
    glow="the gate hall's lights (not baked: real emission)",
    eye_0="the lion's left eye: a cut red stone (the engine's eye glint twinkles on it)",
    eye_1="the lion's right eye",
    fan_0="the extractor's rotor on the lodge's roof (spins about its local +Y in the glb)",
    flag_0_0="..flag_0_4: the west flag, a chain of five strips - the skull variant's: four - (each hinged on its leading edge: its local +Y in the glb)",
    flag_1_0="..flag_1_4: the east flag",
)
ANCHOR_DOC = dict(
    fx_roar_0="in the lion's mouth; its local +Y in the glb (Blender's local +Z) looks out of the mouth - the roar's way",
    fx_brazier_0="the west brazier's coals (on the newel at the steps' foot)", fx_brazier_1="the east brazier's coals",
    fx_brazier_2="the small fire bowl west of the crown (the statue's: in the corner of its pedestal; the skull's: on the sun disc)", fx_brazier_3="the one east of it",   # (not fx_fire*: the engine puts a damaged building's fires there)
    fx_light_0="the lamp in the gate's keystone (SceneLights' warm lamp)",
    fx_light_1="..: the lamp posts on the steps' cheek walls, the lamp over the service door",
    fx_work_0="the signal lamp west of the gate (runs while the barracks trains)", fx_work_1="the signal lamp east of the gate",
    fx_vent_0="over the extractor",
)

# ------------------------------------------------------------------------------------------------
# Palette (sRGB; (metallic, roughness, kind)). em_* = this model's own; the fittings' names are building_common's,
# re-coloured to dark bronze and brass. Nothing here is the house's colour: that is the HOUSE material alone (banners,
# flags, the pedestal's field, bands), so a red, a blue or a purple player's barracks differ only there.

COL = dict(
    em_basalt_a=(0.066, 0.092, 0.084),   # the stone: polished green-black marble in five close tones
    em_basalt_b=(0.052, 0.074, 0.068),
    em_basalt_c=(0.080, 0.106, 0.094),
    em_basalt_d=(0.044, 0.062, 0.058),
    em_basalt_e=(0.086, 0.094, 0.082),   # a replaced slab now and then: browner
    em_basalt_dk=(0.036, 0.048, 0.046),  # plinths, cornices, sills
    em_step=(0.105, 0.135, 0.120),       # the steps' treads: the same marble, a tone lighter
    em_core=(0.020, 0.024, 0.024),       # under the slabs: the joints
    em_gold=(1.000, 0.740, 0.290),       # aged imperial gold: the statue
    em_trim=(0.980, 0.720, 0.280),       # gilding: copings, the gate's band, caps, inlay lines, the sunburst
    em_gold_dk=(0.700, 0.490, 0.170),    # studs, bezels, brackets
    em_bronze=(0.270, 0.195, 0.115),     # dark bronze: poles
    em_bone=(0.745, 0.665, 0.505),       # the skull: old bone, ochre (the Harkonnen ram's skull is white)
    em_tooth=(0.830, 0.750, 0.570),      # its teeth: ivory
    em_path=(0.150, 0.165, 0.150),       # the processional way: grey-green marble, sand-worn
    em_sand=(0.700, 0.600, 0.440),       # sand drifted into the corners
    em_hall=(0.060, 0.052, 0.046),       # inside the gate hall
    em_coal=(0.070, 0.058, 0.050),       # the braziers' coals
    em_ember=(0.950, 0.330, 0.060),      # ... and what glows between them
    em_window=(0.850, 0.600, 0.250),     # the slit windows: amber glass, lit from inside
    # the eyes: cut red stones, gold at the heart - five tones, dark beside light (a cut stone shows its facets so)
    em_eye_lo=(0.110, 0.008, 0.006), em_eye_dk=(0.250, 0.022, 0.012), em_eye_md=(0.480, 0.060, 0.020), em_eye=(0.760, 0.140, 0.040),
    em_eye_hi=(1.000, 0.600, 0.260),
    em_lens=(0.220, 0.130, 0.070),       # the signal lamps' lenses
    em_stencil=(0.640, 0.540, 0.330),    # the stencilled number: dull gold paint
    door=(0.250, 0.185, 0.110),          # the service door's leaf: dark bronze
    door_fr=(0.640, 0.500, 0.270),       # frames, handles, small fittings: brass
    rail=(0.520, 0.410, 0.230),
    concrete=(0.066, 0.082, 0.076),      # the door's step: the marble
    steel=(0.380, 0.300, 0.180),         # the vents' slats: bronze
    steel_dk=(0.200, 0.160, 0.110),
    blade=(0.560, 0.470, 0.300),         # the fan's blades: brass
    em_wood=(0.330, 0.240, 0.150),       # crates: dark wood, bronze bands
    em_drum=(0.150, 0.130, 0.125),       # drums: blackened steel
)
SPEC = dict(
    em_basalt_a=(0.0, 0.28, "paint"), em_basalt_b=(0.0, 0.32, "paint"), em_basalt_c=(0.0, 0.26, "paint"), em_basalt_d=(0.0, 0.34, "paint"),
    em_basalt_e=(0.0, 0.42, "paint"), em_basalt_dk=(0.0, 0.28, "paint"), em_step=(0.0, 0.36, "paint"), em_core=(0.0, 0.8, "dark"),
    em_gold=(1.0, 0.28, "steel"), em_trim=(1.0, 0.28, "steel"), em_gold_dk=(1.0, 0.40, "steel"), em_bronze=(0.8, 0.48, "steel"),
    em_bone=(0.0, 0.62, "paint"), em_tooth=(0.0, 0.42, "paint"),
    em_path=(0.0, 0.5, "paint"), em_sand=(0.0, 0.95, "dark"), em_hall=(0.0, 0.9, "dark"), em_coal=(0.0, 0.9, "dark"),
    em_ember=(0.0, 0.6, "glass"), em_window=(0.0, 0.2, "glass"),
    em_eye_lo=(0.7, 0.16, "glass"), em_eye_dk=(0.7, 0.12, "glass"), em_eye_md=(0.7, 0.10, "glass"), em_eye=(0.7, 0.09, "glass"),
    em_eye_hi=(0.7, 0.06, "glass"),
    em_lens=(0.0, 0.1, "glass"), em_stencil=(0.0, 0.55, "paint"),
    door=(0.5, 0.5, "steel"), door_fr=(0.6, 0.38, "steel"), rail=(0.6, 0.42, "steel"), concrete=(0.0, 0.4, "paint"),
    steel=(0.6, 0.45, "steel"), steel_dk=(0.6, 0.5, "steel"), blade=(0.7, 0.34, "steel"),
    em_wood=(0.0, 0.75, "paint"), em_drum=(0.4, 0.5, "steel"),
)
# (linear RGB, the brightest channel = strength.) The eyes smoulder - the engine's glint does the rest -, the coals
# and the windows glow.
EMIT = dict(em_eye=(0.200, 0.030, 0.008), em_eye_md=(0.090, 0.012, 0.004), em_eye_dk=(0.035, 0.004, 0.002), em_eye_hi=(0.420, 0.180, 0.060),
            em_ember=(1.000, 0.300, 0.040), em_lens=(0.30, 0.15, 0.04), em_window=(1.000, 0.560, 0.170))
if DAMAGED:                              # the eyes at two thirds, half the windows' light
    EMIT = {k: tuple(c * (0.66 if k.startswith("em_eye") else 0.5 if k == "em_window" else 1.0) for c in v) for k, v in EMIT.items()}
EYE = (("em_eye_lo",), ("em_eye_dk", "em_eye_lo", "em_eye_dk", "em_eye_md"), ("em_eye", "em_eye_md", "em_eye_hi", "em_eye_md", "em_eye", "em_eye_dk", "em_eye", "em_eye_md"),
       "em_eye")
UV_SCALE = dict(em_core=0.3, em_hall=0.3, em_lens=0.3, em_sand=0.5, em_coal=0.5, em_ember=0.5, em_window=1.7,
                em_eye=1.6, em_eye_lo=1.6, em_eye_dk=1.6, em_eye_md=1.6, em_eye_hi=1.6, em_gold=1.45, em_bone=1.25, em_tooth=1.1)
LAMP_RGB, WARM_RGB = (1.0, 0.82, 0.52), (1.0, 0.66, 0.30)       # the hall's lights (heavy_factory_kit's)
TONES = ("em_basalt_a", "em_basalt_a", "em_basalt_a", "em_basalt_b", "em_basalt_b", "em_basalt_b", "em_basalt_c", "em_basalt_c", "em_basalt_d", "em_basalt_d",
         "em_basalt_e")

# The surface pass (building_common.surface): this building's material kinds and how much of each layer they take
# at WEATHERING 1 (the pass scales them with WEATHERING / MOTTLE and caps them: these rows are written for 3 / 3).
KIND = dict(em_basalt_a="basalt", em_basalt_b="basalt", em_basalt_c="basalt", em_basalt_d="basalt", em_basalt_e="basalt", em_basalt_dk="basalt",
            em_step="pave", em_path="pave", em_gold="gold", em_trim="trim", em_gold_dk="trim", em_bronze="trim", em_bone="bone", em_tooth="bone",
            em_stencil="basalt", door="trim", door_fr="trim", rail="trim", steel="trim", steel_dk="trim", blade="trim", concrete="basalt",
            em_wood="basalt", em_drum="trim")
#              mottle film  soft  cavity wear  chips grime streak dust  sand
WEAR = dict(
    basalt=(0.050, 0.02, 0.02, 0.42, 0.25, 0.10, 0.02, 0.03, 0.02, 0.22),
    pave=(0.050, 0.02, 0.02, 0.40, 0.20, 0.08, 0.02, 0.00, 0.03, 0.12),      # the way and the steps: at the ground, and still stone to the eye
    gold=(0.050, 0.02, 0.10, 0.20, 0.60, 0.00, 0.02, 0.02, 0.02, 0.14),
    trim=(0.050, 0.03, 0.10, 0.30, 0.60, 0.00, 0.03, 0.03, 0.03, 0.20),
    bone=(0.070, 0.08, 0.24, 0.30, 0.20, 0.10, 0.10, 0.10, 0.05, 0.28),
)
#              blotch run-off low  soot  rust  recess sand
GRIME_W = dict(
    basalt=(0.010, 0.035, 0.03, 0.0, 0.0, 0.09),
    pave=(0.010, 0.0, 0.02, 0.0, 0.0, 0.12),
    gold=(0.015, 0.05, 0.03, 0.0, 0.0, 0.07),
    trim=(0.020, 0.06, 0.04, 0.0, 0.0, 0.09),
    bone=(0.09, 0.14, 0.06, 0.0, 0.0, 0.14),
)
# The grime's colours: on black stone dirt is PALE (dust, dried run-off); on gold the same tones read as tarnish.
STAIN = (0.100, 0.100, 0.090)
RUNOFF = (0.460, 0.420, 0.330)
LOW = (0.600, 0.510, 0.375)
DUST = (0.800, 0.690, 0.500)
SAND = (0.720, 0.615, 0.435)
CAVITY = (0.050, 0.046, 0.040)
GRIME = (0.430, 0.370, 0.290)
V3.DIRT["chip_light"] = (0.300, 0.310, 0.300)      # (the pass chips dark paint to this: a chipped slab shows its pale break)
VEIL_RGB = (0.640, 0.560, 0.420)     # the dust film over everything
VEIN = (0.520, 0.600, 0.500)         # the marble's veins: pale green
CLOUD = (0.110, 0.150, 0.130)        # ... and the paler clouds in it
TARNISH = (0.330, 0.240, 0.100)      # the gold where the wind never rubs it: brown
PATINA = (0.215, 0.140, 0.060)       # ... and deep in its hollows: nearly black
WORN = (1.000, 0.820, 0.440)         # ... and on its rubbed crowns and edges: bright
BONE_STAIN = (0.390, 0.280, 0.155)   # the bone in its hollows: brown
BONE_SUN = (0.880, 0.830, 0.700)     # ... and where the sun has bleached it
BURNT = (0.130, 0.085, 0.052)        # the damaged model: burnt round a fire's heart
SOOT_RGB = (0.035, 0.032, 0.030)     # ... and soot
BREAK = (0.420, 0.430, 0.410)        # a fresh break in the stone
ASH = (0.440, 0.420, 0.390)          # ash round a burn on the black stone
#           the film, sand lying on what faces up, sand banked up the walls' lower part
DUSTING = dict(basalt=(0.02, 0.30, 0.70), pave=(0.03, 0.40, 0.0), gold=(0.02, 0.10, 0.0), trim=(0.03, 0.24, 0.50), bone=(0.08, 0.34, 0.0))
DUSTING_OTHER = (0.18, 0.40, 0.85)
NO_DUST = ("em_sand", "em_hall", "em_ember", "em_coal", "em_window")
DETAIL = dict(panel_keep=0.0, rivet_keep=0.0, bevel_r=0.011, house_uv=0.9, ao_distance=0.3, dent=0.05, wear=0.3)


# ------------------------------------------------------------------------------------------------
# Small helpers


def sub(a, b):
    return (a[0] - b[0], a[1] - b[1])


def norm2(v):
    ln = math.hypot(v[0], v[1]) or 1.0
    return (v[0] / ln, v[1] / ln)


def offset_poly(pts, d):
    """The closed polygon pts [(x, y)] (counter-clockwise) moved out by d: mitred."""
    n = len(pts)
    out = []
    for i in range(n):
        e1, e2 = norm2(sub(pts[i], pts[i - 1])), norm2(sub(pts[(i + 1) % n], pts[i]))
        n1, n2 = (e1[1], -e1[0]), (e2[1], -e2[0])
        k = max(0.35, 1.0 + n1[0] * n2[0] + n1[1] * n2[1])
        out.append((pts[i][0] + (n1[0] + n2[0]) / k * d, pts[i][1] + (n1[1] + n2[1]) / k * d))
    return out


def rect(x0, x1, y0, y1):
    return [(x0, y0), (x1, y0), (x1, y1), (x0, y1)]


def notched(x0, x1, y0, y1, n0, n1, n_to):
    """The rectangle with a notch in its south side from x n0 to n1, reaching north to n_to (the gate's place)."""
    if n_to <= y0:
        return rect(x0, x1, y0, y1)
    return [(x0, y0), (n0, y0), (n0, n_to), (n1, n_to), (n1, y0), (x1, y0), (x1, y1), (x0, y1)]


def prism(name, poly, z0, z1, material, bev=0.0):
    bm = bmesh.new()
    rings_solid(bm, [[(x, y, z0) for (x, y) in poly], [(x, y, z1) for (x, y) in poly]])
    return new_obj(name, bm, material, bev)


class Slope:
    """A flat wall between four corners, for building_common.plate: t from its top edge (0) to its foot (1), a along
    it (0 at the first corners, 1 at the second), lift out of it."""

    def __init__(self, top_a, top_b, foot_a, foot_b, out):
        self.ta, self.tb, self.fa, self.fb = Vector(top_a), Vector(top_b), Vector(foot_a), Vector(foot_b)
        n = (self.tb - self.ta).cross(self.fa - self.ta)
        n.normalize()
        self.n = n if n.dot(Vector(out)) >= 0 else -n
        self.D = max(0.5, ((self.fa - self.ta).length + (self.fb - self.tb).length) / 2)
        self.L = max(0.5, ((self.tb - self.ta).length + (self.fb - self.fa).length) / 2)

    def S(self, t, a, lift=0.0):
        p = self.ta.lerp(self.tb, a).lerp(self.fa.lerp(self.fb, a), t)
        return p + self.n * lift if lift else p


def stones(out, name, sl, course=4.4, block=7.5, tone=0, lift=0.28, thick=0.5, gap=0.32, skip=None, bond=True, mats=None):
    """Slabs of marble on a wall (Slope): courses about `course` px high of slabs about `block` px long, each a
    plate of its own drawn in by half a (fine) joint, in one of the close tones; every second course is shifted by
    half a slab. skip(a0, a1, t0, t1) -> True leaves a slab out (an opening, what nobody sees)."""
    mats = mats or TONES
    nc = max(1, round(sl.D / course))
    nb = max(1, round(sl.L / block))
    k = 0
    for c in range(nc):
        t0, t1 = c / nc, (c + 1) / nc
        cuts = [i / nb for i in range(nb + 1)]
        if bond and c % 2 and nb > 1:
            cuts = [0.0] + [(i + 0.5) / nb for i in range(nb)] + [1.0]
        for a0, a1 in zip(cuts[:-1], cuts[1:]):
            k += 1
            if a1 - a0 < 0.02 or (skip and skip(a0, a1, t0, t1)):
                continue
            m = mats[(tone * 7 + c * 13 + k * 5 + 3) % len(mats)]
            o = BC.plate(f"{name}_{c}_{k}", sl, t0, t1, a0, a1, lift, thick, m, na=1, nt=1, gap=gap)
            o["em_stone"] = 1                              # (the damaged model picks its sprung and missing blocks among these)
            out.append(o)
    return k


def tier(out, name, poly, z0, z1, lean=0.10, course=4.4, block=7.5, hidden=(), cheap=(), tone=0, coping=True, holes=None, plumb=()):
    """A battered block of marble over the polygon `poly` (its foot, counter-clockwise) from z0 to z1: a dark core,
    slabs on every wall but the `hidden` edges (the `cheap` ones - never seen from the south - get big
    blocks), a gold coping line under the top edge. holes = {edge: skip function}; the `plumb` edges (axis-aligned)
    stand upright (a notch round the gate). -> the top's outline."""
    h = z1 - z0
    top = offset_poly(poly, -lean * h)
    n = len(poly)
    for i in plumb:                                        # an upright wall: its two top corners back over its foot's line
        a, b = poly[i], poly[(i + 1) % n]
        for j in (i, (i + 1) % n):
            top[j] = (a[0], top[j][1]) if abs(a[0] - b[0]) < 1e-6 else (top[j][0], a[1])
    bm = bmesh.new()
    rings_solid(bm, [[(x, y, z0) for (x, y) in poly], [(x, y, z1) for (x, y) in top]])
    out.append(new_obj(f"{name}_core", bm, "em_core"))
    n = len(poly)
    for i in range(n):
        if i in hidden:
            continue
        a, b, ta, tb = poly[i], poly[(i + 1) % n], top[i], top[(i + 1) % n]
        e = norm2(sub(b, a))
        en = (e[1], -e[0], 0.0)
        sl = Slope((ta[0], ta[1], z1), (tb[0], tb[1], z1), (a[0], a[1], z0), (b[0], b[1], z0), en)
        stones(out, f"{name}_w{i}", sl, course, block * (2.2 if i in cheap else 1.0), tone + i, skip=(holes or {}).get(i))
        if coping and i not in cheap:
            o = Vector(en) * 0.22
            out.append(beam(f"{name}_cope{i}", tuple(Vector((ta[0], ta[1], z1 - 0.32)) + o), tuple(Vector((tb[0], tb[1], z1 - 0.32)) + o), 0.55, 0.5, "em_trim"))
    return top


def pave(out, name, x0, x1, y0, y1, z, bx=8.0, by=6.0, tone=0, skip=None, mats=None, bond=True):
    """Paving slabs on a level floor."""
    if x1 - x0 < 0.8 or y1 - y0 < 0.8:
        return 0
    sl = Slope((x0, y1, z), (x1, y1, z), (x0, y0, z), (x1, y0, z), (0.0, 0.0, 1.0))
    return stones(out, name, sl, by, bx, tone, skip=skip, mats=mats, bond=bond)


class Face:
    """A wall's face: c = (x, y) at its foot, out_ang = where it looks (deg), z0 = its foot's height, lean = how far
    it leans back per px of height. P(u, v, z): u along the wall (to the left, seen from outside), v out of it, z up
    the face."""

    def __init__(self, c, out_ang, z0=0.0, lean=0.0):
        self.c, self.ang, self.z0 = c, out_ang, z0
        o, a = unit(out_ang), unit(out_ang - 90.0)
        k = math.hypot(1.0, lean)
        self.a = Vector((a[0], a[1], 0.0))
        self.n = Vector((o[0] / k, o[1] / k, lean / k))
        self.up = Vector((-o[0] * lean / k, -o[1] * lean / k, 1.0 / k))
        self.o3 = Vector((c[0], c[1], z0))

    def P(self, u, v, z):
        return tuple(self.o3 + self.a * u + self.n * v + self.up * (z - self.z0))


def fbox(name, face, u0, u1, v0, v1, z0, z1, material):
    """A box on a face, in the face's own measures."""
    bm = bmesh.new()
    rings_solid(bm, [[face.P(u, v, z) for (u, v) in ((u0, v0), (u1, v0), (u1, v1), (u0, v1))] for z in (z0, z1)])
    return new_obj(name, bm, material)


class WallText:
    """A wall for building_common.stencil: the text starts at p0 and runs along `run`, its height along `down`."""
    D = 1.0

    def __init__(self, p0, run, down, out):
        self.p0, self.run, self.down, self.out = Vector(p0), Vector(run), Vector(down), Vector(out)

    def S(self, t, ang, lift=0.0):
        return self.p0 - self.run * t + self.down * ang + self.out * lift


def lamp_post(out, anchors, name, p, z0, h, anchor):
    """A small bronze lamp post standing on z0 at p (x, y): a warm bead under a gold cap."""
    out.append(K.cyl(f"{name}_foot", p, 0.5, z0, z0 + 0.6, "em_basalt_dk", 8))
    out.append(tube(f"{name}_post", (p[0], p[1], z0), (p[0], p[1], z0 + h - 0.4), 0.22, "em_bronze", 6))
    out.extend(K.lamp(f"{name}_lamp", (p[0], p[1], z0 + h), 0.55))
    out.append(K.cyl(f"{name}_cap", p, 0.4, z0 + h + 0.68, z0 + h + 0.9, "em_trim", 8, 0.18))
    anchors.append((anchor, (p[0], p[1], z0 + h + 0.25), 0.6))


def house_panel(out, name, face, u0, u1, z0, z1, shade=0.82, frame=0.32):
    """A house-colour panel let into a wall: enamel in a gold frame."""
    out.append(fbox(f"{name}_fr", face, u0 - frame, u1 + frame, 0.2, 0.5, z0 - frame, z1 + frame, "em_trim"))
    out.append(K.house(fbox(name, face, u0, u1, 0.3, 0.62, z0, z1, "HOUSE"), shade))


LIGHTS = []                          # the lamp posts' and doors' fx_light numbers, handed out in build order


def next_light():
    LIGHTS.append(len(LIGHTS) + 1)
    return f"fx_light_{LIGHTS[-1]}"




# ------------------------------------------------------------------------------------------------
# The gate: the portal between the two pylons, the lit hall behind it, the processional way out


def open_outlines():
    """The portal's opening, counter-clockwise seen from the south from its east foot (px from the axis, height),
    and the gold band's outer outline round it."""
    inner = OPEN[::-1]
    outer = offset_poly(inner, GATE["trim"])
    outer[0] = (inner[0][0] + GATE["trim"], 0.0)
    outer[-1] = (inner[-1][0] - GATE["trim"], 0.0)
    return inner, outer


def face_poly(name, pts, y, material, lift=0.28, thick=0.5, gap=0.5):
    """A stone on a south facade (the plane y): the polygon pts [(x, z)] (counter-clockwise seen from the south),
    drawn in by half a joint, standing `lift` px proud."""
    q = offset_poly(pts, -gap / 2) if gap else pts
    bm = bmesh.new()
    rings_solid(bm, [[(x, y - lift, z) for (x, z) in q], [(x, y - lift + thick, z) for (x, z) in q]])
    return new_obj(name, bm, material)


def portal(main, moving, anchors):
    G = GATE
    cx, yf, yb, zl, half = G["x"], G["front"], G["hall_back"], G["lintel"], G["half"]
    inner, outer = open_outlines()
    ow = inner[0][0]                                       # the opening's half width
    out = []
    # ---- the bridge between the pylons: the hall's casing (open underneath) up to the lintel's top
    body = [(-half, 0.0), (-half, zl), (half, zl), (half, 0.0)]
    bore = offset_poly(inner, 0.15)                        # (a little wider than the opening: the lining stands in it)
    bore[0], bore[-1] = (inner[0][0] + 0.15, 0.0), (inner[-1][0] - 0.15, 0.0)
    bm = bmesh.new()
    rings_solid(bm, [[(cx + dx, y, z) for (dx, z) in bore[::-1] + body[::-1]] for y in (yf, G["back"])])
    out.append(new_obj("gate_block", bm, "em_basalt_dk"))
    lin = offset_poly(inner, 0.3)
    lin[0], lin[-1] = (inner[0][0] + 0.3, 0.0), (inner[-1][0] - 0.3, 0.0)
    bm = bmesh.new()
    rings_solid(bm, [[(cx + dx, y, z) for (dx, z) in inner[::-1] + lin] for y in (yf + 0.8, yb + 0.2)])
    out.append(new_obj("gate_lining", bm, "em_hall"))
    out.append(K.box("gate_hall_back", cx - half, cx + half, yb, yb + 0.6, 0.0, inner[2][1] + 0.6, "em_hall"))
    out.append(K.box("gate_floor", cx - ow, cx + ow, yf, yb, 0.0, 0.25, "em_path"))
    # ---- the facade over the opening: a corbel stone in each splayed corner, the lintel in three
    xj, zj = outer[1]                                      # where the band's upright ends
    xh, zh = outer[2]                                      # ... and its splay
    z_at = zj + (xj - half) / (xj - xh) * (zh - zj)        # the splay's height at the pylon's face
    for s in (-1, 1):
        pts = [(half, z_at), (half, zh), (xh, zh)] if s > 0 else [(-xh, zh), (-half, zh), (-half, z_at)]
        out.append(face_poly(f"gate_corbel{s}", [(cx + x, z) for (x, z) in pts], yf, "em_basalt_dk", gap=0.3))
    cut = 3.9
    for i, (a, b) in enumerate(((-half, -cut), (-cut, cut), (cut, half))):
        out.append(face_poly(f"gate_lintel{i}", [(cx + a, zh), (cx + b, zh), (cx + b, zl), (cx + a, zl)], yf, "em_basalt_dk" if i == 1 else TONES[(i * 5 + 2) % len(TONES)]))
    # ---- the gold band round the opening, studs on it; a gold cornice over the lintel
    bm = bmesh.new()
    rings_solid(bm, [[(cx + xi, yf - 0.55, zi), (cx + xo, yf - 0.55, zo), (cx + xo, yf + 0.3, zo), (cx + xi, yf + 0.3, zi)]
                     for (xi, zi), (xo, zo) in zip(inner, outer)])
    out.append(new_obj("gate_band", bm, "em_trim"))
    mid = [((a[0] + b[0]) / 2, (a[1] + b[1]) / 2) for a, b in zip(inner, outer)]
    studs = [(mid[0][0], z) for z in (4.0, 9.0, 14.0, 19.0)] + [(mid[-1][0], z) for z in (4.0, 9.0, 14.0, 19.0)]
    studs += [((mid[1][0] + mid[2][0]) / 2, (mid[1][1] + mid[2][1]) / 2), ((mid[3][0] + mid[4][0]) / 2, (mid[3][1] + mid[4][1]) / 2), (-3.4, mid[2][1]), (3.4, mid[2][1])]
    for i, (dx, z) in enumerate(studs):
        out.append(BC.bolt(f"gate_stud{i}", Vector((cx + dx, yf - 0.55, z)), (0.0, -1.0, 0.0), 0.44, 0.26, "em_gold_dk"))
    out.append(K.box("gate_cornice", cx - half - 0.1, cx + half + 0.1, yf - 0.75, yf + 0.3, zl - 0.55, zl + 0.3, "em_trim", 0.06))
    # the keystone: a gold cartouche on the lintel's middle stone, the warm lamp in it
    zk = (zh + zl) / 2 - 0.2
    out.append(K.box("gate_key", cx - 1.7, cx + 1.7, yf - 0.8, yf - 0.1, zk - 1.1, zk + 1.1, "em_trim", 0.12))
    lp = (cx, yf - 0.85, zk)
    if DAMAGED:                                            # broken: a dark stub, a shard of its globe; its effect point stays, tiny
        out.append(K.cyl("gate_lamp", (lp[0], lp[1] + 0.2), 0.34, lp[2] - 0.4, lp[2] + 0.1, "em_basalt_dk", 6))
        out.append(beam("gate_lamp_shard", (lp[0] - 0.4, lp[1] - 0.1, lp[2] - 0.3), (lp[0] + 0.1, lp[1] - 0.3, lp[2] + 0.25), 0.3, 0.12, "em_lens"))
    else:
        out.append(K.ball("gate_lamp", lp, 0.55, "lamp", 8))
    anchors.append(("fx_light_0", (lp[0], lp[1] - 0.3, lp[2]), 0.05 if DAMAGED else 1.0))
    # the signal lamps on the pylons' faces beside the band (fx_work: they run while the barracks trains)
    for i, s in enumerate((-1, 1)):
        p = (cx + s * 12.55, yf - 0.45, 14.6)
        out.append(K.box(f"work{i}_socket", p[0] - 0.62, p[0] + 0.62, yf - 0.5, yf - 0.05, p[2] - 0.95, p[2] + 0.95, "em_gold_dk", 0.06))
        out.append(K.ball(f"work{i}_lens", (p[0], yf - 0.55, p[2]), 0.45, "em_lens", 8))
        anchors.append((f"fx_work_{i}", p, 0.8))
    # ---- the processional way: at ground level from the hall out over the walkable row (0.25 px thin: infantry get
    # no deck), a gold threshold, joints, a gold line along either edge
    out.append(K.box("gate_sill", cx - ow, cx + ow, yf - 0.6, yf + 0.5, 0.0, 0.3, "em_trim"))
    out.append(K.box("path", cx - ow, cx + ow, G["path_to"], yf - 0.6, 0.0, 0.25, "em_path"))
    for s in (-1, 1):
        xk = cx + s * (ow + 0.3)
        out.append(K.box(f"kerb{s}", xk - 0.3, xk + 0.3, G["path_to"], PLAN[2], 0.0, 0.4, "em_basalt_dk"))
        xg = cx + s * (ow - 1.6)
        out.append(K.box(f"path_gold{s}", xg - 0.13, xg + 0.13, G["path_to"] + 0.4, yf - 0.6, 0.2, 0.3, "em_trim"))
    nj = max(1, int((yb - G["path_to"]) / 3.6))
    for i in range(1, nj):
        y = yb - (yb - G["path_to"]) * i / nj
        out.append(K.box(f"path_joint{i}", cx - ow + 0.1, cx + ow - 0.1, y - 0.07, y + 0.07, 0.2, 0.3, "em_basalt_dk"))
    # ---- the way's cheek walls between the steps (their tops rise with the steps), a newel at each one's foot with
    # a gold brazier on it
    for i, s in enumerate((-1, 1)):
        xa, xb = sorted((cx + s * ow, cx + s * STAIR["x_in"]))
        yn = PLAN[2] + 6.0                                 # (from the newel's back)
        zn = 2.4 + 6.8 * (yn - PLAN[2]) / (yf - PLAN[2])
        sec = [(yn, 0.0), (yf, 0.0), (yf, 9.2), (yn, zn)]
        bm = bmesh.new()
        rings_solid(bm, [[(x, y, z) for (y, z) in sec] for x in (xa, xb)])
        out.append(new_obj(f"cheek{i}", bm, "em_basalt_a"))
        xm = (xa + xb) / 2
        out.append(beam(f"cheek{i}_cope", (xm, yn, zn + 0.15), (xm, yf, 9.35), xb - xa + 0.3, 0.3, "em_basalt_dk"))
        out.append(beam(f"cheek{i}_line", (xm, yn, zn + 0.38), (xm, yf, 9.58), 0.5, 0.2, "em_trim"))
        na, nb = sorted((cx + s * ow, cx + s * (ow + 6.2)))
        out.append(K.box(f"newel{i}", na, nb, PLAN[2], PLAN[2] + 6.2, 0.0, 4.2, "em_basalt_dk", 0.08))
        out.append(K.box(f"newel{i}_gold", na + 0.12, nb - 0.12, PLAN[2] + 0.12, PLAN[2] + 6.08, 4.2, 4.5, "em_trim"))
        brazier(out, anchors, f"brazier{i}", (cx + s * (ow + 3.1), PLAN[2] + 3.1), 4.5, f"fx_brazier_{i}")
    # ---- the hall's light (the "glow" node): a warm strip under the vault's crown, a tall lit door on the back wall,
    # a sconce on either side wall - all outside the soldiers' way
    import heavy_factory_kit as HF
    zc = inner[2][1]
    lit = [(K.box("glow_hall_strip", cx - 2.6, cx + 2.6, yb - 5.0, yb - 3.4, zc - 0.5, zc - 0.1, "em_hall"), "GLOW_bay", LAMP_RGB, 2.5),
           (K.box("glow_hall_panel", cx - 4.6, cx + 4.6, yb - 0.2, yb + 0.06, 1.6, 15.0, "em_hall"), "GLOW_window", WARM_RGB, 1.2)]
    for s in (-1, 1):
        lit.append((K.box(f"glow_hall_sconce{s}", cx + s * (ow - 0.18), cx + s * (ow + 0.06), yf + 6.0, yf + 8.4, 4.0, 7.6, "em_hall"), "GLOW_window", WARM_RGB, 1.2))
    lit.append((HS.ballast("glow_ballast", (cx, yb + 0.9, 4.0), (0.0, 1.0, 0.0), 8, 0.5, "em_hall"), "GLOW_window", WARM_RGB, 1.2))
    for i, (x0_, x1_, z0_, z1_) in enumerate(((-5.0, -4.4, 1.2, 15.6), (4.4, 5.0, 1.2, 15.6), (-5.0, 5.0, 15.0, 15.6), (-1.75, -1.35, 1.6, 15.0), (1.35, 1.75, 1.6, 15.0),
                                              (-4.4, 4.4, 10.3, 10.7))):
        out.append(K.box(f"hall_door{i}", cx + x0_, cx + x1_, yb - 0.38, yb - 0.19, z0_, z1_, "em_gold_dk"))
    glow = []
    for o, mat, rgb, k_ in lit:
        o.data.materials.clear()
        o.data.materials.append(HF.glow_material(mat, rgb, k_))
        glow.append(o)
    moving.append((glow, "glow", (0.0, 0.0, 0.0), None))
    main.extend(out)


# ------------------------------------------------------------------------------------------------
# Braziers, obelisks, banners, windows, steps, flags


def brazier(out, anchors, name, p, z0, anchor, k=1.0):
    """A gilded bowl of glowing coals on three legs; its effect point over the coals. k = its size."""
    x, y = p
    out.append(K.box(f"{name}_ped", x - 1.5 * k, x + 1.5 * k, y - 1.5 * k, y + 1.5 * k, z0, z0 + 0.5 * k, "em_basalt_dk", 0.06))
    for i in range(3):
        a = 90.0 + 120.0 * i
        out.append(beam(f"{name}_leg{i}", polar(p, 1.05 * k, a, z0 + 0.4 * k), polar(p, 1.9 * k, a, z0 + 2.9 * k), 0.42 * k, 0.42 * k, "em_gold_dk"))
    zb = z0 - 1.6 * k                                      # (the bowl's numbers are a brazier's on a 2 px block)
    out.append(K.lathe(f"{name}_bowl", p, [(0.6 * k, zb + 3.5 * k), (1.6 * k, zb + 3.75 * k), (2.5 * k, zb + 4.55 * k), (2.8 * k, zb + 5.5 * k), (2.45 * k, zb + 5.5 * k),
                                            (2.2 * k, zb + 4.85 * k), (0.2 * k, zb + 4.5 * k)], "em_trim", 14))
    out.append(K.lathe_loop(f"{name}_rim", p, [(2.4 * k, zb + 5.38 * k), (2.92 * k, zb + 5.38 * k), (2.92 * k, zb + 5.74 * k), (2.4 * k, zb + 5.74 * k)], "em_gold_dk", 14))
    out.append(K.lathe(f"{name}_embers", p, [(2.42 * k, zb + 5.15 * k), (2.2 * k, zb + 5.72 * k), (1.4 * k, zb + 6.12 * k), (0.05, zb + 6.35 * k)], "em_ember", 12))
    rnd = random.Random(sum(ord(c) for c in name))
    for i in range(6 if k > 0.9 else 3):                   # the coals: dark lumps on the glowing bed
        a, r = rnd.uniform(0.0, 360.0), rnd.uniform(0.2, 1.9) * k
        q = polar(p, r, a)
        out.append(K.ball(f"{name}_coal{i}", (q[0], q[1], zb + 6.3 * k - 0.22 * r), rnd.uniform(0.5, 0.78) * k, "em_coal", 5))
    anchors.append((anchor, (x, y, zb + 6.7 * k), 1.0 if k > 0.9 else 0.6))


def obelisk(out, name, p, z0, h):
    """A marble needle with a gold point, gold bands at its foot and under the point."""
    x, y = p
    out.append(K.box(f"{name}_base", x - 1.85, x + 1.85, y - 1.85, y + 1.85, z0, z0 + 1.4, "em_basalt_dk", 0.08, 0.9))
    out.append(K.box(f"{name}_band", x - 1.55, x + 1.55, y - 1.55, y + 1.55, z0 + 1.4, z0 + 1.85, "em_trim"))
    out.append(K.box(f"{name}_shaft", x - 1.45, x + 1.45, y - 1.45, y + 1.45, z0 + 1.85, z0 + h, "em_basalt_a", 0.05, 0.62))
    out.append(K.box(f"{name}_collar", x - 1.02, x + 1.02, y - 1.02, y + 1.02, z0 + h - 0.5, z0 + h, "em_gold_dk"))
    out.append(K.box(f"{name}_point", x - 0.92, x + 0.92, y - 0.92, y + 0.92, z0 + h, z0 + h + 3.4, "em_trim", 0.0, 0.04))


def banner(out, name, x, y_wall, z_top, z_bot, w, shade=(0.92, 0.76), torn=False):
    """A long house-colour banner hanging down a south wall from a gold rod: two lengths side by side (a fold between
    them), a swallow tail, a gold weight on each point, a gold ring on the cloth. torn (the damaged model): one
    length is burnt off half way down, the other is short of its point."""
    yc = y_wall - 0.66                                     # the cloth's face
    out.append(beam(f"{name}_rod", (x - w / 2 - 0.7, y_wall - 0.55, z_top + 0.3), (x + w / 2 + 0.7, y_wall - 0.55, z_top + 0.3), 0.42, 0.42, "em_trim"))
    notch = 2.6
    for i, sg in enumerate((-1, 1)):
        out.append(K.ball(f"{name}_knob{i}", (x + sg * (w / 2 + 0.85), y_wall - 0.55, z_top + 0.3), 0.44, "em_trim", 6))
        out.append(K.box(f"{name}_arm{i}", x + sg * (w / 2 + 0.3) - 0.16, x + sg * (w / 2 + 0.3) + 0.16, y_wall - 0.6, y_wall + 0.1, z_top + 0.12, z_top + 0.48, "em_gold_dk"))
        xa, xb = (x - w / 2, x - 0.05) if sg < 0 else (x + 0.05, x + w / 2)
        za, zb = (z_bot, z_bot + notch) if sg < 0 else (z_bot + notch, z_bot)       # the tail: long at the outer edge
        if torn:
            za, zb = (za + 9.6, zb + 8.2) if sg < 0 else (zb + 3.4, za + 1.2)
        pts = [(xa, za), (xb, zb), (xb, z_top), (xa, z_top)]
        yy = yc - (0.09 if i else 0.0)
        bm = bmesh.new()
        rings_solid(bm, [[(px_, yy, pz) for (px_, pz) in pts], [(px_, yy + 0.2, pz) for (px_, pz) in pts]])
        out.append(K.house(new_obj(f"{name}_cloth{i}", bm, "HOUSE"), (0.5 if DAMAGED else 1.0) * shade[i]))
        if not torn:
            out.append(K.ball(f"{name}_weight{i}", (xa if sg < 0 else xb, yc, z_bot - 0.3), 0.38, "em_trim", 6))
    out.append(HS.revolve(f"{name}_ring", (x, yc - 0.12, z_top - 4.4), (0.0, -1.0, 0.0), [(1.0, 0.0), (1.6, 0.0), (1.6, 0.16), (1.0, 0.16)], "em_trim", 14))


def slit(out, name, face, u, z0, w=0.6, h=3.8):
    """A slit window on a wall's face: an amber pane lit from inside (emission) in a gold frame."""
    out.append(fbox(f"{name}_fr", face, u - w / 2 - 0.22, u + w / 2 + 0.22, 0.2, 0.42, z0 - 0.22, z0 + h + 0.22, "em_trim"))
    out.append(fbox(name, face, u - w / 2, u + w / 2, 0.3, 0.48, z0, z0 + h, "em_window"))


def girdle(out, name, poly, top, f, z, edges, w=0.42):
    """A gold inlay line round a battered block at the height z (f of the way up it): on the given edges."""
    n = len(poly)
    pts = [(poly[i][0] + (top[i][0] - poly[i][0]) * f, poly[i][1] + (top[i][1] - poly[i][1]) * f) for i in range(n)]
    for i in edges:
        a, b = pts[i], pts[(i + 1) % n]
        e = norm2(sub(b, a))
        o = (e[1] * 0.3, -e[0] * 0.3)
        out.append(beam(f"{name}_{i}", (a[0] + o[0], a[1] + o[1], z), (b[0] + o[0], b[1] + o[1], z), w, 0.32, "em_trim"))


def steps(out, anchors):
    """The two wings of ceremonial steps either side of the processional way: six broad steps with gold nosings up
    to the podium, an outer cheek wall with a gold coping, a lamp post at its foot."""
    S = STAIR
    n = S["n"]
    rise, tread = PODIUM["z"] / n, (PODIUM["y0"] - S["y0"]) / n
    for i, s in enumerate((-1, 1)):
        xa, xb = sorted((AX + s * S["x_in"], AX + s * S["x_out"]))
        for k in range(n):
            y, z1 = S["y0"] + tread * k, (k + 1) * rise
            out.append(K.box(f"step{i}_{k}", xa, xb, y, PODIUM["y0"] + 0.3, z1 - rise, z1, "em_step"))
            out.append(K.box(f"step{i}_{k}_nose", xa, xb, y - 0.08, y + 0.2, z1 - 0.2, z1 + 0.05, "em_trim"))
        oa, ob = sorted((AX + s * S["x_out"], AX + s * (S["x_out"] + S["cheek"])))
        sec = [(PLAN[2], 0.0), (PODIUM["y0"] + 0.3, 0.0), (PODIUM["y0"] + 0.3, 9.2), (PLAN[2], 2.4)]
        bm = bmesh.new()
        rings_solid(bm, [[(x, y, z) for (y, z) in sec] for x in (oa, ob)])
        out.append(new_obj(f"cheek_o{i}", bm, "em_basalt_a"))
        xm = (oa + ob) / 2
        out.append(beam(f"cheek_o{i}_cope", (xm, PLAN[2] + 0.1, 2.55), (xm, PODIUM["y0"] + 0.3, 9.35), S["cheek"] + 0.3, 0.3, "em_basalt_dk"))
        out.append(beam(f"cheek_o{i}_line", (xm, PLAN[2] + 0.1, 2.78), (xm, PODIUM["y0"] + 0.3, 9.58), 0.5, 0.2, "em_trim"))
        lamp_post(out, anchors, f"lamp_s{i}", (xm, PLAN[2] + 1.0), 3.1, 4.2, next_light())


def cloth(name, length, h, t0, t1, shade, nx=6):
    """A flag's strip about its hinge (the local origin; x along the cloth, z up): two sheets back to back, each a row
    of nx flat quads (sheets, not a box: the simplified model thins every node's mesh - a box comes out as teeth).
    t0 / t1 = how much of the height is left at its two ends (a torn flag's ragged top edge)."""
    bm = bmesh.new()
    for side in (-1, 1):
        cols = []
        for i in range(nx + 1):
            f = i / nx
            cols.append((bm.verts.new((length * f, side * 0.07, -h / 2)), bm.verts.new((length * f, side * 0.07, -h / 2 + h * (t0 + (t1 - t0) * f)))))
        for a, b in zip(cols[:-1], cols[1:]):
            bm.faces.new((a[0], b[0], b[1], a[1]))
    o = new_obj(name, bm, "HOUSE")
    for p in o.data.polygons:                              # (open sheets: each looks out of the cloth)
        if p.normal.y * p.center.y < 0:
            p.flip()
    return K.house(o, shade)


HERO = {}                            # what the lion's part builder leaves for the others: its fields, its marks
SCORCH_HERO = []                     # the damaged model: a burn on the lion itself, put where the player sees it (x, y, z, radius)
POLES = []                           # the flag poles' feet (x, y, z): on the pylons' heads (pylon())


def flags(main, moving, anchors):
    F = FLAG
    for k, (x, y, z0) in enumerate(POLES):
        zf = z0 + F["rise"]
        top = zf + F["h"] + 1.0
        bent = DAMAGED and k == BENT_POLE
        main.append(K.cyl(f"pole{k}_socket", (x, y), 0.8, z0 - 0.3, z0 + 1.0, "em_trim", 10, 0.6))
        if bent:
            # the damaged model: the pole is bent over above the flag's middle (the flag's hinge - every strip's
            # origin - stays where it is), the flag torn off its upper ring: what is left hangs in a ragged triangle
            zb = zf + F["h"] * 0.6
            tip = (x + 3.4, y - 1.0, zb + 3.2)
            main.append(tube(f"pole{k}", (x, y, z0), (x, y, zb), 0.34, "em_bronze", 8, 0.3))
            main.append(tube(f"pole{k}_bent", (x, y, zb - 0.1), tip, 0.3, "em_bronze", 8, 0.24))
            main.append(K.ball(f"pole{k}_finial", (tip[0] + 0.35, tip[1] - 0.1, tip[2] + 0.3), 0.6, "em_trim", 8))
            main.append(K.cyl(f"pole{k}_ring0", (x, y), 0.46, zf + 0.14, zf + 0.46, "em_trim", 8))
        else:
            main.append(tube(f"pole{k}", (x, y, z0), (x, y, top), 0.34, "em_bronze", 8, 0.24))
            main.append(K.box(f"pole{k}_finial", x - 0.5, x + 0.5, y - 0.5, y + 0.5, top, top + 1.5, "em_trim", 0.0, 0.05))
            for i, z in enumerate((zf + 0.3, zf + F["h"] - 0.3)):       # the two rings the flag hangs from
                main.append(K.cyl(f"pole{k}_ring{i}", (x, y), 0.46, z - 0.16, z + 0.16, "em_trim", 8))
        yaw = WIND
        hinge = Vector((x + 0.34 * math.cos(math.radians(yaw)), y + 0.34 * math.sin(math.radians(yaw)), zf + F["h"] / 2))
        near = 1e9                                         # how near the flag comes to the lion (its fields' distance)
        for i in range(F["n"]):
            yaw += F["wave"][i]
            end = hinge + Vector((math.cos(math.radians(yaw)), math.sin(math.radians(yaw)), 0.0)) * F["strip"]
            for fld in HERO.get("fields", {}).values():
                pts = inside_box(fld, [(q.x, q.y, q.z + dz) for q in (hinge, end) for dz in (-F["h"] / 2, 0.0, F["h"] / 2)])
                if pts:
                    near = min(near, float(min(fld.sample(pts))))
            if bent:
                o = cloth(f"flag{k}_{i}", F["strip"] + 0.04, F["h"], TORN[i], TORN[i + 1], 0.50 if i % 2 else 0.42)
            else:
                o = cloth(f"flag{k}_{i}", F["strip"] + 0.04, F["h"], 1.0, 1.0, 0.92 if i % 2 else 0.84)
            opt = dict(yaw=yaw)
            if i:
                opt["parent"] = f"flag_{k}_{i - 1}"
            moving.append(([o], f"flag_{k}_{i}", tuple(hinge), (0, 0, 1), opt))
            hinge = end
        log(f"flag {k}: its pole stands on {z0:.1f} px, the cloth {zf:.1f}..{zf + F['h']:.1f} px, to x {hinge.x:.1f}; it keeps {min(near, 99.0):.1f} px clear of the lion")
        if near < 1.8:
            raise SystemExit(f"flags: flag {k} comes within {near:.1f} px of the lion")


# ------------------------------------------------------------------------------------------------
# What is fitted on the sculpts: teeth, eyes, bands, chains


def tooth_obj(name, pts, radii, material, segs=8, smooth=3):
    """A tooth or a claw: a round, tapering solid through the points."""
    q = [(float(p[0]), float(p[1]), float(p[2]), float(r)) for p, r in zip(pts, radii)]
    if smooth and len(q) > 2:
        q = HS.catmull(q, smooth)
    chord = Vector(q[-1][:3]) - Vector(q[0][:3])
    hint = chord.cross(Vector((0.0, 0.0, 1.0)))
    if hint.length < 1e-3:
        hint = Vector((1.0, 0.0, 0.0))
    rings = []
    for i, (x, y, z, r) in enumerate(q):
        t = (Vector(q[min(i + 1, len(q) - 1)][:3]) - Vector(q[max(i - 1, 0)][:3])).normalized()
        _, u, v = HS.frame(t, hint)
        r = max(r, 0.05)
        rings.append([tuple(Vector((x, y, z)) + (u * math.cos(2 * math.pi * k / segs) + v * math.sin(2 * math.pi * k / segs)) * r) for k in range(segs)])
    bm = bmesh.new()
    rings_solid(bm, rings)
    return new_obj(name, bm, material)


def eye(main, moving, name, c, axis, hint, r, h):
    """A cut red stone in a gold bezel at c, its table looking along `axis`: a node of its own (the bezel stays)."""
    c, axis = Vector(c), Vector(axis).normalized()
    main.append(HS.revolve(f"{name}_bezel", c, axis, [(r + 0.02, -0.2), (r + 0.5, -0.2), (r + 0.5, 0.3 * h + 0.1), (r + 0.02, 0.2 * h + 0.05)], "em_gold_dk", 12,
                           hint=hint))
    gem = HS.cut_gem(name, (0.0, 0.0, 0.0), axis, r, r, h, EYE, hint=hint, tiers=((0.82, 0.55), (0.5, 1.0)), girdle=0.1)
    gem.append(HS.ballast(f"{name}_ballast", -axis * 0.15, axis, 9, min(0.4, r * 0.4), "em_hall"))      # (keeps the stone whole in the simplified model)
    moving.append((gem, name, tuple(c), None))


def band_on(out, name, fld, pts_dirs, along, width, material, lo=0.04, hi=0.36, shade=None, tails=None):
    """A band lying on a sculpt: for every (point outside, the way in) its place on the field's surface; the band is
    `width` px wide along `along`, standing hi px proud. Points that miss the sculpt are left out. -> the band's
    points on the surface [(p, n)]."""
    al = Vector(along).normalized()
    got = []
    for (o, d) in pts_dirs:
        p = fld.ray(o, d, 60.0)
        if p is None:
            continue
        got.append((Vector(p), Vector(fld.normal(p))))
    if len(got) < 2:
        return got
    if tails is not None:                                  # its two ends carried straight down to a floor (a lashing)
        for end in (0, -1):
            p, n = got[end]
            nh = Vector((n.x, n.y, 0.0))
            nh = nh.normalized() if nh.length > 1e-3 else Vector((1.0, 0.0, 0.0))
            q = (Vector((p.x + nh.x * 0.9, p.y + nh.y * 0.9, tails)), nh)
            got = [q] + got if end == 0 else got + [q]
    rings = []
    for (p, n) in got:
        f = (al - n * al.dot(n)).normalized()
        rings.append([tuple(p - f * (width / 2) + n * lo), tuple(p + f * (width / 2) + n * lo), tuple(p + f * (width / 2) + n * hi), tuple(p - f * (width / 2) + n * hi)])
    bm = bmesh.new()
    rings_solid(bm, rings)
    o = new_obj(name, bm, material)
    out.append(K.house(o, shade) if shade is not None else o)
    return got


def chain(out, name, a, b, sag=1.6, link=1.15, material="em_bronze"):
    """A chain from a to b, hanging a little: flat links, every second one turned."""
    a, b = Vector(a), Vector(b)
    n = max(3, int((b - a).length / (link * 0.82)))
    pts = [a.lerp(b, i / n) - Vector((0.0, 0.0, sag * math.sin(math.pi * i / n))) for i in range(n + 1)]
    for i, (p, q) in enumerate(zip(pts[:-1], pts[1:])):
        m, d = (p + q) / 2, (q - p).normalized()
        w, h = (0.62, 0.24) if i % 2 else (0.24, 0.62)
        out.append(beam(f"{name}_{i}", tuple(m - d * (link / 2)), tuple(m + d * (link / 2)), w, h, material))


def vent(out, name, face, u, z0, hw=1.7, h=2.6):
    """A louvred vent on a wall's face at u along it."""
    out.append(fbox(f"{name}_f", face, u - hw - 0.45, u + hw + 0.45, 0.2, 0.75, z0 - 0.4, z0 + h + 0.4, "door_fr"))
    out.append(fbox(f"{name}_d", face, u - hw, u + hw, 0.3, 0.85, z0, z0 + h, "em_core"))
    n = max(2, int(h / 0.8))
    for i in range(n):
        z = z0 + (i + 0.5) * h / n
        out.append(fbox(f"{name}_s{i}", face, u - hw, u + hw, 0.6, 1.05, z - 0.17, z + 0.17, "steel"))


def hatch(out, name, p, z):
    """A round roof hatch: a coaming, a hazard ring, a lid with a bar."""
    x, y = p
    out.append(K.cyl(f"{name}", p, 1.55, z - 0.1, z + 0.9, "em_basalt_dk", 12))
    out.append(K.lathe_loop(f"{name}_ring", p, [(1.55, z + 0.45), (1.82, z + 0.45), (1.82, z + 0.75), (1.55, z + 0.75)], "hz_y", 12))
    out.append(K.cyl(f"{name}_lid", p, 1.3, z + 0.9, z + 1.15, "door", 12))
    out.append(beam(f"{name}_bar", (x - 0.8, y, z + 1.28), (x + 0.8, y, z + 1.28), 0.2, 0.2, "door_fr"))


def drift(out, name, c, r, h, squash=0.5, ang=0.0):
    """Sand blown against a wall: a low mound at c (x, y, z) - put its middle on the wall's line, the wall hides
    half of it."""
    out.append(HS.revolve(name, c, (0.0, 0.0, 1.0), [(r, 0.0), (r * 0.84, h * 0.40), (r * 0.56, h * 0.78), (r * 0.2, h * 0.97), (0.0, h)], "em_sand", 10,
                          squash=squash, hint=(math.cos(math.radians(ang)), math.sin(math.radians(ang)), 0.0)))


def service_door(out, anchors, name, x, y_wall, z0, h_porch=6.2):
    """An upright porch out of a leaning south wall, the service door in its front; a gland box beside it.
    -> (the conduit's start, the door's lamp point)."""
    out.append(K.box(f"{name}_porch", x - 2.15, x + 2.15, y_wall - 0.55, y_wall + 1.6, z0, z0 + h_porch, "em_basalt_dk", 0.06))
    out.append(K.box(f"{name}_porch_cap", x - 2.35, x + 2.35, y_wall - 0.75, y_wall + 1.6, z0 + h_porch, z0 + h_porch + 0.4, "em_trim"))
    lamp = BC.door(out, name, (x, y_wall - 0.55), 270.0, z0, 2.5, 4.9)
    anchors.append((next_light(), lamp, 0.6))
    out.append(K.box(f"{name}_gland", x + 2.15, x + 2.75, y_wall - 0.5, y_wall + 0.3, z0 + 1.2, z0 + 3.0, "door_fr"))
    return (x + 2.45, y_wall - 0.2, z0 + 1.4)


def conduit(out, name, pts, r=0.26):
    out.extend(K.pipe(name, pts, r, "rubber", 6))
    for i, q in enumerate(pts[1:-1]):
        out.append(K.box(f"{name}_clamp{i}", q[0] - 0.4, q[0] + 0.4, q[1] - 0.4, q[1] + 0.4, q[2] - 0.45, q[2] + 0.4, "door_fr"))


def stores(out, name, p, z, ang=0.0, drums=2, crate=True):
    """A few drums and a banded crate standing together at p (x, y) on z."""
    import ho_common as HC
    ux, uy = unit(ang)
    for i in range(drums):
        q = (p[0] + ux * 2.3 * i, p[1] + uy * 2.3 * i)
        HC.barrel(out, f"{name}_drum{i}", q, "em_drum", z, "em_bronze")
    if crate:
        q = (p[0] - uy * 2.6 + ux * 0.8, p[1] + ux * 2.6 + uy * 0.8)
        HC.crate(out, f"{name}_crate", q, ang + 12.0, 1.3, 1.05, 2.0, z, "em_wood", "em_bronze")


def fan(out, moving, anchors, p, z, r=1.9):
    import ho_common as HC
    HC.fan(out, moving, anchors, "fan", p, z, "fan_0", 0, lambda parts, node, origin: parts, r=r, cowl="em_bronze", guard="door_fr", base="em_basalt_dk",
           blade="blade", tip_mat="em_trim")


def number(out, face, u, z, text="01", w=1.5, h=2.5):
    """The unit's number, stencilled on a wall: its bottom left corner at u along the face, z up it."""
    st = WallText(face.P(u, 0.0, z), -face.a, -face.up, face.n)
    BC.stencil(out, "num", st, text, 0.0, 0.0, w, h, 0.46, "em_stencil")


def ladder(out, name, x, y_foot, y_top, z0, z1):
    """A ladder up a leaning south wall from z0 to over its top edge z1."""
    pa, pb = [], []
    for sx, lst in ((-0.75, pa), (0.75, pb)):
        lst.append((x + sx, y_foot - 0.75, z0))
        lst.append((x + sx, y_top - 0.75, z1 + 0.3))
        lst.append((x + sx, y_top + 0.9, z1 + 1.9))
        lst.append((x + sx, y_top + 1.6, z1 + 0.1))
    BC.ladder(out, name, pa, pb)
    for i, f in enumerate((0.25, 0.8)):
        for sx in (-0.75, 0.75):
            y = y_foot + (y_top - y_foot) * f
            z = z0 + (z1 - z0) * f
            out.append(beam(f"{name}_st{i}{sx > 0}", (x + sx, y - 0.75, z), (x + sx, y + 0.2, z), 0.2, 0.2, "rail"))


# ------------------------------------------------------------------------------------------------
# The hall: the podium and its steps, the two pylons, the terraces behind them, the lodge


def box_of(pts):
    return min(p[0] for p in pts), max(p[0] for p in pts), min(p[1] for p in pts), max(p[1] for p in pts)


def pylon(out, i, s):
    """One of the two pylons (s = -1 the west one, 1 the east one): its south face and its face to the gate stand
    upright, the other two are battered. A gold frieze under a dark cap with a gold lip, a gold bead up its south
    corners, three gold inlay lines round it; down its face the house's banner between two files of slit windows,
    three more windows under the frieze; a louvred vent and four slits on its flank; a flag pole's place on its head."""
    P = PYLON
    xa, xb = sorted((AX + s * P["x_in"], AX + s * P["x_out"]))
    z0, z1 = P["z0"], P["top"]
    inner, outer = (1, 3) if s < 0 else (3, 1)             # the edges of rect(): 0 south, 1 east, 2 north, 3 west
    poly = rect(xa, xb, P["y0"], P["y1"])

    def hidden_by_bridge(a0, a1, t0, t1):                  # its face to the gate: only what stands over the bridge shows
        return z1 - (z1 - z0) * t0 < GATE["lintel"] + 1.0
    top = tier(out, f"pylon{i}", poly, z0, z1, P["lean"], course=5.7, block=5.2, plumb=(0, inner), cheap=(2,), tone=3 + 4 * i, coping=False,
               holes={inner: hidden_by_bridge})

    def f(z):
        return (z - z0) / (z1 - z0)
    # the head: frieze, cap, lip, the roof slab
    out.append(prism(f"pylon{i}_frieze", offset_poly(top, 0.62), z1 - 2.3, z1 - 1.45, "em_trim"))
    out.append(prism(f"pylon{i}_cap", offset_poly(top, 1.05), z1 - 1.45, z1 - 0.2, "em_basalt_dk", 0.08))
    out.append(prism(f"pylon{i}_lip", offset_poly(top, 1.25), z1 - 0.2, z1 + 0.22, "em_trim"))
    tx0, tx1, ty0, ty1 = box_of(top)
    out.append(K.box(f"pylon{i}_roof", tx0 - 0.6, tx1 + 0.6, ty0 - 0.6, ty1 + 0.6, z1 + 0.22, z1 + 0.5, "em_basalt_b"))
    xp = tx0 if s < 0 else tx1                             # (the flag pole stands in the outer front corner)
    for j, (xf, yf_) in enumerate(((tx0 + 0.45, ty0 + 0.45), (tx1 - 0.45, ty0 + 0.45), (tx1 - 0.45, ty1 - 0.45), (tx0 + 0.45, ty1 - 0.45))):
        if abs(xf - xp) < 1.0 and yf_ < ty0 + 1.0:
            continue
        if SKULL and math.hypot(xf - SUN["c"][0], yf_ - SUN["c"][1]) < SUN["long"] + 1.2:      # (the sun disc lies there)
            continue
        out.append(K.box(f"pylon{i}_fin{j}", xf - 0.8, xf + 0.8, yf_ - 0.8, yf_ + 0.8, z1 + 0.5, z1 + 0.9, "em_basalt_dk"))
        out.append(K.box(f"pylon{i}_fin{j}_p", xf - 0.66, xf + 0.66, yf_ - 0.66, yf_ + 0.66, z1 + 0.9, z1 + 2.9, "em_trim", 0.0, 0.05))
    for j, (a_, b_, c_, d_) in enumerate(((tx0 + 1.7, tx1 - 1.7, ty0 + 1.7, ty0 + 2.0), (tx0 + 1.7, tx1 - 1.7, ty1 - 2.0, ty1 - 1.7), (tx0 + 1.7, tx0 + 2.0, ty0 + 1.7, ty1 - 1.7),
                                          (tx1 - 2.0, tx1 - 1.7, ty0 + 1.7, ty1 - 1.7))):
        if not SKULL:
            out.append(K.box(f"pylon{i}_roofline{j}", a_, b_, c_, d_, z1 + 0.45, z1 + 0.62, "em_trim"))
    # gold beads up the two south corners (the one at the gate: from the gate's cornice up)
    jg = 1 if s < 0 else 0
    for j in (0, 1):
        zb = GATE["lintel"] + 0.5 if j == jg else z0
        a, b = poly[j], top[j]
        out.append(beam(f"pylon{i}_bead{j}", (a[0] + (b[0] - a[0]) * f(zb), a[1] - 0.36, zb), (b[0], b[1] - 0.36, z1 - 2.3), 0.5, 0.5, "em_trim"))
    for k, z in enumerate((17.9, 23.9, 29.9)):
        girdle(out, f"pylon{i}_inlay{k}", poly, top, f(z), z, (0, outer))
    # its south face: the banner, the slit windows
    face = Face((AX, P["y0"]), 270.0, z0, 0.0)             # (u = AX - x)
    B = BANNER
    banner(out, f"banner{i}", AX + s * B["x"], P["y0"], B["top"], B["bot"], B["w"], torn=DAMAGED and i == 1)
    for k, z in enumerate((13.0, 19.0, 25.0)):
        for c, d in enumerate((12.55, 19.05)):
            if c == 0 and k == 0:                          # (the signal lamp's place)
                continue
            slit(out, f"pylon{i}_slit{c}{k}", face, -s * d, z, 0.62, 3.8)
    for k, d in enumerate((13.7, 15.8, 17.9)):
        slit(out, f"pylon{i}_head{k}", face, -s * d, 37.0, 1.1, 1.9)
    # its flank
    fo = Face((AX + s * P["x_out"], 0.0), 0.0 if s > 0 else 180.0, z0, P["lean"])        # (u = -s y)
    for k, z in enumerate((19.0, 25.0)):
        for c, y in enumerate((-1.4, 6.2)):
            slit(out, f"pylon{i}_fslit{c}{k}", fo, -s * y, z, 0.62, 3.8)
    vent(out, f"vent{i}", fo, -s * 2.4, 10.3, 1.5, 2.4)
    POLES.append((AX + s * (P["x_out"] - P["lean"] * (z1 - z0) - 1.5), P["y0"] + 1.6, z1 + 0.5))


def windows(out, name, half, y0, y1, z0, lean, z, h, w, ys, xs, south=()):
    """Lit slit windows along a terrace's flanks (at the ys), its back (at the xs about the axis) and its front."""
    fe, fw = Face((AX + half, 0.0), 0.0, z0, lean), Face((AX - half, 0.0), 180.0, z0, lean)
    for k, y in enumerate(ys):
        slit(out, f"win_{name}_e{k}", fe, -y, z, w, h)
        slit(out, f"win_{name}_w{k}", fw, y, z, w, h)
    fn = Face((0.0, y1), 90.0, z0, lean)
    for k, x in enumerate(xs):
        slit(out, f"win_{name}_n{k}", fn, AX + x, z, w, h)
    fs = Face((0.0, y0), 270.0, z0, lean)
    for k, x in enumerate(south):
        slit(out, f"win_{name}_s{k}", fs, -(AX + x), z, w, h)


def hall(main, moving, anchors):
    out = []
    n0, n1, nt = NOTCH
    Pd = PODIUM
    px0, px1, zp = AX - Pd["half"], AX + Pd["half"], Pd["z"]
    # ---- the podium (its south face is the steps'), the steps
    tier(out, "podium", notched(px0, px1, Pd["y0"], Pd["y1"], n0, n1, nt), 0.0, zp, Pd["lean"], course=4.0, block=8.6, hidden=(0, 1, 2, 3, 4),
         plumb=(0, 1, 2, 3, 4), cheap=(6,), tone=1)
    steps(out, anchors)
    # ---- the pylons
    for i, s in enumerate((-1, 1)):
        pylon(out, i, s)
    # ---- the terraces behind them: three, stepping up and in
    for k, (name, (half, y0, y1, z0, z1)) in enumerate(TIERS.items()):
        x0, x1 = AX - half, AX + half
        if y0 < nt:
            hid = (0, 1, 2, 3, 4) if name == "b" else (1, 2, 3)
            tier(out, f"tier_{name}", notched(x0, x1, y0, y1, n0, n1, nt), z0, z1, 0.03, course=3.7, block=7.4, hidden=hid, plumb=(0, 1, 2, 3, 4), cheap=(6,),
                 tone=5 + 3 * k)
        else:
            tier(out, f"tier_{name}", rect(x0, x1, y0, y1), z0, z1, 0.03, course=3.5, block=6.6, cheap=(2,), tone=5 + 3 * k)
    (bh, by0, by1, _, zb), (ch, cy0, cy1, _, zc), (dh, dy0, dy1, _, zd) = TIERS["b"], TIERS["c"], TIERS["d"]
    # the podium's walks: one along either flank, one behind
    pave(out, "pod_w", px0 + 0.5, AX - bh - 0.15, Pd["y0"] + 0.4, Pd["y1"] - 0.5, zp, 4.6, 5.6, 20)
    pave(out, "pod_e", AX + bh + 0.15, px1 - 0.5, Pd["y0"] + 0.4, Pd["y1"] - 0.5, zp, 4.6, 5.6, 22)
    pave(out, "pod_n", AX - bh - 0.1, AX + bh + 0.1, by1 + 0.15, Pd["y1"] - 0.5, zp, 7.2, 4.4, 24)
    # the first terrace's roof round the second
    pyb = PYLON["y1"] - PYLON["lean"] * (zb - PYLON["z0"])            # the pylons' backs at this height
    pave(out, "b_w", AX - bh + 0.5, AX - ch - 0.15, pyb + 0.1, by1 - 0.5, zb, 5.8, 5.2, 26)
    pave(out, "b_e", AX + ch + 0.15, AX + bh - 0.5, pyb + 0.1, by1 - 0.5, zb, 5.8, 5.2, 28)
    pave(out, "b_n", AX - ch - 0.1, AX + ch + 0.1, cy1 + 0.15, by1 - 0.5, zb, 7.8, 3.6, 30)
    pave(out, "b_sw", AX - ch - 0.1, n0 - 0.1, pyb + 0.1, cy0 - 0.15, zb, 5.0, 4.4, 31)
    pave(out, "b_se", n1 + 0.1, AX + ch + 0.1, pyb + 0.1, cy0 - 0.15, zb, 5.0, 4.4, 33)
    # the second's round the third
    pave(out, "c_w", AX - ch + 0.5, AX - dh - 0.15, nt + 0.1, cy1 - 0.5, zc, 5.2, 4.6, 35)
    pave(out, "c_e", AX + dh + 0.15, AX + ch - 0.5, nt + 0.1, cy1 - 0.5, zc, 5.2, 4.6, 37)
    pave(out, "c_n", AX - dh - 0.1, AX + dh + 0.1, dy1 + 0.15, cy1 - 0.5, zc, 6.8, 3.6, 39)
    pave(out, "c_sw", AX - ch + 0.5, n0 - 0.1, cy0 + 0.4, nt, zc, 3.4, 3.6, 40)
    pave(out, "c_se", n1 + 0.1, AX + ch - 0.5, cy0 + 0.4, nt, zc, 3.4, 3.6, 41)
    # the third: the lantern over the hall. The statue's: a low pyramid roof with gold hips; the skull's: a flat roof
    # (the skull's posts stand on it)
    dz = zd + 0.02
    dx0, dx1 = AX - dh + 0.03 * (zd - zc), AX + dh - 0.03 * (zd - zc)
    da, db = dy0 + 0.03 * (zd - zc), dy1 - 0.03 * (zd - zc)
    if SKULL:
        pave(out, "d_roof", dx0 + 0.3, dx1 - 0.3, da + 0.3, db - 0.3, zd, 6.4, 4.4, 43)
    else:
        cx_, cy_, zt = AX, (da + db) / 2, zd + 4.4
        base = [(dx0 - 0.3, da - 0.3), (dx1 + 0.3, da - 0.3), (dx1 + 0.3, db + 0.3), (dx0 - 0.3, db + 0.3)]
        tip = [(cx_ - 1.3, cy_ - 1.0), (cx_ + 1.3, cy_ - 1.0), (cx_ + 1.3, cy_ + 1.0), (cx_ - 1.3, cy_ + 1.0)]
        bm = bmesh.new()
        rings_solid(bm, [[(x, y, dz) for (x, y) in base], [(x, y, zt) for (x, y) in tip]])
        out.append(new_obj("d_roof", bm, "em_basalt_b"))
        for j in range(4):
            a, b = base[j], tip[j]
            out.append(beam(f"d_hip{j}", (a[0], a[1], dz + 0.12), (b[0], b[1], zt + 0.1), 0.5, 0.42, "em_trim"))
        out.append(K.box("d_finial", cx_ - 1.5, cx_ + 1.5, cy_ - 1.2, cy_ + 1.2, zt, zt + 2.6, "em_trim", 0.0, 0.05))
    # ---- lit slit windows along the terraces
    windows(out, "b", bh, by0, by1, TIERS["b"][3], 0.03, 11.3, 4.4, 0.9, (13.5, 18.5, 23.5, 28.5, 33.5, 37.6), (-15.0, -9.0, -3.0, 3.0, 9.0, 15.0))
    windows(out, "c", ch, cy0, cy1, TIERS["c"][3], 0.03, 21.9, 4.2, 0.9, (17.0, 22.3, 27.7, 33.0), (-9.6, -3.2, 3.2, 9.6))
    windows(out, "d", dh, dy0, dy1, TIERS["d"][3], 0.03, 31.0, 3.4, 0.8, (21.0, 25.1, 29.2), (-5.6, 0.0, 5.6), (-6.8, 6.8))
    # ---- the gatekeeper's lodge on the west strip: the service door and its lamp, the unit's number, a hatch and
    # the extractor on its roof; stores in the yard south of it, a conduit to the steps' wall
    lx0, lx1, ly0, ly1, lz = PLAN[0] + 0.5, px0 + 0.3, 4.0, 27.0, 6.6
    ltop = tier(out, "lodge", rect(lx0, lx1, ly0, ly1), 0.0, lz, 0.03, course=3.3, block=6.0, hidden=(1,), plumb=(1,), cheap=(2,), tone=9)
    qx0, _, qy0, qy1 = box_of(ltop)
    pave(out, "lodge_roof", qx0 + 0.2, lx1 - 0.4, qy0 + 0.2, qy1 - 0.2, lz, 7.5, 5.6, 45)
    anchors.append((next_light(), BC.door(out, "sdoor", (-27.2, ly0 - 0.3), 270.0, 0.0, 2.5, 4.9), 0.6))
    number(out, Face((0.0, ly0), 270.0, 0.0, 0.03), 25.3, 2.3, w=1.05, h=1.8)
    hatch(out, "hatch", (-26.0, 9.4), lz + 0.28)
    fan(out, moving, anchors, (-26.0, 20.4), lz + 0.28, 1.9)
    out.append(K.box("gland", -23.5, -22.8, ly0 - 0.7, ly0 + 0.2, 0.3, 1.5, "door_fr"))
    conduit(out, "conduit", [(-23.15, ly0 - 0.6, 0.9), (-23.15, ly0 - 1.0, 0.42), (-23.6, -3.0, 0.42), (-23.6, -7.4, 0.42), (-23.6, -7.4, 2.4), (-22.6, -7.4, 2.4)])
    stores(out, "stores", (-27.8, -1.6), 0.0, -90.0, 2, True)
    # ---- the obelisks at the podium's four corners, lamp posts on its walks
    for i, p in enumerate(OBELISKS):
        obelisk(out, f"obelisk{i}", p, zp + 0.28, 21.0)
    # ---- sand blown against the walls
    zw = zp + 0.28
    for i, (x, y, z, r, h, a) in enumerate(((px0 - 0.1, -9.4, 0.0, 3.0, 1.0, 90.0), (px0 - 0.1, 34.0, 0.0, 3.4, 1.1, 90.0), (lx0 + 3.4, ly1 + 0.1, 0.0, 3.0, 0.9, 0.0),
                                              (AX - bh - 0.1, 30.5, zw, 2.6, 0.8, 90.0), (AX + bh + 0.1, 15.0, zw, 2.4, 0.8, 90.0), (AX + 9.0, by1 + 0.1, zw, 3.2, 0.8, 0.0),
                                              (AX - ch - 0.1, 23.0, zb + 0.28, 2.4, 0.8, 90.0), (AX + ch + 0.1, 31.0, zb + 0.28, 2.2, 0.7, 90.0),
                                              (AX - 14.0, pyb + 0.2, zb + 0.28, 2.4, 0.7, 0.0))):
        drift(out, f"drift{i}", (x, y, z), r, h, 0.5, a)
    main.extend(out)


# ------------------------------------------------------------------------------------------------
# The crown over the gate: a pedestal on the bridge between the pylons; on it the lion - or the skull in its sunburst

CROWN = dict(step=2.2, x=9.9, y0=-5.8, y1=17.3, top=36.5)                 # the statue's pedestal
LION = dict(s=0.92, o=(AX, 4.35), tris=24000)
DISC = dict(z=PYLON["top"] + 0.5, beams=(-2.2, 5.6))                       # the skull's sun disc: on the pylons' heads' level; the two beams under it (y)
# the skull looks to the SIDE, as the other houses' emblems do (the Harkonnen ram's head is yawed 39 deg east of the
# gate's axis: reimagined_harkonnen_ram.YAW) - so the player sees it in three-quarter profile: its flank, the jaws
# and the fangs from the side, one eye. yaw east of south, pitch = the snout raised, roll = its right side (the
# player's) lifted; the jaw lies level at gape = pitch.
SKULL_AT = dict(s=1.0, yaw=39.0, pitch=24.0, roll=12.0, gape=24.0, chin=PLAN[2] + 1.0, tris=18000)
SUN = dict(c=(AX, 3.4), enamel=8.4, plate=11.5, rim=13.2, long=18.2, short=15.8, n=28)   # the sun disc under it: radii (px) about c


def inside_box(fld, pts):
    """The points that lie inside a field's box (outside it the field's samples say nothing)."""
    lo = [float(v) for v in fld.lo]
    hi = [lo[i] + fld.h * (fld.d.shape[i] - 1) for i in range(3)]
    return [p for p in pts if all(lo[i] <= p[i] <= hi[i] for i in range(3))]


def pedestal(out, anchors):
    """The crown's pedestal: a dark step between the pylons with a gold line, a block with a gold cornice, the
    house's colour in an enamel field on its face (where it is high enough); a small gilded fire bowl in either
    front corner, between the block and the pylon (fx_brazier_2 / fx_brazier_3): their light is on the crown at
    night. -> its top."""
    C = CROWN
    z0 = GATE["lintel"]
    zs, z1 = z0 + C["step"], C["top"]
    hb = GATE["half"] - 0.15
    x0, x1 = AX - C["x"], AX + C["x"]
    out.append(K.box("ped_step", AX - hb, AX + hb, GATE["front"] - 0.7, GATE["back"], z0, zs, "em_basalt_dk", 0.08))
    out.append(K.box("ped_step_line", AX - hb - 0.05, AX + hb + 0.05, GATE["front"] - 0.86, GATE["front"] - 0.4, zs - 0.8, zs - 0.42, "em_trim"))
    out.append(K.box("ped_block", x0, x1, C["y0"], C["y1"], zs, z1 - 0.9, "em_basalt_b", 0.06))
    out.append(K.box("ped_cornice", x0 - 0.5, x1 + 0.5, C["y0"] - 0.5, C["y1"] + 0.5, z1 - 0.9, z1 - 0.3, "em_trim", 0.05))
    out.append(K.box("ped_cap", x0 - 0.25, x1 + 0.25, C["y0"] - 0.25, C["y1"] + 0.25, z1 - 0.3, z1, "em_basalt_dk"))
    if z1 - zs > 2.8:
        house_panel(out, "ped_field", Face((AX, C["y0"]), 270.0, zs, 0.0), -6.2, 6.2, zs + 0.55, z1 - 1.5, 0.86)
    for i, sx in enumerate((-1, 1)):
        brazier(out, anchors, f"crown_brazier{i}", (AX + sx * (hb - 0.55), GATE["front"] + 0.4), zs, f"fx_brazier_{2 + i}", 0.42)
    return z1


def hero_statue(main, moving, anchors):
    out = []
    zb = pedestal(out, anchors)
    s = LION["s"]
    fr = SD.Frame((LION["o"][0], LION["o"][1], zb), (0.0, -1.0, 0.0), (0.0, 0.0, 1.0))
    sc = EL.statue(fr, s=s, voxel=VOXEL, chipped=DAMAGED)
    F, mk = sc["fields"]["gold"], sc["marks"]
    HERO.update(fields=sc["fields"], marks=mk)
    B = sc["kits"]["body"]
    v, q = SD.surface_nets(F)
    out.append(SD.mesh_object("lion", v, q, "em_gold", target=LION["tris"]))
    for (name, pts, radii, role) in sc["teeth"]:
        fang = role == "fang"
        out.append(tooth_obj(f"lion_{name}", pts, radii, "em_trim" if role == "claw" else "em_gold", 8 if fang else 6, 3 if fang else 0))
    up = Vector(mk["head_up"])
    for i, tag in enumerate(("l", "r")):
        eye(out, moving, f"eye_{i}", mk[f"eye_{tag}"], mk[f"eye_axis_{tag}"], up, 1.0 * s, 0.55 * s)
    anchors.append(("fx_roar_0", tuple(mk["mouth"]), 1.0))
    HERO["roar"] = tuple(mk["roar"])
    if DAMAGED:                                            # a burn on its left shoulder
        SCORCH_HERO.append((*B.P(3.4, 5.6, 20.5), 7.0 * s))
    # house-colour bands round the forelegs, gold-edged
    fwd, upv, left = Vector(B.V(1, 0, 0)), Vector(B.V(0, 0, 1)), Vector(B.V(0, 1, 0))
    for sg, tag in ((1, "l"), (-1, "r")):
        c = Vector(B.P(5.1, sg * 4.34, 9.4))
        rays = []
        for a in range(-170, 171, 20):
            d = fwd * math.cos(math.radians(a)) + left * math.sin(math.radians(a))
            rays.append((tuple(c + d * (3.9 * s)), tuple(-d)))
        band_on(out, f"armlet_{tag}", F, rays, upv, 2.2 * s, "HOUSE", shade=0.42 if DAMAGED else 0.9)
        for e, dz in enumerate((-1.25 * s, 1.25 * s)):
            band_on(out, f"armlet_{tag}_e{e}", F, [(tuple(Vector(o_) + upv * dz), d) for (o_, d) in rays], upv, 0.4, "em_trim", hi=0.5)
    main.extend(out)
    b = F.volume_bounds()
    log(f"lion: {mk['locks']:.0f} locks in its mane; x {b[0][0]:.1f}..{b[0][1]:.1f}, y {b[1][0]:.1f}..{b[1][1]:.1f}, z {b[2][0]:.1f}..{b[2][1]:.1f}; its mouth at "
        f"({mk['mouth'][0]:.1f}, {mk['mouth'][1]:.1f}, {mk['mouth'][2]:.1f}), the roar goes ({mk['roar'][0]:.2f}, {mk['roar'][1]:.2f}, {mk['roar'][2]:.2f})")


def mount(out):
    """The skull's variant: what carries its sun disc over the gate - the dark step on the gate's bridge (the
    statue's pedestal's), and between the pylons' heads two gilded beams with a brace under either end. (Round 2
    had a whole attic storey there: it made a box of the gate.) -> the beams' top: the level of the pylons' heads."""
    z0 = GATE["lintel"]
    zs, z1 = z0 + CROWN["step"], DISC["z"]
    hb = GATE["half"] - 0.15
    out.append(K.box("ped_step", AX - hb, AX + hb, GATE["front"] - 0.7, GATE["back"], z0, zs, "em_basalt_dk", 0.08))
    out.append(K.box("ped_step_line", AX - hb - 0.05, AX + hb + 0.05, GATE["front"] - 0.86, GATE["front"] - 0.4, zs - 0.8, zs - 0.42, "em_trim"))
    for k, y in enumerate(DISC["beams"]):
        out.append(K.box(f"sun_beam{k}", AX - hb - 0.9, AX + hb + 0.9, y - 0.8, y + 0.8, z1 - 1.3, z1, "em_trim", 0.06))
        for sx in (-1, 1):
            out.append(beam(f"sun_brace{k}{sx}", (AX + sx * (hb + 0.2), y, z1 - 6.8), (AX + sx * (hb - 5.6), y, z1 - 1.2), 0.9, 0.8, "em_gold_dk"))
            out.append(K.box(f"sun_shoe{k}{sx}", AX + sx * hb - 0.5, AX + sx * hb + 0.5, y - 0.75, y + 0.75, z1 - 8.2, z1 - 6.2, "em_gold_dk", 0.06))
    return z1


def sun_disc(out, anchors, z):
    """The skull's gilded SUNBURST: a great rayed disc lying on the pylons' heads and the two beams between them - a gold plate with
    a ring of the house's enamel, a raised rim, 28 rays round it (a long one, a short one) -, the skull on it. Two
    small fire bowls stand on it either side of the skull (fx_brazier_2 / fx_brazier_3): their light is on the
    skull at night. -> the plate's top."""
    S = SUN
    c = S["c"]
    zt = z + 0.7
    out.append(K.cyl("sun_plate", c, S["rim"] - 0.2, z, zt, "em_gold_dk", 40))
    out.append(K.house(K.lathe_loop("sun_enamel", c, [(S["enamel"], zt - 0.1), (S["plate"] - 0.3, zt - 0.1), (S["plate"] - 0.3, zt + 0.12), (S["enamel"], zt + 0.12)], "HOUSE", 40),
                       0.42 if DAMAGED else 0.86))
    out.append(K.lathe_loop("sun_bead", c, [(S["enamel"] - 0.5, zt - 0.1), (S["enamel"], zt - 0.1), (S["enamel"], zt + 0.3), (S["enamel"] - 0.5, zt + 0.3)], "em_trim", 40))
    out.append(K.lathe_loop("sun_rim", c, [(S["plate"] - 0.3, z + 0.3), (S["rim"], z + 0.3), (S["rim"], zt + 0.5), (S["plate"] - 0.3, zt + 0.5)], "em_trim", 40))
    n = S["n"]
    w = S["rim"] * math.tan(math.pi / n) * 0.94
    bm = bmesh.new()
    for k in range(n):
        a = 2.0 * math.pi * (k + 0.5) / n
        d, t = Vector((math.cos(a), math.sin(a), 0.0)), Vector((-math.sin(a), math.cos(a), 0.0))
        o3 = Vector((c[0], c[1], 0.0))
        base, tip = o3 + d * (S["rim"] - 0.35), o3 + d * (S["long"] if k % 2 == 0 else S["short"])
        rings_solid(bm, [[tuple(base + t * (sx * w) + Vector((0.0, 0.0, zz))) for sx, zz in ((-1, z + 0.15), (1, z + 0.15), (1, zt + 0.25), (-1, zt + 0.25))],
                         [tuple(tip + t * (sx * w * 0.08) + Vector((0.0, 0.0, zz))) for sx, zz in ((-1, z + 0.32), (1, z + 0.32), (1, z + 0.56), (-1, z + 0.56))]])
    out.append(new_obj("sun_rays", bm, "em_trim"))
    return zt


def roof_under(x, y):
    """The roof a prop stands on at (x, y): the sun disc's plate, a terrace."""
    if SKULL and math.hypot(x - SUN["c"][0], y - SUN["c"][1]) < SUN["rim"] - 0.6:
        return DISC["z"] + 0.7
    for (half, y0, y1, _, z1) in (TIERS["d"], TIERS["c"], TIERS["b"]):
        if abs(x - AX) < half - 0.8 and y0 + 0.8 < y < y1 - 0.8:
            return z1 + 0.28
    return PODIUM["z"] + 0.28


def hero_skull(main, moving, anchors):
    A = SKULL_AT
    s = A["s"]
    out = []
    zp = sun_disc(out, anchors, mount(out))
    yw, p_, r_ = math.radians(A["yaw"]), math.radians(A["pitch"]), math.radians(A["roll"])
    fwd = (math.sin(yw) * math.cos(p_), -math.cos(yw) * math.cos(p_), math.sin(p_))
    up = (math.cos(yw) * math.sin(r_), math.sin(yw) * math.sin(r_), math.cos(r_))      # (leaning to its left: its right side lifted)
    sc = EL.skull(SD.Frame((AX, 9.0, zp + 16.5 * s), fwd, up), s=s, voxel=VOXEL, gape=A["gape"], broken=("fang_ur",) if DAMAGED else ())
    F = sc["fields"]["bone"]
    b = F.volume_bounds()
    # its plan's middle on the gate's axis, its chin - and the lower canines before it, in their ferrules - out
    # over the gate inside the plan, its jaw ON the sun disc
    y_min = min([b[1][0]] + [float(q[1]) - float(r) - 0.6 for (_, pts, radii, _) in sc["teeth"] for q, r in zip(pts, radii)])
    EL.shift(sc, (AX - (b[0][0] + b[0][1]) / 2, A["chin"] - y_min, zp + 0.15 - b[2][0]))
    mk = sc["marks"]
    HERO.update(fields=sc["fields"], marks=mk)
    C, J, j = sc["kits"]["cranium"], sc["kits"]["jaw"], sc["kits"]["j"]
    if DAMAGED:                                            # a burn on the forehead, over the eye the player sees
        SCORCH_HERO.append((*C.P(2.5, -3.2, 5.4), 6.2 * s))
    v, q = SD.surface_nets(F)
    out.append(SD.mesh_object("skull", v, q, "em_bone", target=A["tris"]))
    for (name, pts, radii, role) in sc["teeth"]:
        fang = role == "fang"
        out.append(tooth_obj(f"skull_{name}", pts, radii, "em_tooth", 8 if fang else 6, 3 if fang else 0))
        if fang:                                           # a gold ferrule where each fang leaves the bone
            a, d = Vector(pts[0]), (Vector(pts[1]) - Vector(pts[0])).normalized()
            r = radii[0]
            out.append(HS.revolve(f"skull_{name}_ferrule", a + d * (0.95 * s), d, [(r * 0.9, -0.5), (r + 0.42, -0.5), (r + 0.42, 0.55), (r * 0.9, 0.7)], "em_trim", 10))
    f3, l3, u3 = Vector(mk["forward"]), Vector(mk["left"]), Vector(mk["up"])
    cam = Vector((0.0, -1.0, 1.0)).normalized()             # towards the game camera
    seen = []
    for i, tag in enumerate(("l", "r")):                   # the eyes: a red stone on the back wall of each socket, turned
        ax = Vector(mk[f"eye_axis_{tag}"])                 # half way to the game camera
        c = Vector(mk[f"eye_{tag}"])
        w = F.ray(tuple(c + ax * 2.5), tuple(-ax), 8.0)
        c = (Vector(w) if w is not None else c) + ax * 0.3
        ax = (ax + cam * 0.8).normalized()
        for step in range(9):                              # (out of the wall a little, if the socket's rim hides it)
            if F.ray(tuple(c + cam * 1.3), tuple(cam), 30.0) is None:
                break
            c = c + ax * (0.36 * s)
        seen.append(F.ray(tuple(c + cam * 1.3), tuple(cam), 30.0) is None)
        eye(out, moving, f"eye_{i}", c, ax, u3, 1.4 * s, 0.8 * s)
    anchors.append(("fx_roar_0", tuple(mk["mouth"]), 1.0))
    HERO["roar"] = tuple(mk["roar"])
    # ---- the two small fire bowls on the disc, either side of the skull: where the bone leaves them room
    for i, sx in enumerate((-1, 1)):
        x, y = AX + sx * 10.6, SUN["c"][1] - 2.0
        for _ in range(8):
            pts = inside_box(F, [(x + dx, y + dy, zp + dz) for dx in (-1.3, 0.0, 1.3) for dy in (-1.3, 0.0, 1.3) for dz in (1.0, 3.0, 6.0)])
            if not pts or float(min(F.sample(pts))) > 1.2:
                break
            y -= 1.0
        brazier(out, anchors, f"crown_brazier{i}", (x, y), zp, f"fx_brazier_{2 + i}", 0.42)
    # ---- what holds it: gilded chocks under the jaw where it stands off the disc (the skull leans), two gilded props
    # under the cranium's base, two gilded pikes that prop the jaws
    for i, (x, y) in enumerate(((9.0, 5.4), (9.0, -5.4), (2.5, 6.4), (2.5, -6.4), (-3.0, 6.8), (-3.0, -6.8))):
        w = J.P(*j((x, y, -8.6)))
        z0 = roof_under(w[0], w[1])
        hit = F.ray((w[0], w[1], z0 - 0.05), (0.0, 0.0, 1.0), 14.0)
        if hit is not None and float(hit[2]) - z0 > 0.35 and z0 > DISC["z"]:
            out.append(K.box(f"skull_chock{i}", w[0] - 1.4, w[0] + 1.4, w[1] - 1.0, w[1] + 1.0, z0 - 0.05, float(hit[2]) + 0.45, "em_gold_dk", 0.08, 0.8))

    def prop(name, xy, r, material, cap=None):
        z0 = roof_under(xy[0], xy[1])
        hit = F.ray((xy[0], xy[1], z0), (0.0, 0.0, 1.0), 40.0)
        if hit is None:
            return
        out.append(tube(name, (xy[0], xy[1], z0), (xy[0], xy[1], float(hit[2]) + 0.3), r, material, 8))
        out.append(K.cyl(f"{name}_foot", xy, r * 2.2, z0, z0 + 0.55, "em_gold_dk", 8, r * 1.5))
        if cap:
            out.append(K.cyl(f"{name}_cap", xy, r * 1.7, float(hit[2]) - 1.1, float(hit[2]) - 0.5, cap, 8))
    for i, y in enumerate((4.6, -4.6)):
        w = C.P(-12.5, y, -3.0)
        prop(f"skull_post{i}", (w[0], w[1]), 0.75, "em_bronze", "em_trim")
    mouth = Vector(mk["mouth"])
    for i, sx in enumerate((-1, 1)):                       # the pikes: from the mouth's floor up to the palate
        o_ = mouth + l3 * (sx * 2.7 * s)
        lo_, hi_ = F.ray(tuple(o_), (0.0, 0.0, -1.0), 20.0), F.ray(tuple(o_), (0.0, 0.0, 1.0), 20.0)
        if lo_ is None or hi_ is None:
            continue
        out.append(tube(f"skull_pike{i}", (o_.x, o_.y, float(lo_[2]) - 0.3), (o_.x, o_.y, float(hi_[2]) + 0.3), 0.42, "em_trim", 8))
        for k, zz in enumerate((float(lo_[2]) + 0.2, float(hi_[2]) - 0.6)):
            out.append(K.cyl(f"skull_pike{i}_c{k}", (o_.x, o_.y), 0.8, zz, zz + 0.4, "em_gold_dk", 8))
    # ---- the house's colour: a band over the muzzle, gold-edged, a gold clasp on each end (the damaged model: torn -
    # only its far half is left); a gold boss on the brow
    cb = Vector(C.P(11.4, 0.0, 0.5))
    rays = []
    for a in range(-60, 15 if DAMAGED else 61, 10):
        d = u3 * math.cos(math.radians(a)) + l3 * math.sin(math.radians(a))
        rays.append((tuple(cb + d * 24.0), tuple(-d)))
    got = band_on(out, "strap", F, rays, f3, 2.3 * s, "HOUSE", shade=0.42 if DAMAGED else 0.9)
    for e, dx in enumerate((-1.27 * s, 1.27 * s)):
        band_on(out, f"strap_e{e}", F, [(tuple(Vector(o_) + f3 * dx), d) for (o_, d) in rays], f3, 0.3, "em_trim", hi=0.46)
    for e, (p, n) in enumerate((got[0], got[-1]) if got and not DAMAGED else got[:1]):
        out.append(beam(f"strap_clasp{e}", tuple(p - f3 * (1.42 * s) + n * 0.25), tuple(p + f3 * (1.42 * s) + n * 0.25), 0.9, 0.5, "em_trim"))
    hb = F.ray(tuple(Vector(C.P(1.0, 0.0, 0.0)) + u3 * 16.0), tuple(-u3), 20.0)
    if hb is not None:
        nb = Vector(F.normal(hb))
        out.append(HS.revolve("skull_boss", Vector(hb), nb, [(0.0, -0.3), (2.1 * s, -0.3), (2.1 * s, 0.12), (1.3 * s, 0.5), (0.0, 0.62)], "em_trim", 14, hint=tuple(l3)))
        out.append(HS.revolve("skull_boss_ring", Vector(hb), nb, [(2.1 * s, -0.3), (2.6 * s, -0.3), (2.6 * s, 0.3), (2.1 * s, 0.3)], "em_gold_dk", 14, hint=tuple(l3)))
    main.extend(out)
    b = F.volume_bounds()
    log(f"skull: yawed {A['yaw']:.0f} deg east, the snout raised {A['pitch']:.0f} deg, leaning {A['roll']:.0f} deg; the game camera sees its eyes (left, right): {seen}")
    log(f"skull: {mk['length']:.1f} px long, x {b[0][0]:.1f}..{b[0][1]:.1f}, y {b[1][0]:.1f}..{b[1][1]:.1f}, z {b[2][0]:.1f}..{b[2][1]:.1f}; its chin at "
        f"({mk['chin'][0]:.1f}, {mk['chin'][1]:.1f}, {mk['chin'][2]:.1f}), mouth ({mk['mouth'][0]:.1f}, {mk['mouth'][1]:.1f}, {mk['mouth'][2]:.1f}), "
        f"the roar goes ({mk['roar'][0]:.2f}, {mk['roar'][1]:.2f}, {mk['roar'][2]:.2f})")


# ------------------------------------------------------------------------------------------------
# The damaged variant (--damaged). Everything in model px.

SCORCH = ((AX - 15.8, -5.0, 24.0, 8.0), (AX + 18.5, -10.0, 4.0, 7.0), (AX - 22.5, 22.0, 12.0, 8.0), (AX + 21.5, 2.0, 30.0, 7.0), (AX + 12.5, 28.0, 29.0, 7.0),
          (-26.0, 14.0, 7.0, 6.0), (AX + 2.5, -5.0, 29.0, 5.5), (12.0, -19.0, 0.2, 5.0))       # where it burnt: (x, y, z, radius) - black at the heart, burnt brown round it
SPRUNG = ((AX - 13.0, -5.2, 20.0), (AX - 19.0, -5.2, 30.0), (AX + 17.0, -5.2, 14.0), (AX + 21.6, 2.0, 26.0), (AX - 21.8, 24.0, 14.0), (AX + 21.8, 30.0, 14.0),
          (AX - 26.2, 36.0, 4.0), (AX - 15.7, 26.0, 24.0))               # slabs sprung from their seats: the one nearest to each point
GONE = ((AX - 17.0, -5.2, 27.0), (AX + 14.0, -5.2, 33.0), (AX - 21.8, 31.0, 12.0))           # slabs gone: the dark core shows
# (what broke off the crown lies by it: bone on the sun disc, gold on the pedestal's step)
_BITS = (((-3.6, -3.4, DISC["z"] + 0.7, 0.7, "em_bone"), (9.6, 9.0, DISC["z"] + 0.7, 0.6, "em_tooth")) if SKULL else
         ((-7.4, 2.0, 33.2, 0.7, "em_gold_dk"), (14.4, -1.0, 33.2, 0.6, "em_gold")))
RUBBLE = ((-20.4, 12.0, 8.28, 1.5, "em_basalt_b"), (-19.6, 15.2, 8.28, 1.0, "em_basalt_d"), (-20.8, 27.0, 8.28, 1.2, "em_basalt_a"),
          (27.4, 28.0, 8.28, 1.3, "em_basalt_b"), (26.9, 31.2, 8.28, 0.9, "em_basalt_dk"), (-15.2, 26.0, 19.28, 1.2, "em_basalt_d"),
          (-14.2, 29.6, 19.28, 0.8, "em_basalt_a"), (20.0, -9.3, 5.34, 1.0, "em_basalt_b"), (-16.0, -14.0, 1.34, 0.9, "em_basalt_d")) + _BITS + (
          (1.2, -17.6, 0.25, 0.3, "em_basalt_dk"), (11.6, -20.4, 0.25, 0.3, "em_basalt_b"), (2.6, -24.0, 0.25, 0.3, "em_basalt_d"))


def wreck(main, moving, anchors):
    """The damaged model's stones: the block nearest to each GONE point is taken out (the dark core shows), the one
    nearest to each SPRUNG point is tilted out of its seat; rubble lies where they fell."""
    if not DAMAGED:
        return
    stones_ = [o for o in main if o.get("em_stone")]

    def centre(o):
        return sum((Vector(v.co) for v in o.data.vertices), Vector()) / len(o.data.vertices)
    used = set()
    for k, pts in enumerate((GONE, SPRUNG)):
        for i, p in enumerate(pts):
            o = min((q for q in stones_ if q.name not in used), key=lambda q: (centre(q) - Vector(p)).length)
            used.add(o.name)
            if k == 0:
                stones_.remove(o)
                main.remove(o)
                bpy.data.objects.remove(o, do_unlink=True)
                continue
            c = centre(o)
            n = Vector(max(o.data.polygons, key=lambda f: f.area).normal).normalized()
            vs = [Vector(v.co) for v in o.data.vertices]
            far = max(vs, key=lambda q: ((q - c) - n * (q - c).dot(n)).length)
            e1 = ((far - c) - n * (far - c).dot(n)).normalized()
            axis = (e1 * 0.8 + n.cross(e1) * 0.6).normalized()
            o.data.transform(Matrix.Translation(c + n * (0.35 + 0.1 * (i % 3))) @ Matrix.Rotation(math.radians((7.0, -9.0, 11.0, -6.0)[i % 4]), 4, axis) @ Matrix.Translation(-c))
    rnd = random.Random(1907)
    for i, (x, y, z0, size, material) in enumerate(RUBBLE):
        h = size * rnd.uniform(0.45, 0.8)
        if y < WALK_Y:                                     # on the walkable row: chips, nothing a soldier could stand on
            h = min(h, 0.17)
        yaw = rnd.uniform(0.0, math.pi)
        ca, sa = math.cos(yaw), math.sin(yaw)
        rings = []
        for zz, k in ((0.0, 1.0), (h, rnd.uniform(0.45, 0.8))):
            ring = []
            for (u, v) in ((-1, -1), (1, -1), (1, 1), (-1, 1)):
                du, dv = u * size * 0.5 * k * rnd.uniform(0.7, 1.15), v * size * 0.38 * k * rnd.uniform(0.7, 1.15)
                ring.append((x + du * ca - dv * sa, y + du * sa + dv * ca, z0 + zz * rnd.uniform(0.8, 1.0)))
            rings.append(ring)
        bm = bmesh.new()
        rings_solid(bm, rings)
        main.append(new_obj(f"rubble{i}", bm, material))


# ------------------------------------------------------------------------------------------------
# Checks: the plan is where the cells are, the gate is clear, the soldier's hall is where he appears


def check_plan(main, moving, anchors):
    def world(parts, origin, opt):
        yaw = math.radians((opt or {}).get("yaw", 0.0))
        c, s = math.cos(yaw), math.sin(yaw)
        for o in parts:
            for v in o.data.vertices:
                yield (origin[0] + v.co.x * c - v.co.y * s, origin[1] + v.co.x * s + v.co.y * c, origin[2] + v.co.z)
    pts = [(v.co.x, v.co.y, v.co.z, o.name) for o in main for v in o.data.vertices]
    for mv in moving:
        if mv[3] is None and mv[1] != "glow":              # (a still node built about its own origin: an eye)
            pts.extend((mv[2][0] + v.co.x, mv[2][1] + v.co.y, mv[2][2] + v.co.z, mv[1]) for o in mv[0] for v in o.data.vertices)
        else:
            pts.extend((x, y, z, mv[1]) for (x, y, z) in world(mv[0], mv[2] if mv[1] != "glow" else (0.0, 0.0, 0.0), mv[4] if len(mv) > 4 else None))
    ex = [min(pts, key=lambda p: p[0]), max(pts, key=lambda p: p[0]), min(pts, key=lambda p: p[1]), max(pts, key=lambda p: p[1]), max(pts, key=lambda p: p[2])]
    x0, x1, y0, y1 = ex[0][0], ex[1][0], ex[2][1], ex[3][1]
    stand = [p for p in pts if p[2] > 0.451]
    sx0, sx1, sy0, sy1 = min(p[0] for p in stand), max(p[0] for p in stand), min(p[1] for p in stand), max(p[1] for p in stand)
    log(f"plan x {x0:.2f}..{x1:.2f}, y {y0:.2f}..{y1:.2f} ({', '.join(e[3] for e in ex[:4])}); what stands: x {sx0:.2f}..{sx1:.2f}, y {sy0:.2f}..{sy1:.2f}; "
        f"{ex[4][2]:.1f} px high ({ex[4][3]}); Graphics: 3D shows it where it is (no fit move); a soldier appears at {SPAWN}, "
        f"{SPAWN[1] - GATE['front']:.1f} px behind the gate's face, {GATE['hall_back'] - SPAWN[1]:.1f} px before the hall's back")
    bad = []
    if x0 < CELLS[0] - 0.5 or x1 > CELLS[1] + 0.5 or y0 < CELLS[2] - 0.5 or y1 > CELLS[3] + 0.5:
        bad.append("the plan reaches past its cells (fitToFootprint would move it)")
    flag = lambda p: p[3].startswith("flag_")
    out_ = [p for p in stand if not flag(p) and (p[0] < PLAN[0] - 0.01 or p[0] > PLAN[1] + 0.01 or p[1] < PLAN[2] - 0.01 or p[1] > PLAN[3] + 0.01)]
    if out_:
        bad.append(f"{len(out_)} standing vertices outside the plan {PLAN}, e.g. {[(p[3], round(p[0], 1), round(p[1], 1), round(p[2], 1)) for p in out_[:3]]}")
    walk = [p for p in stand if p[1] < WALK_Y]
    if walk:
        bad.append(f"{len(walk)} vertices stand on the walkable row, e.g. {[(p[3], round(p[0], 1), round(p[1], 1), round(p[2], 2)) for p in walk[:3]]}")
    a = PASSAGE
    way = [p for p in pts if a[0] < p[0] < a[1] and a[2] < p[1] < a[3] and a[4] + 1e-4 < p[2] < a[5]]
    way += [p for p in pts if abs(p[0] - SPAWN[0]) < 6.5 and GATE["path_to"] - 10.0 < p[1] < GATE["hall_back"] - 0.4 and 0.451 < p[2] < 20.0]
    if way:
        bad.append(f"{len(way)} vertices in the soldiers' way, e.g. {[(p[3], round(p[0], 1), round(p[1], 1), round(p[2], 2)) for p in way[:4]]}")
    if not (GATE["front"] + 2.0 < SPAWN[1] < GATE["hall_back"] - 3.0 and abs(SPAWN[0] - AX) + 6.5 < OPEN[-1][0]):
        bad.append("the soldiers' spawn point is not inside the hall")
    for a_ in anchors:
        p = a_[1]
        if not (PLAN[0] <= p[0] <= PLAN[1] and PLAN[2] <= p[1] <= PLAN[3]):
            bad.append(f"the effect point {a_[0]} lies outside the plan")
    if bad:
        raise SystemExit("check_plan: " + "; ".join(bad))


# ------------------------------------------------------------------------------------------------
# This building's own dirt, over building_common's shared layers and under its blown sand


def dust_and_sand(T, name, kind, ctx, cur, rough_s, metal_s, W):
    """A patchy dust FILM that takes colour and gloss, sand LYING on whatever faces up (terraces, ledges, the lion's
    back, the skull's crown), sand BANKED up the lower part of what stands on the ground - its top edge ragged."""
    if name in NO_DUST:
        return cur, rough_s, metal_s
    k = min(1.0, W / 3.0)
    film, lie, bank = (w * k for w in DUSTING.get(kind, DUSTING_OTHER))
    remap, mix, mixf, mul, noise = T.remap, T.mix, T.mixf, T.mul, T.noise
    z, nz = ctx["pos"].outputs["Z"], ctx["nrm"].outputs["Z"]
    f = mul(mul(remap(noise(3.2, 3.0, offset=101.0), 0.30, 0.70, 0.45, 1.0), remap(noise(21.0, 2.0, offset=103.0), 0.30, 0.70, 0.75, 1.0)), film)
    cur = mix(f, cur, T.rgb(VEIL_RGB))
    rough_s = mixf(f, rough_s, 0.92)
    metal_s = mixf(f, metal_s, 0.0)
    if lie:
        # (in drifts, not as an even coat: the wind sweeps the open floor and leaves it against whatever stands on it)
        streak = mul(remap(noise(9.0, 3.0, mapping=(0.28, 1.5, 1.0), offset=105.0), 0.50, 0.66, 0.0, 1.0), remap(noise(2.4, 2.0, offset=106.0), 0.38, 0.62, 0.25, 1.0))
        lee = T.op("MAXIMUM", streak, mul(ctx["near"], 2.4))
        m = mul(mul(remap(nz, 0.86, 0.97, 0.0, 1.0) if kind in ("gold", "trim") else remap(nz, 0.74, 0.94, 0.0, 1.0), lee), lie)
        cur = mix(m, cur, T.rgb(SAND))
        rough_s = mixf(m, rough_s, 0.95)
        metal_s = mixf(m, metal_s, 0.0)
    if bank:
        top = remap(noise(1.9, 2.0, offset=107.0), 0.30, 0.70, 1.2 * PX, 4.2 * PX)      # how high the sand stands here
        mr = T.nodes.new("ShaderNodeMapRange")
        T.links.new(z, mr.inputs["Value"])
        T.links.new(top, mr.inputs["From Min"])
        T.links.new(T.opf("SUBTRACT", top, 2.2 * PX), mr.inputs["From Max"])
        mr.inputs["To Min"].default_value = 0.0
        mr.inputs["To Max"].default_value = 1.0
        b = mul(mul(mr.outputs[0], remap(noise(9.0, 3.0, offset=109.0), 0.25, 0.60, 0.55, 1.0)), bank)
        cur = mix(b, cur, T.rgb(SAND))
        rough_s = mixf(b, rough_s, 0.95)
        metal_s = mixf(b, metal_s, 0.0)
    return cur, rough_s, metal_s


def hollows(T, dist, lo, hi):
    """1 in what lies deep (occlusion within `dist` tiles from hi down to lo), 0 on what stands free."""
    ao = T.nodes.new("ShaderNodeAmbientOcclusion")
    ao.inputs["Distance"].default_value = dist
    ao.samples = 16
    return T.remap(ao.outputs["AO"], hi, lo, 0.0, 1.0)


def edges(T, radius):
    """1 on an edge or along a crest (the bevel node's normal against the face's own), 0 on what is flat."""
    bev = T.nodes.new("ShaderNodeBevel")
    bev.samples = 8
    bev.inputs["Radius"].default_value = radius
    dot = T.nodes.new("ShaderNodeVectorMath")
    dot.operation = "DOT_PRODUCT"
    T.links.new(bev.outputs["Normal"], dot.inputs[0])
    T.links.new(T.geo.outputs["Normal"], dot.inputs[1])
    return T.remap(dot.outputs["Value"], 0.996, 0.90, 0.0, 1.0)


def surface_extra(T, name, kind, ctx, cur, rough_s, metal_s, W):
    k = min(1.0, W / 2.0)
    z, nz = ctx["pos"].outputs["Z"], ctx["nrm"].outputs["Z"]
    remap, mix, mixf, mul, noise = T.remap, T.mix, T.mixf, T.mul, T.noise
    if kind in ("basalt", "pave"):
        # polished marble: clouds of a paler green in it, pale veins that wander (the lines where a noise crosses its
        # middle) - a few strong ones, a web of fine ones -, here and there, not everywhere
        off = 7.0 * (sum(ord(ch) for ch in name) % 5)          # (every tone its own block: the veins break at the joints)
        cloud = mul(remap(noise(2.6, 4.0, offset=61.0 + off), 0.40, 0.66, 0.0, 1.0), 0.22 * k)
        cur = mix(cloud, cur, T.rgb(CLOUD))
        v1 = noise(4.2, 5.0, offset=63.0 + off)
        vein = mul(remap(v1, 0.474, 0.497, 0.0, 1.0), remap(v1, 0.503, 0.526, 1.0, 0.0))
        v2 = noise(10.0, 4.0, mapping=(1.0, 1.0, 0.5), offset=65.0 + off)
        fine = mul(remap(v2, 0.480, 0.497, 0.0, 1.0), remap(v2, 0.503, 0.520, 1.0, 0.0))
        where = remap(noise(1.7, 2.0, offset=67.0 + off), 0.36, 0.62, 0.12, 1.0)
        vv = mul(T.op("MAXIMUM", vein, mul(fine, 0.55)), mul(where, 0.66 * k))
        cur = mix(vv, cur, T.rgb(VEIN))
        rough_s = mixf(mul(vv, 0.6), rough_s, 0.55)
        # the polish: a gloss that comes and goes in broad patches (the wind has dulled what faces it)
        rough_s = T.op("ADD", rough_s, remap(noise(2.2, 3.0, offset=69.0), 0.3, 0.7, -0.07, 0.10))
        # sand-blasted lower walls: the polish gone, paler and greyer, in ragged bands up to ~7 px over the ground
        blast = mul(remap(z, 6.0 * PX, 1.0 * PX, 0.0, 1.0), remap(noise(13.0, 3.0, offset=77.0), 0.34, 0.68, 0.0, 1.0))
        b = mul(mul(blast, ctx["upright"]), (0.22 if kind == "basalt" else 0.0) * k)
        cur = mix(b, cur, T.rgb((0.300, 0.290, 0.250)))
        rough_s = mixf(b, rough_s, 0.9)
        # run-off: narrow pale streaks down the walls - dried dust washed off the ledges
        st = remap(noise(34.0, 2.0, mapping=(1.0, 1.0, 0.045), offset=91.0), 0.58, 0.68, 0.0, 1.0)
        st = mul(mul(st, ctx["upright"]), remap(noise(5.0, 2.0, offset=93.0), 0.35, 0.65, 0.2, 1.0))
        st = mul(mul(st, remap(ctx["part_h"], 0.15, 0.95, 0.35, 1.0)), 0.25 * k)
        cur = mix(st, cur, T.rgb(RUNOFF))
        rough_s = mixf(st, rough_s, 0.85)
    elif kind in ("gold", "trim"):
        sculpt = name == "em_gold"
        # aged gold: nearly black in its hollows and on what faces down, brown round them and in cloudy patches,
        # worn bright along every crest and edge - it is the contrast that makes it metal at the game's size
        deep = hollows(T, 0.11 if sculpt else 0.085, 0.60, 0.95)
        under = remap(nz, 0.15, -0.6, 0.0, 1.0)
        pat = mul(T.op("MAXIMUM", deep, mul(under, 0.75)), remap(noise(11.0, 3.0, offset=81.0), 0.25, 0.70, 0.6, 1.0))
        soft = hollows(T, 0.21 if sculpt else 0.15, 0.58, 0.97)
        tar = mul(T.op("MAXIMUM", mul(soft, 0.95), remap(noise(5.5, 4.0, offset=85.0), 0.42, 0.68, 0.0, 0.5)), (0.50 if sculpt else 0.36) * k)
        cur = mix(tar, cur, T.rgb(TARNISH))
        rough_s = mixf(tar, rough_s, 0.52)
        cur = mix(mul(pat, (0.86 if sculpt else 0.84) * k), cur, T.rgb(PATINA))
        rough_s = mixf(mul(pat, 0.9), rough_s, 0.66)
        metal_s = mixf(mul(pat, 0.9), metal_s, 0.6)
        crest = mul(mul(edges(T, 0.030 if sculpt else 0.014), remap(deep, 0.30, 0.0, 0.0, 1.0)), remap(noise(15.0, 3.0, offset=87.0), 0.25, 0.7, 0.5, 1.0))
        cur = mix(mul(crest, 0.90 * k), cur, T.rgb(WORN))
        rough_s = mixf(mul(crest, 0.9), rough_s, 0.16)
        metal_s = mixf(crest, metal_s, 1.0)
        # cast and chased, not mirror-polished: fine streaks in the gloss, on the statue in the colour too
        rough_s = T.op("ADD", rough_s, remap(noise(60.0, 2.0, mapping=(1.0, 1.0, 0.08), offset=83.0), 0.3, 0.7, -0.08, 0.10))
        if sculpt:
            ch = mul(remap(noise(44.0, 3.0, mapping=(1.0, 1.0, 0.12), offset=89.0), 0.34, 0.66, 0.0, 1.0), 0.20 * k)
            cur = mix(ch, cur, T.rgb(tuple(0.6 * c + 0.4 * t for c, t in zip(V3.COL[name], TARNISH))))
    elif kind == "bone":
        # old bone: brown in its hollows and its seams, bleached pale where the sun and the sand reach it, fine
        # cracks, pores
        deep = hollows(T, 0.22, 0.42, 0.88)
        st = mul(mul(T.op("MAXIMUM", ctx["near"], deep), remap(noise(8.0, 3.0, offset=121.0), 0.25, 0.70, 0.55, 1.0)), 0.86 * k)
        cur = mix(st, cur, T.rgb(BONE_STAIN))
        rough_s = mixf(st, rough_s, 0.85)
        sun = mul(mul(remap(nz, 0.2, 0.85, 0.0, 1.0), remap(deep, 0.3, 0.0, 0.0, 1.0)), 0.45 * k)
        cur = mix(sun, cur, T.rgb(BONE_SUN))
        blot = mul(remap(noise(4.2, 4.0, offset=123.0), 0.40, 0.62, 0.0, 1.0), 0.42 * k)
        cur = mix(blot, cur, T.rgb(tuple(0.6 * c + 0.4 * b for c, b in zip(V3.COL[name], BONE_STAIN))))
        if name == "em_bone":
            vor = T.nodes.new("ShaderNodeTexVoronoi")
            vor.feature = "DISTANCE_TO_EDGE"
            vor.inputs["Scale"].default_value = 3.4
            T.links.new(T.geo.outputs["Position"], vor.inputs["Vector"])
            crack = mul(remap(vor.outputs["Distance"], 0.006, 0.022, 1.0, 0.0), remap(noise(2.6, 2.0, offset=125.0), 0.46, 0.62, 0.0, 1.0))
            cur = mix(mul(crack, 0.90 * k), cur, T.rgb((0.170, 0.120, 0.075)))
            pore = mul(remap(noise(95.0, 2.0, offset=127.0), 0.62, 0.72, 0.0, 1.0), 0.35 * k)
            cur = mix(pore, cur, T.rgb(BONE_STAIN))
    cur, rough_s, metal_s = dust_and_sand(T, name, kind, ctx, cur, rough_s, metal_s, W)
    if DAMAGED:
        cur, rough_s, metal_s = damage(T, name, kind, ctx, cur, rough_s, metal_s)
    return cur, rough_s, metal_s


def damage(T, name, kind, ctx, cur, rough_s, metal_s):
    """The damaged model's burns, over the dust (they are fresh): round every SCORCH point a ragged patch - burnt
    brown at its rim, soot black at its heart, matt; cracks through the stone and the bone where it burnt; the
    statue's gold chipped to its dark core there."""
    opf, remap, mix, mixf, mul, noise = T.opf, T.remap, T.mix, T.mixf, T.mul, T.noise
    px = [opf("DIVIDE", ctx["pos"].outputs[a], PX) for a in "XYZ"]
    rag = remap(noise(8.0, 4.0, offset=131.0), 0.25, 0.75, -0.5, 0.5)
    rim = heart = None
    for (x, y, z, r) in tuple(SCORCH) + tuple(SCORCH_HERO):
        d2 = None
        for q, c in zip(px, (x, y, z)):
            dq = opf("SUBTRACT", q, c)
            d2 = opf("MULTIPLY", dq, dq) if d2 is None else opf("ADD", d2, opf("MULTIPLY", dq, dq))
        d = opf("ADD", opf("SQRT", d2), opf("MULTIPLY", rag, r * 0.55))          # (the edge wanders by a quarter of the radius)
        a, b = remap(d, r, 0.45 * r, 0.0, 1.0), remap(d, 0.62 * r, 0.22 * r, 0.0, 1.0)
        rim = a if rim is None else T.op("MAXIMUM", rim, a)
        heart = b if heart is None else T.op("MAXIMUM", heart, b)
    if kind in ("gold", "trim"):                               # chipped: flakes of the gold gone, the dark core under it
        chip = mul(remap(noise(26.0, 4.0, offset=135.0), 0.50, 0.56, 0.0, 1.0), remap(rim, 0.05, 0.5, 0.0, 1.0))
        cur = mix(mul(chip, 0.95), cur, T.rgb((0.150, 0.105, 0.070)))
        rough_s = mixf(chip, rough_s, 0.8)
        metal_s = mixf(chip, metal_s, 0.3)
    if kind == "basalt":                                       # (black on black shows nothing: pale ash lies round the burn's heart)
        ash = mul(mul(remap(rim, 0.0, 0.45, 0.0, 1.0), remap(heart, 0.15, 0.75, 1.0, 0.0)), remap(noise(18.0, 3.0, offset=137.0), 0.30, 0.66, 0.25, 1.0))
        cur = mix(mul(ash, 0.62), cur, T.rgb(ASH))
    else:
        cur = mix(mul(rim, 0.90 if kind != "gold" else 0.55), cur, T.rgb(BURNT))
    cur = mix(mul(heart, 0.94 if kind != "gold" else 0.7), cur, T.rgb(SOOT_RGB))
    rough_s = mixf(mul(rim, 0.9), rough_s, 0.95)
    metal_s = mixf(mul(rim, 0.8 if kind != "gold" else 0.4), metal_s, 0.05)
    if kind in ("basalt", "bone"):                             # cracked through where it burnt
        vor = T.nodes.new("ShaderNodeTexVoronoi")
        vor.feature = "DISTANCE_TO_EDGE"
        vor.inputs["Scale"].default_value = 6.5 if kind == "basalt" else 5.0
        T.links.new(T.geo.outputs["Position"], vor.inputs["Vector"])
        crack = mul(remap(vor.outputs["Distance"], 0.012, 0.05, 1.0, 0.0), remap(rim, 0.05, 0.45, 0.0, 1.0))
        cur = mix(crack, cur, T.rgb(BREAK if kind == "basalt" else (0.060, 0.045, 0.035)))
    return cur, rough_s, metal_s


# ------------------------------------------------------------------------------------------------

if not hasattr(BC, "_em_mat0"):      # (several runs in one Blender - blender_batch.py: wrap the originals once)
    BC._em_mat0, BC._em_build0 = BC.RF.mat, BC.build
_RF_MAT = BC._em_mat0


def _mat(name):
    """Without an atlas (--no-bake, --preview) the glass carries its emission in the material itself."""
    m = _RF_MAT(name)
    e = V2.EMIT.get(name)
    if PLAIN and e:
        b = m.node_tree.nodes.get("Principled BSDF")
        k = max(e)
        b.inputs["Emission Color"].default_value = (e[0] / k, e[1] / k, e[2] / k, 1.0)
        b.inputs["Emission Strength"].default_value = k
    return m


BC.RF.mat = _mat
SCULPT_MATS = ("em_gold", "em_bone")


def _uv_unwrap(objs, margin=0.003):
    """combat_tank_v3.uv_unwrap, with a second pass for the sculpts: smart projection at 60 deg cuts a mane of crisp
    locks into hundreds of islands smaller than a texel (specks in the bake); at 86 deg it is a handful of large
    ones."""
    bpy.ops.object.select_all(action="DESELECT")
    for o in objs:
        o.select_set(True)
    bpy.context.view_layer.objects.active = objs[0]
    bpy.ops.object.mode_set(mode="EDIT")
    bpy.ops.mesh.select_all(action="SELECT")
    bpy.ops.uv.smart_project(angle_limit=math.radians(60), island_margin=margin, scale_to_bounds=False)
    bpy.ops.mesh.select_mode(type="FACE")
    bpy.ops.mesh.select_all(action="DESELECT")
    bpy.ops.object.mode_set(mode="OBJECT")
    n = 0
    for o in objs:
        me = o.data
        idx = {i for i, m in enumerate(me.materials) if m is not None and m.name.split(".")[0] in SCULPT_MATS}
        for p in me.polygons:
            p.select = p.material_index in idx
            n += p.select
    if n:
        bpy.ops.object.mode_set(mode="EDIT")
        bpy.ops.uv.smart_project(angle_limit=math.radians(86), island_margin=margin, scale_to_bounds=False)
        bpy.ops.object.mode_set(mode="OBJECT")
    for o in objs:
        me = o.data
        uv = me.uv_layers.active.data
        for poly in me.polygons:
            k = V3.UV_SCALE.get(me.materials[poly.material_index].name, 1.0)
            if k != 1.0:
                for li in poly.loop_indices:
                    uv[li].uv = uv[li].uv * k
    bpy.ops.object.mode_set(mode="EDIT")
    bpy.ops.mesh.select_all(action="SELECT")
    bpy.ops.uv.pack_islands(margin=margin, rotate=True, scale=True)
    bpy.ops.object.mode_set(mode="OBJECT")
    log(f"  unwrap: {n} sculpt faces in their own projection")


V3.uv_unwrap = _uv_unwrap
_BC_BUILD = BC._em_build0


def _build(tris=False):
    """building_common.build, then the roar's effect point is turned: its local +Y in the glb (Blender's local +Z)
    looks out of the lion's mouth - the direction convention of the Harkonnen barracks' effect points."""
    root, nodes, anchors = _BC_BUILD(tris)
    e = bpy.data.objects.get("fx_roar_0")
    if e is not None and HERO.get("roar"):
        q = Vector((0.0, 0.0, 1.0)).rotation_difference(Vector(HERO["roar"]).normalized())
        loc, _, sca = e.matrix_world.decompose()
        e.matrix_world = Matrix.LocRotScale(loc, q, sca)
        bpy.context.view_layer.update()
        d = HERO["roar"]
        log(f"  fx_roar_0 looks ({d[0]:.3f}, {d[1]:.3f}, {d[2]:.3f}) in model px axes (x east, y north, z up) = glb ({d[0]:.3f}, {d[2]:.3f}, {-d[1]:.3f})")
    return root, nodes, anchors


BC.build = _build

PREVIEW_VIEWS = ((-70, 28, 4.2, (0.1, 0.5, 0.6)), (-120, 26, 4.4, (-0.1, 0.6, 0.6)), (-90, 85, 4.6, (0.0, 0.7, 0.3)),
                 (40, 28, 4.4, (0.2, 0.9, 0.6)), (150, 28, 4.4, (-0.1, 0.9, 0.6)))
REVIEW = dict(dist=7.6, target=(0.0, 0.5, 0.9),
              closeups=[("closeup_front", -75, 26, 4.2, 70, (0.1, 0.3, 0.55)), ("closeup_game", -90, 45, 5.6, 60, (0.0, 0.5, 0.5))])

PARTS = [("gate", portal), ("hall", hall), ("crown", hero_skull if SKULL else hero_statue)]


BC.setup(KEY, PARTS + [("flags", flags), ("damage", wreck), ("checks", check_plan)],
         col=COL, spec=SPEC, emit=EMIT, uv_scale=UV_SCALE, kind=KIND, wear=WEAR, grime_w=GRIME_W,
         NODES=NODES, ANCHOR_DOC=ANCHOR_DOC, SHELL_MATS=(), SHELL_STREAKS=None, FLUE_TOP=None, POLISH=("steel", "gold", "trim"),
         STAIN=STAIN, RUNOFF=RUNOFF, LOW=LOW, DUST=DUST, SAND=SAND, CAVITY=CAVITY, GRIME=GRIME, SURFACE_EXTRA=surface_extra,
         DETAIL=DETAIL, REVIEW=REVIEW, PREVIEW_VIEWS=PREVIEW_VIEWS, PREVIEW_DIST=6.8)
BC.WEATHERING, BC.MOTTLE = 3.0, 3.0                 # the Ordos barracks v3's level: a desert building


def run_damaged():
    """--damaged: the variant is built into a folder of its own inside --out and then put beside the intact model as
    KEY_damaged.glb / KEY_damaged_lod1.glb (stats/KEY_damaged.json) - so its root node keeps the model's name, as
    every other node keeps its own."""
    import shutil
    out = None
    if "--out" in sys.argv:
        i = sys.argv.index("--out") + 1
        out = sys.argv[i]
        sys.argv[i] = os.path.join(out, "_damaged")
    BC.main()
    if out:
        tmp = os.path.join(out, "_damaged")
        for sub_, a, b in (("models/building", KEY + ".glb", KEY + "_damaged.glb"), ("models/building", KEY + "_lod1.glb", KEY + "_damaged_lod1.glb"),
                           ("stats", KEY + ".json", KEY + "_damaged.json")):
            src = os.path.join(tmp, sub_, a)
            if os.path.exists(src):
                os.makedirs(os.path.join(out, sub_), exist_ok=True)
                shutil.move(src, os.path.join(out, sub_, b))
        shutil.rmtree(tmp, ignore_errors=True)
        log(f"the damaged variant: {os.path.join(out, 'models', 'building', KEY + '_damaged.glb')}")


if __name__ == "__main__":
    log(f"variant {VARIANT}" + (", damaged" if DAMAGED else ""))
    if DAMAGED:
        run_damaged()
    else:
        BC.main()
