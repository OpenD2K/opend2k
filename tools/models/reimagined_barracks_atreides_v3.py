"""Reimagined Atreides barracks, redesign v3 - "the eagle hall": a new design scripted from scratch on the wind trap
recipe (docs/3d-models.md "Wind trap redesigns"; the Ordos barracks v3 is its sister: reimagined_barracks_ordos_v3.py).
Concept and layout are the owner's own model (a raptor with spread wings crowning a round infantry hall, three covered
entrances, a tower behind, a ventilation fan, work lamps): his hall's place and the three gates' headings, the tower's
place at the hall's back and - since round 3 - his eagle itself are kept; the hall's proportions are compared loosely,
no silhouette is matched. The hall is rebuilt in our materials:

  * the HALL: a rotunda of smooth ivory enamel PLATES with real joints on a dark core between carved-stone pilasters
    - a base course, a bronze string course, a frieze of small lit windows, a stone cornice with a bronze gutter -
    under a shallow ribbed DOME of ivory plates in three rings (the innermost ring is the house's colour: the crown
    the eagle stands over), bolted rib flanges with a bronze wire; on the dome's crown a stone drum with a
    house-colour band and the bronze PERCH RING the eagle grips;
  * three GATES (barrel-vaulted porches with bronze sheet roofs, bronze hoops and a house-colour band down each
    flank, an ivory archivolt, a bronze keystone that holds a lamp): the south one is the soldiers' - open, 19.8 px
    clear under its crown, a lit hall behind it inside the drum -, the south-east and the east one are closed by
    bronze leaves on a raised floor with a step;
  * the FAN is built into the hall: a round cowl let into the dome's south-west haunch, tilted at the game camera,
    six blades with marked tips behind a guard (node fan_0, its origin on the shaft);
  * the COMMS TOWER at the hall's back (where the owner's stood with its blue ball): a slim stone shaft with lit
    slits, a gallery, and a ribbed cap - eight house-colour gores between bronze ribs - that carries the red beacon
    and a whip aerial;
  * human-scale fittings on the flank the camera sees: a service door with a step, a lamp and the unit number, a
    ladder up the wall and over the cornice to a roof hatch, louvred vents, a conduit with clamps and a junction box,
    hazard edges on every threshold, lamp posts;
  * two small house-colour FLAGS at the soldiers' gate (chains of strips: nodes flag_K_N, waved by the engine);
  * the EAGLE (atreides_eagle.py; round 3, the owner: "I still love my eagle more, can we just improve his wings and
    put it on our building?"): the owner's own white eagle - its shapes, proportions and pose are his concept
    generator's numbers (white body, head and wing tops, brown flight feathers, wings mantling round the hall, the
    hooked golden beak) - with what he asked to be improved: the wings' feathers are real ones (atreides_hawk.feather:
    tapered, cambered, curved, shingled - 17 long brown flight feathers a wing where his 12 planks hung, 21 brown
    coverts, a row of white coverts and white scales over the arm), the white is smooth plumage, as dusty as the hall;
    the eyes are cut amber stones in his sockets (nodes eye_0 / eye_1); it stands his way on our crown, its toes
    wrapped over the perch ring, and a feather that would hang into the dome, the cowl or the tower lies on the roof
    instead. (Rounds 1 and 2 had a bronze hawk of ours here.)

Game constraints (tools/models/barracks_door.py, docs/3d-models.md "Barracks doors"): a trained soldier appears at px
(7, 2) from the footprint's centre and walks straight south. The plan lies inside the 2 x 3 cells (x -32..32,
y -48..48), so Graphics: 3D shows the model where it is authored (no fit move): the soldier appears inside the drum,
5.5 px behind the wall's face, in the hall behind the south gate, and walks out through the porch (10 px wide,
19.8 px clear; a soldier stands about 22 px tall: the vault hides his head while he is inside). The walkable front
row (y < -16) holds only the paved path, 0.25 px thin. check_plan() stops the build otherwise.

    blender -b --factory-startup --python tools/models/reimagined_barracks_atreides_v3.py -- --out DIR [--work DIR]
        [--no-bake] [--bake-size 2048] [--lod 0.36] [--weathering 2.0] [--mottle 1.0] [--preview DIR]
        [--turntable DIR --samples 24] [--tris] [--damaged]
    --damaged = the damaged variant (a second run into the same DIR): DIR/models/building/ATREIDES_BARRACKS_damaged.glb
    and ..._damaged_lod1.glb, the same nodes, origins and effect points as the intact model.
    review sheets: tools/models/wind_trap_check/shots_atreides_barracks.sh WORK OUT
    install:
        tools/models/wind_trap_check/install.sh DIR artpacks/models-reimagined ATREIDES_BARRACKS
        cp DIR/models/building/ATREIDES_BARRACKS_damaged*.glb artpacks/models-reimagined/models/building/
    and a section of its own in artpacks/models-reimagined/models.ini ([ATREIDES_BARRACKS], fit=contain): without it
    the base pack's [ATREIDES_BARRACKS] applies, whose three anchors (fx_light_2, fx_work_0 / 1) are the old model's
    doorway. The model brings its nodes and effect points itself (NODES, ANCHOR_DOC).

The simplified model (KEY_lod1.glb) is exported by export_lod below, not by the kit's: its shading normals are made
anew after the collapse.

Everything is in ORIGINAL SPRITE PIXELS (1 px = 1/32 tile; x east, y north of the footprint centre, z up).
Nothing is copied from the original art. The hall is ours (of the owner's concept only its layout); the eagle is the
owner's own, from his generator's numbers (atreides_eagle.py).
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
import ordos_serpent as HS  # noqa: E402  (revolve, cut gems, ballast)
import atreides_hawk as HK  # noqa: E402  (feathers)
import atreides_eagle as EG  # noqa: E402  (the owner's eagle)
import reimagined_kit as RK  # noqa: E402  (the simplified model: export_lod below)

K, PX = BC.K, BC.PX
V2, V3 = BC.V2, BC.V3
beam, tube, obox, polar = BC.beam, BC.tube, BC.obox, BC.polar
new_obj, rings_solid, unit = BC.new_obj, BC.rings_solid, BC.unit
log = BC.log

KEY = "ATREIDES_BARRACKS"
PLAIN = "--no-bake" in sys.argv or "--preview" in sys.argv     # no atlas: the materials carry their emission themselves
# --damaged: the DAMAGED variant (the game swaps it in below half health): the same nodes, origins and effect points.
DAMAGED = "--damaged" in sys.argv
if DAMAGED:
    sys.argv.remove("--damaged")
# For the silhouette comparison with the owner's concept only (atreides_barracks_concept.py --body): the model without
# what the concept does not have - the path south of the soldiers' gate, the flags and their poles, the lamp posts,
# the service yard.
BODY_ONLY = os.environ.get("D2K_BARRACKS_BODY") == "1"

# ------------------------------------------------------------------------------------------------
# The game's numbers (barracks_door.py) and the layout

CELLS = (-32.0, 32.0, -48.0, 48.0)   # the 2 x 3 cells in model px: x0, x1, y0, y1 (the plan lies inside: no fit move)
WALK_Y = -16.0                       # south of it: the walkable front row
SPAWN = (7.0, 2.0)                   # where a soldier appears
C = (7.0, 13.0)                      # the hall's axis (the owner's)
R = 16.5                             # the drum's radius (the plates' core)
PLINTH = 1.0
FRIEZE = (20.0, 21.8)                # the frieze under the cornice
CORNICE = 23.4                       # the cornice's top: the dome's springing
DOME = ((6.3, 30.5), (7.5, 30.1), (9.5, 29.2), (12.0, 27.6), (14.5, 25.5), (16.3, 23.4))    # the dome's outline: (radius, height)
WALL = (22.5, 247.5)                 # the azimuths where the drum's wall stands (the rest: the three gates)
# The gates: where each looks (deg from the hall's axis), the vault's inner radius, its springing, the shell, how far
# out its front stands. The first one is the soldiers'.
GATES = (dict(ang=-90.0, ri=5.0, spring=14.8, shell=1.3, front=24.5, main=True),
         dict(ang=-45.0, ri=4.4, spring=13.0, shell=1.2, front=22.6, main=False),
         dict(ang=0.0, ri=4.4, spring=13.0, shell=1.2, front=22.6, main=False))
DOOR = dict(x=7.0, front=C[1] - 24.5, back=9.5, path_to=-27.0, width=10.0, spring=14.8)   # the soldiers' way (model px)
CROWN = dict(drum=5.3, z0=30.9, z1=33.3, ring_r=5.9, ring_z=33.2, tube=0.8, cap=(5.2, 33.5, 1.5))
COWL = dict(az=-118.0, r=11.4, radius=4.3)                 # the fan's cowl on the dome
TOWER = dict(az=110.0, dist=16.3, r=4.2, eaves=42.4, cap=3.9)
LADDER_AZ, DOOR_AZ = 210.0, 236.25
YARD = (-28.5, -15.0, -10.5, 2.5)    # the service yard's pad west of the hall: x0, x1, y0, y1
MAST = (-26.3, -8.7, 12.2)           # its floodlight mast: x, y, height (round 3: under the eagle's near wing - lower, in the pad's corner)
WIND = math.degrees(math.atan2(6.0, 13.0))   # the engine's wind (13, -6) px/s, east-north-east: the flags' rest pose
POLES = ((C[0] - 7.6, C[1] - 23.9), (C[0] + 7.6, C[1] - 23.9))     # the flag poles: at the soldiers' gate's two corners
FLAG = dict(z0=24.2, h=4.8, strip=1.32, n=5, top=30.4, wave=(6.0, -10.0, -8.0, 9.0, 10.0))
TORN = (0.80, 0.66, 0.5, 0.33, 0.14, 0.04)
BENT_POLE = 1

NODES = dict(
    main="everything that does not move",
    glow="the soldiers' hall's lights (not baked: real emission)",
    fan_0="the ventilation fan in the dome's cowl (its origin on the shaft; spins about the cowl's axis)",
    eye_0="the eagle's left eye: a cut amber stone in his socket (the engine's eye glint)",
    eye_1="the eagle's right eye",
    flag_0_0="..flag_0_4: the west flag at the soldiers' gate, a chain of five strips (each hinged on its leading edge)",
    flag_1_0="..flag_1_4: the east flag",
)
ANCHOR_DOC = dict(
    fx_light_0="the lamp in the keystone over the soldiers' gate (SceneLights' warm lamp)",
    fx_light_1="..2: the lamps in the south-east and the east gate's keystones",
    fx_light_3="the lamp over the service door",
    fx_light_4="..7: the lamp posts",
    fx_light_8="the floodlights on the service yard's mast",
    fx_work_0="the signal lamp west of the soldiers' gate (runs while the barracks trains)",
    fx_work_1="the signal lamp east of it",
    fx_vent_0="the fan's cowl: a warm puff while the barracks works",
    fx_beacon_0="the red beacon on the comms tower's cap",
)

# ------------------------------------------------------------------------------------------------
# Palette (sRGB; (metallic, roughness, kind)). ab_* = this model's own; the fittings' names are building_common's.

COL = dict(
    ab_base=(0.530, 0.490, 0.420),       # the plinth: pale sandstone
    ab_base_dk=(0.300, 0.275, 0.240),    # the base course, the gates' foot blocks, sills
    ab_path=(0.740, 0.700, 0.620),       # the paved path
    ab_sand=(0.700, 0.600, 0.440),       # sand banked against the hall
    ab_core=(0.200, 0.170, 0.140),       # under the plates: the joints
    # the ivory enamel plates: five close tones
    ab_ivory_a=(0.940, 0.900, 0.800),
    ab_ivory_b=(0.905, 0.868, 0.770),
    ab_ivory_c=(0.948, 0.892, 0.770),
    ab_ivory_d=(0.885, 0.850, 0.760),
    ab_ivory_e=(0.835, 0.795, 0.700),    # a replaced plate now and then: a dustier stock
    ab_stone=(0.800, 0.755, 0.650),      # carved stone: pilasters, frieze, cornice, the gates' walls, the tower
    ab_stone_b=(0.735, 0.695, 0.600),    # ... a second bed: the rib flanges, the tower's rings
    ab_trim=(0.640, 0.420, 0.200),       # bronze fittings: the perch ring, hoops, keystones, the cowl
    ab_trim_dk=(0.360, 0.225, 0.110),    # ... dark: gutters, window frames
    ab_tile=(0.470, 0.280, 0.135),       # the gates' sheet roofs
    ab_gate=(0.300, 0.200, 0.115),       # the closed gates' leaves
    ab_hall=(0.070, 0.060, 0.050),       # inside the soldiers' hall
    ab_lens=(0.200, 0.160, 0.100),       # the signal lamps' lenses
    ab_pole=(0.280, 0.200, 0.115),       # flag poles, lamp posts: dark bronze
    # rounds 1 / 2's hawk (atreides_hawk.hawk; not built now): flight feathers in three bronzes, brassier coverts, a pale breast
    ab_feather_a=(0.400, 0.225, 0.090),
    ab_feather_b=(0.310, 0.170, 0.068),
    ab_feather_c=(0.470, 0.270, 0.108),
    ab_covert_a=(0.580, 0.375, 0.165),
    ab_covert_b=(0.490, 0.300, 0.128),
    ab_gilt_a=(0.760, 0.580, 0.300),     # the smallest coverts along the wings' leading edges: brass, rubbed bright
    ab_gilt_b=(0.680, 0.500, 0.250),
    ab_crate=(0.340, 0.385, 0.410),      # supply crates: blue-grey steel
    ab_lamp_box=(0.250, 0.250, 0.255),   # the floodlights' housings
    ab_down=(0.790, 0.620, 0.350),
    ab_down_dk=(0.450, 0.290, 0.130),
    ab_bar=(0.370, 0.220, 0.095),
    ab_dark=(0.200, 0.125, 0.065),       # the malar stripes
    ab_beak=(0.120, 0.118, 0.130),       # the beak: blued steel
    ab_cere=(0.840, 0.650, 0.270),       # the cere, the lids, the gape: brass
    ab_foot=(0.800, 0.610, 0.270),       # shanks and toes: brass
    ab_foot_dk=(0.560, 0.400, 0.170),
    ab_talon=(0.085, 0.085, 0.095),      # the talons: polished black steel
    ab_pit=(0.040, 0.030, 0.025),        # sockets, nostrils
    # the eyes: cut amber in five tones (the girdle darkest, dark beside light round the tiers, one facet flashing)
    ab_eye_lo=(0.200, 0.075, 0.010), ab_eye_dk=(0.400, 0.165, 0.020), ab_eye_md=(0.640, 0.310, 0.040), ab_eye=(0.900, 0.520, 0.080),
    ab_eye_hi=(1.000, 0.840, 0.420),
    ab_pupil=(0.012, 0.010, 0.010),
    blade=(0.215, 0.225, 0.245),         # the fan's blades: dark gunmetal (they read against the ivory dome)
    # the owner's eagle: his colours - white plumage (two close tones), the mantle's shade, his three bronzes for the
    # brown feathers, his golden beak, the dark of the sockets
    ae_white=(0.980, 0.950, 0.870),
    ae_white_b=(0.945, 0.910, 0.825),
    ae_shade=(0.780, 0.750, 0.680),
    ae_brown=(0.330, 0.180, 0.085),
    ae_brown_mid=(0.510, 0.300, 0.150),
    ae_brown_lt=(0.740, 0.510, 0.280),
    ae_beak=(0.810, 0.610, 0.320),
    ae_socket=(0.160, 0.130, 0.090),
)
SPEC = dict(
    ab_base=(0.0, 0.85, "paint"), ab_base_dk=(0.0, 0.9, "paint"), ab_path=(0.0, 0.8, "dark"), ab_sand=(0.0, 0.95, "dark"),
    ab_core=(0.2, 0.75, "dark"),
    ab_ivory_a=(0.0, 0.30, "paint"), ab_ivory_b=(0.0, 0.34, "paint"), ab_ivory_c=(0.0, 0.32, "paint"), ab_ivory_d=(0.0, 0.36, "paint"),
    ab_ivory_e=(0.0, 0.42, "paint"), ab_stone=(0.0, 0.62, "paint"), ab_stone_b=(0.0, 0.66, "paint"),
    ab_trim=(0.85, 0.42, "steel"), ab_trim_dk=(0.8, 0.5, "steel"), ab_tile=(0.75, 0.48, "steel"), ab_gate=(0.7, 0.5, "steel"),
    ab_hall=(0.0, 0.9, "dark"), ab_lens=(0.0, 0.1, "glass"), ab_pole=(0.7, 0.45, "steel"),
    ab_feather_a=(0.9, 0.38, "steel"), ab_feather_b=(0.9, 0.42, "steel"), ab_feather_c=(0.9, 0.36, "steel"),
    ab_covert_a=(0.9, 0.38, "steel"), ab_covert_b=(0.9, 0.40, "steel"), ab_gilt_a=(0.9, 0.34, "steel"), ab_gilt_b=(0.9, 0.36, "steel"),
    ab_crate=(0.3, 0.55, "paint"), ab_lamp_box=(0.6, 0.45, "steel"), blade=(0.85, 0.36, "steel"),
    ab_down=(0.85, 0.40, "steel"), ab_down_dk=(0.85, 0.46, "steel"),
    ab_bar=(0.85, 0.46, "steel"), ab_dark=(0.8, 0.5, "steel"), ab_beak=(0.85, 0.26, "steel"), ab_cere=(0.85, 0.34, "steel"),
    ab_foot=(0.85, 0.38, "steel"), ab_foot_dk=(0.8, 0.44, "steel"), ab_talon=(0.85, 0.22, "steel"), ab_pit=(0.0, 0.7, "dark"),
    ab_eye_lo=(0.7, 0.16, "glass"), ab_eye_dk=(0.7, 0.12, "glass"), ab_eye_md=(0.7, 0.10, "glass"), ab_eye=(0.7, 0.09, "glass"),
    ab_eye_hi=(0.7, 0.06, "glass"), ab_pupil=(0.0, 0.3, "glass"),
    ae_white=(0.0, 0.46, "paint"), ae_white_b=(0.0, 0.50, "paint"), ae_shade=(0.0, 0.52, "paint"),
    ae_brown=(0.71, 0.42, "steel"), ae_brown_mid=(0.65, 0.43, "steel"), ae_brown_lt=(0.72, 0.36, "steel"), ae_beak=(0.73, 0.32, "steel"),
    ae_socket=(0.4, 0.4, "dark"),
)
# (linear RGB, the brightest channel = strength.) The eyes are stones: they catch the light on their facets and only
# smoulder inside - the engine's eye glint swells them.
EMIT = dict(ab_eye=(0.120, 0.052, 0.004), ab_eye_md=(0.060, 0.024, 0.002), ab_eye_dk=(0.025, 0.010, 0.001), ab_eye_hi=(0.240, 0.150, 0.040),
            ab_lens=(0.30, 0.17, 0.05))
if DAMAGED:
    EMIT = {k: tuple(c * (0.7 if k.startswith("ab_eye") else 1.0) for c in v) for k, v in EMIT.items()}
EYE = (("ab_eye_lo",), ("ab_eye_dk", "ab_eye_lo", "ab_eye_dk", "ab_eye_md"), ("ab_eye", "ab_eye_md", "ab_eye_hi", "ab_eye_md", "ab_eye", "ab_eye_dk", "ab_eye", "ab_eye_md"),
       "ab_eye")
UV_SCALE = dict(ab_core=0.3, ab_hall=0.3, ab_lens=0.3, ab_pit=0.3, ab_pupil=0.5, ab_sand=0.4, ab_path=0.5, ab_base=0.6, ab_base_dk=0.6,
                ab_ivory_a=0.9, ab_ivory_b=0.9, ab_ivory_c=0.9, ab_ivory_d=0.9, ab_ivory_e=0.9, ab_stone=0.85, ab_stone_b=0.85,
                ab_down=1.15, ab_down_dk=0.8, ab_bar=1.15, ab_crate=0.7,
                ab_eye=1.6, ab_eye_lo=1.6, ab_eye_dk=1.6, ab_eye_md=1.6, ab_eye_hi=1.6,
                ab_feather_a=1.35, ab_feather_b=1.35, ab_feather_c=1.35, ab_covert_a=1.35, ab_covert_b=1.35, ab_gilt_a=1.25, ab_gilt_b=1.25, ab_beak=1.4, ab_cere=1.3,
                ab_foot=1.2, ab_talon=1.3, ae_white=1.15, ae_white_b=1.15, ae_shade=1.0, ae_brown=1.35, ae_brown_mid=1.35, ae_brown_lt=1.35, ae_beak=1.3,
                ae_socket=0.4)
LAMP_RGB, WARM_RGB = (1.0, 0.82, 0.52), (1.0, 0.70, 0.34)       # the hall's lights (heavy_factory_kit's)
TONES = ("ab_ivory_a", "ab_ivory_a", "ab_ivory_a", "ab_ivory_b", "ab_ivory_b", "ab_ivory_b", "ab_ivory_c", "ab_ivory_c", "ab_ivory_d", "ab_ivory_d", "ab_ivory_e")

# The surface pass (building_common.surface): this building's material kinds and how much of each layer they take
# at WEATHERING 1 (the pass scales them with WEATHERING / MOTTLE and caps them). Written for WEATHERING 2 / MOTTLE 1.
BRONZE = ("ab_trim", "ab_trim_dk", "ab_tile", "ab_gate", "ab_pole", "ab_feather_a", "ab_feather_b", "ab_feather_c", "ab_covert_a", "ab_covert_b", "ab_gilt_a", "ab_gilt_b",
          "ab_down", "ab_down_dk", "ab_bar", "ab_dark", "ab_cere", "ab_foot", "ab_foot_dk")
KIND = dict({m: "bronze" for m in BRONZE + ("ae_brown", "ae_brown_mid", "ae_brown_lt")}, ae_white="plume", ae_white_b="plume", ae_shade="plume", ae_beak="horn",
            ab_ivory_a="ivory", ab_ivory_b="ivory", ab_ivory_c="ivory", ab_ivory_d="ivory", ab_ivory_e="ivory",
            ab_stone="stone", ab_stone_b="stone", ab_base="stone", ab_base_dk="stone", concrete="stone", ab_beak="horn", ab_talon="horn")
#              mottle film  soft  cavity wear  chips grime streak dust  sand
WEAR = dict(
    ivory=(0.022, 0.15, 0.20, 0.42, 0.22, 0.13, 0.08, 0.10, 0.22, 0.42),
    stone=(0.045, 0.22, 0.22, 0.42, 0.20, 0.16, 0.10, 0.11, 0.30, 0.44),
    bronze=(0.070, 0.05, 0.05, 0.36, 0.22, 0.00, 0.04, 0.03, 0.04, 0.30),
    horn=(0.030, 0.04, 0.10, 0.30, 0.45, 0.00, 0.00, 0.00, 0.05, 0.10),
    plume=(0.022, 0.17, 0.24, 0.42, 0.10, 0.00, 0.08, 0.12, 0.26, 0.30),     # the eagle's white: as dusty as the hall's ivory
)
#              blotch run-off low  soot  rust  recess sand
GRIME_W = dict(
    ivory=(0.05, 0.24, 0.13, 0.0, 0.0, 0.24),
    stone=(0.09, 0.22, 0.16, 0.0, 0.0, 0.30),
    bronze=(0.03, 0.05, 0.05, 0.0, 0.0, 0.03),
    horn=(0.0, 0.0, 0.0, 0.0, 0.0, 0.05),
    plume=(0.06, 0.26, 0.0, 0.0, 0.0, 0.26),
)
# The grime's colours on ivory: warm dust, never grey
STAIN = (0.470, 0.400, 0.300)
RUNOFF = (0.520, 0.440, 0.320)
LOW = (0.560, 0.470, 0.340)
DUST = (0.800, 0.700, 0.530)
SAND = (0.715, 0.615, 0.445)
CAVITY = (0.230, 0.185, 0.135)
GRIME = (0.520, 0.440, 0.330)
VEIL_RGB = (0.700, 0.610, 0.460)     # the dust film
VERDIGRIS = (0.330, 0.430, 0.370)    # bronze's run-off on pale stone, bronze oxidised in its crevices
PATINA = (0.170, 0.110, 0.060)       # the bronze's dark oxide: the feathers' roots, what the rain never washes
WORN = (0.900, 0.640, 0.330)         # the bronze of a worn edge
BURNT = (0.150, 0.100, 0.060)        # the damaged model: burnt round a fire's heart
SOOT_RGB = (0.035, 0.032, 0.030)
#           the film, sand lying on what faces up, sand banked up the walls' foot
DUSTING = dict(ivory=(0.20, 0.52, 0.92), stone=(0.27, 0.66, 0.92), bronze=(0.05, 0.10, 0.0), horn=(0.03, 0.05, 0.0), steel=(0.10, 0.16, 0.5),
               plume=(0.26, 0.56, 0.0))
# what counts as "facing up" for the sand that lies on a surface (the normal's z from .. to), and how much of it
# is covered (the patches' noise from .. to): a plate's flat top only - but a bird's rounded back, head and wings
# hold sand all over their upper sides
LIE = dict(plume=((0.38, 0.84), (0.30, 0.58)))
LIE_OTHER = ((0.80, 0.97), (0.40, 0.62))
BARS = 0.0                           # a hawk's bars across the long feathers (rounds 1 / 2: 0.5); the owner's eagle has none
TIP_DUST = 0.62                      # dust on the brown flight feathers' outer halves (the owner: "dusty at their tips")
OVERLAP = (0.400, 0.330, 0.250)      # the white plumage: darker grime in the feathers' overlaps and under the wings
PLUME_ROOT = (0.700, 0.655, 0.570)   # ... and each white feather a shade greyer where it comes out from under the next
DUSTING_OTHER = (0.22, 0.50, 0.85)
NO_DUST = ("ab_sand", "ab_hall", "ab_pit")
DETAIL = dict(panel_keep=0.0, rivet_keep=0.0, bevel_r=0.011, house_uv=0.9, ao_distance=0.3, dent=0.03, wear=0.3)

# ------------------------------------------------------------------------------------------------
# The eagle (atreides_eagle.py): the owner's own bird - its shapes, proportions and pose are his numbers - on our hall
# (round 3). Rounds 1 and 2 had a bronze hawk of ours here (atreides_hawk.hawk: its feathers are what this eagle's
# wings are now made of).

EAGLE = dict(
    # where his bird stands, from its place on his hall (x, y, z): 1.8 px back along its line of sight (its feet come
    # down on our crown's perch ring), 0.8 px to its right (its flank clear of the tower), up by what our crown is higher
    shift=(-2.03, 0.45, 4.8),
    eye=(0.56, 0.34), eye_mats=EYE,          # the stones in his sockets: radius, height
    legs=dict(ring=C, ring_r=CROWN["ring_r"], ring_z=CROWN["ring_z"], tube=CROWN["tube"], feet=(-34.8 + 38.0, -34.8 - 38.0)),
    tail_turn=2.2,                           # (the tail's ends this far to the bird's right: clear of the tower)
)
# The damaged model: long flight feathers broken off or gone - index along the wing: how much is left (of those that
# hang free outside the wall: the inner ones lie on the dome); tail: (side, index)
BROKEN = dict(wing_L={7: 0.5, 8: 0.0, 13: 0.45}, wing_R={10: 0.0, 11: 0.45, 14: 0.55}, tail=((1, 2),))
SCORCH = ((16.0, -6.0, 18.0, 8.5), (-4.0, 6.0, 12.0, 8.0), (22.0, 17.0, 26.0, 9.0), (10.0, -13.0, 0.3, 5.5), (27.0, 13.0, 9.0, 7.0),
          (16.5, 26.0, 36.5, 7.0), (-10.5, 1.0, 29.0, 7.0))   # where it burnt: (x, y, z, radius) - the last two in the wings' gaps
MISSING = ("dome1_2_pl", "wall8_lo")      # ivory plates gone: the dark core shows
BUCKLED = dict(dome1_15_pl=(9.0, 0.5), dome2_1_pl=(-8.0, 0.45), wall9_up=(7.0, 0.4), wall1_lo=(-6.0, 0.4), dome1_5_pl=(8.0, 0.45))
RUBBLE = ((15.5, -8.0, 1.4, "ab_stone"), (17.8, -9.6, 1.0, "ab_ivory_d"), (19.5, -7.2, 1.2, "ab_tile"), (-3.5, -2.5, 1.2, "ab_stone"),
          (-6.0, 0.5, 0.9, "ab_ivory_e"), (29.5, 6.0, 1.1, "ab_stone"), (25.0, -5.5, 1.0, "ab_trim_dk"), (-12.0, -5.2, 1.3, "ae_brown"),
          (11.5, -15.0, 0.3, "ab_stone"), (3.5, -18.0, 0.3, "ab_ivory_d"), (9.0, -21.0, 0.3, "ab_base_dk"))   # (x, y, size, material)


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


def slab(name, poly, z0, z1, material, chamfer=0.0):
    """A prism over the polygon (counter-clockwise), its top edge chamfered."""
    rings = [[(x, y, z0) for (x, y) in poly]]
    if chamfer > 0.0:
        rings.append([(x, y, z1 - chamfer) for (x, y) in poly])
        rings.append([(x, y, z1) for (x, y) in offset_poly(poly, -chamfer)])
    else:
        rings.append([(x, y, z1) for (x, y) in poly])
    bm = bmesh.new()
    rings_solid(bm, rings)
    return new_obj(name, bm, material)


def ring(name, profile, material, segs=64, arc=None, c=C):
    """A ring about the vertical through c: the closed profile [(radius, z)]; arc = (a0, a1) deg: that part only."""
    return HS.revolve(name, (c[0], c[1], 0.0), (0.0, 0.0, 1.0), profile, material, segs, hint=(1.0, 0.0, 0.0), arc=arc)


def sheet(name, faces, material, away):
    """An open sheet of faces [[(x, y, z), ...]] that looks away from the point `away` (or along it: a Vector)."""
    bm = bmesh.new()
    for f in faces:
        bm.faces.new([bm.verts.new(tuple(p)) for p in f])
    bmesh.ops.remove_doubles(bm, verts=bm.verts, dist=1e-5)
    o = new_obj(name, bm, material)
    for p in o.data.polygons:
        if Vector(p.normal).dot(Vector(p.center) - Vector(away)) < 0:
            p.flip()
    return o


def ribbon(name, pts, nrm, section, material):
    """A bar along the points pts lying on a surface with the normals nrm: `section` = [(across, along the normal)]."""
    pts, nrm = [Vector(p) for p in pts], [Vector(n).normalized() for n in nrm]
    rings = []
    for i, (p, n) in enumerate(zip(pts, nrm)):
        t = (pts[min(i + 1, len(pts) - 1)] - pts[max(i - 1, 0)]).normalized()
        b = n.cross(t)
        if b.length < 1e-6:
            b = Vector((1, 0, 0))
        b.normalize()
        rings.append([tuple(p + b * a + n * h) for (a, h) in section])
    bm = bmesh.new()
    rings_solid(bm, rings)
    return new_obj(name, bm, material)


class Gate:
    """A covered entrance on the drum. P(u, v, z): u across it (to the left of someone walking out), v out from the
    hall's axis, z up."""

    def __init__(self, i, g):
        self.i, self.g, self.ang = i, g, g["ang"]
        o = unit(g["ang"])
        self.out, self.side = Vector((o[0], o[1], 0.0)), Vector((-o[1], o[0], 0.0))
        self.ri, self.zs, self.ro, self.front = g["ri"], g["spring"], g["ri"] + g["shell"], g["front"]
        self.main = g["main"]
        self.floor = 0.0 if self.main else PLINTH
        self.v0 = 14.4                                     # where the porch enters the drum

    def P(self, u, v, z):
        return Vector((C[0], C[1], 0.0)) + self.out * v + self.side * u + Vector((0.0, 0.0, z))

    def arch(self, r, n=12):
        """(u, z) round the vault of radius r from +u over the crown to -u."""
        return [(r * math.cos(math.pi * j / n), self.zs + r * math.sin(math.pi * j / n)) for j in range(n + 1)]

    def block(self, name, v0, v1, material, top=None, z0=0.0):
        """The porch between v0 and v1: walls and vault round the tunnel; top = a flat top instead of the vault's back."""
        outer = [(self.ro, top), (-self.ro, top)] if top else self.arch(self.ro)
        sec = [(self.ro, z0)] + outer + [(-self.ro, z0), (-self.ri, z0)] + self.arch(self.ri)[::-1] + [(self.ri, z0)]
        bm = bmesh.new()
        rings_solid(bm, [[tuple(self.P(u, v, z)) for (u, z) in sec] for v in (v0, v1)])
        return new_obj(name, bm, material)

    def band(self, name, v0, v1, r0, r1, material, b0=0.0, b1=180.0, n=12, legs=None):
        """A band round the vault between the radii r0 < r1 from the arch angle b0 to b1 (0 = +u's springing, 90 =
        the crown); legs = down to this height at both ends (a hoop with feet, the lining)."""
        rings = []
        for j in range(n + 1):
            b = math.radians(b0 + (b1 - b0) * j / n)
            rings.append([tuple(self.P(r * math.cos(b), v, self.zs + r * math.sin(b))) for (r, v) in ((r0, v0), (r1, v0), (r1, v1), (r0, v1))])
        if legs is not None:
            rings = [[tuple(self.P(r, v, legs)) for (r, v) in ((r0, v0), (r1, v0), (r1, v1), (r0, v1))]] + rings + \
                    [[tuple(self.P(-r, v, legs)) for (r, v) in ((r0, v0), (r1, v0), (r1, v1), (r0, v1))]]
        bm = bmesh.new()
        rings_solid(bm, rings)
        return new_obj(name, bm, material)

    def box(self, name, u0, u1, v0, v1, z0, z1, material):
        bm = bmesh.new()
        rings_solid(bm, [[tuple(self.P(u, v, z)) for (u, v) in ((u0, v0), (u1, v0), (u1, v1), (u0, v1))] for z in (z0, z1)])
        return new_obj(name, bm, material)


_ZD = HS.curve(list(DOME))


class DomeShell:
    """The dome for building_common.plate: t from the crown ring (0) down to the eaves (1), ang = the azimuth (deg)."""
    R0, R1 = DOME[0][0], DOME[-1][0]
    D = 12.4

    def rz(self, t, lift=0.0):
        r = self.R0 + (self.R1 - self.R0) * t
        z = _ZD(r)
        e = 0.06
        dz = (_ZD(min(self.R1, r + e)) - _ZD(max(self.R0, r - e))) / (min(self.R1, r + e) - max(self.R0, r - e))
        k = math.hypot(1.0, dz)
        return r - lift * dz / k, z + lift / k, (-dz / k, 1.0 / k)

    def S(self, t, ang, lift=0.0):
        r, z, _ = self.rz(t, lift)
        a = math.radians(ang)
        return Vector((C[0] + r * math.cos(a), C[1] + r * math.sin(a), z))

    def N(self, t, ang):
        _, _, (nr, nz) = self.rz(t)
        a = math.radians(ang)
        return Vector((nr * math.cos(a), nr * math.sin(a), nz))

    def t_of(self, r):
        return (r - self.R0) / (self.R1 - self.R0)


class DrumShell:
    """The drum's wall for building_common.plate: t from the frieze (0) down to the base course (1), ang = azimuth."""
    Z0, Z1 = FRIEZE[0], 2.6
    D = FRIEZE[0] - 2.6

    def __init__(self, c=C, r=R):
        self.c, self.r = c, r

    def t_of(self, z):
        return (self.Z0 - z) / (self.Z0 - self.Z1)

    def S(self, t, ang, lift=0.0):
        a = math.radians(ang)
        return Vector((self.c[0] + (self.r + lift) * math.cos(a), self.c[1] + (self.r + lift) * math.sin(a), self.Z0 + (self.Z1 - self.Z0) * t))


class WallText:
    """The drum's wall for building_common.stencil: the text is centred on the azimuth az, its foot at z0."""
    D = 1.0

    def __init__(self, az, r, z0):
        self.az, self.r, self.z0 = az, r, z0

    def S(self, t, ang, lift=0.0):
        a = math.radians(self.az) - t / self.r
        return Vector((C[0] + (self.r + lift) * math.cos(a), C[1] + (self.r + lift) * math.sin(a), self.z0 - ang))


DOME_S, DRUM_S = DomeShell(), DrumShell()
GATE = [Gate(i, g) for i, g in enumerate(GATES)]


_cb, _ca = DOME_S.S(DOME_S.t_of(COWL["r"]), COWL["az"]), DOME_S.N(DOME_S.t_of(COWL["r"]), COWL["az"])
COWL_TOP = (_cb.x + _ca.x * 1.6, _cb.y + _ca.y * 1.6, _cb.z + _ca.z * 2.75 + COWL["radius"] * math.sqrt(max(0.0, 1.0 - _ca.z ** 2)) + 0.6)


def hall_top(x, y):
    """The hall's height under (x, y): what a hanging feather has to stay above - the crown, the dome with its ribs,
    the cornice, the cowl, the gates' roofs; the tower stands through everything."""
    r = math.hypot(x - C[0], y - C[1])
    cr = CROWN
    z = 0.0
    if r < cr["cap"][0]:
        z = cr["cap"][1] + cr["cap"][2] * math.sqrt(1.0 - (r / cr["cap"][0]) ** 2) + 0.3
    if r < cr["ring_r"] + cr["tube"] + 0.2:
        z = max(z, cr["ring_z"] + cr["tube"] + 0.2)
    if r < R + 1.4:
        z = max(z, _ZD(min(max(r, DOME[0][0]), DOME[-1][0])) + 1.05 if r <= DOME[-1][0] else CORNICE + 0.1)
    if math.hypot(x - COWL_TOP[0], y - COWL_TOP[1]) < COWL["radius"] + 1.5:
        z = max(z, COWL_TOP[2])
    tw = polar(C, TOWER["dist"], TOWER["az"])
    if math.hypot(x - tw[0], y - tw[1]) < TOWER["r"] + 1.6:
        z = max(z, 99.0)
    for G in GATE:
        u, v = (x - C[0]) * G.side.x + (y - C[1]) * G.side.y, (x - C[0]) * G.out.x + (y - C[1]) * G.out.y
        if abs(u) < G.ro + 0.8 and R - 3.0 < v < G.front + 0.8:
            z = max(z, G.zs + math.sqrt(max(0.0, (G.ro + 0.6) ** 2 - u * u)) + 0.3)
    return z


def lamp_post(out, anchors, name, p, z0, h, anchor):
    """A small bronze lamp post standing on z0 at p (x, y): a warm bead under a cap."""
    out.append(K.cyl(f"{name}_foot", p, 0.5, z0, z0 + 0.6, "ab_base_dk", 8))
    out.append(tube(f"{name}_post", (p[0], p[1], z0), (p[0], p[1], z0 + h - 0.4), 0.22, "ab_pole", 6))
    out.extend(K.lamp(f"{name}_lamp", (p[0], p[1], z0 + h), 0.55))
    out.append(K.cyl(f"{name}_cap", p, 0.4, z0 + h + 0.68, z0 + h + 0.9, "ab_trim_dk", 8, 0.18))
    anchors.append((anchor, (p[0], p[1], z0 + h + 0.25), 0.6))


# ------------------------------------------------------------------------------------------------
# The plinth, the soldiers' floor and path


def plinth(main, moving, anchors):
    rp = R + 1.15
    hw = GATE[0].ro + 0.1
    ys = C[1] - math.sqrt(rp * rp - hw * hw)
    a_e = math.degrees(math.atan2(ys - C[1], hw))
    pts = [polar(C, rp, a_e + (360.0 - 2.0 * (90.0 + a_e)) * i / 56) for i in range(57)]      # from the notch's east edge round by the north to its west edge
    poly = pts + [(DOOR["x"] - hw, DOOR["back"] + 0.4), (DOOR["x"] + hw, DOOR["back"] + 0.4)]
    main.append(slab("plinth", poly, 0.0, PLINTH, "ab_base", 0.3))
    # the soldiers' floor (the hall, the porch) and the path out over the walkable row: 0.25 px thin (infantry get no deck)
    w = DOOR["width"] / 2
    main.append(K.box("hall_floor", DOOR["x"] - w, DOOR["x"] + w, DOOR["front"], DOOR["back"], 0.0, 0.25, "ab_path"))
    if not BODY_ONLY:
        main.append(K.box("path", DOOR["x"] - w - 0.4, DOOR["x"] + w + 0.4, DOOR["path_to"], DOOR["front"], 0.0, 0.25, "ab_path"))
        for s in (-1, 1):
            xk = DOOR["x"] + s * (w + 0.7)
            main.append(K.box(f"kerb{s}", xk - 0.3, xk + 0.3, DOOR["path_to"], DOOR["front"] - 0.9, 0.0, 0.4, "ab_base_dk"))
    nj = max(1, int((DOOR["back"] - DOOR["path_to"]) / 3.6))
    for i in range(1, nj):
        y = DOOR["back"] - (DOOR["back"] - DOOR["path_to"]) * i / nj
        if BODY_ONLY and y < DOOR["front"]:
            continue
        ww = w + 0.3 if y < DOOR["front"] else w - 0.1
        main.append(K.box(f"joint{i}", DOOR["x"] - ww, DOOR["x"] + ww, y - 0.07, y + 0.07, 0.2, 0.3, "ab_base_dk"))
    main.append(K.box("sill", DOOR["x"] - w, DOOR["x"] + w, DOOR["front"] - 0.45, DOOR["front"] + 0.45, 0.0, 0.38, "ab_base_dk"))
    for i in range(6):                                     # a hazard edge on the threshold
        xa = DOOR["x"] - 4.8 + 1.6 * i
        main.append(K.box(f"sill_hz{i}", xa, xa + 1.6, DOOR["front"] - 0.58, DOOR["front"] - 0.45, 0.05, 0.4, "hz_y" if i % 2 else "hz_k"))


# ------------------------------------------------------------------------------------------------
# The drum: ivory plates between stone pilasters, base and string courses, the frieze with its windows, the cornice


def tympanum(name, G, material):
    """The drum's wall in a gate's sector: from the porch's vault (and beside its walls: from the plinth) up to the
    frieze - a sheet on the plates' face."""
    rr = R + 0.28
    cols = []
    for i in range(25):
        d = -22.5 + 45.0 * i / 24
        u = rr * math.sin(math.radians(d))
        zl = G.zs + math.sqrt(max(0.0, G.ro ** 2 - u * u)) - 0.3 if abs(u) < G.ro else PLINTH
        p = polar(C, rr, G.ang + d)
        cols.append(((p[0], p[1], min(zl, FRIEZE[0] - 0.05)), (p[0], p[1], FRIEZE[0] + 0.1)))
    return sheet(name, [[a[0], b[0], b[1], a[1]] for a, b in zip(cols[:-1], cols[1:])], material, (C[0], C[1], 10.0))


def drum(main, moving, anchors):
    main.append(K.arc("drum_core", C, R - 1.6, R - 0.02, WALL[0], WALL[1], 0.0, FRIEZE[1] + 0.1, "ab_core", 40))
    # ---- the plates: two tiers a bay, drawn in by half a joint on every side, one of five close tones each
    tone = 0
    pil = math.degrees(0.66 / R)
    t_up, t_lo = (DRUM_S.t_of(19.75), DRUM_S.t_of(11.85)), (DRUM_S.t_of(11.0), DRUM_S.t_of(2.85))
    for k in range(1, 11):
        a0, a1 = 22.5 * k + pil, 22.5 * (k + 1) - pil
        door_bay = abs(22.5 * k + 11.25 - DOOR_AZ) < 1.0
        for nm, (t0, t1) in (("up", t_up), ("lo", t_lo)):
            mat = "ab_stone_b" if door_bay and nm == "lo" else TONES[(tone * 7 + 3) % len(TONES)]
            main.append(BC.plate(f"wall{k}_{nm}", DRUM_S, t0, t1, a0, a1, 0.28, 0.5, mat, na=3, nt=1, gap=0.5))
            tone += 1
        for i, (zz, dz) in enumerate(((17.8, 0.0), (14.0, 0.0), (9.0, 0.0), (4.9, 0.0))):       # a bolt in each corner of a plate
            for sgn in (-1, 1):
                a = (a0 + 0.75 * 57.3 / R) if sgn < 0 else (a1 - 0.75 * 57.3 / R)
                if 180.0 < a < 250.0 or a < 40.0:                           # (the flanks the game camera sees)
                    p = DRUM_S.S(DRUM_S.t_of(zz), a, 0.28)
                    main.append(BC.bolt(f"wall{k}_b{i}{sgn}", p, (math.cos(math.radians(a)), math.sin(math.radians(a)), 0.0), 0.3, 0.2, "ab_trim"))
    # ---- pilasters on the bays' joints: carved stone, a dark foot, a bronze cap
    for k in range(1, 12):
        a = 22.5 * k
        main.append(obox(f"pil{k}", polar(C, R + 0.28, a), a, 0.6, 0.62, PLINTH, FRIEZE[0] + 0.1, "ab_stone"))
        main.append(obox(f"pil{k}_foot", polar(C, R + 0.36, a), a, 0.74, 0.82, PLINTH, 2.95, "ab_base_dk", 0.0, 0.9))
        main.append(obox(f"pil{k}_cap", polar(C, R + 0.36, a), a, 0.72, 0.8, FRIEZE[0] - 0.75, FRIEZE[0] - 0.05, "ab_trim"))
    # ---- the base course, the bronze string course between the tiers (where the wall stands)
    main.append(ring("base_course", [(R - 0.1, PLINTH - 0.05), (R + 0.6, PLINTH - 0.05), (R + 0.6, 2.3), (R + 0.32, 2.62), (R - 0.1, 2.62)], "ab_base_dk", 40, WALL))
    main.append(ring("string_course", [(R - 0.1, 11.12), (R + 0.52, 11.12), (R + 0.62, 11.42), (R + 0.52, 11.72), (R - 0.1, 11.72)], "ab_trim", 40, WALL))
    # ---- the frieze (all round, over the gates too): stone, a small lit window in every bay; the cornice with its gutter
    main.append(ring("frieze", [(R - 0.3, FRIEZE[0]), (R + 0.3, FRIEZE[0]), (R + 0.3, FRIEZE[1]), (R - 0.3, FRIEZE[1])], "ab_stone", 64))
    for k in range(16):
        a = 22.5 * k + 11.25
        main.append(obox(f"clere{k}_f", polar(C, R + 0.3, a), a + 90.0, 1.55, 0.08, FRIEZE[0] + 0.28, FRIEZE[1] - 0.2, "ab_trim_dk"))
        main.append(obox(f"clere{k}", polar(C, R + 0.36, a), a + 90.0, 1.25, 0.08, FRIEZE[0] + 0.45, FRIEZE[1] - 0.38, "win_lit"))
    main.append(ring("cornice", [(R + 0.25, FRIEZE[1]), (R + 0.8, FRIEZE[1]), (R + 1.1, FRIEZE[1] + 0.5), (R + 1.1, CORNICE - 0.45), (R + 0.7, CORNICE),
                                 (R - 0.4, CORNICE), (R - 0.4, FRIEZE[1])], "ab_stone", 64))
    main.append(ring("gutter", [(R + 1.05, CORNICE - 0.62), (R + 1.32, CORNICE - 0.62), (R + 1.32, CORNICE - 0.3), (R + 1.05, CORNICE - 0.3)], "ab_trim", 64))
    for G in GATE:
        main.append(tympanum(f"tympanum{G.i}", G, "ab_stone"))
    log(f"drum: {tone} plates")


# ------------------------------------------------------------------------------------------------
# The dome: three rings of plates between sixteen ribs, the crown with the perch ring


def dome(main, moving, anchors):
    S = DOME_S
    outer = [(r - 0.02, z - 0.26) for (r, z) in reversed(DOME)]
    inner = [(r, z - 1.3) for (r, z) in DOME]
    main.append(K.lathe_loop("dome_core", C, outer + inner, "ab_core", 48))
    # ---- plates: (ring: from, to radius, pieces across a gore, the house's colour)
    tone = 5
    for ri, (r0, r1, na, house) in enumerate(((12.35, 16.05, 3, False), (9.15, 12.0, 2, False), (6.75, 8.85, 2, True))):
        t0, t1 = S.t_of(r0), S.t_of(r1)
        for k in range(16):
            a0, a1 = 22.5 * k + 0.0, 22.5 * (k + 1)
            m = 0.72 * 57.3 / ((r0 + r1) / 2)              # (the rib's flange covers the joint: the plates end beside it)
            nm = f"dome{2 - ri}_{k}_pl"
            if house:
                main.append(K.house(BC.plate(nm, S, t0, t1, a0 + m, a1 - m, 0.3, 0.5, "HOUSE", na=na, nt=2, gap=0.3), 0.78 if k % 2 else 0.66))
            else:
                main.append(BC.plate(nm, S, t0, t1, a0 + m, a1 - m, 0.28, 0.5, TONES[(tone * 7 + 3) % len(TONES)], na=na, nt=3, gap=0.4))
                tone += 1
    # ---- the ribs over the gores' joints: a stone flange, a bronze wire on it, bolts on the sides the camera sees
    for k in range(16):
        a = 22.5 * k
        ts = (0.035, 0.2, 0.4, 0.6, 0.8, 0.985)
        pts, nrm = [S.S(t, a) for t in ts], [S.N(t, a) for t in ts]
        main.append(ribbon(f"rib{k}", pts, nrm, [(-0.72, -0.25), (0.72, -0.25), (0.72, 0.44), (0.34, 0.74), (-0.34, 0.74), (-0.72, 0.44)], "ab_stone_b"))
        main.append(ribbon(f"rib{k}_wire", pts, nrm, [(-0.17, 0.7), (0.17, 0.7), (0.17, 0.98), (-0.17, 0.98)], "ab_trim"))
        if math.sin(math.radians(a)) < 0.4:
            for i, t in enumerate((0.45, 0.7, 0.92)):
                p, n = S.S(t, a), S.N(t, a)
                b = Vector((-math.sin(math.radians(a)), math.cos(math.radians(a)), 0.0))
                for sgn in (-1, 1):
                    main.append(BC.bolt(f"rib{k}_b{i}{sgn}", p + b * (sgn * 0.53) + n * 0.42, n, 0.22, 0.18, "ab_trim"))
    # ---- thin bronze rings on the two joints between the plate rings
    for i, r in enumerate((9.0, 12.18)):
        t = S.t_of(r)
        _, z, _ = S.rz(t)
        main.append(ring(f"dome_ring{i}", [(r - 0.16, z + 0.1), (r + 0.16, z - 0.04), (r + 0.2, z + 0.34), (r - 0.12, z + 0.48)], "ab_trim", 48))
    # ---- the crown: a stone drum with a house-colour band between bronze mullions, the perch ring, a low bronze cap
    cr = CROWN
    main.append(ring("crown_step", [(5.2, 30.2), (6.75, 30.2), (6.75, 30.72), (6.2, 30.95), (5.2, 30.95)], "ab_stone", 48))
    main.append(K.cyl("crown_drum", C, cr["drum"], cr["z0"] - 0.1, cr["z1"], "ab_stone", 40))
    for k in range(8):
        a0, a1 = 45.0 * k + 3.2, 45.0 * (k + 1) - 3.2
        main.append(K.house(K.arc(f"crown_band{k}", C, cr["drum"] - 0.1, cr["drum"] + 0.14, a0, a1, cr["z0"] + 0.35, cr["z1"] - 0.95, "HOUSE", 4), 0.82))
        main.append(obox(f"crown_mullion{k}", polar(C, cr["drum"] + 0.12, 45.0 * k), 45.0 * k, 0.2, 0.36, cr["z0"] + 0.05, cr["z1"] - 0.7, "ab_trim"))
    n = 10
    main.append(K.lathe_loop("perch_ring", C, [(cr["ring_r"] + cr["tube"] * math.cos(2 * math.pi * i / n), cr["ring_z"] + cr["tube"] * math.sin(2 * math.pi * i / n))
                                               for i in range(n)], "ab_trim", 40))
    main.append(K.dome("crown_cap", C, cr["cap"][0], cr["cap"][1], cr["cap"][2], "ab_ivory_c", 36, 5))
    main.append(K.cyl("crown_neck", C, cr["cap"][0], cr["z1"] - 0.05, cr["cap"][1] + 0.02, "ab_stone_b", 36))
    for k in range(8):                                     # bronze straps over the cap
        a = math.radians(45.0 * k + 22.5)
        pts = [(C[0] + cr["cap"][0] * math.cos(b) * math.cos(a), C[1] + cr["cap"][0] * math.cos(b) * math.sin(a), cr["cap"][1] + cr["cap"][2] * math.sin(b))
               for b in (0.0, 0.5, 0.95, 1.3)]
        nrm = [(math.cos(b) * math.cos(a), math.cos(b) * math.sin(a), math.sin(b) * 2.0) for b in (0.0, 0.5, 0.95, 1.3)]
        main.append(ribbon(f"crown_strap{k}", pts, nrm, [(-0.22, -0.05), (0.22, -0.05), (0.22, 0.16), (-0.22, 0.16)], "ab_trim"))


def wreck_plates(main):
    """The damaged model: the MISSING plates are taken out - the dark core shows, members of its frame across the
    hole -, the BUCKLED ones are sprung from their seats (tilted about their own middle, lifted)."""
    names = {o.name: o for o in main}
    lost = [n_ for n_ in list(MISSING) + list(BUCKLED) if n_ not in names]
    if lost:
        raise SystemExit("wreck_plates: no such plate: " + ", ".join(lost))

    def frame_of(o):
        vs = [Vector(v.co) for v in o.data.vertices]
        c = sum(vs, Vector()) / len(vs)
        big = max(o.data.polygons, key=lambda p: p.area)
        n = Vector(big.normal).normalized()
        far = max(vs, key=lambda q: ((q - c) - n * (q - c).dot(n)).length)
        e1 = ((far - c) - n * (far - c).dot(n)).normalized()
        e2 = n.cross(e1)
        return c, n, e1, e2, max(abs((q - c).dot(e1)) for q in vs), max(abs((q - c).dot(e2)) for q in vs)
    for name in MISSING:
        o = names[name]
        c, n, e1, e2, a1, a2 = frame_of(o)
        main.remove(o)
        bpy.data.objects.remove(o, do_unlink=True)
        for i, f in enumerate((-0.5, 0.05, 0.55)):
            q = c + e1 * (f * a1) - n * 0.2
            main.append(beam(f"{name}_frame{i}", tuple(q - e2 * (a2 * 0.92)), tuple(q + e2 * (a2 * 0.92)), 0.5, 0.45, "steel"))
        main.append(beam(f"{name}_tie", tuple(c - e1 * (a1 * 0.9) - n * 0.25), tuple(c + e1 * (a1 * 0.9) - n * 0.25), 0.4, 0.35, "steel"))
    for name, (tilt, lift) in BUCKLED.items():
        o = names[name]
        c, n, e1, e2, a1, a2 = frame_of(o)
        axis = (e1 * 0.8 + e2 * 0.6).normalized()
        o.data.transform(Matrix.Translation(c + n * lift) @ Matrix.Rotation(math.radians(tilt), 4, axis) @ Matrix.Translation(-c))


def wreck(main, moving, anchors):
    if DAMAGED:
        wreck_plates(main)


# ------------------------------------------------------------------------------------------------
# The gates


def gates(main, moving, anchors):
    import heavy_factory_kit as HF
    for G in GATE:
        g = f"gate{G.i}"
        ri, ro, zs, vf, v0 = G.ri, G.ro, G.zs, G.front, G.v0
        # ---- the porch: stone walls and vault, a bronze sheet roof with hoops, a house-colour band down each flank
        main.append(G.block(f"{g}_porch", v0, vf, "ab_stone", z0=0.0))
        main.append(G.band(f"{g}_roof", v0 + 0.1, vf - 0.45, ro - 0.02, ro + 0.2, "ab_tile"))
        nh = 4 if G.main else 3
        for i in range(nh):
            v = v0 + 1.9 + (vf - 0.6 - v0 - 1.9) * i / (nh - 1)
            main.append(G.band(f"{g}_hoop{i}", v - 0.26, v + 0.26, ro + 0.1, ro + 0.5, "ab_trim"))
        for s, (b0, b1) in enumerate(((24.0, 64.0), (116.0, 156.0))):
            hb = G.band(f"{g}_house{s}", v0 + 2.5, vf - 1.25, ro + 0.12, ro + 0.36, "HOUSE", b0, b1, 6)
            main.append(K.house(hb, 0.8))
            for e, b in enumerate((b0 - 1.6, b1 + 0.2)):       # its brass edges
                main.append(G.band(f"{g}_house{s}_e{e}", v0 + 2.3, vf - 1.05, ro + 0.1, ro + 0.44, "ab_trim", b, b + 1.4, 1))
        for s in (-1, 1):                                  # gutters along the springing
            main.append(beam(f"{g}_gutter{s}", tuple(G.P(s * (ro + 0.22), v0 + 0.2, zs + 0.1)), tuple(G.P(s * (ro + 0.22), vf - 0.1, zs + 0.1)), 0.46, 0.4, "ab_trim_dk"))
            # the side walls: stone in three courses, their joints cut in
            zc = (G.floor + 2.1, G.floor + 2.1 + (zs - G.floor - 2.1) / 3, G.floor + 2.1 + 2 * (zs - G.floor - 2.1) / 3, zs - 0.5)
            ue = s * (ro + 0.01)
            for i, z in enumerate(zc[1:3]):
                main.append(beam(f"{g}_course{s}{i}", tuple(G.P(ue, v0 + 1.2, z)), tuple(G.P(ue, vf - 0.4, z)), 0.16, 0.14, "ab_core"))
            for i, (z0, z1) in enumerate(zip(zc[:-1], zc[1:])):
                for j, f in enumerate((0.36, 0.7) if i % 2 else (0.52,)):
                    v = v0 + 1.2 + (vf - 0.4 - v0 - 1.2) * f
                    main.append(G.box(f"{g}_joint{s}{i}{j}", ue - 0.08, ue + 0.08, v - 0.07, v + 0.07, z0, z1, "ab_core"))
        # ---- the front: an ivory archivolt on bronze imposts, dark foot blocks, the bronze keystone that holds a lamp
        main.append(G.band(f"{g}_arch", vf - 0.12, vf + 0.36, ri - 0.02, ro + 0.28, "ab_ivory_b", legs=G.floor))
        for s in (-1, 1):
            um = s * (ri + ro + 0.26) / 2
            hw = (ro + 0.26 - ri) / 2 + 0.16
            main.append(G.box(f"{g}_impost{s}", um - hw, um + hw, vf - 0.2, vf + 0.5, zs - 0.45, zs + 0.3, "ab_trim"))
            main.append(G.box(f"{g}_foot{s}", um - hw - 0.1, um + hw + 0.1, vf - 0.3, vf + 0.62, 0.0, G.floor + 1.9, "ab_base_dk"))
            for i in range(4):                             # corner guards on the jambs' inner edges: yellow / black
                z = G.floor + 2.0 + 0.62 * i
                main.append(G.box(f"{g}_guard{s}{i}", s * ri - 0.14, s * ri + 0.14, vf + 0.3, vf + 0.44, z, z + 0.62, "hz_y" if i % 2 else "hz_k"))
        zk = zs + ri
        main.append(G.box(f"{g}_key", -0.95, 0.95, vf - 0.2, vf + 0.75, zk - 0.45, zk + 1.75, "ab_trim"))
        lp = G.P(0.0, vf + 0.82, zk + 0.45)
        broken = DAMAGED and G.i == 0
        if broken:                                         # a dark stub, a shard of its globe; its effect point stays, tiny
            main.append(tube(f"{g}_lamp", tuple(lp - G.out * 0.3), tuple(lp + G.out * 0.05), 0.3, "ab_base_dk", 6))
        else:
            main.append(K.ball(f"{g}_lamp", tuple(lp), 0.52, "lamp", 8))
        anchors.append((f"fx_light_{G.i}", tuple(lp + G.out * 0.3), 0.05 if broken else 1.0))
        if G.main:
            # ---- the soldiers' gate: a dark lining through the porch and the hall behind it inside the drum, the
            # signal lamps on the jambs, the hall's lights (the "glow" node)
            vb = C[1] - DOOR["back"]                       # the hall's back wall (v)
            main.append(G.block(f"{g}_hall", vb, v0, "ab_hall", top=zs + ro + 0.2))
            main.append(G.band(f"{g}_lining", vb + 0.05, vf - 0.5, ri - 0.07, ri + 0.02, "ab_hall", legs=0.0))
            main.append(G.box(f"{g}_back", -ro, ro, vb - 0.8, vb, 0.0, zs + ro + 0.2, "ab_hall"))
            for i, s in enumerate((1, -1)):                # (+u = east for the south gate: fx_work_0 is the west one)
                p = G.P(-s * (ri + 0.78), vf + 0.42, 10.6)
                main.append(G.box(f"work{i}_socket", -s * (ri + 0.78) - 0.52, -s * (ri + 0.78) + 0.52, vf + 0.3, vf + 0.52, 9.9, 11.3, "ab_trim_dk"))
                main.append(K.ball(f"work{i}_lens", tuple(G.P(-s * (ri + 0.78), vf + 0.55, 10.6)), 0.4, "ab_lens", 8))
                anchors.append((f"fx_work_{i}", tuple(p), 0.8))
            for i, v in enumerate((v0 - 3.0, v0 + 2.6, v0 + 6.4)):         # bronze hoops under the vault
                main.append(G.band(f"{g}_inhoop{i}", v - 0.3, v + 0.3, ri - 0.24, ri - 0.02, "ab_pole", legs=0.0))
            x = DOOR["x"]
            yb = DOOR["back"]
            lit = [(K.box("glow_hall_strip", x - 2.0, x + 2.0, yb - 4.6, yb - 3.2, zs + ri - 0.6, zs + ri - 0.25, "ab_hall"), "GLOW_bay", LAMP_RGB, 2.5),
                   (K.box("glow_hall_panel", x - 3.2, x + 3.2, yb - 0.26, yb - 0.02, 1.6, 6.2, "ab_hall"), "GLOW_window", WARM_RGB, 1.2)]
            for s in (-1, 1):
                xa, xb = sorted((x + s * (ri - 0.26), x + s * (ri - 0.05)))
                sconce = K.box(f"glow_hall_sconce{s}", xa, xb, yb - 6.6, yb - 5.0, 2.8, 4.9, "ab_hall")
                lit.append((sconce, "GLOW_window", WARM_RGB, 1.2))
            lit.append((HS.ballast("glow_ballast", (x, yb + 0.5, 3.0), (0.0, 1.0, 0.0), 8, 0.5, "ab_hall"), "GLOW_window", WARM_RGB, 1.2))
            glow = []
            for o, mat, rgb, k in lit:
                o.data.materials.clear()
                o.data.materials.append(HF.glow_material(mat, rgb, k))
                glow.append(o)
            moving.append((glow, "glow", (0.0, 0.0, 0.0), None))
        else:
            # ---- a closed gate: a raised floor with a step and a hazard edge, two bronze leaves with stiffeners and
            # a lit slit each under a grilled lunette
            main.append(G.box(f"{g}_floor", -ro, ro, v0, vf + 0.9, 0.0, PLINTH, "ab_base"))
            main.append(G.box(f"{g}_step", -ri - 0.4, ri + 0.4, vf + 0.9, vf + 1.8, 0.0, PLINTH * 0.5, "ab_base"))
            for i in range(6):
                u0 = -ri + 2 * ri * i / 6
                main.append(G.box(f"{g}_hz{i}", u0, u0 + 2 * ri / 6, vf + 0.76, vf + 0.92, PLINTH - 0.32, PLINTH + 0.04, "hz_y" if i % 2 else "hz_k"))
            vd = v0 + 1.5
            main.append(G.box(f"{g}_back", -ro, ro, v0 - 0.3, vd, 0.0, zs + ro, "ab_hall"))
            main.append(G.band(f"{g}_lining", vd - 0.05, vf - 0.5, ri - 0.07, ri + 0.02, "ab_hall", legs=PLINTH))
            for s in (-1, 1):
                ua, ub = sorted((s * 0.07, s * (ri - 0.1)))
                main.append(G.box(f"{g}_leaf{s}", ua, ub, vd, vd + 0.3, PLINTH, zs + 0.2, "ab_gate"))
                for i, z in enumerate((PLINTH + 1.0, 5.6, 9.4)):
                    main.append(G.box(f"{g}_leaf{s}_st{i}", ua + 0.2, ub - 0.2, vd + 0.3, vd + 0.5, z, z + 0.42, "ab_trim"))
                uw = s * ri * 0.5
                main.append(G.box(f"{g}_leaf{s}_win", uw - 0.9, uw + 0.9, vd + 0.3, vd + 0.4, 10.6, 11.7, "win_lit"))
                main.append(G.box(f"{g}_leaf{s}_handle", s * 0.5 - 0.14, s * 0.5 + 0.14, vd + 0.3, vd + 0.62, 6.5, 8.0, "door_fr"))
            main.append(G.band(f"{g}_lunette", vd, vd + 0.25, 0.0, ri - 0.08, "ab_trim_dk"))
            for i in range(5):
                b = math.radians(30.0 + 30.0 * i)
                main.append(beam(f"{g}_lunette_bar{i}", tuple(G.P(0.0, vd + 0.32, zs + 0.2)), tuple(G.P((ri - 0.3) * math.cos(b), vd + 0.32, zs + (ri - 0.3) * math.sin(b))),
                                 0.22, 0.18, "ab_trim"))


# ------------------------------------------------------------------------------------------------
# The fan, built into the dome: a round cowl tilted at the game camera


def cowl(main, moving, anchors):
    S = DOME_S
    t = S.t_of(COWL["r"])
    B, A = S.S(t, COWL["az"]), S.N(t, COWL["az"])
    r = COWL["radius"]
    hint = (A.cross(Vector((0.0, 0.0, 1.0)))).normalized()
    rv = lambda name, prof, mat, segs=28: HS.revolve(name, B, A, prof, mat, segs, hint=hint)
    main.append(rv("cowl_flange", [(r - 0.1, -0.9), (r + 0.95, -0.9), (r + 0.95, 0.1), (r + 0.45, 0.42), (r - 0.1, 0.42)], "ab_stone_b"))
    main.append(rv("cowl_wall", [(r - 0.62, -1.7), (r, -1.7), (r, 2.1), (r - 0.2, 2.5), (r - 0.62, 2.5)], "ab_trim"))
    main.append(rv("cowl_lip", [(r - 0.78, 2.15), (r + 0.24, 2.15), (r + 0.24, 2.72), (r - 0.78, 2.72)], "ab_trim_dk"))
    main.append(rv("cowl_well", [(0.0, 0.25), (r - 0.6, 0.25), (r - 0.6, 0.4), (0.0, 0.4)], "duct_dk"))
    side = A.cross(hint).normalized()
    for k, a in enumerate((0.0, 60.0, 120.0)):             # the stator: three struts under the rotor
        d = hint * math.cos(math.radians(a)) + side * math.sin(math.radians(a))
        main.append(beam(f"cowl_strut{k}", tuple(B + A * 0.75 - d * (r - 0.65)), tuple(B + A * 0.75 + d * (r - 0.65)), 0.42, 0.3, "slat"))
    for k, a in enumerate((45.0, 135.0)):                  # the guard: two bars across the mouth, a ring on them
        d = hint * math.cos(math.radians(a)) + side * math.sin(math.radians(a))
        main.append(beam(f"cowl_guard{k}", tuple(B + A * 2.62 - d * (r - 0.3)), tuple(B + A * 2.62 + d * (r - 0.3)), 0.24, 0.2, "ab_trim"))
    main.append(rv("cowl_guard_ring", [(r * 0.5, 2.52), (r * 0.5 + 0.22, 2.52), (r * 0.5 + 0.22, 2.74), (r * 0.5, 2.74)], "ab_trim", 20))
    for k in range(10):                                    # bolts round the flange
        a = math.radians(36.0 * k + 18.0)
        d = hint * math.cos(a) + side * math.sin(a)
        main.append(BC.bolt(f"cowl_b{k}", B + d * (r + 0.6) + A * 0.3, A, 0.3, 0.22, "ab_trim"))
    rr = r - 0.82
    parts = BC.rotor("fan_0", 6, 0.8, rr, 1.15, 1.95, 0.16, 28.0, "blade", hub=(0.85, -0.3, 0.3, 0.75), tips=0.5)
    parts.append(HS.ballast("fan_0_ballast", (0.0, 0.0, -0.2), (0.0, 0.0, 1.0), 6, 0.5, "duct_dk"))
    moving.append((parts, "fan_0", tuple(B + A * 1.55), tuple(A)))
    anchors.append(("fx_vent_0", tuple(B + A * 3.1), 0.6))
    log(f"cowl: the fan's shaft at ({B.x:.1f}, {B.y:.1f}, {B.z:.1f}), looks {math.degrees(math.atan2(A.y, A.x)):.0f} deg, {math.degrees(math.asin(A.z)):.0f} deg up; {2 * rr:.1f} px across")


# ------------------------------------------------------------------------------------------------
# The comms tower at the hall's back: a slim shaft, a gallery, a ribbed cap with the beacon


def tower(main, moving, anchors):
    T = polar(C, TOWER["dist"], TOWER["az"])
    r, ze = TOWER["r"], TOWER["eaves"]
    main.append(K.cyl("tower_foot", T, r + 0.75, 0.0, 2.4, "ab_base_dk", 24, r + 0.35))
    main.append(K.cyl("tower_core", T, r - 0.02, 2.0, ze, "ab_core", 24))
    # stone drums between bronze rings, with real joints
    cuts = (2.4, 12.6, 13.4, 24.4, 25.2, 34.6, 35.4, ze)
    for i in range(0, len(cuts), 2):
        for k in range(8):
            a0, a1 = 45.0 * k + 22.5, 45.0 * (k + 1) + 22.5
            sh = DrumShell(T, r)
            sh.Z0, sh.Z1 = cuts[i + 1], cuts[i]
            sh.D = cuts[i + 1] - cuts[i]
            main.append(BC.plate(f"tower_pl{i}_{k}", sh, 0.02, 0.98, a0, a1, 0.26, 0.45, "ab_stone" if (k + i // 2) % 3 else "ab_stone_b", na=2, nt=1, gap=0.4))
    for i, z in enumerate((12.6, 24.4, 34.6)):
        main.append(ring(f"tower_ring{i}", [(r - 0.1, z), (r + 0.5, z), (r + 0.62, z + 0.4), (r + 0.5, z + 0.8), (r - 0.1, z + 0.8)], "ab_trim", 24, c=T))
    # lit slits in two tiers on the four sides, rungs up the north-west side
    for i, z in enumerate((17.0, 28.4)):
        for k in range(4):
            a = 90.0 * k + 45.0 * (i % 2) + TOWER["az"] - 180.0
            main.append(obox(f"tower_slit{i}{k}_f", polar(T, r + 0.28, a), a + 90.0, 0.62, 0.08, z - 0.3, z + 3.3, "ab_trim_dk"))
            main.append(obox(f"tower_slit{i}{k}", polar(T, r + 0.34, a), a + 90.0, 0.36, 0.08, z, z + 3.0, "win_lit"))
    az = TOWER["az"] + 62.0
    ux, uy = unit(az)
    for k in range(int((ze - 3.0) / 1.5)):
        z = 3.2 + 1.5 * k
        p = (T[0] + ux * (r + 0.55), T[1] + uy * (r + 0.55))
        main.append(beam(f"tower_rung{k}", (p[0] + uy * 0.7, p[1] - ux * 0.7, z), (p[0] - uy * 0.7, p[1] + ux * 0.7, z), 0.18, 0.18, "rail"))
    # the gallery: a bronze cornice, a low parapet ring
    main.append(ring("tower_gallery", [(r - 0.1, ze), (r + 0.55, ze), (r + 1.05, ze + 0.55), (r + 1.05, ze + 1.15), (r - 0.1, ze + 1.15)], "ab_trim", 24, c=T))
    main.append(ring("tower_parapet", [(r + 0.72, ze + 1.15), (r + 1.0, ze + 1.15), (r + 1.0, ze + 2.0), (r + 0.72, ze + 2.0)], "ab_trim_dk", 24, c=T))
    # the cap: a stone drum, a dome of eight house-colour gores between bronze ribs, a bronze collar, the beacon
    zc = ze + 1.15
    main.append(K.cyl("tower_cap_drum", T, r - 0.5, zc, zc + 1.0, "ab_stone", 24))
    rc, hc = r - 0.3, TOWER["cap"]
    z0 = zc + 1.0
    prof = [(rc * math.cos(math.pi / 2 * j / 6), z0 + hc * math.sin(math.pi / 2 * j / 6)) for j in range(6)]
    main.append(K.lathe("tower_cap_core", T, prof + [(0.9, z0 + hc * 0.985)], "ab_core", 24))

    class Cap:
        D = 6.0

        def S(self, t, ang, lift=0.0):
            b = math.pi / 2 * (1.0 - t)
            a = math.radians(ang)
            rr, zz = (rc + lift) * math.cos(b), z0 + (hc + lift) * math.sin(b)
            return Vector((T[0] + rr * math.cos(a), T[1] + rr * math.sin(a), zz))
    cap = Cap()
    for k in range(8):
        a0, a1 = 45.0 * k + 5.5, 45.0 * (k + 1) - 5.5
        gore = BC.plate(f"tower_gore{k}", cap, 0.16, 0.985, a0, a1, 0.2, 0.4, "HOUSE", na=3, nt=5)
        main.append(K.house(gore, 0.8 if not DAMAGED else 0.6))
        pts = [cap.S(t, 45.0 * k) for t in (0.14, 0.35, 0.55, 0.75, 0.9, 1.0)]
        nrm = [(p - Vector((T[0], T[1], z0))).normalized() for p in pts]
        main.append(ribbon(f"tower_cap_rib{k}", pts, nrm, [(-0.3, 0.0), (0.3, 0.0), (0.3, 0.5), (-0.3, 0.5)], "ab_trim"))
    zt = z0 + hc
    main.append(K.cyl("tower_collar", T, 1.1, zt - 0.5, zt + 0.25, "ab_trim", 12, 0.85))
    main.append(K.cyl("tower_lamp_socket", T, 0.6, zt + 0.2, zt + 0.7, "ab_trim_dk", 10))
    if DAMAGED:
        main.append(K.cyl("tower_beacon", T, 0.3, zt + 0.7, zt + 0.95, "ab_base_dk", 6))
    else:
        main.append(K.ball("tower_beacon", (T[0], T[1], zt + 1.15), 0.62, "red", 10))
    anchors.append(("fx_beacon_0", (T[0], T[1], zt + 1.2), 0.05 if DAMAGED else 0.6))
    # a whip aerial and a small aerial yoke on the gallery
    ax, ay = unit(TOWER["az"] + 150.0)
    wp = (T[0] + ax * (r + 0.86), T[1] + ay * (r + 0.86))
    if DAMAGED:
        main.append(tube("tower_whip", (wp[0], wp[1], ze + 1.9), (wp[0] + ax * 2.2, wp[1] + ay * 2.2, ze + 6.6), 0.1, "steel_dk", 5, 0.05))
    else:
        main.append(tube("tower_whip", (wp[0], wp[1], ze + 1.9), (wp[0], wp[1], ze + 13.0), 0.1, "steel_dk", 5, 0.05))
    main.append(K.cyl("tower_whip_foot", wp, 0.26, ze + 1.9, ze + 2.6, "door_fr", 6))
    bx, by = unit(TOWER["az"] - 140.0)
    yp = (T[0] + bx * (r + 0.86), T[1] + by * (r + 0.86))
    main.append(tube("tower_yoke_post", (yp[0], yp[1], ze + 1.9), (yp[0], yp[1], ze + 4.6), 0.14, "rail", 6))
    for i in range(3):
        z = ze + 3.0 + 0.7 * i
        w = 1.3 - 0.3 * i
        main.append(beam(f"tower_yoke{i}", (yp[0] - by * w, yp[1] + bx * w, z), (yp[0] + by * w, yp[1] - bx * w, z), 0.12, 0.12, "rail"))
    log(f"tower: at ({T[0]:.1f}, {T[1]:.1f}), {zt + 1.8:.1f} px to the beacon's top")


# ------------------------------------------------------------------------------------------------
# Human-scale fittings on the flank the camera sees


def fittings(main, moving, anchors):
    S = DOME_S
    # ---- the service door in the south-west bay: a step with a hazard edge, a lamp, the unit number over it
    lamp = BC.door(main, "sdoor", polar(C, R + 0.3, DOOR_AZ), DOOR_AZ, PLINTH, 2.5, 4.9)
    anchors.append(("fx_light_3", lamp, 0.6))
    BC.stencil(main, "num", WallText(DOOR_AZ, R + 0.28, 13.6), "01", 1.5 * (1.45 + 1.0) / 2, 0.0, 1.5, 2.5, 0.2)
    BC.warning_plate(main, "sdoor_warn", polar(C, R + 0.3, DOOR_AZ + 7.4), DOOR_AZ + 7.4, PLINTH + 3.3, 1.2)
    # ---- the ladder: up the wall, over the cornice, up the dome to a hatch
    ds = math.degrees(0.75 / R)
    pa, pb = [], []
    for a, lst in ((LADDER_AZ - ds, pa), (LADDER_AZ + ds, pb)):
        for (rr, z) in ((R + 0.95, PLINTH + 1.5), (R + 0.95, FRIEZE[1] - 0.6), (R + 1.95, FRIEZE[1] + 0.3), (R + 1.95, CORNICE + 0.5)):
            lst.append(polar(C, rr, a, z))
        for t in (0.93, 0.8, 0.68, 0.56):
            lst.append(tuple(S.S(t, a, 0.75)))
    BC.ladder(main, "ladder", pa, pb)
    for i, z in enumerate((4.5, 10.0, 15.5)):              # stand-offs
        for a in (LADDER_AZ - ds, LADDER_AZ + ds):
            main.append(beam(f"ladder_st{i}{a > LADDER_AZ}", polar(C, R + 0.3, a, z), polar(C, R + 0.95, a, z), 0.2, 0.2, "rail"))
    hp, hn = S.S(0.47, LADDER_AZ), S.N(0.47, LADDER_AZ)
    main.append(tube("hatch", tuple(hp - hn * 0.2), tuple(hp + hn * 0.7), 1.5, "ab_stone_b", 12))
    main.append(HS.revolve("hatch_ring", hp + hn * 0.45, hn, [(1.5, 0.0), (1.75, 0.0), (1.75, 0.3), (1.5, 0.3)], "hz_y", 12))
    main.append(tube("hatch_lid", tuple(hp + hn * 0.7), tuple(hp + hn * 0.95), 1.26, "door", 12))
    e = hn.cross(Vector((0, 0, 1))).normalized()
    main.append(beam("hatch_bar", tuple(hp + hn * 1.1 - e * 0.8), tuple(hp + hn * 1.1 + e * 0.8), 0.2, 0.2, "door_fr"))
    # ---- louvred vents low in three bays, a conduit along the wall's foot from the door to a junction box
    for i, a in enumerate((191.25, 146.25, 56.25)):
        main.extend(K.vent(f"vent{i}", polar(C, R + 0.3, a), a + 90.0, 1.5, 4.2, 6.8, 0.5, 3, "ab_trim_dk"))
    az = [DOOR_AZ - 6.5 - 6.0 * i for i in range(5)]
    pts = [polar(C, R + 0.95, a, PLINTH + 0.55) for a in az]
    main.extend(K.pipe("conduit", pts, 0.26, "rubber", 6))
    for i, a in enumerate(az[1::2]):
        main.append(obox(f"conduit_clamp{i}", polar(C, R + 0.85, a), a, 0.42, 0.32, PLINTH, PLINTH + 0.95, "door_fr"))
    jb = az[-1] - 1.4
    main.append(obox("jbox", polar(C, R + 0.62, jb), jb, 0.42, 0.9, PLINTH + 0.2, PLINTH + 2.6, "door_fr"))
    main.append(obox("jbox_lid", polar(C, R + 1.08, jb), jb, 0.05, 0.7, PLINTH + 0.5, PLINTH + 2.3, "steel_dk"))


# ------------------------------------------------------------------------------------------------
# The eagle


def eagle(main, moving, anchors):
    n0 = len(main)
    EG.eagle(main, moving, anchors, EAGLE, hall_top, BROKEN if DAMAGED else None, log=log)
    # the fit, measured: what of the wings and the tail stands below the roof's envelope under it (hall_top: the
    # crown, the dome with its ribs, the cowl, the gates' roofs, each with a little room - by more than 0.15 px
    # sideways too: its upright sides are no depths), and how near they come to the tower's wall
    tw = polar(C, TOWER["dist"], TOWER["az"])
    under, deepest, total, gap, by = 0, 0.0, 0, 99.0, {}
    for o_ in main[n0:]:
        if o_.name.startswith(("eagle_wing", "eagle_tail")):
            for v in o_.data.vertices:
                total += 1
                dt = math.hypot(v.co.x - tw[0], v.co.y - tw[1]) - TOWER["r"]
                if dt < 1.6:                               # (inside hall_top's room round the tower)
                    gap = min(gap, dt)
                    continue
                d = min(hall_top(v.co.x + ex, v.co.y + ey) for ex, ey in ((0.0, 0.0), (0.15, 0.0), (-0.15, 0.0), (0.0, 0.15), (0.0, -0.15))) - v.co.z
                if d > 0.0:
                    under += 1
                    by[o_.name] = max(by.get(o_.name, 0.0), d)
                    deepest = max(deepest, d)
    log(f"eagle: of the wings' and the tail's {total} vertices {under} are below the roof's envelope"
        + (f" (the deepest {deepest:.2f} px: {', '.join(f'{k} {v:.1f}' for k, v in sorted(by.items(), key=lambda e: -e[1])[:6])})" if under else "")
        + (f"; the nearest to the tower's wall {gap:.2f} px" if gap < 99.0 else "; none within 1.6 px of the tower's wall"))


def cloth(name, length, h, t0, t1, shade, nx=6):
    """A flag's strip about its hinge (the local origin; x along the cloth, z up): two sheets back to back, each a row
    of nx flat quads (sheets, not a box: the simplified model thins every node's mesh to a third)."""
    bm = bmesh.new()
    for side in (-1, 1):
        cols = []
        for i in range(nx + 1):
            f = i / nx
            cols.append((bm.verts.new((length * f, side * 0.07, -h / 2)), bm.verts.new((length * f, side * 0.07, -h / 2 + h * (t0 + (t1 - t0) * f)))))
        for a, b in zip(cols[:-1], cols[1:]):
            bm.faces.new((a[0], b[0], b[1], a[1]))
    o = new_obj(name, bm, "HOUSE")
    for p in o.data.polygons:
        if p.normal.y * p.center.y < 0:
            p.flip()
    return K.house(o, shade)


def flags(main, moving, anchors):
    if BODY_ONLY:
        return
    F = FLAG
    for k, (x, y) in enumerate(POLES):
        bent = DAMAGED and k == BENT_POLE
        main.append(K.cyl(f"pole{k}_socket", (x, y), 0.75, 0.0, 1.5, "ab_base_dk", 10, 0.55))
        if bent:
            zb = F["z0"] + F["h"] * 0.6
            tip = (x + 3.2, y - 1.0, zb + 3.0)
            main.append(tube(f"pole{k}", (x, y, 0.0), (x, y, zb), 0.32, "ab_pole", 8, 0.28))
            main.append(tube(f"pole{k}_bent", (x, y, zb - 0.1), tip, 0.28, "ab_pole", 8, 0.22))
            main.append(K.ball(f"pole{k}_finial", (tip[0] + 0.3, tip[1] - 0.1, tip[2] + 0.28), 0.5, "ab_trim", 8))
            main.append(K.cyl(f"pole{k}_ring0", (x, y), 0.44, F["z0"] + 0.14, F["z0"] + 0.46, "ab_trim", 8))
        else:
            main.append(tube(f"pole{k}", (x, y, 0.0), (x, y, F["top"]), 0.32, "ab_pole", 8, 0.22))
            main.append(K.ball(f"pole{k}_finial", (x, y, F["top"] + 0.42), 0.5, "ab_trim", 8))
            for i, z in enumerate((F["z0"] + 0.3, F["z0"] + F["h"] - 0.3)):
                main.append(K.cyl(f"pole{k}_ring{i}", (x, y), 0.44, z - 0.16, z + 0.16, "ab_trim", 8))
        yaw = WIND
        hinge = Vector((x + 0.32 * math.cos(math.radians(yaw)), y + 0.32 * math.sin(math.radians(yaw)), F["z0"] + F["h"] / 2))
        for i in range(F["n"]):
            yaw += F["wave"][i]
            if bent:
                o = cloth(f"flag{k}_{i}", F["strip"] + 0.04, F["h"], TORN[i], TORN[i + 1], 0.50 if i % 2 else 0.42)
            else:
                o = cloth(f"flag{k}_{i}", F["strip"] + 0.04, F["h"], 1.0, 1.0, 0.92 if i % 2 else 0.84)
            opt = dict(yaw=yaw)
            if i:
                opt["parent"] = f"flag_{k}_{i - 1}"
            moving.append(([o], f"flag_{k}_{i}", tuple(hinge), (0, 0, 1), opt))
            hinge = hinge + Vector((math.cos(math.radians(yaw)), math.sin(math.radians(yaw)), 0.0)) * F["strip"]


# ------------------------------------------------------------------------------------------------
# Lamp posts, sand, rubble


def lamps(main, moving, anchors):
    if BODY_ONLY:
        return
    for i, p in enumerate(((-10.4, -12.4), (20.4, -12.6), (30.6, 4.2), (-11.2, 16.0))):
        lamp_post(main, anchors, f"lamp{i}", p, 0.0, 6.2 if i < 2 else 5.4, f"fx_light_{i + 4}")


def yard(main, moving, anchors):
    """The service yard west of the hall (where the owner's fan unit stood): a paved pad, a floodlight mast that
    lights the gate (work lamps), supply crates and drums, a cable from the hall's junction box."""
    if BODY_ONLY:
        return
    x0, x1, y0, y1 = YARD
    main.append(K.box("yard_pad", x0, x1, y0, y1, 0.0, 0.3, "ab_base", 0.1))
    for i in range(1, 3):
        x = x0 + (x1 - x0) * i / 3
        main.append(K.box(f"yard_joint_x{i}", x - 0.07, x + 0.07, y0 + 0.2, y1 - 0.2, 0.26, 0.34, "ab_base_dk"))
    main.append(K.box("yard_joint_y", x0 + 0.2, x1 - 0.2, (y0 + y1) / 2 - 0.07, (y0 + y1) / 2 + 0.07, 0.26, 0.34, "ab_base_dk"))
    # the mast: four legs leaning in, braces, a head with two floodlights
    mx, my, h = MAST
    b0, b1 = 1.25, 0.5
    main.append(K.box("mast_foot", mx - b0 - 0.3, mx + b0 + 0.3, my - b0 - 0.3, my + b0 + 0.3, 0.3, 0.9, "ab_base_dk", 0.1))
    corners = ((-1, -1), (1, -1), (1, 1), (-1, 1))
    for i, (sx, sy) in enumerate(corners):
        main.append(beam(f"mast_leg{i}", (mx + sx * b0, my + sy * b0, 0.9), (mx + sx * b1, my + sy * b1, h), 0.24, 0.24, "ab_pole"))
    lv = [0.9 + (h - 0.9) * f for f in (0.0, 0.3, 0.58, 0.82, 1.0)]
    for j, (za, zb) in enumerate(zip(lv[:-1], lv[1:])):
        ka, kb = b0 + (b1 - b0) * (za - 0.9) / (h - 0.9), b0 + (b1 - b0) * (zb - 0.9) / (h - 0.9)
        for i, ((sx, sy), (tx, ty)) in enumerate(zip(corners, corners[1:] + corners[:1])):
            a_, b_ = ((sx, sy), (tx, ty)) if (i + j) % 2 else ((tx, ty), (sx, sy))
            main.append(beam(f"mast_brace{j}{i}", (mx + a_[0] * ka, my + a_[1] * ka, za), (mx + b_[0] * kb, my + b_[1] * kb, zb), 0.14, 0.14, "ab_pole"))
            main.append(beam(f"mast_ring{j}{i}", (mx + sx * kb, my + sy * kb, zb), (mx + tx * kb, my + ty * kb, zb), 0.16, 0.16, "ab_pole"))
    main.append(K.box("mast_head", mx - 1.3, mx + 1.3, my - 0.5, my + 0.5, h, h + 0.4, "ab_trim_dk"))
    for i, (dx, aim) in enumerate(((-0.75, -18.0), (0.75, 4.0))):       # the two floodlights look east along the hall's front
        ax, ay = unit(aim)
        c = Vector((mx + dx, my, h + 1.15))
        d = Vector((ax, ay, -0.42)).normalized()
        main.append(beam(f"flood{i}_box", tuple(c - d * 0.55), tuple(c + d * 0.55), 1.1, 1.0, "ab_lamp_box"))
        main.append(beam(f"flood{i}_lens", tuple(c + d * 0.55), tuple(c + d * 0.66), 0.86, 0.76, "lamp"))
        main.append(beam(f"flood{i}_yoke", (c.x, c.y, h + 0.4), (c.x, c.y, h + 0.75), 0.2, 0.2, "ab_pole"))
    anchors.append(("fx_light_8", (mx + 0.5, my - 0.2, h + 1.0), 1.0))
    # crates and drums on the pad
    for i, (cx, cy, ang, hl, hw, hh, z0) in enumerate(((x0 + 3.2, y1 - 2.6, 8.0, 1.9, 1.4, 2.2, 0.3), (x0 + 6.9, y1 - 2.3, -6.0, 1.5, 1.3, 1.9, 0.3),
                                                      (x0 + 3.5, y1 - 2.7, 20.0, 1.4, 1.1, 1.6, 2.5))):
        main.append(obox(f"crate{i}", (cx, cy), ang, hl, hw, z0, z0 + hh, "ab_crate", 0.06))
        ux, uy = unit(ang)
        for k_, t in enumerate((-0.6, 0.6)):
            main.append(obox(f"crate{i}_b{k_}", (cx + ux * hl * t, cy + uy * hl * t), ang, 0.16, hw + 0.07, z0 + 0.04, z0 + hh + 0.07, "door_fr"))
    for i, (cx, cy) in enumerate(((x1 - 2.2, y1 - 1.9), (x1 - 4.4, y1 - 1.6), (x1 - 3.2, y1 - 3.7))):
        main.append(K.cyl(f"drum{i}", (cx, cy), 0.95, 0.3, 2.9, "rust" if i != 1 else "ab_crate", 10))
        main.append(K.cyl(f"drum{i}_lid", (cx, cy), 0.78, 2.9, 2.97, "steel_dk", 10))
        for z in (1.15, 2.05):
            main.append(K.cyl(f"drum{i}_hoop{int(z * 10)}", (cx, cy), 1.0, z, z + 0.15, "steel_dk", 10))
    jb = polar(C, R + 1.1, DOOR_AZ - 6.5 - 24.0 - 1.4)
    main.extend(K.pipe("yard_cable", [(jb[0], jb[1], PLINTH + 0.3), (jb[0] - 1.6, jb[1] - 0.8, 0.22), (x1 + 0.6, my + 3.0, 0.22), (mx + 1.6, my + 1.2, 0.5), (mx + 0.9, my + 0.6, 1.1)],
                       0.2, "rubber", 6))


def sand(main, moving, anchors):
    """Sand banked against the hall: a slope from the ground up the plinth and the wall's foot, all round but the
    gates - higher where the wind piles it; heaps in the corners between the porches and behind the tower."""
    gaps = [(G.ang, math.degrees(math.asin(min(0.99, (G.ro + 1.6) / (R + 1.0))))) for G in GATE]
    prev = None
    faces = []
    n = 180
    for i in range(n + 1):
        a = 360.0 * i / n
        if any(abs((a - ga + 180.0) % 360.0 - 180.0) < w for ga, w in gaps) or abs((a - DOOR_AZ + 180.0) % 360.0 - 180.0) < 6.5:
            prev = None
            continue
        h = 1.25 + 0.85 * math.sin(math.radians(a * 3.0 + 40.0)) + 0.55 * math.sin(math.radians(a * 7.0 + 10.0)) + (0.9 if 20.0 < a < 110.0 else 0.0)
        h = max(0.35, h)
        out = 0.9 + 0.75 * h
        cur = [polar(C, R + 1.15 + out, a, 0.0), polar(C, R + 1.15 + out * 0.45, a, 0.42 * (PLINTH + h)), polar(C, R + 0.62, a, PLINTH + h)]
        if prev is not None:
            for j in range(2):
                faces.append([prev[j], cur[j], cur[j + 1], prev[j + 1]])
        prev = cur
    main.append(sheet("sand_bank", faces, "ab_sand", (C[0], C[1], -40.0)))
    drifts = [(polar(C, R + 2.4, -66.0), 3.4, 2.4, -66.0), (polar(C, R + 2.3, -23.0), 3.2, 2.2, -23.0), (polar(C, R + 2.2, -113.5), 2.4, 1.5, -113.5),
              (polar(polar(C, TOWER["dist"], TOWER["az"]), TOWER["r"] + 1.6, TOWER["az"] + 80.0), 3.4, 2.4, 0.0),
              (polar(polar(C, TOWER["dist"], TOWER["az"]), TOWER["r"] + 1.6, TOWER["az"] - 85.0), 3.0, 2.0, 0.0),
              (polar(C, R + 2.6, 24.0), 3.0, 2.0, 24.0)]
    for i, (p, r, h, a) in enumerate(drifts):
        along = (-math.sin(math.radians(a)), math.cos(math.radians(a)), 0.0)
        main.append(HS.revolve(f"drift{i}", (p[0], p[1], 0.0), (0.0, 0.0, 1.0), [(r, 0.0), (r * 0.84, h * 0.40), (r * 0.56, h * 0.78), (r * 0.2, h * 0.97), (0.0, h)],
                               "ab_sand", 12, squash=0.62, hint=along))


def rubble(main, moving, anchors):
    if not DAMAGED:
        return
    rnd = random.Random(1907)
    for i, (x, y, size, material) in enumerate(RUBBLE):
        on_path = abs(x - DOOR["x"]) <= DOOR["width"] / 2 + 0.4 and y < DOOR["front"]
        z0 = 0.25 if on_path else 0.0
        h = size * rnd.uniform(0.45, 0.8)
        if y < WALK_Y:                                     # on the walkable row: chips, nothing a soldier could stand on
            h = min(h, 0.17)
        yaw = rnd.uniform(0.0, math.pi)
        ca, sa = math.cos(yaw), math.sin(yaw)
        rings = []
        for zz, k in ((0.0, 1.0), (h, rnd.uniform(0.45, 0.8))):
            rg = []
            for (u, v) in ((-1, -1), (1, -1), (1, 1), (-1, 1)):
                du, dv = u * size * 0.5 * k * rnd.uniform(0.7, 1.15), v * size * 0.38 * k * rnd.uniform(0.7, 1.15)
                rg.append((x + du * ca - dv * sa, y + du * sa + dv * ca, z0 + zz * rnd.uniform(0.8, 1.0)))
            rings.append(rg)
        bm = bmesh.new()
        rings_solid(bm, rings)
        main.append(new_obj(f"rubble{i}", bm, material))


# ------------------------------------------------------------------------------------------------
# Checks: the plan lies in its cells, the walkable row is free, the soldiers' way is clear


def check_plan(main, moving, anchors):
    def world(parts, origin, axis, opt):
        yaw = math.radians((opt or {}).get("yaw", 0.0))
        c, s = math.cos(yaw), math.sin(yaw)
        q = Vector((0, 0, 1)).rotation_difference(Vector(axis).normalized()) if axis not in (None, "fixed") else None
        for o in parts:
            for v in o.data.vertices:
                p = Vector((v.co.x * c - v.co.y * s, v.co.x * s + v.co.y * c, v.co.z))
                if q is not None:
                    p = q @ p
                yield (origin[0] + p.x, origin[1] + p.y, origin[2] + p.z)
    pts = [(v.co.x, v.co.y, v.co.z, o.name) for o in main for v in o.data.vertices]
    for mv in moving:
        pts.extend((x, y, z, mv[1]) for (x, y, z) in world(mv[0], mv[2], mv[3], mv[4] if len(mv) > 4 else None))
    ex = [min(pts, key=lambda p: p[0]), max(pts, key=lambda p: p[0]), min(pts, key=lambda p: p[1]), max(pts, key=lambda p: p[1]), max(pts, key=lambda p: p[2])]
    log(f"plan x {ex[0][0]:.2f}..{ex[1][0]:.2f}, y {ex[2][1]:.2f}..{ex[3][1]:.2f}, {ex[4][2]:.1f} px high ({', '.join(e[3] for e in ex)}); "
        f"a soldier appears at ({SPAWN[0]:g}, {SPAWN[1]:g}), {SPAWN[1] - (C[1] - R):.1f} px behind the wall's face")
    bad = []
    if ex[0][0] < CELLS[0] - 0.5 or ex[1][0] > CELLS[1] + 0.5 or ex[2][1] < CELLS[2] - 0.5 or ex[3][1] > CELLS[3] + 0.5:
        bad.append("the plan reaches past its cells (Graphics: 3D would move it)")
    walk = [p for p in pts if p[1] < WALK_Y - 0.05 and p[2] > 0.45]
    if walk:
        bad.append(f"{len(walk)} vertices stand over the walkable row, e.g. {[(p[3], round(p[0], 1), round(p[1], 1), round(p[2], 1)) for p in walk[:3]]}")
    hw = DOOR["width"] / 2 - 0.3
    way = [(p[3], round(p[0], 1), round(p[1], 1), round(p[2], 1)) for p in pts
           if abs(p[0] - DOOR["x"]) < hw and DOOR["path_to"] < p[1] < DOOR["back"] - 0.4 and 0.45 < p[2] < DOOR["spring"] - 0.2]
    if way:
        bad.append(f"{len(way)} vertices in the soldiers' way, e.g. {way[:3]}")
    if not (DOOR["front"] < SPAWN[1] < DOOR["back"] and abs(SPAWN[0] - DOOR["x"]) < hw):
        bad.append("the soldiers' spawn point is not inside the hall")
    if bad:
        raise SystemExit("check_plan: " + "; ".join(bad))


# ------------------------------------------------------------------------------------------------
# This building's own surface, over building_common's shared layers and under its blown sand


def feathers(T, name, cur, rough_s, metal_s):
    """The feathers, drawn on their own coordinates ("feather_uv": x along the feather 0..1, y across it -1..1, z its
    kind - atreides_hawk.Batch): a bright shaft, fine barbs slanting back from it, roots dark with oxide, edges and
    tips worn bright, dust on the long feathers' outer halves (TIP_DUST) - and, with BARS, a hawk's bars across the
    flight and the tail feathers (the owner's eagle has none)."""
    opf, remap, mix, mixf, mul = T.opf, T.remap, T.mix, T.mixf, T.mul
    at = T.nodes.new("ShaderNodeAttribute")
    at.attribute_name = "feather_uv"
    sep = T.nodes.new("ShaderNodeSeparateXYZ")
    T.links.new(at.outputs["Vector"], sep.inputs[0])
    t, x, kind = sep.outputs["X"], sep.outputs["Y"], sep.outputs["Z"]
    on = remap(kind, 0.5, 0.9, 0.0, 1.0)
    ax = opf("ABSOLUTE", x)
    flight = mul(remap(kind, 0.5, 0.9, 0.0, 1.0), remap(kind, 1.6, 1.2, 0.0, 1.0))       # kind 1
    tailf = mul(remap(kind, 2.6, 2.9, 0.0, 1.0), remap(kind, 3.4, 3.1, 0.0, 1.0))        # kind 3
    # the roots: dark oxide where one feather lies under the next
    long_f = opf("MAXIMUM", flight, tailf)                       # (the small feathers - coverts, body - keep their own tone: 0.4)
    root = mul(mul(remap(t, 0.55, 0.06, 0.0, 1.0), on), remap(long_f, 0.0, 1.0, 0.4, 0.8))
    cur = mix(root, cur, T.rgb(PATINA))
    rough_s = mixf(mul(root, 0.8), rough_s, 0.7)
    # bars: three across a flight feather, a broad one before the tail's tip and two narrow ones
    fb = opf("FRACT", opf("ADD", opf("MULTIPLY", t, 3.6), opf("MULTIPLY", ax, 0.35)))
    bar = mul(mul(remap(opf("ABSOLUTE", opf("SUBTRACT", fb, 0.5)), 0.20, 0.10, 0.0, 1.0), remap(t, 0.30, 0.42, 0.0, 1.0)), flight)
    tb = opf("MAXIMUM", mul(remap(t, 0.70, 0.74, 0.0, 1.0), remap(t, 0.90, 0.86, 0.0, 1.0)),
             remap(opf("ABSOLUTE", opf("SUBTRACT", opf("FRACT", opf("MULTIPLY", t, 4.4)), 0.5)), 0.13, 0.07, 0.0, 1.0))
    bar = opf("MAXIMUM", bar, mul(mul(tb, remap(t, 0.22, 0.34, 0.0, 1.0)), tailf))
    if BARS:
        cur = mix(mul(bar, BARS), cur, T.rgb(PATINA))
        rough_s = mixf(mul(bar, BARS), rough_s, 0.66)
    # barbs: fine lines slanting back from the shaft, cut into the gloss and a little into the colour
    bb = opf("FRACT", opf("SUBTRACT", opf("MULTIPLY", t, 30.0), opf("MULTIPLY", ax, 5.0)))
    barb = mul(remap(opf("ABSOLUTE", opf("SUBTRACT", bb, 0.5)), 0.30, 0.48, 0.0, 1.0), mul(on, remap(ax, 0.06, 0.16, 0.0, 1.0)))
    cur = mix(mul(barb, 0.26), cur, T.rgb(PATINA))
    rough_s = mixf(mul(barb, 0.5), rough_s, 0.68)
    # the shaft and the worn rim: bright, smooth
    shaft = mul(remap(ax, 0.085, 0.025, 0.0, 1.0), mul(on, remap(t, 0.02, 0.2, 0.3, 1.0)))
    rim = mul(opf("MAXIMUM", remap(ax, 0.80, 0.97, 0.0, 1.0), remap(t, 0.90, 0.985, 0.0, 1.0)), on)
    w = opf("MAXIMUM", mul(shaft, 0.5), mul(rim, 0.5))
    cur = mix(w, cur, T.rgb(WORN))
    rough_s = mixf(w, rough_s, 0.24)
    metal_s = mixf(w, metal_s, 0.95)
    if TIP_DUST:                                                 # dust settled on the long feathers' outer halves, thicker to the tips
        td = mul(mul(remap(t, 0.45, 1.0, 0.0, 1.0), long_f), mul(remap(T.noise(11.0, 3.0, offset=141.0), 0.25, 0.7, 0.45, 1.0), TIP_DUST))
        cur = mix(td, cur, T.rgb(VEIL_RGB))
        rough_s = mixf(td, rough_s, 0.9)
        metal_s = mixf(mul(td, 0.8), metal_s, 0.0)
    return cur, rough_s, metal_s


def plumes(T, name, cur, rough_s):
    """The white feathers, drawn on their own coordinates: each a shade greyer where it comes out from under the
    next, a faint shaft, fine barbs in the gloss."""
    opf, remap, mix, mixf, mul = T.opf, T.remap, T.mix, T.mixf, T.mul
    at = T.nodes.new("ShaderNodeAttribute")
    at.attribute_name = "feather_uv"
    sep = T.nodes.new("ShaderNodeSeparateXYZ")
    T.links.new(at.outputs["Vector"], sep.inputs[0])
    t, x, kind = sep.outputs["X"], sep.outputs["Y"], sep.outputs["Z"]
    on = remap(kind, 0.5, 0.9, 0.0, 1.0)
    ax = opf("ABSOLUTE", x)
    root = mul(remap(t, 0.5, 0.04, 0.0, 1.0), on)
    cur = mix(mul(root, 0.55), cur, T.rgb(PLUME_ROOT))
    shaft = mul(remap(ax, 0.09, 0.03, 0.0, 1.0), mul(on, remap(t, 0.05, 0.25, 0.0, 1.0)))
    cur = mix(mul(shaft, 0.35), cur, T.rgb(PLUME_ROOT))
    bb = opf("FRACT", opf("SUBTRACT", opf("MULTIPLY", t, 30.0), opf("MULTIPLY", ax, 5.0)))
    barb = mul(remap(opf("ABSOLUTE", opf("SUBTRACT", bb, 0.5)), 0.30, 0.48, 0.0, 1.0), mul(on, remap(ax, 0.06, 0.16, 0.0, 1.0)))
    rough_s = mixf(mul(barb, 0.5), rough_s, 0.7)
    return cur, rough_s


def dust_and_sand(T, name, kind, ctx, cur, rough_s, metal_s, W):
    """This building's own dust and sand, over everything else: a thin dust FILM that takes colour and gloss (thicker
    in the recesses), sand LYING on what faces up, sand BANKED up the foot of what stands on the ground."""
    if name in NO_DUST:
        return cur, rough_s, metal_s
    k = min(1.0, W / 2.0)
    film, lie, bank = (w * k for w in DUSTING.get(kind, DUSTING_OTHER))
    remap, mix, mixf, mul, noise = T.remap, T.mix, T.mixf, T.mul, T.noise
    z, nz = ctx["pos"].outputs["Z"], ctx["nrm"].outputs["Z"]
    # (smooth plates stay smooth: the film is even, a little heavier in the recesses and in broad, soft patches)
    f = remap(noise(2.6, 2.0, offset=101.0), 0.30, 0.70, 0.55, 1.0)
    if kind not in ("bronze", "horn"):
        f = T.op("MAXIMUM", f, ctx["near"])
    f = mul(f, film)
    cur = mix(f, cur, T.rgb(VEIL_RGB))
    rough_s = mixf(f, rough_s, 0.9)
    metal_s = mixf(f, metal_s, 0.0)
    if lie:
        (z0, z1), (c0, c1) = LIE.get(kind, LIE_OTHER)
        m = mul(mul(remap(nz, z0, z1, 0.0, 1.0), remap(noise(5.5, 3.0, offset=105.0), c0, c1, 0.0, 1.0)), lie)
        if kind not in ("bronze", "horn"):                     # ... and in every corner it can settle in (not between the feathers)
            m = T.op("MAXIMUM", m, mul(mul(remap(nz, 0.35, 0.8, 0.0, 1.0), ctx["near"]), min(0.95, lie * 1.6)))
        cur = mix(m, cur, T.rgb(SAND))
        rough_s = mixf(m, rough_s, 0.95)
        metal_s = mixf(m, metal_s, 0.0)
    if bank:
        top = remap(noise(1.9, 2.0, offset=107.0), 0.30, 0.70, 1.8 * PX, 5.2 * PX)       # how high the sand stands here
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


def surface_extra(T, name, kind, ctx, cur, rough_s, metal_s, W):
    k = min(1.0, W / 2.0)
    nz = ctx["nrm"].outputs["Z"]
    if kind == "plume":
        # the eagle's white is as weathered as the hall's: each feather drawn, darker grime in the feathers' overlaps
        # and under the wings, pale dust washed down what stands upright (the film and the sand lying on its tops:
        # dust_and_sand)
        cur, rough_s = plumes(T, name, cur, rough_s)
        ov = T.mul(T.mul(ctx["near"], T.remap(T.noise(10.0, 3.0, offset=151.0), 0.25, 0.7, 0.45, 1.0)), 0.52 * k)
        cur = T.mix(ov, cur, T.rgb(OVERLAP))
        rough_s = T.mixf(ov, rough_s, 0.85)
        under = T.mul(T.remap(nz, 0.1, -0.6, 0.0, 1.0), T.mul(T.remap(T.noise(7.0, 3.0, offset=153.0), 0.25, 0.7, 0.5, 1.0), 0.5 * k))
        cur = T.mix(under, cur, T.rgb(OVERLAP))
        # run-off: what the dew washes down from the tops - long soft streaks down everything that stands or leans
        ws = T.remap(T.noise(20.0, 2.0, mapping=(1.0, 1.0, 0.05), offset=93.0), 0.44, 0.66, 0.0, 1.0)
        ws = T.mul(T.mul(ws, T.remap(nz, 0.78, 0.30, 0.0, 1.0)), 0.55 * k)
        cur = T.mix(ws, cur, T.rgb(RUNOFF))
        rough_s = T.mixf(ws, rough_s, 0.8)
    elif kind in ("ivory", "stone"):
        # bronze's run-off: thin green-brown streaks down the upright faces from the joints above, weak
        st = T.remap(T.noise(30.0, 2.0, mapping=(1.0, 1.0, 0.045), offset=91.0), 0.58, 0.70, 0.0, 1.0)
        st = T.mul(T.mul(st, ctx["upright"]), T.mul(T.remap(ctx["part_h"], 0.35, 1.0, 0.15, 1.0), 0.36 * k))
        cur = T.mix(st, cur, T.rgb(VERDIGRIS))
        rough_s = T.mixf(st, rough_s, 0.8)
        # pale dust washed down from every ledge: soft, long streaks
        ws = T.remap(T.noise(22.0, 2.0, mapping=(1.0, 1.0, 0.04), offset=93.0), 0.50, 0.70, 0.0, 1.0)
        ws = T.mul(T.mul(ws, ctx["upright"]), 0.44 * k)
        cur = T.mix(ws, cur, T.rgb(RUNOFF))
        rough_s = T.mixf(ws, rough_s, 0.78)
    elif kind == "bronze":
        cur, rough_s, metal_s = feathers(T, name, cur, rough_s, metal_s)
        # oxide where the rain never washes (what faces down); a breath of verdigris here and there in the recesses
        under = T.remap(nz, 0.2, -0.6, 0.0, 1.0)
        pat = T.mul(under, T.mul(T.remap(T.noise(9.0, 3.0, offset=81.0), 0.30, 0.70, 0.5, 1.0), 0.6 * k))
        cur = T.mix(pat, cur, T.rgb(PATINA))
        rough_s = T.mixf(pat, rough_s, 0.74)
        metal_s = T.mixf(pat, metal_s, 0.5)
        vg = T.mul(T.mul(ctx["near"], T.remap(T.noise(13.0, 3.0, offset=87.0), 0.58, 0.70, 0.0, 1.0)), 0.42 * k)
        cur = T.mix(vg, cur, T.rgb(VERDIGRIS))
        rough_s = T.mixf(vg, rough_s, 0.85)
        metal_s = T.mixf(vg, metal_s, 0.15)
        # cast and hand-finished, not machined: cloudy tone, fine streaks in the gloss
        dull = T.mul(T.remap(T.noise(5.5, 4.0, offset=85.0), 0.36, 0.64, 0.0, 1.0), 0.22 * k)
        cur = T.mix(dull, cur, T.rgb(tuple(0.6 * c + 0.4 * p for c, p in zip(V3.COL[name], PATINA))))
        rough_s = T.mixf(dull, rough_s, 0.6)
        rough_s = T.op("ADD", rough_s, T.remap(T.noise(60.0, 2.0, mapping=(1.0, 1.0, 0.08), offset=83.0), 0.3, 0.7, -0.06, 0.08))
    cur, rough_s, metal_s = dust_and_sand(T, name, kind, ctx, cur, rough_s, metal_s, W)
    if DAMAGED:
        cur, rough_s, metal_s = damage(T, name, kind, ctx, cur, rough_s, metal_s)
    return cur, rough_s, metal_s


def damage(T, name, kind, ctx, cur, rough_s, metal_s):
    """The damaged model's burns, over the dust (they are fresh): round every SCORCH point a ragged patch - burnt
    brown at its rim, soot black at its heart, matt; cracks through the ivory where it burnt."""
    opf, remap, mix, mixf, mul, noise = T.opf, T.remap, T.mix, T.mixf, T.mul, T.noise
    px = [opf("DIVIDE", ctx["pos"].outputs[a], PX) for a in "XYZ"]
    rag = remap(noise(8.0, 4.0, offset=131.0), 0.25, 0.75, -0.5, 0.5)
    rim = heart = None
    for (x, y, z, r) in SCORCH:
        d2 = None
        for q, c in zip(px, (x, y, z)):
            dq = opf("SUBTRACT", q, c)
            d2 = opf("MULTIPLY", dq, dq) if d2 is None else opf("ADD", d2, opf("MULTIPLY", dq, dq))
        d = opf("ADD", opf("SQRT", d2), opf("MULTIPLY", rag, r * 0.55))
        a, b = remap(d, r, 0.45 * r, 0.0, 1.0), remap(d, 0.62 * r, 0.22 * r, 0.0, 1.0)
        rim = a if rim is None else T.op("MAXIMUM", rim, a)
        heart = b if heart is None else T.op("MAXIMUM", heart, b)
    cur = mix(mul(rim, 0.9), cur, T.rgb(BURNT))
    cur = mix(mul(heart, 0.94), cur, T.rgb(SOOT_RGB))
    rough_s = mixf(mul(rim, 0.9), rough_s, 0.95)
    metal_s = mixf(mul(rim, 0.8), metal_s, 0.05)
    if kind in ("ivory", "stone"):                             # cracked through where it burnt, and a little all over
        vor = T.nodes.new("ShaderNodeTexVoronoi")
        vor.feature = "DISTANCE_TO_EDGE"
        vor.inputs["Scale"].default_value = 6.0
        T.links.new(T.geo.outputs["Position"], vor.inputs["Vector"])
        crack = mul(remap(vor.outputs["Distance"], 0.012, 0.05, 1.0, 0.0), remap(rim, 0.02, 0.4, 0.12, 1.0))
        cur = mix(crack, cur, T.rgb((0.060, 0.050, 0.040)))
    return cur, rough_s, metal_s


# ------------------------------------------------------------------------------------------------

_RF_MAT = BC.RF.mat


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


def export_lod(root, path, ratio):
    """reimagined_kit.export_lod with the simplified meshes' shading normals made anew. The full meshes carry custom
    normals (finish_node's weighted normals), and the Decimate modifier drags them along onto faces they were not
    made for: in the kit's simplified models a sixth to a half of the surface is shaded 37 deg or more off its face
    (here the path's top was lit like its sides: dark). So every node's mesh is collapsed as the kit does it, its
    custom normals are dropped, its edges are marked sharp by their angle again (32 deg, as finish_node) and the
    weighted normals are applied anew on the way out."""
    objs = V2.meshes_under(root)
    for o_ in objs:
        m = o_.modifiers.new("lod", "DECIMATE")
        m.decimate_type = "COLLAPSE"
        m.ratio = ratio
        m.use_collapse_triangulate = True
    bpy.context.view_layer.update()
    deps = bpy.context.evaluated_depsgraph_get()
    saved = [(o_, o_.data, bpy.data.meshes.new_from_object(o_.evaluated_get(deps), preserve_all_data_layers=True, depsgraph=deps)) for o_ in objs]
    tris = 0
    for o_, _, me in saved:
        o_.modifiers.remove(o_.modifiers["lod"])
        o_.data = me
        if "custom_normal" in me.attributes:
            me.attributes.remove(me.attributes["custom_normal"])
        me.set_sharp_from_angle(angle=math.radians(32.0))
        m = o_.modifiers.new("wn", "WEIGHTED_NORMAL")
        m.keep_sharp = True
        m.weight = 60
        tris += sum(len(p.vertices) - 2 for p in me.polygons)
    bpy.context.view_layer.update()
    V3.export_glb(root, path)                              # (export_apply: the weighted normals are applied on the way out)
    for o_, me0, me in saved:
        o_.modifiers.remove(o_.modifiers["wn"])
        o_.data = me0
        bpy.data.meshes.remove(me)
    log(f"exported {path} ({os.path.getsize(path) // 1024} KB, {tris} triangles)")
    return tris


RK.export_lod = export_lod

_UV_UNWRAP = V3.uv_unwrap
BAKE_SIZE = int(sys.argv[sys.argv.index("--bake-size") + 1]) if "--bake-size" in sys.argv else 2048


def uv_unwrap(objs, margin=0.003):
    """The kit's unwrap (smart projection, then packed), and then no face of the EAGLE keeps a picture too small to
    be baked. The projection cuts a small curved feather where its faces turn past the angle limit, and what it cuts
    off - the two little triangles at a scallop's tip, a quill's cap - can come out under a texel wide: no texel's
    middle lies in it, it is never baked, and it stays the atlas's black (in the game: black notches along the rows
    of white feathers). Such a face takes its good neighbour's picture instead, mirrored in their common edge: the
    edge's corners as they are there, its other corners on that neighbour's other corners (a triangle's third corner:
    between them) - the same texels per px as the neighbour, no corner twice (the game makes its tangents from the
    picture's coordinates). Only what could not be baked at all is touched (under 0.6 texels high or 1 texel in all:
    a thin picture of some size still gets its texels, and the bake's margin does the rest), and only on the open
    sheets (the scallops); the solid feathers' and the hall's faces are left as they were."""
    _UV_UNWRAP(objs, margin)
    fixed = 0
    for o_ in objs:
        me = o_.data
        ids = {i for i, m in enumerate(me.materials) if m is not None and m.name.startswith("ae_")}
        if not ids or me.uv_layers.active is None:
            continue
        bm = bmesh.new()
        bm.from_mesh(me)
        uvl = bm.loops.layers.uv.active

        def measure(f):
            """(the area, the smallest height) of the face's picture, in texels."""
            pts = [l[uvl].uv * BAKE_SIZE for l in f.loops]
            area, low = 0.0, 1e9
            for k in range(1, len(pts) - 1):
                a, b, c = pts[0], pts[k], pts[k + 1]
                ar = abs((b - a).cross(c - a)) / 2.0
                area += ar
                low = min(low, 2.0 * ar / max((b - a).length, (c - b).length, (a - c).length, 1e-9))
            return area, low

        def lost(f):
            area, low = measure(f)
            return area < 1.0 or low < 0.6
        done = set()
        # (the open sheets only - the small feathers that lie on the arm and the body: a face of theirs has an edge
        # no other face shares. The feathers that are solids keep their pictures: a thin one still shows the
        # feather's own colours, and a neighbour's picture would put its root's shade or its tip's dust elsewhere)
        faces = [f for f in bm.faces if f.material_index in ids and any(len(e.link_faces) == 1 for e in f.edges)]
        for _ in range(5):
            todo = [f for f in faces if f not in done and lost(f)]
            n = 0
            for f in todo:
                best = None
                for e in f.edges:
                    for g in e.link_faces:
                        if g is f or g.material_index != f.material_index or (g not in done and lost(g)):
                            continue
                        ga = measure(g)[0]
                        if ga >= 2.0 and (best is None or ga > best[0]):
                            best = (ga, g, e)
                if best is None:
                    continue
                g, e = best[1], best[2]
                guv = {l.vert: l[uvl].uv.copy() for l in g.loops}
                rest = [v_ for v_ in guv if v_ not in e.verts]                 # the neighbour's other corners
                mid = sum((guv[v_] for v_ in rest), Vector((0.0, 0.0))) / max(1, len(rest)) if rest else (guv[e.verts[0]] + guv[e.verts[1]]) / 2.0
                beside = {}                                                    # the neighbour's corner next to each end of the edge
                for l in g.loops:
                    if l.vert in e.verts:
                        for other in (l.link_loop_next.vert, l.link_loop_prev.vert):
                            if other not in e.verts:
                                beside[l.vert] = guv[other]
                k = 0
                for l in f.loops:
                    if l.vert in e.verts:
                        l[uvl].uv = guv[l.vert]
                        continue
                    ends = [v_ for v_ in (l.link_loop_next.vert, l.link_loop_prev.vert) if v_ in e.verts]
                    if len(ends) == 1 and ends[0] in beside and len(f.loops) == 4:
                        l[uvl].uv = beside[ends[0]] + (guv[ends[0]] - beside[ends[0]]) * 0.08   # a quad on its neighbour: mirrored
                    else:
                        k += 1
                        near = min(e.verts, key=lambda v_: (v_.co - l.vert.co).length)
                        l[uvl].uv = mid + (guv[near] - mid) * (0.06 * (k - 1))   # a triangle's third corner; a cap's corners spread a little
                done.add(f)
                n += 1
            fixed += n
            if not n:
                break
        bm.to_mesh(me)
        bm.free()
    log(f"  uv: {fixed} faces of the eagle's small feathers had a picture too small to bake (under 0.6 texels high or 1 texel in all at {BAKE_SIZE}): "
        f"they take their neighbours'")


V3.uv_unwrap = uv_unwrap

# --preview: (azimuth, elevation, distance in tiles, target in tiles) - east, the back, the head, the talons, the flank
PREVIEW_VIEWS = ((-22, 20, 6.4, (0.3, 0.45, 0.75)), (118, 27, 6.6, (0.2, 0.5, 0.8)), (-58, 8, 1.45, (0.52, 0.2, 1.3)), (-48, 30, 1.9, (0.36, 0.3, 1.1)),
                 (-125, 22, 3.6, (-0.05, 0.25, 0.5)), (-90, 85, 6.2, (0.2, 0.3, 0.3)))
REVIEW = dict(dist=6.8, target=(0.2, 0.45, 0.7),
              closeups=[("closeup_front", -75, 24, 4.0, 70, (0.25, 0.1, 0.5)), ("closeup_head", -58, 10, 1.6, 70, (0.5, 0.2, 1.3)),
                        ("closeup_game", -90, 45, 5.8, 60, (0.2, 0.5, 0.6))])

BC.setup(KEY, [("plinth and path", plinth), ("drum", drum), ("dome and crown", dome), ("damage", wreck), ("gates", gates), ("cowl", cowl), ("tower", tower),
               ("fittings", fittings), ("yard", yard), ("eagle", eagle), ("flags", flags), ("lamps", lamps), ("sand", sand), ("rubble", rubble),
               ("checks", check_plan)],
         col=COL, spec=SPEC, emit=EMIT, uv_scale=UV_SCALE, kind=KIND, wear=WEAR, grime_w=GRIME_W,
         NODES=NODES, ANCHOR_DOC=ANCHOR_DOC, SHELL_MATS=(), SHELL_STREAKS=None, FLUE_TOP=None, POLISH=("steel", "bronze", "horn"),
         STAIN=STAIN, RUNOFF=RUNOFF, LOW=LOW, DUST=DUST, SAND=SAND, CAVITY=CAVITY, GRIME=GRIME, SURFACE_EXTRA=surface_extra,
         DETAIL=DETAIL, REVIEW=REVIEW, PREVIEW_VIEWS=PREVIEW_VIEWS, PREVIEW_DIST=7.0)
BC.WEATHERING, BC.MOTTLE = 2.0, 1.0


def run_damaged():
    """--damaged: the variant is built into a folder of its own inside --out and then put beside the intact model as
    KEY_damaged.glb / KEY_damaged_lod1.glb (stats/KEY_damaged.json) - so its root node keeps the model's name."""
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
    if DAMAGED:
        run_damaged()
    else:
        BC.main()
