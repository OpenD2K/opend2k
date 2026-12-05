"""Reimagined Ordos barracks, redesign v3 - a new design scripted from scratch on the wind trap recipe
(docs/superpowers/specs/2026-12-03-ordos-barracks-design.md; docs/3d-models.md "Wind trap redesigns"). The layout and
the proportions are the owner's own concept model (a serpent coiled into a tower on a low ribbed mound with cyan gems
in arched niches and one arched doorway), measured on the concept LEVELLED (its mesh leans 11 deg) through the game
camera: plan, lobes, the mound's steep flanks, the pile's turns, the head's place, heading and tilt are the concept's
(tools/models/wind_trap_check/ordos_barracks_concept.py prints the silhouettes' IoU). It is rebuilt in our materials:

  * a dark stone PLINTH, long sand drifts in the valleys between the lobes, a paved path out of the doorway;
  * the HALL: a low mound with battered (leaning) walls, dark-teal enamel PLATES with real joints (five close tones) on
    a dark core between bolted, gold-edged ribs (cloisonne), six lobes with gabled ends; an arched, gold-framed NICHE
    in five of the gables, each holding a CUT GEM (a faceted teal stone in a gold bezel with prongs: its facets in
    five tones, dark beside light, one flashing; only a weak inner glow), smaller cut stones on three roofs, a gold
    collar on a drum under the serpent; a service door in a porch, a ladder to a roof hatch, vents, a conduit, the
    unit number, lamp posts;
  * the DOORWAY at the soldiers' spawn point: an arched portal with a studded gold archivolt and a keystone that
    holds the warm lamp, a lit hall behind it under the serpent's coils, a forecourt between the two front lobes, a
    flag pole on each lobe (the west one on its lobe's front wall, the east one behind its gable) with a
    house-colour FLAG (a chain of strips: nodes flag_K_N, the engine's Building life waves them; they fly
    east-north-east, clear of the coils - the build stops if one would reach them);
  * the SERPENT in aged gold (ordos_serpent.py): a smooth, round body whose small diamond scales are DRAWN (the
    surface pass, on the body's own coordinates: tarnished grooves, worn free edges), a keel along the back, a paler
    belly of wide plates; four turns of their own size, a little off the axis, winding clockwise; the body lifts off
    its fourth turn and rears: the neck rises steeply, spread into a cobra's hood, and carries a sculpted head with
    plates, brow ridges, a cut mouth, a chin, nostrils, and cut-gem eyes with slit pupils under gold lids (nodes
    eye_0 / eye_1). It is ROUND 3's serpent number for number (the owner, after round 4's new pose: "the 3rd model
    was better, I just asked to move the entrance to this side"), turned WHOLE about the pile's axis by SERPENT_YAW:
    its head, which looked north-north-west, away from the player, looks south over the doorway, a little east of
    the door's line. Small HOUSE-colour straps with gold edges and a buckle round three coils and a collar under
    the hood carry the player's colour on it; sand lies in the lap of the top turn.

Small nodes and the simplified model: reimagined_kit.export_lod thins EVERY node's mesh to a third. The flags'
strips are therefore sheets of coplanar quads (a box came out as jagged teeth - round 3 in the game), and the eyes
and the hall's lights carry a hidden flat grid as ballast (ordos_serpent.ballast).

Dirt: WEATHERING 3.0 / MOTTLE 3.0 (the owner, twice: "too clean for a desert") on building_common's surface pass with
rows of this building's own (WEAR / GRIME_W), and on top of it this building's own layers (surface_extra): flaked
enamel down to rusty metal, sand-blasted lower walls, rust and pale run-off streaks, dark grime beside the ribs,
tarnish and dull patches on the gold - and over everything a dust FILM that takes colour and gloss, sand LYING on
whatever faces up, sand BANKED up the walls' lower third (dust_and_sand), besides real sand: banks against the
walls, drifts in the valleys. The gold is old (metal 0.9, roughness 0.55 - 0.7 after the dirt): dull, tarnished
brown-olive in the grooves, bright only on the scales' worn edges.

The DAMAGED variant (--damaged; the game swaps it in below half health): the same nodes, origins and effect points,
with burns (SCORCH: soot at the heart, burnt brown round it, cracks through the enamel, soot up the coils), plates
missing and buckled, two stones shattered and the rest dim, the east pole bent and its flag torn, the serpent's
straps scorched and one of them torn, rubble, the doorway lamp broken (its effect point kept, tiny).

Game constraints (tools/models/barracks_door.py, docs/3d-models.md "Barracks doors"): a trained soldier appears at px
(7, 2) from the footprint's centre and walks straight south. This model is authored like the model it replaces: its
plan's north edge is 55.5 px north of the origin, so Graphics: 3D shows it FIT_S = 7.5 px south (fitToFootprint) and
the soldier appears at model px (7, 9.5) - inside the hall, 3.5 px behind the door plane (y = 6), under the serpent's
lowest coil (a soldier stands about 22 px tall: what is above the arch hides his head while he is inside). The solid
2 x 2 cells are x -32..32, y -8.5..55.5 here; south of y = -8.5 (the walkable row) only the path lies, 0.25 px thin.
check_plan() stops the build if the plan would be placed anywhere else.

    blender -b --factory-startup --python tools/models/reimagined_barracks_ordos_v3.py -- --out DIR [--work DIR]
        [--no-bake] [--bake-size 2048] [--lod 0.36] [--weathering 3.0] [--mottle 3.0] [--preview DIR]
        [--turntable DIR --samples 24] [--tris] [--damaged]
    --damaged = the damaged variant (a second run into the same DIR): DIR/models/building/ORDOS_BARRACKS_damaged.glb
    and ..._damaged_lod1.glb, the same nodes, origins and effect points as the intact model.
    review sheets: tools/models/wind_trap_check/shots_ordos_barracks.sh WORK OUT
    install (only once the owner has approved a round):
        tools/models/wind_trap_check/install.sh DIR artpacks/models-reimagined ORDOS_BARRACKS

Everything is in ORIGINAL SPRITE PIXELS (1 px = 1/32 tile; x east, y north of the footprint centre, z up).
Nothing is copied from the original art, and nothing of the owner's concept mesh is in here but its measures.
"""
import math
import os
import sys

import bmesh
import bpy
from mathutils import Matrix, Vector

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import building_common as BC  # noqa: E402  (the helpers, the surface / weathering pass, build, run, the command line)
import ordos_serpent as HS  # noqa: E402  (the serpent, the cut gems)

K, PX = BC.K, BC.PX
V2, V3 = BC.V2, BC.V3
beam, tube, obox, polar = BC.beam, BC.tube, BC.obox, BC.polar
new_obj, rings_solid, unit = BC.new_obj, BC.rings_solid, BC.unit
log = BC.log

KEY = "ORDOS_BARRACKS"
PLAIN = "--no-bake" in sys.argv or "--preview" in sys.argv     # no atlas: the materials carry their emission themselves
# --damaged: the DAMAGED variant (the game swaps it in below half health; the 2D pipeline renders the damaged frame
# from it): the same model with the same nodes, origins and effect points - scorched and cracked enamel, plates
# buckled and missing, two stones shattered and the others dim, the east flag pole bent and its flag torn, soot up
# the coils, rubble, the doorway lamp broken. Written beside the intact model as KEY_damaged.glb /
# KEY_damaged_lod1.glb (run_damaged below).
DAMAGED = "--damaged" in sys.argv
if DAMAGED:
    sys.argv.remove("--damaged")
# For the silhouette comparison with the concept only (ordos_barracks_concept.py --body): the model without what the
# concept cannot have - the path outside the plinth, the flags and their poles.
BODY_ONLY = os.environ.get("D2K_BARRACKS_BODY") == "1"

# ------------------------------------------------------------------------------------------------
# The game's numbers (barracks_door.py) and the layout

FIT_S = 7.5                          # Graphics: 3D shows the model this many px south (fitToFootprint)
BLOCK = (-32.0, 32.0, -8.5, 55.5)    # the solid 2 x 2 cells in model px: x0, x1, y0, y1
SPAWN = (7.0, 2.0 + FIT_S)           # where a soldier appears, in model px
DOOR = dict(x=7.0, y=6.0, path_to=-18.5, width=10.0, spring=11.0, depth=10.6)   # centre line, door plane, the path's
#                                      south end, the opening's width, the arch's springing height, the hall's depth
AX = (6.0, 22.0)                     # the pile's axis (the concept's): the collar, the mound's crest
ROOF_Z = 18.6                        # the collar's top: what the serpent lies on
RC = 17.2                            # where the mound's roof meets the pile's drum (radius; the height: OUTLINE's crest)
PLINTH = 1.2                         # the plinth's top
MARGIN = 0.55                        # the plinth stands this far out of the walls' foot
VALLEY = -3.8                        # where the concept's base begins between the two front lobes (BODY_ONLY)
WIND = math.degrees(math.atan2(6.0, 13.0))   # the engine's wind (13, -6) px/s, east-north-east: the flags' rest pose

NODES = dict(
    main="everything that does not move",
    glow="the hall's lights (not baked: real emission)",
    eye_0="the serpent's left eye: a cut stone with a slit pupil (the engine's eye glow drives its emission)",
    eye_1="the serpent's right eye",
    flag_0_0="..flag_0_6: the west flag, a chain of seven strips (each hinged on its leading edge: local +Z)",
    flag_1_0="..flag_1_6: the east flag",
)
ANCHOR_DOC = dict(
    fx_light_0="the lamp in the keystone over the doorway (SceneLights' warm lamp)",
    fx_light_1="..5: the lamp posts on the plinth (the forecourt's two corners, the west lobe, the east skirt, the south lobe)",
    fx_light_6="the lamp over the service door (the west lobe's south flank)",
    fx_work_0="the signal lamp west of the arch (runs while the barracks trains)",
    fx_work_1="the signal lamp east of the arch",
)

# ------------------------------------------------------------------------------------------------
# Palette (sRGB; (metallic, roughness, kind)). ob_* = this model's own; the fittings' names are building_common's,
# re-coloured to bronze and brass.
# The base teal is fixed (not the house colour): dark, bluer and far less bright than the Ordos house green, so an
# Ordos player's flags still read on it. The serpent is the brightest, warmest thing - aged gold, not a mirror.

COL = dict(
    ob_stone=(0.200, 0.192, 0.184),      # the plinth: dark basalt
    ob_stone_dk=(0.125, 0.120, 0.117),   # kerbs, joints, the sill
    ob_path=(0.500, 0.470, 0.410),       # the paved path
    ob_sand=(0.700, 0.600, 0.440),       # sand drifted into the plinth's corners
    ob_core=(0.030, 0.048, 0.058),       # under the plates: the joints
    # the enamel plates: five close tones. (So dark a surface is half sky by its gloss alone: any darker and the baked
    # dust turns it grey instead of teal.)
    ob_teal_a=(0.052, 0.272, 0.300),
    ob_teal_b=(0.044, 0.248, 0.278),
    ob_teal_c=(0.062, 0.290, 0.312),
    ob_teal_d=(0.040, 0.226, 0.258),
    ob_teal_e=(0.095, 0.252, 0.262),     # a replaced plate now and then: duller, greyer
    ob_teal_dk=(0.034, 0.168, 0.196),    # the ribs' fins, the niche housings, the portal
    ob_trim=(0.760, 0.550, 0.240),       # gold trim: rib edges, niche frames, bezels, the collar, the archivolt
    ob_gold=(0.930, 0.690, 0.280),       # the serpent: aged gold
    ob_gold_dk=(0.560, 0.380, 0.150),    # its grooves: darker
    ob_gold_pale=(0.960, 0.800, 0.460),  # its belly plates, the throat
    # the cut stones: deep teal-cyan glass in five tones - a cut stone shows its facets by their tones: the girdle
    # darkest (the dark edge), dark beside light round the two tiers, one facet flashing
    ob_gem_lo=(0.006, 0.070, 0.100), ob_gem_dk=(0.012, 0.130, 0.180), ob_gem_md=(0.020, 0.220, 0.290), ob_gem=(0.040, 0.340, 0.420),
    ob_gem_hi=(0.300, 0.780, 0.820),
    # the eyes: the same cut, a little brighter
    ob_eye_lo=(0.010, 0.110, 0.150), ob_eye_dk=(0.020, 0.200, 0.260), ob_eye_md=(0.040, 0.330, 0.400), ob_eye=(0.080, 0.500, 0.560),
    ob_eye_hi=(0.450, 0.900, 0.900),
    ob_pupil=(0.010, 0.012, 0.014),      # the slit pupils
    ob_mouth=(0.050, 0.020, 0.018),      # inside the mouth, the nostrils
    ob_niche=(0.020, 0.055, 0.070),      # the back of a niche
    ob_hall=(0.060, 0.052, 0.045),       # inside the hall
    ob_well=(0.050, 0.062, 0.070),       # the core inside the pile
    ob_pole=(0.250, 0.190, 0.110),       # flag poles, lamp posts: dark bronze
    ob_lens=(0.200, 0.160, 0.100),       # the signal lamps' lenses
    ob_stencil=(0.560, 0.640, 0.630),    # the stencilled number: pale on the enamel
    door=(0.300, 0.225, 0.125),          # the service door's leaf: dark bronze
    door_fr=(0.700, 0.560, 0.320),       # frames, handles, small fittings: brass
    rail=(0.600, 0.480, 0.280),          # the ladder, grab rails
    concrete=(0.200, 0.192, 0.184),      # the door's step: the plinth's stone
    steel=(0.420, 0.330, 0.200),         # the vents' slats: bronze
)
SPEC = dict(
    ob_stone=(0.0, 0.85, "paint"), ob_stone_dk=(0.0, 0.9, "dark"), ob_path=(0.0, 0.8, "dark"), ob_sand=(0.0, 0.95, "dark"),
    ob_core=(0.3, 0.6, "dark"),
    ob_teal_a=(0.0, 0.42, "paint"), ob_teal_b=(0.0, 0.46, "paint"), ob_teal_c=(0.0, 0.44, "paint"), ob_teal_d=(0.0, 0.50, "paint"),
    ob_teal_e=(0.0, 0.56, "paint"), ob_teal_dk=(0.0, 0.50, "paint"),
    ob_trim=(0.85, 0.42, "steel"), ob_gold=(0.9, 0.40, "steel"), ob_gold_dk=(0.85, 0.54, "steel"), ob_gold_pale=(0.9, 0.38, "steel"),
    # the cut stones: no refraction in the game - what makes a stone of them is each flat facet mirroring another
    # part of the sky or the ground (hence the metal), a dark girdle, a bright table
    ob_gem_lo=(0.7, 0.16, "glass"), ob_gem_dk=(0.7, 0.12, "glass"), ob_gem_md=(0.7, 0.10, "glass"), ob_gem=(0.7, 0.09, "glass"),
    ob_gem_hi=(0.7, 0.06, "glass"),
    ob_eye_lo=(0.7, 0.16, "glass"), ob_eye_dk=(0.7, 0.12, "glass"), ob_eye_md=(0.7, 0.10, "glass"), ob_eye=(0.7, 0.09, "glass"),
    ob_eye_hi=(0.7, 0.06, "glass"),
    ob_pupil=(0.0, 0.3, "glass"), ob_mouth=(0.0, 0.7, "dark"),
    ob_niche=(0.0, 0.5, "dark"), ob_hall=(0.0, 0.9, "dark"), ob_well=(0.2, 0.6, "dark"),
    ob_pole=(0.7, 0.45, "steel"), ob_lens=(0.0, 0.1, "glass"), ob_stencil=(0.0, 0.55, "paint"),
    door=(0.5, 0.5, "steel"), door_fr=(0.6, 0.38, "steel"), rail=(0.6, 0.42, "steel"), concrete=(0.0, 0.85, "paint"),
    steel=(0.6, 0.45, "steel"),
)
# (linear RGB, the brightest channel = strength.) The stones are STONES: they catch the light on their facets and
# only smoulder inside (a tenth of round 1's glow); the eyes a little more - the engine's eye glow swells them.
EMIT = dict(ob_gem=(0.002, 0.028, 0.034), ob_gem_md=(0.001, 0.014, 0.018), ob_gem_hi=(0.012, 0.070, 0.076),
            ob_eye=(0.010, 0.110, 0.120), ob_eye_md=(0.004, 0.050, 0.060), ob_eye_dk=(0.002, 0.020, 0.025), ob_eye_hi=(0.050, 0.220, 0.220),
            ob_lens=(0.30, 0.17, 0.05))
if DAMAGED:                              # the stones that are left smoulder at a third, the eyes at two thirds
    EMIT = {k: tuple(c * (0.35 if k.startswith("ob_gem") else 0.7 if k.startswith("ob_eye") else 1.0) for c in v) for k, v in EMIT.items()}
# a stone's facets: (girdle, lower tier, upper tier - each taken in turn round the stone -, table)
GEM = (("ob_gem_lo",), ("ob_gem_dk", "ob_gem_lo", "ob_gem_dk", "ob_gem_md"), ("ob_gem", "ob_gem_md", "ob_gem_hi", "ob_gem_md", "ob_gem", "ob_gem_dk", "ob_gem", "ob_gem_md"),
       "ob_gem")
EYE = (("ob_eye_lo",), ("ob_eye_dk", "ob_eye_lo", "ob_eye_dk", "ob_eye_md"), ("ob_eye", "ob_eye_md", "ob_eye_hi", "ob_eye_md", "ob_eye", "ob_eye_dk", "ob_eye", "ob_eye_md"),
       "ob_eye")
UV_SCALE = dict(ob_core=0.3, ob_niche=0.4, ob_hall=0.3, ob_well=0.25, ob_lens=0.3, ob_mouth=0.3, ob_pupil=0.5, ob_sand=0.5,
                ob_gem=1.3, ob_gem_lo=1.3, ob_gem_dk=1.3, ob_gem_md=1.3, ob_gem_hi=1.3,
                ob_eye=1.6, ob_eye_lo=1.6, ob_eye_dk=1.6, ob_eye_md=1.6, ob_eye_hi=1.6, ob_gold=1.1, ob_gold_pale=1.1)
LAMP_RGB, WARM_RGB = (1.0, 0.82, 0.52), (1.0, 0.70, 0.34)       # the hall's lights (heavy_factory_kit's)

# The surface pass (building_common.surface): this building's material kinds and how much of each layer they take
# at WEATHERING 1 (the pass scales them with WEATHERING / MOTTLE and caps them).
KIND = dict(ob_teal_a="enamel", ob_teal_b="enamel", ob_teal_c="enamel", ob_teal_d="enamel", ob_teal_e="enamel", ob_teal_dk="enamel",
            ob_trim="trim", ob_gold="gold", ob_gold_dk="gold", ob_gold_pale="gold", ob_stone="stone", ob_stencil="enamel",
            ob_pole="trim", door="trim", door_fr="trim", rail="trim", steel="trim", concrete="stone")
# (Round 3, the owner: "still too clean for a desert" - WEATHERING 3.0 / MOTTLE 3.0. The pass multiplies these rows
# by up to 4.6 at that setting and caps them near 0.9: they are written for it.)
#              mottle film  soft  cavity wear  chips grime streak dust  sand
WEAR = dict(
    enamel=(0.050, 0.16, 0.12, 0.42, 0.25, 0.22, 0.07, 0.10, 0.08, 0.40),
    gold=(0.075, 0.08, 0.20, 0.45, 0.50, 0.00, 0.05, 0.05, 0.06, 0.30),
    trim=(0.070, 0.14, 0.20, 0.45, 0.45, 0.00, 0.06, 0.06, 0.10, 0.40),
    stone=(0.060, 0.30, 0.20, 0.45, 0.25, 0.20, 0.10, 0.10, 0.30, 0.40),
)
#              blotch run-off low  soot  rust  recess sand
GRIME_W = dict(
    enamel=(0.07, 0.20, 0.07, 0.0, 0.0, 0.14),
    gold=(0.05, 0.12, 0.06, 0.0, 0.0, 0.12),
    trim=(0.06, 0.16, 0.08, 0.0, 0.0, 0.14),
    stone=(0.08, 0.16, 0.14, 0.0, 0.0, 0.30),
)
# The grime's colours: on dark enamel dirt is PALE (dust, dried run-off), on gold the same tones read as tarnish.
STAIN = (0.250, 0.220, 0.170)
RUNOFF = (0.470, 0.400, 0.300)
LOW = (0.600, 0.505, 0.365)
DUST = (0.800, 0.690, 0.500)
SAND = (0.720, 0.615, 0.435)
CAVITY = (0.085, 0.070, 0.055)
GRIME = (0.450, 0.380, 0.290)
METAL = (0.300, 0.200, 0.120)        # the dark, rusty metal under flaked enamel
V3.DIRT["chip_light"] = METAL        # (the pass chips dark paint to this: chipped enamel shows the metal)
# This building's own dust and sand, over the shared layers (surface_extra / dust_and_sand), at WEATHERING 3:
VEIL_RGB = (0.640, 0.560, 0.420)     # the dust film over everything: it takes the colour and the gloss
RUST = (0.310, 0.175, 0.090)         # rust run out from under the ribs and the gems' bezels
SOIL = (0.110, 0.095, 0.080)         # dark grime in the corners under them
TARNISH = (0.300, 0.235, 0.105)      # the gold in the grooves between the scales: brown-olive
WORN = (1.000, 0.820, 0.420)         # the gold of the scales' worn edges
BURNT = (0.135, 0.088, 0.052)        # the damaged model: burnt enamel / gold round a fire's heart
SOOT_RGB = (0.035, 0.032, 0.030)     # ... and soot
#           the film, sand lying on what faces up, sand banked up the walls' lower third
DUSTING = dict(enamel=(0.24, 0.70, 0.95), gold=(0.09, 0.55, 0.0), trim=(0.16, 0.65, 0.90), stone=(0.40, 0.90, 0.95))
DUSTING_OTHER = (0.25, 0.50, 0.85)   # the fittings and the dark parts (the path keeps its joints)
NO_DUST = ("ob_sand", "ob_hall", "ob_well", "ob_mouth")
DETAIL = dict(panel_keep=0.0, rivet_keep=0.0, bevel_r=0.011, house_uv=0.9, ao_distance=0.3, dent=0.05, wear=0.3)

# ------------------------------------------------------------------------------------------------
# The mound's outline: the walls' foot on the plinth, counter-clockwise from the portal's east end. Per vertex: the
# eaves' height there, the crest's height (where the roof meets the pile's drum above it), the roof's shape p (its
# fall from the crest to the eaves is 1 - t ** p: 3 stays high and drops late - a lobe's back -, 1 is a straight
# slope, below 1 it sags), whether a rib runs over it; lean (the wall's run per px of rise: every wall is a flat,
# leaning plane) and the tag belong to the EDGE that starts at the vertex - but tag "niche": a gem niche stands AT
# this vertex, the peak of a lobe's gabled end (the two edges either side of it are one wall). Plan and heights are
# the concept's, levelled: lobes about 18 px high at the pile with noses of 60 deg, between them valleys where the
# base falls away from under the pile's lowest turn (crest 12 px: the drum under the collar shows there).


def V(x, y, ze, lean=0.50, zc=17.5, p=3.0, rib=1, tag=""):
    return dict(x=x, y=y, ze=ze, lean=lean, zc=zc, p=p, rib=rib, tag=tag)


OUTLINE = [
    V(14.0, 6.0, 16.6, lean=0.0, rib=0),                         # the portal's east end; the forecourt's east wall (upright)
    V(14.0, -5.6, 9.5, lean=0.55, p=2.0),                        # the south-east lobe: its gabled south end
    V(18.2, -5.6, 14.0, lean=0.55, rib=0, tag="niche"),
    V(22.4, -5.6, 9.5, lean=0.52, tag="ladder"),                 # its south-east face: the ladder to the roof hatch
    V(26.7, -2.1, 9.0, lean=0.46, p=1.6),
    V(30.3, 1.8, 8.5, lean=0.46, p=2.0, tag="vent"),
    V(27.3, 9.4, 8.8, p=0.9),                                    # the valley east of it
    V(27.7, 13.9, 8.2, zc=12.0, p=1.2),
    V(29.8, 17.9, 8.3, zc=12.2, p=1.2),                          # the east skirt
    V(30.1, 22.0, 8.4, zc=12.4, p=1.2, tag="vent"),
    V(30.1, 26.4, 8.6, zc=12.8, p=1.2),
    V(28.6, 30.6, 7.6, zc=12.5, p=1.2),
    V(27.6, 35.0, 8.7, p=0.85),
    V(30.8, 43.0, 8.0, lean=0.50, p=2.0),                        # the north-east lobe
    V(25.6, 49.4, 6.0, lean=0.38, p=2.0),                                   # its gabled north end
    V(20.6, 52.2, 10.0, lean=0.38, rib=0, tag="niche"),
    V(16.4, 53.0, 9.5),
    V(11.0, 49.0, 7.4, zc=12.6, p=1.2),                          # the valley between the two northern lobes
    V(6.3, 48.1, 8.4, zc=12.5, p=1.2),
    V(1.6, 54.87, 4.2, zc=14.0, p=1.0),                           # the north lobe: a low apron under the serpent's head
    V(-1.9, 54.87, 6.4, zc=14.0, p=1.0),
    V(-5.4, 54.87, 4.2, zc=14.0, p=1.0),
    V(-8.7, 51.0, 6.5, zc=14.5, p=1.2),
    V(-13.5, 45.8, 9.5, tag="vent"),                             # the shoulder under the serpent's head
    V(-12.3, 38.3, 8.4, zc=12.0, p=1.2),                         # the north-west valley
    V(-17.3, 35.1, 8.3, zc=16.0, p=1.0),
    V(-25.0, 32.6, 7.0, p=1.2),                                  # the west lobe's end: a gabled north-west face,
    V(-27.9, 29.8, 10.4, rib=0, tag="niche", p=1.7),
    V(-30.9, 27.0, 11.6, lean=0.22, p=1.9),                      # the west face,
    V(-30.9, 20.0, 11.6, p=4.0),                                 # a gabled south-west face
    V(-28.5, 17.2, 12.3, rib=0, tag="niche"),
    V(-26.4, 14.4, 9.8, lean=0.48, p=1.3, tag="door"),           # its south flank: the service door in a porch
    V(-20.7, 13.9, 8.6, lean=0.48, zc=16.2, p=1.1, tag="number"),   # the unit number
    V(-14.7, 10.2, 8.2, zc=11.5, p=1.2),                         # the south-west valley
    V(-12.6, 5.8, 9.4, p=4.0),
    V(-13.5, -1.4, 9.5, lean=0.52, p=4.0),                       # the south lobe: its gabled south-west face
    V(-9.2, -4.0, 13.5, lean=0.52, rib=0, tag="niche"),
    V(-4.9, -7.1, 9.7, lean=0.55, p=1.7),                        # its short south front
    V(0.0, -7.1, 9.0, lean=0.0, p=2.0),                          # the forecourt's west wall (upright)
    V(0.0, 6.0, 16.6, lean=0.0, rib=0),                          # the portal's west end
]
TONES = ("ob_teal_a", "ob_teal_a", "ob_teal_a", "ob_teal_b", "ob_teal_b", "ob_teal_b", "ob_teal_c", "ob_teal_c", "ob_teal_d", "ob_teal_d", "ob_teal_e")
ROOF_GEMS = ((28.5, 0.52), (36.0, 0.50), (2.0, 0.40))               # small cut stones on three lobes' roofs: (along the outline s, down the roof t)
HATCH = (3.5, 0.42)                                                 # the roof hatch at the ladder's top (s, t)
POLES = ((-5.2, -3.0), (16.6, 3.2))                               # the flag poles: on the two front lobes (the flags fly
#                                                                     east-north-east: over their own lobe, clear of the door)
TORN = (0.80, 0.70, 0.60, 0.47, 0.36, 0.20, 0.09, 0.03)             # the damaged model's torn flag: how much of its height is left at each strip's edge
FLAG = dict(z0=24.5, h=6.9, strip=1.53, n=7, top=32.4, wave=(7.0, -11.0, -9.0, 8.0, 11.0, 6.0, -9.0))   # wave: each strip's turn
#                                                                     against the one before it in the rest pose (deg)
LAMPS = (38, 1, 29, 7, 35)                                          # the lamp posts: on the plinth at these outline vertices
DRIFTS = ((33.5, 3.4, 2.7), (24.5, 4.2, 3.3), (6.5, 3.0, 2.4), (17.5, 4.0, 3.1), (11.5, 3.6, 2.8), (32.5, 2.6, 2.0), (7.6, 2.4, 1.8), (25.4, 3.0, 2.2),
          (12.4, 2.6, 2.0))   # sand piled on the plinth
#                                                                     against the valleys' walls: (s, radius, height over the ground)

# ------------------------------------------------------------------------------------------------
# The damaged variant (--damaged). Everything in model px.
SCORCH = ((22.0, -1.0, 9.0, 12.0), (-22.0, 22.0, 13.0, 10.0), (18.0, 9.0, 29.0, 10.5), (10.0, -12.5, 0.2, 6.0), (-16.0, 3.0, 1.5, 6.5),
          (29.5, 22.0, 5.0, 7.5), (-8.0, 2.0, 12.0, 6.0))   # where it burnt: (x, y, z, radius) - black at the heart, burnt brown round it
SOOT_UP = (18.0, 9.0, 29.0)               # soot rises from this fire up the coils
MISSING = ("wall4_pl0", "wall35_pl")      # enamel plates gone: the dark core and its frame show
BUCKLED = dict(roof3_pl1=(9.0, 0.5), roof2_pl1=(11.0, 0.6), roof36_pl1=(-8.0, 0.45), wall33_pl0=(7.0, 0.4), wall28_pl0=(-6.0, 0.4),
               roof29_pl1=(10.0, 0.5), wall5_pl0=(8.0, 0.4))      # plates sprung from their seats: (tilt in deg, lift in px)
BROKEN_NICHES, BROKEN_ROOF_GEMS = (2,), (0,)   # the shattered stones: the south-east lobe's niche, the west lobe's roof gem
BENT_POLE = 1                             # the east flag pole: bent over above its flag's middle, the flag torn
RUBBLE = ((17.0, -7.4, 1.5, "ob_teal_dk"), (20.5, -7.9, 1.1, "ob_stone_dk"), (23.5, -7.1, 1.3, "ob_trim"), (25.6, -5.2, 1.0, "ob_teal_dk"),
          (12.9, -3.0, 1.2, "ob_stone_dk"), (13.2, 1.5, 0.9, "ob_gem_dk"), (12.6, -5.6, 0.8, "ob_teal_dk"), (-15.8, 0.5, 1.2, "ob_stone_dk"),
          (-17.4, 4.6, 0.9, "ob_teal_dk"), (31.2, 19.0, 1.1, "ob_stone_dk"), (1.2, -4.5, 0.8, "ob_trim"),
          (11.8, -11.0, 0.3, "ob_stone_dk"), (12.4, -14.2, 0.3, "ob_teal_dk"), (2.0, -12.6, 0.3, "ob_stone_dk"))   # (x, y, size, material)

# The serpent (ordos_serpent.py). The pile: per turn (centre x, y, outer radius, the body's radius) - the concept's
# four turns, each of its own size and a little off the axis; ellipse: per turn (flattening, the long axis' heading).
# It winds clockwise going up (hand -1). The fourth turn ends where the body lifts off its coils and rears: the
# neck rises steeply over the pile's edge, spread into a hood, and carries the head above the pile.
# These are ROUND 3's numbers, untouched: the serpent is built exactly where it lay then - its neck rising at the
# south-south-west, its head looking north-north-west (118 deg, the concept's heading), away from the player - and
# serpent() then turns it WHOLE about the pile's axis by SERPENT_YAW.

PILE = dict(
    phi0=2.0, step=6.0, hand=-1, phase=180.0,
    turns=((6.0, 22.0, 17.9, 3.45), (6.1, 21.6, 17.4, 3.55), (5.5, 23.0, 16.3, 3.40), (6.5, 22.3, 14.4, 3.20), (6.5, 22.3, 14.4, 3.05)),
    ellipse=((0.012, 0.0), (0.020, 90.0), (0.015, 140.0), (0.028, 90.0), (0.028, 90.0)),
    swell=0.035, swell_len=31.0,         # the body swells and thins a little along its length
    lean=(2.8, 270.0),                   # the pile's top stands higher towards this heading (px at the fourth turn, deg)
    phi_end=1388.0, kappa=0.93, tail=44.0)
# the neck's control points after the pile (x, y, z, radius): out of the turn's line, steeply up, and over into the
# back of the skull (the last one)
NECK = ((-1.7, 14.9, 43.6, 3.2), (-2.1, 15.6, 47.5, 3.2), (-0.4, 15.1, 52.5, 3.2), (2.0, 14.5, 57.2, 3.2), (1.5, 16.0, 61.4, 3.2),
        (-0.4, 19.6, 63.1, 3.2))
# Round 4b (the owner: "the 3rd model was better, I just asked to move the entrance to this side"): the whole
# serpent - pile, neck, hood, head, the sand in its lap - turned this many degrees about the pile's axis (AX), a
# pure yaw and nothing else. The head's heading becomes 118 + 152 = 270 deg: it looks SOUTH, at the player, over
# the doorway and 6 px east of the door's line; the neck rises at the pile's east side.
# (D2K_SERPENT_YAW=0 builds it where it lay in round 3: the comparison with that round and with the concept.)
SERPENT_YAW = float(os.environ.get("D2K_SERPENT_YAW", 152.0))
# House-colour straps on the serpent (the owner, round 4: the player's colour at game size; small): a band round a
# coil at (turns from the tail, width px) - after the yaw on the second turn at the front left, the third at the
# front right, the fourth at the front - and a collar under the hood (px before the head, width). Gold edges, a
# gold buckle. (A turn t lies at 330 - 360 t deg from the pile's axis after the yaw.)
STRAPS = ((1.250, 2.7), (2.097, 2.7), (3.200, 2.5))
COLLAR = (21.5, 2.3)
TORN_STRAP = 1                            # the damaged model: this strap (in the fire on the south-east) hangs torn, all are scorched
# Sand lies in the lap of the top turn (serpent()); on it smaller heaps: (heading from the lap's middle in deg - as
# built, before the yaw -, how far out, radius, height in px)
LAP_DUNES = ((338.0, 4.4, 4.2, 1.5), (138.0, 3.6, 3.2, 1.0), (48.0, 5.4, 2.6, 0.8))
# The body: a smooth tube (a ring every `ring` px); the scales are drawn by surface_extra on the body's own
# coordinates - scale = (a scale's length in px, how many round the body): small, and the body stays round (the
# owner, round 3: the geometric scale rows read as "a pineapple"). hood: (px before the head, wide, high) - a
# cobra's hood on the reared neck.
BODY = dict(ring=2.2, segs=14, ridge=0.03, belly=2, hand=-1, scale=(1.5, 16.0),
            hood=((19.0, 1.0, 1.0), (14.0, 1.5, 0.88), (9.0, 2.0, 0.74), (4.5, 1.86, 0.80), (1.5, 1.62, 0.98), (0.0, 1.56, 1.05)))
HEAD = dict(
    heading=118.0, pitch=-5.0,           # as the concept's head, levelled (the line across its two eyes), the snout a little
    length=15.6,                         # down - before SERPENT_YAW turns the whole serpent
    stations=(-0.05, 0.0, 0.07, 0.15, 0.24, 0.33, 0.42, 0.50, 0.58, 0.66, 0.74, 0.82, 0.89, 0.94, 0.975, 1.0),
    # along the head 0 (the back of the skull) .. 1 (the snout's tip): half width, the crown's height, the upper lip's
    # height, where the brow line lies (of the half width), the mouth's gape, the chin line
    width=((-0.05, 4.95), (0.0, 5.10), (0.08, 5.45), (0.18, 5.80), (0.30, 5.90), (0.42, 5.60), (0.52, 5.15), (0.62, 4.55), (0.72, 3.90), (0.82, 3.35),
           (0.90, 2.95), (0.95, 2.50), (0.985, 1.85), (1.0, 1.12)),
    top=((-0.05, 3.20), (0.0, 3.50), (0.08, 3.90), (0.18, 4.20), (0.30, 4.35), (0.42, 4.25), (0.52, 4.00), (0.62, 3.60), (0.72, 3.15), (0.82, 2.70),
         (0.90, 2.25), (0.95, 1.85), (0.985, 1.30), (1.0, 0.60)),
    lip=((-0.05, -0.70), (0.30, -0.85), (0.60, -1.00), (0.90, -1.15), (1.0, -1.00)),
    crown=((-0.05, 0.50), (0.30, 0.56), (0.55, 0.62), (0.80, 0.68), (1.0, 0.72)),
    gape=((-0.05, 0.0), (0.30, 0.0), (0.45, 0.22), (0.70, 0.55), (0.955, 0.85)),
    chin=((-0.05, -3.10), (0.0, -3.50), (0.15, -3.90), (0.30, -4.00), (0.50, -3.80), (0.68, -3.55), (0.80, -3.55), (0.88, -3.45), (0.93, -3.00),
          (0.955, -2.30)),
    jaw_end=0.955, jaw_narrow=0.94, hinge=0.30, joint=0.26,
    eye=(0.56, 0.58, 1.6, 0.9),          # the eyes: along, down the side (q), radius, the stone's height. They lie low on the
    eye_sink=0.72,                       # bevel between the crown and the cheek (it faces 45 deg up), turned back down a little
    eye_up=-0.22, eye_fwd=-0.10, eye_mats=EYE,   # (eye_up) and a little to the rear (eye_fwd): round 3's eyes
    pupil=0.17,                          # the slit's half width
    brow=(0.45, 0.78, 0.33, 1.05, 0.42),   # the brow ridges: from, to (along), on the brow line (q), how far out, how far down
    nostril=(0.905, 0.52),
    # the head plates on the skull: (name, from, to along the head, from, to down the side q (0 = the middle line,
    # 0.33 = the brow line, 1 = the lip), proud, thick, material, on both sides)
    plates=(
        ("rostral", 0.935, 0.992, -0.62, 0.62, 0.14, 0.30, "ob_gold", False),
        ("internasal", 0.800, 0.925, 0.015, 0.300, 0.13, 0.28, "ob_gold", True),
        ("prefrontal", 0.600, 0.790, 0.015, 0.290, 0.13, 0.28, "ob_gold", True),
        ("frontal", 0.360, 0.585, -0.200, 0.200, 0.15, 0.30, "ob_gold", False),
        ("supraocular", 0.370, 0.585, 0.215, 0.330, 0.20, 0.36, "ob_gold", True),
        ("parietal", 0.050, 0.345, 0.015, 0.310, 0.15, 0.30, "ob_gold", True),
        ("temporal_a", 0.050, 0.190, 0.370, 0.730, 0.14, 0.28, "ob_gold", True),
        ("temporal_b", 0.205, 0.360, 0.370, 0.730, 0.14, 0.28, "ob_gold", True),
        ("loreal", 0.718, 0.800, 0.370, 0.730, 0.13, 0.26, "ob_gold", True),
        ("nasal", 0.815, 0.930, 0.360, 0.720, 0.13, 0.26, "ob_gold", True),
        ("lip_a", 0.050, 0.190, 0.770, 0.985, 0.13, 0.26, "ob_gold", True),
        ("lip_b", 0.205, 0.360, 0.770, 0.985, 0.13, 0.26, "ob_gold", True),
        ("lip_c", 0.375, 0.520, 0.830, 0.985, 0.12, 0.24, "ob_gold", True),
        ("lip_d", 0.535, 0.675, 0.830, 0.985, 0.12, 0.24, "ob_gold", True),
        ("lip_e", 0.690, 0.800, 0.770, 0.985, 0.12, 0.24, "ob_gold", True),
        ("lip_f", 0.815, 0.930, 0.760, 0.985, 0.12, 0.24, "ob_gold", True),
    ),
    # ... and on the lower jaw (q: 0 = its lip, 1 = the keel under the chin): lip scales, the chin's shields, and
    # the throat's wide plates in the belly's gold
    jaw_plates=(
        ("jawlip_a", 0.050, 0.190, 0.030, 0.440, 0.12, 0.24, "ob_gold", True),
        ("jawlip_b", 0.205, 0.360, 0.030, 0.440, 0.12, 0.24, "ob_gold", True),
        ("jawlip_c", 0.375, 0.520, 0.030, 0.440, 0.12, 0.24, "ob_gold", True),
        ("jawlip_d", 0.535, 0.675, 0.030, 0.440, 0.12, 0.24, "ob_gold", True),
        ("jawlip_e", 0.690, 0.800, 0.030, 0.440, 0.12, 0.24, "ob_gold", True),
        ("jawlip_f", 0.815, 0.915, 0.030, 0.440, 0.12, 0.24, "ob_gold", True),
        ("throat_a", 0.030, 0.170, 0.520, 0.975, 0.12, 0.24, "ob_gold_pale", True),
        ("throat_b", 0.185, 0.330, 0.520, 0.975, 0.12, 0.24, "ob_gold_pale", True),
        ("throat_c", 0.345, 0.560, 0.520, 0.975, 0.12, 0.24, "ob_gold_pale", True),
        ("chin_a", 0.575, 0.740, 0.520, 0.975, 0.13, 0.26, "ob_gold_pale", True),
        ("chin_b", 0.755, 0.900, 0.520, 0.975, 0.13, 0.26, "ob_gold_pale", True),
    ),
)


# ------------------------------------------------------------------------------------------------
# Small helpers


def sub(a, b):
    return (a[0] - b[0], a[1] - b[1])


def norm2(v):
    ln = math.hypot(v[0], v[1]) or 1.0
    return (v[0] / ln, v[1] / ln)


def offset_poly(pts, d):
    """The closed polygon pts [(x, y)] (counter-clockwise) moved out by d (one number, or one per vertex): mitred."""
    n = len(pts)
    out = []
    for i in range(n):
        e1, e2 = norm2(sub(pts[i], pts[i - 1])), norm2(sub(pts[(i + 1) % n], pts[i]))
        n1, n2 = (e1[1], -e1[0]), (e2[1], -e2[0])
        k = max(0.35, 1.0 + n1[0] * n2[0] + n1[1] * n2[1])
        dd = d[i] if isinstance(d, (list, tuple)) else d
        out.append((pts[i][0] + (n1[0] + n2[0]) / k * dd, pts[i][1] + (n1[1] + n2[1]) / k * dd))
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


class Face:
    """A wall's face: c = (x, y) at its foot, out_ang = where it looks (deg), z0 = its foot's height, lean = how far
    it leans back per px of height (a battered wall). P(u, v, z): u along the wall (to the left, seen from outside),
    v out of it (square to the leaning face), z up the face from the ground (along the slope above z0)."""

    def __init__(self, c, out_ang, z0=0.0, lean=0.0):
        self.c, self.ang, self.z0 = c, out_ang, z0
        o, a = unit(out_ang), unit(out_ang - 90.0)
        k = math.hypot(1.0, lean)
        self.a = Vector((a[0], a[1], 0.0))
        self.n = Vector((o[0] / k, o[1] / k, lean / k))                 # out of the face
        self.up = Vector((-o[0] * lean / k, -o[1] * lean / k, 1.0 / k))   # up the face
        self.o3 = Vector((c[0], c[1], z0))

    def P(self, u, v, z):
        return tuple(self.o3 + self.a * u + self.n * v + self.up * (z - self.z0))


def fbox(name, face, u0, u1, v0, v1, z0, z1, material):
    """A box on a face, in the face's own measures."""
    bm = bmesh.new()
    rings_solid(bm, [[face.P(u, v, z) for (u, v) in ((u0, v0), (u1, v0), (u1, v1), (u0, v1))] for z in (z0, z1)])
    return new_obj(name, bm, material)


def arch_path(r, z_foot, z_spring, n=10):
    """(u, z) up the left leg, round the arch of radius r, down the right leg."""
    return [(-r, z_foot)] + [(r * math.cos(math.pi * (1.0 - j / n)), z_spring + r * math.sin(math.pi * (1.0 - j / n)))
                             for j in range(n + 1)] + [(r, z_foot)]


def arch_band(name, face, r_in, r_out, z_foot, z_spring, v0, v1, material, n=10):
    """An arch-shaped band on a face: between the arches r_in and r_out (legs down to z_foot), from depth v0 to v1."""
    rings = []
    for (ui, zi), (uo, zo) in zip(arch_path(r_in, z_foot, z_spring, n), arch_path(r_out, z_foot, z_spring, n)):
        rings.append([face.P(ui, v0, zi), face.P(uo, v0, zo), face.P(uo, v1, zo), face.P(ui, v1, zi)])
    bm = bmesh.new()
    rings_solid(bm, rings)
    return new_obj(name, bm, material)


def arch_panel(name, face, r, z_foot, z_spring, v0, v1, material, n=10):
    """The arch r filled: a slab from depth v0 to v1."""
    pts = arch_path(r, z_foot, z_spring, n)
    bm = bmesh.new()
    rings_solid(bm, [[face.P(u, v, z) for (u, z) in pts] for v in (v0, v1)])
    return new_obj(name, bm, material)


def ribbon(name, pts, nrm, section, material, low=None):
    """A bar along the points pts lying on a surface with the normals nrm: `section` = [(across, along the normal)],
    counter-clockwise. low = per point how much of the section's height is left (a rib dying into the plinth)."""
    pts, nrm = [Vector(p) for p in pts], [Vector(n).normalized() for n in nrm]
    rings = []
    for i, (p, n) in enumerate(zip(pts, nrm)):
        t = (pts[min(i + 1, len(pts) - 1)] - pts[max(i - 1, 0)]).normalized()
        b = n.cross(t)
        if b.length < 1e-6:
            b = Vector((1, 0, 0))
        b.normalize()
        k = low[i] if low else 1.0
        rings.append([tuple(p + b * a + n * (h * k if h > 0 else h)) for (a, h) in section])
    bm = bmesh.new()
    rings_solid(bm, rings)
    return new_obj(name, bm, material)


def set_gem(out, name, c, axis, hint, ru, rv, height, mats=None, prongs=4, broken=False):
    """A cut stone in its setting: a gold bezel round the girdle, prongs over the lower facets. broken (the damaged
    model): the stone is shattered - a jagged ring of dark shards in the bezel, a prong gone."""
    n, u, v = HS.frame(axis, hint)
    c = Vector(c)
    out.append(HS.revolve(f"{name}_bezel", c, axis, [(ru + 0.02, -0.12), (ru + 0.5, -0.12), (ru + 0.5, 0.26 * height + 0.12), (ru + 0.02, 0.2 * height + 0.05)],
                          "ob_trim", 16, squash=(rv + 0.5) / (ru + 0.5), hint=hint))
    if broken:
        out.extend(HS.broken_gem(name, c, axis, ru, rv, height, ("ob_gem_lo", "ob_gem_dk", "ob_niche"), hint=hint))
    else:
        out.extend(HS.cut_gem(name, c, axis, ru, rv, height, mats or GEM, hint=hint))
    for i in range(prongs):
        if broken and i == 1:
            continue
        a = math.radians(45.0 + 360.0 * i / prongs)
        e = u * (math.cos(a) * ru) + v * (math.sin(a) * rv)
        out.append(beam(f"{name}_prong{i}", tuple(c + e * 1.08 + n * (0.1 * height)), tuple(c + e * 0.80 + n * (0.62 * height)), 0.42, 0.3, "ob_trim"))


def lamp_post(out, anchors, name, p, z0, h, anchor):
    """A small bronze lamp post standing on z0 at p (x, y): a warm bead under a gold cap."""
    out.append(K.cyl(f"{name}_foot", p, 0.5, z0, z0 + 0.6, "ob_stone_dk", 8))
    out.append(tube(f"{name}_post", (p[0], p[1], z0), (p[0], p[1], z0 + h - 0.4), 0.22, "ob_pole", 6))
    out.extend(K.lamp(f"{name}_lamp", (p[0], p[1], z0 + h), 0.55))
    out.append(K.cyl(f"{name}_cap", p, 0.4, z0 + h + 0.68, z0 + h + 0.9, "ob_trim", 8, 0.18))
    anchors.append((anchor, (p[0], p[1], z0 + h + 0.25), 0.6))


# ------------------------------------------------------------------------------------------------
# The mound: battered walls from the foot to the eaves, the roof from the eaves up to the collar


class Mound:
    """s runs along the outline (vertex k at s = k). roof(s, t): t from the crest (0) to the eaves (1); wall(s, w):
    w from the eaves (0) down to the foot (1). The crest of a point is the drum's point at its azimuth about the
    pile's axis - but for the two front lobes' inner flanks (the forecourt's walls run past the axis), whose crest
    stays the portal's corner."""

    def __init__(self):
        O = OUTLINE
        self.foot = [(v["x"], v["y"]) for v in O]
        self.ze = [v["ze"] for v in O]
        self.lean = [v["lean"] for v in O]
        self.zc = [v["zc"] for v in O]
        self.p = [v["p"] for v in O]
        n = len(O)
        self.en = []                                       # the edges' outward normals
        for k in range(n - 1):
            e = norm2(sub(self.foot[k + 1], self.foot[k]))
            self.en.append((e[1], -e[0]))
        self.eav = []                                      # the eaves' points: where the two walls' planes meet at the eaves' height
        for k in range(n):
            rise = self.ze[k] - PLINTH
            rows = [(self.en[j], self.lean[j] * rise) for j in (k - 1, k) if 0 <= j < n - 1]
            fx, fy = self.foot[k]
            if len(rows) == 1 or abs(rows[0][0][0] * rows[1][0][1] - rows[0][0][1] * rows[1][0][0]) < 0.05:
                nx, ny = norm2((sum(r[0][0] for r in rows), sum(r[0][1] for r in rows)))
                b = sum(r[1] for r in rows) / len(rows)
                self.eav.append((fx - nx * b, fy - ny * b))
            else:
                (n1, b1), (n2, b2) = rows
                det = n1[0] * n2[1] - n1[1] * n2[0]
                self.eav.append((fx + (-b1 * n2[1] + b2 * n1[1]) / det, fy + (b1 * n2[0] - b2 * n1[0]) / det))
        az = []
        for (x, y) in self.eav:
            a = math.degrees(math.atan2(y - AX[1], x - AX[0])) % 360.0
            if az:
                while a - az[-1] > 180.0:
                    a -= 360.0
                while a - az[-1] <= -180.0:
                    a += 360.0
            az.append(a)
        lo, hi = az[0], az[-1]
        self.az = [min(max(a, lo), hi) for a in az]

    def n(self):
        return len(self.foot)

    def _k(self, s):
        k = min(max(int(math.floor(s)), 0), self.n() - 2)
        return k, s - k

    def _lerp(self, vals, s):
        k, f = self._k(s)
        return vals[k] + (vals[k + 1] - vals[k]) * f

    def F(self, s):
        k, f = self._k(s)
        return (self.foot[k][0] + (self.foot[k + 1][0] - self.foot[k][0]) * f, self.foot[k][1] + (self.foot[k + 1][1] - self.foot[k][1]) * f)

    def E(self, s):
        k, f = self._k(s)
        return (self.eav[k][0] + (self.eav[k + 1][0] - self.eav[k][0]) * f, self.eav[k][1] + (self.eav[k + 1][1] - self.eav[k][1]) * f,
                self.ze[k] + (self.ze[k + 1] - self.ze[k]) * f)

    def crest(self, s):
        a = math.radians(self._lerp(self.az, s))
        return (AX[0] + RC * math.cos(a), AX[1] + RC * math.sin(a))

    def roof(self, s, t):
        (x, y, ze), (qx, qy) = self.E(s), self.crest(s)
        return Vector((qx + (x - qx) * t, qy + (y - qy) * t, ze + (self._lerp(self.zc, s) - ze) * (1.0 - t ** self._lerp(self.p, s))))

    def wall(self, s, w):
        (x, y, ze), (fx, fy) = self.E(s), self.F(s)
        return Vector((x + (fx - x) * w, y + (fy - y) * w, ze + (PLINTH - ze) * w))

    def roof_n(self, s, t):
        e = 0.02
        s0, s1 = max(0.0, s - e), min(self.n() - 1.0, s + e)
        t0, t1 = max(0.0, t - e), min(1.0, t + e)
        n = (self.roof(s1, t) - self.roof(s0, t)).cross(self.roof(s, t1) - self.roof(s, t0))
        if n.length < 1e-9:
            return Vector((0, 0, 1))
        n.normalize()
        return n if n.z > 0 else -n

    def wall_n(self, s):
        """Out of the wall of the edge s lies on (a flat plane: its lean)."""
        k, _ = self._k(s)
        c = math.hypot(1.0, self.lean[k])
        return Vector((self.en[k][0] / c, self.en[k][1] / c, self.lean[k] / c))

    def out_normal(self, k):
        """The horizontal way out of the wall at vertex k (the mitre of its two edges)."""
        ns = [self.en[j] for j in (k - 1, k) if 0 <= j < self.n() - 1]
        v = norm2((sum(q[0] for q in ns), sum(q[1] for q in ns)))
        return Vector((v[0], v[1], 0.0))

    def edge_len(self, k):
        return math.hypot(self.foot[k + 1][0] - self.foot[k][0], self.foot[k + 1][1] - self.foot[k][1])

    def edge_face(self, k, at=0.5):
        """The face of the edge k -> k + 1 at `at` along it (looking out, leaning as the wall) and the wall's length
        up the slope there."""
        fx, fy = self.F(k + at)
        rise = self.E(k + at)[2] - PLINTH
        return Face((fx, fy), math.degrees(math.atan2(self.en[k][1], self.en[k][0])), PLINTH, self.lean[k]), rise * math.hypot(1.0, self.lean[k])

    def top(self, x, y):
        """The mound's height over (x, y) - roof or leaning wall: the nearest of a sampled grid."""
        best = (1e9, PLINTH)
        for k in range(self.n() - 1):
            for i in range(9):
                for j in range(17):
                    p = self.roof(k + i / 8.0, j / 10.0) if j < 11 else self.wall(k + i / 8.0, (j - 10) / 7.0)
                    d = (p.x - x) ** 2 + (p.y - y) ** 2
                    if d < best[0]:
                        best = (d, p.z)
        return best[1]


class RoofPanel:
    """The roof between two ribs as a shell for building_common.plate: t down the roof, a across it (0..1)."""

    def __init__(self, k):
        self.k = k
        self.D = max(2.0, sum((MOUND.roof(k + 0.5, (i + 1) / 6) - MOUND.roof(k + 0.5, i / 6)).length for i in range(6)))

    def S(self, t, a, lift=0.0):
        s = min(max(self.k + a, 0.0), MOUND.n() - 1.0)
        p = MOUND.roof(s, t)
        return p + MOUND.roof_n(s, t) * lift if lift else p


class WallPanel:
    """The wall under it: t from the eaves (0) to the foot (1)."""

    def __init__(self, k):
        self.k = k
        self.D = max(2.0, (MOUND.wall(k + 0.5, 1.0) - MOUND.wall(k + 0.5, 0.0)).length)

    def S(self, t, a, lift=0.0):
        s = min(max(self.k + a, self.k + 0.0), self.k + 1.0)
        p = MOUND.wall(s, t)
        return p + MOUND.wall_n(s) * lift if lift else p


class WallText:
    """A leaning wall for building_common.stencil: the text starts at p0 and runs along `run`, its height down the
    wall along `down`."""
    D = 1.0

    def __init__(self, p0, run, down, out):
        self.p0, self.run, self.down, self.out = Vector(p0), Vector(run), Vector(down), Vector(out)

    def S(self, t, ang, lift=0.0):
        return self.p0 - self.run * t + self.down * ang + self.out * lift


MOUND = Mound()
NT = 5                               # the core's steps from the collar to the eaves


def mound(main, moving, anchors):
    M = MOUND
    n = M.n()
    # ---- the dark core under the plates (the joints): a roof strip and a wall strip per edge
    bm = bmesh.new()
    cols = []
    for k in range(n - 1):
        ns = max(1, round(M.edge_len(k) / 5.0))
        for i in range(ns + (1 if k == n - 2 else 0)):
            s = k + i / ns
            vs = [bm.verts.new(tuple(M.roof(s, j / NT))) for j in range(NT + 1)]
            vs.append(bm.verts.new(tuple(M.wall(s, 1.0) - Vector((0, 0, 0.15)))))
            cols.append(vs)
    for a, b in zip(cols[:-1], cols[1:]):
        for j in range(NT + 1):
            bm.faces.new([a[j], a[j + 1], b[j + 1], b[j]])
    bmesh.ops.remove_doubles(bm, verts=bm.verts, dist=1e-4)
    shell = new_obj("mound_core", bm, "ob_core")
    out = sum((Vector(p.normal).dot(Vector(p.center) - Vector((AX[0], AX[1], 4.0))) * p.area for p in shell.data.polygons), 0.0)
    if out < 0:                                            # (an open shell: the normals' side is not decided by a volume)
        shell.data.flip_normals()
    main.append(shell)
    # ---- the enamel plates: proud of the core, drawn in by half a joint on every side, one of five close tones each
    tone = 0
    for k in range(n - 1):
        if M.lean[k] == 0.0:                               # the forecourt's walls: one upright plate each, no roof to speak of
            wp = WallPanel(k)
            main.append(BC.plate(f"wall{k}_pl", wp, 0.04, 0.985, 0.03, 0.97, 0.28, 0.5, "ob_teal_dk", na=2, nt=2, gap=0.55))
            continue
        rp, wp = RoofPanel(k), WallPanel(k)
        cuts = (0.07, 0.50, 0.985) if rp.D > 9.0 else (0.09, 0.985)
        for i, (t0, t1) in enumerate(zip(cuts[:-1], cuts[1:])):
            main.append(BC.plate(f"roof{k}_pl{i}", rp, t0, t1, 0.0, 1.0, 0.28, 0.5, TONES[(tone * 7 + 3) % len(TONES)], na=1, nt=3 if rp.D > 9.0 else 2, gap=0.55))
            tone += 1
        ln = M.edge_len(k)
        if OUTLINE[k]["tag"] == "niche" or OUTLINE[k + 1]["tag"] == "niche":   # (half a gabled end: the niche stands at its peak)
            a0, a1 = (4.0 / ln, 1.0) if OUTLINE[k]["tag"] == "niche" else (0.0, 1.0 - 4.0 / ln)
            if a1 - a0 > 0.1:
                main.append(BC.plate(f"wall{k}_pl", wp, 0.04, 0.985, a0, a1, 0.28, 0.5, TONES[(tone * 7 + 3) % len(TONES)], na=1, nt=1, gap=0.55))
                tone += 1
        elif OUTLINE[k]["tag"] == "door":                  # (the porch stands in this wall: plates either side of it only)
            for i, (a0, a1) in enumerate(((0.0, 0.5 - 2.5 / ln), (0.5 + 2.5 / ln, 1.0))):
                if a1 - a0 > 0.08:
                    main.append(BC.plate(f"wall{k}_pl{i}", wp, 0.03, 0.985, a0, a1, 0.28, 0.5, TONES[(tone * 7 + 3) % len(TONES)], na=1, nt=1, gap=0.55))
                    tone += 1
        else:
            parts = 2 if M.edge_len(k) > 8.5 else 1
            for i in range(parts):
                main.append(BC.plate(f"wall{k}_pl{i}", wp, 0.03, 0.985, i / parts, (i + 1) / parts, 0.28, 0.5, TONES[(tone * 7 + 3) % len(TONES)], na=1, nt=1,
                                     gap=0.55))
                tone += 1
    # ---- the ribs over the joints: a flange with a fin on it from the collar over each marked vertex down the
    # wall to the plinth, a gold wire on the fin's edge, bolts through the flange on the sides the camera sees
    nb = 0
    for k in range(n):
        if not OUTLINE[k]["rib"]:
            continue
        long = (M.roof(float(k), 1.0) - M.roof(float(k), 0.0)).length > 7.0
        pts, nrm = [], []
        for t in ((0.06, 0.30, 0.55, 0.78, 0.93) if long else (0.10, 0.55)):
            pts.append(M.roof(float(k), t))
            nrm.append((M.roof_n(max(0.0, k - 0.03), t) + M.roof_n(min(n - 1.0, k + 0.03), t)).normalized())
        wn = Vector((0.0, 0.0, 0.0))
        for j in (k - 1, k):
            if 0 <= j < n - 1:
                wn += M.wall_n(min(max(k + (0.01 if j == k else -0.01), j + 0.001), j + 0.999))
        wn.normalize()
        eave = M.roof(float(k), 1.0)
        pts.append(eave)
        nrm.append((nrm[-1] + wn).normalized())
        foot = M.wall(float(k), 1.0)
        pts.append(eave.lerp(foot, 0.5))
        nrm.append(wn)
        pts.append(foot)
        nrm.append(wn)
        low = [1.0] * (len(pts) - 2) + [0.85, 0.42]         # (it dies into the plinth: the foot stays inside the plinth's margin)
        main.append(ribbon(f"rib{k}", pts, nrm, [(-1.0, -0.3), (1.0, -0.3), (1.0, 0.5), (0.42, 1.25), (-0.42, 1.25), (-1.0, 0.5)], "ob_teal_dk", low))
        main.append(ribbon(f"rib{k}_wire", pts, nrm, [(-0.26, 1.2), (0.26, 1.2), (0.26, 1.5), (-0.26, 1.5)], "ob_trim", low))
        on = M.out_normal(k)
        if on.y < 0.35 or on.x < -0.5:                     # the south and the west: where the game camera looks
            for i in ((1, 3, len(pts) - 2) if long else (1, len(pts) - 2)):
                p, nn = pts[i], nrm[i]
                t = (pts[i + 1] - pts[i - 1]).normalized()
                b = nn.cross(t).normalized()
                for sgn in (-1, 1):
                    main.append(BC.bolt(f"rib{k}_b{i}{sgn}", p + b * (sgn * 0.72) + nn * 0.5, nn, 0.36, 0.26, "ob_trim"))
                    nb += 1
    # ---- the eaves: a gold line, a dark drip edge under it
    for k in range(n - 1):
        a, b = M.roof(float(k), 1.0), M.roof(float(k + 1), 1.0)
        o = Vector((M.en[k][0], M.en[k][1], 0.0))
        main.append(beam(f"eaves{k}", tuple(a + o * 0.15), tuple(b + o * 0.15), 0.6, 0.5, "ob_trim"))
        if M.lean[k]:
            dn = Vector((0.0, 0.0, -0.5))
            main.append(beam(f"drip{k}", tuple(a + o * 0.42 + dn), tuple(b + o * 0.42 + dn), 0.36, 0.5, "ob_teal_dk"))
    # ---- the collar the serpent lies on (a gold ring, studs round it), the dark deck inside it
    main.append(K.lathe_loop("collar", AX, [(16.6, ROOF_Z - 1.5), (18.0, ROOF_Z - 1.5), (18.3, ROOF_Z - 0.75), (18.0, ROOF_Z), (16.6, ROOF_Z)],
                             "ob_trim", 48))
    main.append(K.cyl("collar_deck", AX, 16.7, ROOF_Z - 1.3, ROOF_Z - 0.1, "ob_well", 32))
    # the drum under it: where a valley's roof falls away from the pile, the pile's own wall shows (enamel, a gold band)
    # (not across the forecourt: the portal stands there)
    a0 = math.degrees(math.atan2(M.foot[0][1] - AX[1], M.foot[0][0] - AX[0])) + 1.5
    a1 = math.degrees(math.atan2(M.foot[-1][1] - AX[1], M.foot[-1][0] - AX[0])) % 360.0 - 1.5
    main.append(K.arc("drum", AX, 15.0, RC - 0.1, a0, a1, 9.5, ROOF_Z - 1.45, "ob_teal_dk", 44))
    main.append(K.arc("drum_band", AX, RC - 0.2, RC + 0.2, a0, a1, 13.6, 14.2, "ob_trim", 44))
    for i in range(24):
        a = math.radians(7.5 + 15.0 * i)
        if math.sin(a) > 0.45:                             # (not behind: never seen from the game camera)
            continue
        p = Vector((AX[0] + 18.22 * math.cos(a), AX[1] + 18.22 * math.sin(a), ROOF_Z - 0.75))
        main.append(BC.bolt(f"collar_stud{i}", p, (math.cos(a), math.sin(a), 0.0), 0.5, 0.26, "ob_gold_dk"))
    # ---- small cut stones on three roofs, each in a bezel
    for i, (s, t) in enumerate(ROOF_GEMS):
        p, nn = M.roof(s, t), M.roof_n(s, t)
        out_ = []
        set_gem(out_, f"roofgem{i}", p + nn * 0.2, nn, (0, 0, 1), 1.45, 1.45, 1.0, broken=DAMAGED and i in BROKEN_ROOF_GEMS)
        main.extend(out_)
    log(f"mound: {tone} plates, {nb} bolts")
    if DAMAGED:
        wreck_plates(main)


def wreck_plates(main):
    """The damaged model: the MISSING plates are taken out - the dark core shows, three members of its frame across
    the hole -, the BUCKLED ones are sprung from their seats (tilted about their own middle, lifted)."""
    from mathutils import Matrix
    names = {o.name: o for o in main}
    lost = [n_ for n_ in list(MISSING) + list(BUCKLED) if n_ not in names]
    if lost:
        raise SystemExit("wreck_plates: no such plate: " + ", ".join(lost))

    def frame_of(o):
        """(middle, out, the long way, the short way, half length, half width) of a plate."""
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
        for i, f in enumerate((-0.5, 0.05, 0.55)):         # the frame under it
            q = c + e1 * (f * a1) - n * 0.2
            main.append(beam(f"{name}_frame{i}", tuple(q - e2 * (a2 * 0.92)), tuple(q + e2 * (a2 * 0.92)), 0.5, 0.45, "steel"))
        main.append(beam(f"{name}_tie", tuple(c - e1 * (a1 * 0.9) - n * 0.25), tuple(c + e1 * (a1 * 0.9) - n * 0.25), 0.4, 0.35, "steel"))
    for name, (tilt, lift) in BUCKLED.items():
        o = names[name]
        c, n, e1, e2, a1, a2 = frame_of(o)
        axis = (e1 * 0.8 + e2 * 0.6).normalized()
        o.data.transform(Matrix.Translation(c + n * lift) @ Matrix.Rotation(math.radians(tilt), 4, axis) @ Matrix.Translation(-c))


# ------------------------------------------------------------------------------------------------
# The niches: an arched housing on a lobe's leaning face, a gold frame, the recess, the cut stone in its bezel


def niche(main, name, face, slope, edge, w, broken=False):
    """slope = the wall's length up the slope at the niche's middle, edge = at the housing's two sides (a gable).
    broken (the damaged model): its stone is shattered, shards lie on the sill."""
    r = w / 2
    z0 = face.z0
    sill = 0.9
    h_leg = max(2.4, min(slope - sill - r - 1.3 - 0.7, edge - sill - 0.5))
    z_sill, z_spring = z0 + sill, z0 + sill + h_leg
    proud, deep = 0.55, 1.5
    main.append(arch_band(f"{name}_house", face, r, r + 1.3, z0, z_spring, -2.4, proud, "ob_teal_dk"))
    main.append(fbox(f"{name}_sill", face, -r - 0.02, r + 0.02, -2.4, proud, z0, z_sill, "ob_teal_dk"))
    main.append(arch_band(f"{name}_frame", face, r - 0.05, r + 0.75, z_sill - 0.35, z_spring, proud - 0.1, proud + 0.3, "ob_trim"))
    main.append(fbox(f"{name}_sillbar", face, -r - 0.75, r + 0.75, proud - 0.1, proud + 0.4, z_sill - 0.45, z_sill + 0.05, "ob_trim"))
    main.append(arch_panel(f"{name}_back", face, r + 0.05, z_sill - 0.1, z_spring, proud - deep - 0.25, proud - deep, "ob_niche"))
    for i, a in enumerate((35.0, 90.0, 145.0)):            # studs on the frame
        p = Vector(face.P((r + 0.38) * math.cos(math.radians(a)), proud + 0.28, z_spring + (r + 0.38) * math.sin(math.radians(a))))
        main.append(BC.bolt(f"{name}_stud{i}", p, face.n, 0.34, 0.2, "ob_gold_dk"))
    zc = z_sill + 0.25 + (h_leg + r - 0.25) / 2
    set_gem(main, f"{name}_gem", face.P(0.0, proud - deep, zc), face.n, face.up, (h_leg + r) / 2 - 0.55, r - 0.62, 1.45, broken=broken)
    if broken:
        for i, (u, dz, ln) in enumerate(((-0.9, 0.0, 1.1), (0.5, 0.05, 0.8), (1.3, 0.0, 0.6))):
            a = Vector(face.P(u, proud - 0.6, z_sill + 0.2 + dz))
            main.append(beam(f"{name}_shard{i}", tuple(a), tuple(a + Vector(face.a) * ln + face.n * 0.35), 0.45, 0.3, "ob_gem_dk"))


def niches(main, moving, anchors):
    M = MOUND
    for k, v in enumerate(OUTLINE):
        if v["tag"] == "niche":                            # at the peak of a gabled end: the edges k - 1 and k are one wall
            half = min(M.edge_len(k - 1), M.edge_len(k))
            w = min(5.2, 2.0 * half - 3.6)
            face, slope = M.edge_face(k, 0.0)
            rise = lambda u: (M.E(k + u / M.edge_len(k))[2] - PLINTH) * math.hypot(1.0, M.lean[k])
            niche(main, f"niche{k}", face, slope, min(rise(w / 2 + 1.3), (M.E(k - (w / 2 + 1.3) / M.edge_len(k - 1))[2] - PLINTH) * math.hypot(1.0, M.lean[k - 1])), w,
                  broken=DAMAGED and k in BROKEN_NICHES)


# ------------------------------------------------------------------------------------------------
# The plinth, the forecourt's floor, the path, the sand in the corners


def plinth(main, moving, anchors):
    M = MOUND
    n = M.n()
    ring = offset_poly(M.foot, MARGIN)                     # (the open polygon's two ends are replaced below)
    x0, x1 = DOOR["x"] - 6.0, DOOR["x"] + 6.0              # the notch: the forecourt and the hall's floor stay at ground level
    front = M.foot[1][1] - MARGIN
    poly = [(x1, front)] + ring[3:n - 2] + [(x0, front), (x0, 17.2), (x1, 17.2)]
    main.append(slab("plinth", poly, 0.0, PLINTH, "ob_stone", 0.4))
    # the forecourt's floor and the hall's, then the path out over the walkable row (0.25 px thin: infantry get no deck)
    hw = DOOR["width"] / 2 + 0.4
    # (the comparison with the concept: its base begins at the valley between the two front lobes, VALLEY - what of
    # the paved way lies south of that is path)
    main.append(K.box("court_floor", x0, x1, VALLEY if BODY_ONLY else front, 17.2, 0.0, 0.25, "ob_path"))
    if not BODY_ONLY:
        main.append(K.box("path", DOOR["x"] - hw, DOOR["x"] + hw, DOOR["path_to"], front, 0.0, 0.25, "ob_path"))
        for s in (-1, 1):
            xk = DOOR["x"] + s * (hw + 0.3)
            main.append(K.box(f"kerb{s}", xk - 0.3, xk + 0.3, DOOR["path_to"], front, 0.0, 0.4, "ob_stone_dk"))
    nj = max(1, int((DOOR["y"] - DOOR["path_to"]) / 3.5))
    for i in range(1, nj):
        y = DOOR["y"] - (DOOR["y"] - DOOR["path_to"]) * i / nj
        if BODY_ONLY and y < VALLEY:
            continue
        w = hw if y < front else 6.0
        main.append(K.box(f"joint{i}", DOOR["x"] - w + 0.1, DOOR["x"] + w - 0.1, y - 0.07, y + 0.07, 0.2, 0.3, "ob_stone_dk"))
    main.append(K.box("sill", DOOR["x"] - DOOR["width"] / 2, DOOR["x"] + DOOR["width"] / 2, DOOR["y"] - 0.5, DOOR["y"] + 0.5, 0.0, 0.38,
                      "ob_stone_dk"))
    for i in range(6):                                     # a hazard edge on the threshold
        xa = DOOR["x"] - 4.8 + 1.6 * i
        main.append(K.box(f"sill_hz{i}", xa, xa + 1.6, DOOR["y"] - 0.62, DOOR["y"] - 0.5, 0.05, 0.4, "hz_y" if i % 2 else "hz_k"))
    # sand drifted into the valleys between the lobes: long low mounds against the plinth and the walls' foot
    for i, (sd, r, h) in enumerate(DRIFTS):
        fx, fy = M.F(sd)
        k = min(int(sd), n - 2)
        c = (fx + M.en[k][0] * (MARGIN - 0.35), fy + M.en[k][1] * (MARGIN - 0.35), 0.0)
        along = (-M.en[k][1], M.en[k][0], 0.0)
        main.append(HS.revolve(f"drift{i}", c, (0.0, 0.0, 1.0), [(r, 0.0), (r * 0.84, h * 0.40), (r * 0.56, h * 0.78), (r * 0.2, h * 0.97), (0.0, h)],
                               "ob_sand", 12, squash=0.58, hint=along))
    # sand banked against the hall: a slope from the plinth's edge up the leaning walls, all round but the
    # forecourt - higher in the valleys and where the wind piles it, low under the niches and at the service door.
    # It lies on the plinth (inside its outline: the building's silhouette stays what it is).
    def bank_h(sv):
        k = min(int(sv), n - 2)
        f = sv - k
        lo = min(1.0, 2.4 * min(f, 1.0 - f) + 0.15)        # (the tags of the edge's two ends hold at the ends)
        h = 2.3 + 1.5 * math.sin(1.9 * sv + 0.8) + 0.9 * math.sin(4.7 * sv + 2.0)
        for q, tag in ((k, OUTLINE[k]["tag"]), (k + 1, OUTLINE[k + 1]["tag"])):
            near = 1.0 - min(1.0, abs(sv - q) * 1.6)
            if tag == "niche":
                h -= near * (h - 0.7)
        if OUTLINE[k]["tag"] == "door":
            h = 0.5 + (h - 0.5) * (1.0 - lo)
        return max(0.5, min(h, 0.62 * (M.E(sv)[2] - PLINTH)))
    bm = bmesh.new()
    prev = None
    for k in range(1, n - 2):                              # (not the forecourt's two walls)
        for j in range(4 if k < n - 3 else 5):
            sv = k + j / 4.0
            fx, fy = M.F(sv)
            en = M.en[min(int(sv), n - 2)] if j else tuple(M.out_normal(k)[:2])
            h = bank_h(sv)
            ze = M.E(sv)[2]
            wp = M.wall(sv, 1.0 - h / (ze - PLINTH)) + M.wall_n(sv) * 0.95
            cur = [(fx + en[0] * (MARGIN - 0.04), fy + en[1] * (MARGIN - 0.04), PLINTH + 0.05),
                   (fx + en[0] * 0.30, fy + en[1] * 0.30, PLINTH + 0.42 * h), tuple(wp)]
            if prev is not None:
                for a in range(2):
                    bm.faces.new([bm.verts.new(q) for q in (prev[a], cur[a], cur[a + 1], prev[a + 1])])
            prev = cur
    bmesh.ops.remove_doubles(bm, verts=bm.verts, dist=1e-5)
    main.append(new_obj("sand_bank", bm, "ob_sand"))


# ------------------------------------------------------------------------------------------------
# The doorway: an arched portal into the hall under the coils


def portal(main, moving, anchors):
    x, yd, w = DOOR["x"], DOOR["y"], DOOR["width"]
    r = w / 2
    zs, top = DOOR["spring"], ROOF_Z - 1.4
    x0, x1 = MOUND.foot[-1][0], MOUND.foot[0][0]           # between the forecourt's walls
    arch = [(x + r * math.cos(math.pi * j / 12), zs + r * math.sin(math.pi * j / 12)) for j in range(13)]   # east -> west
    sec = [(x0, 0.0), (x - r, 0.0), (x - r, zs)] + arch[::-1][1:-1] + [(x + r, zs), (x + r, 0.0), (x1, 0.0), (x1, top), (x0, top)]
    yb = yd + DOOR["depth"]

    def block(name, y0, y1, material):
        bm = bmesh.new()
        rings_solid(bm, [[(u, y, z) for (u, z) in sec] for y in (y0, y1)])
        return new_obj(name, bm, material)
    main.append(block("portal_front", yd, yd + 1.1, "ob_teal_dk"))
    main.append(block("hall_vault", yd + 1.1, yb, "ob_hall"))
    main.append(K.box("hall_back", x0 + 0.5, x1 - 0.5, yb, yb + 0.8, 0.0, top, "ob_hall"))
    face = Face((x, yd), 270.0)
    main.append(arch_band("portal_arch", face, r - 0.02, r + 0.9, 0.0, zs, -0.2, 0.45, "ob_trim", 14))
    for i in range(9):                                     # studs round the archivolt
        a = math.radians(18.0 + 18.0 * i)
        p = Vector(face.P((r + 0.45) * math.cos(a), 0.45, zs + (r + 0.45) * math.sin(a)))
        main.append(BC.bolt(f"portal_stud{i}", p, face.n, 0.4, 0.22, "ob_gold_dk"))
    for s in (-1, 1):                                      # the legs' base blocks, a plate with bolts on each jamb
        main.append(fbox(f"portal_base{s}", face, s * (r + 0.85) - 0.75, s * (r + 0.85) + 0.75, -0.1, 0.75, 0.0, 1.7, "ob_stone_dk"))
        for i, z in enumerate((4.0, 8.0)):
            main.append(BC.bolt(f"portal_jb{s}{i}", Vector(face.P(s * (r + 0.45), 0.45, z)), face.n, 0.36, 0.2, "ob_gold_dk"))
    # the keystone: the warm lamp over the doorway sits in it
    main.append(K.box("portal_key", x - 0.95, x + 0.95, yd - 0.75, yd + 0.2, zs + r - 0.35, zs + r + 1.15, "ob_trim", 0.0, 0.8))
    lp = (x, yd - 0.8, zs + r + 0.42)
    if DAMAGED:                                            # broken: a dark stub in the keystone, a shard of its globe; its
        main.append(K.cyl("portal_lamp", (lp[0], lp[1] + 0.15), 0.32, lp[2] - 0.35, lp[2] + 0.1, "ob_stone_dk", 6))     # effect point stays, tiny
        main.append(beam("portal_lamp_shard", (lp[0] - 0.4, lp[1] - 0.1, lp[2] - 0.3), (lp[0] + 0.1, lp[1] - 0.35, lp[2] + 0.25), 0.3, 0.12, "ob_lens"))
    else:
        main.append(K.ball("portal_lamp", lp, 0.55, "lamp", 8))
    anchors.append(("fx_light_0", (lp[0], lp[1] - 0.3, lp[2]), 0.05 if DAMAGED else 1.0))
    main.append(K.box("portal_cornice", x0 - 0.2, x1 + 0.2, yd - 0.45, yd + 1.3, top - 0.1, top + 0.45, "ob_trim"))
    # the signal lamps either side of the arch (fx_work: they run while the barracks trains)
    for i, s in enumerate((-1, 1)):
        p = (x + s * (r + 1.2), yd - 0.25, zs + 3.6)
        main.append(K.box(f"work{i}_socket", p[0] - 0.55, p[0] + 0.55, yd - 0.3, yd + 0.1, p[2] - 0.75, p[2] + 0.75, "ob_trim"))
        main.append(K.ball(f"work{i}_lens", (p[0], yd - 0.35, p[2]), 0.42, "ob_lens", 8))
        anchors.append((f"fx_work_{i}", p, 0.8))
    # inside: two bronze hoops under the vault
    for i, y in enumerate((yd + 3.4, yd + 7.0)):
        hf = Face((x, y), 270.0)
        main.append(arch_band(f"hall_hoop{i}", hf, r - 0.45, r + 0.05, 0.0, zs, -0.35, 0.35, "ob_pole", 12))
    # the hall's light (the "glow" node): a warm strip under the vault's crown, a lit panel low on the back wall and a
    # sconce on either side wall - low, where the game camera looks in through the arch
    import heavy_factory_kit as HF
    lit = [(K.box("glow_hall_strip", x - 2.0, x + 2.0, yb - 5.0, yb - 3.6, zs + r - 0.55, zs + r - 0.2, "ob_hall"), "GLOW_bay", LAMP_RGB, 2.5),
           (K.box("glow_hall_panel", x - 3.2, x + 3.2, yb - 0.2, yb + 0.06, 1.4, 5.4, "ob_hall"), "GLOW_window", WARM_RGB, 1.2)]
    for s in (-1, 1):
        sconce = K.box(f"glow_hall_sconce{s}", x + s * (r - 0.22), x + s * (r + 0.05), yd + 4.4, yd + 6.0, 2.6, 4.6, "ob_hall")
        lit.append((sconce, "GLOW_window", WARM_RGB, 1.2))
    # (ballast, hidden in the back wall: keeps these four boxes whole in the simplified model - ordos_serpent.ballast)
    lit.append((HS.ballast("glow_ballast", (x, yb + 0.45, 3.0), (0.0, 1.0, 0.0), 8, 0.5, "ob_hall"), "GLOW_window", WARM_RGB, 1.2))
    glow = []
    for o, mat, rgb, k in lit:
        o.data.materials.clear()
        o.data.materials.append(HF.glow_material(mat, rgb, k))
        glow.append(o)
    moving.append((glow, "glow", (0.0, 0.0, 0.0), None))


# ------------------------------------------------------------------------------------------------
# Human-scale fittings: the service door in its porch, the ladder to the roof hatch, vents, a conduit, the number


def fittings(main, moving, anchors):
    M = MOUND
    n = M.n()
    for k, v in enumerate(OUTLINE[:-1]):
        what = v["tag"]
        face, slope = M.edge_face(k)
        ln = M.edge_len(k)
        if what == "door":
            # an upright porch out of the leaning wall, the door in its front
            fx, fy = M.F(k + 0.5)
            o = M.en[k]
            ang = face.ang
            c = (fx - o[0] * 1.5, fy - o[1] * 1.5)
            main.append(obox("porch", c, ang - 90.0, 2.25, 1.9, PLINTH, PLINTH + 6.5, "ob_teal_dk", 0.0, 0.97))
            main.append(obox("porch_cap", c, ang - 90.0, 2.5, 2.15, PLINTH + 6.5, PLINTH + 6.95, "ob_trim"))
            lamp = BC.door(main, "sdoor", (fx + o[0] * 0.4, fy + o[1] * 0.4), ang, PLINTH, 2.5, 4.9)
            anchors.append(("fx_light_6", lamp, 0.6))
            # a gland box on the porch's east side, a conduit from it along the walls' foot into the south-west valley
            e = (-face.a.x, -face.a.y)                         # along the wall, eastwards
            g = (fx + e[0] * 2.45 - o[0] * 0.5, fy + e[1] * 2.45 - o[1] * 0.5)
            main.append(obox("gland", g, ang - 90.0, 0.3, 0.5, PLINTH + 1.3, PLINTH + 3.1, "door_fr"))
            pts = [(g[0] + e[0] * 0.3, g[1] + e[1] * 0.3, PLINTH + 1.5), (g[0] + e[0] * 0.3 + o[0] * 0.6, g[1] + e[1] * 0.3 + o[1] * 0.6, PLINTH + 0.4)]
            for s in (k + 1.25, k + 1.75, k + 2.0, k + 2.45):
                q = M.F(s)
                nn = M.en[min(int(s), n - 2)] if s != k + 2.0 else M.out_normal(k + 2)
                pts.append((q[0] + nn[0] * 0.32, q[1] + nn[1] * 0.32, PLINTH + 0.4))
            main.extend(K.pipe("conduit", pts, 0.26, "rubber", 6))
            for i, q in enumerate(pts[2:]):
                main.append(K.box(f"conduit_clamp{i}", q[0] - 0.4, q[0] + 0.4, q[1] - 0.4, q[1] + 0.4, PLINTH - 0.05, PLINTH + 0.75, "door_fr"))
        elif what == "vent":
            hw = min(1.6, ln / 2 - 1.2)
            z0 = PLINTH + slope * 0.34
            main.append(fbox(f"vent{k}_f", face, -hw - 0.45, hw + 0.45, -0.2, 0.42, z0 - 0.4, z0 + 2.8, "door_fr"))
            main.append(fbox(f"vent{k}_d", face, -hw, hw, 0.0, 0.5, z0, z0 + 2.4, "ob_niche"))
            for i in range(3):
                z = z0 + 0.4 + 0.8 * i
                main.append(fbox(f"vent{k}_s{i}", face, -hw, hw, 0.3, 0.7, z - 0.17, z + 0.17, "steel"))
        elif what == "number":
            # the unit number, stencilled pale on the enamel
            st = WallText(face.P(1.65, 0.0, PLINTH + slope * 0.42), -face.a, -face.up, face.n)      # (its bottom left corner)
            BC.stencil(main, "num", st, "07", 0.0, 0.0, 1.35, 2.3, 0.44, "ob_stencil")
        elif what == "ladder":
            # up the leaning wall and over the eaves onto the roof, to the hatch
            s0 = k + 0.5
            ds = 0.75 / ln
            stand = 0.7
            pa, pb = [], []
            for s, lst in ((s0 - ds, pa), (s0 + ds, pb)):
                wn = M.wall_n(s)
                lst.append(tuple(M.wall(s, 1.0) + wn * stand))
                lst.append(tuple(M.wall(s, 0.0) + (wn + M.roof_n(s, 1.0)).normalized() * stand))
                for t in (0.8, 0.6, HATCH[1] + 0.09):
                    lst.append(tuple(M.roof(s, t) + M.roof_n(s, t) * stand))
            BC.ladder(main, "ladder", pa, pb)
            for i, (wv, tv) in enumerate(((0.75, None), (0.25, None), (None, 0.9), (None, 0.62))):      # stand-offs
                for s in (s0 - ds, s0 + ds):
                    if wv is not None:
                        q, nn = M.wall(s, wv), M.wall_n(s)
                    else:
                        q, nn = M.roof(s, tv), M.roof_n(s, tv)
                    main.append(beam(f"ladder_st{i}{s > s0}", tuple(q + nn * 0.2), tuple(q + nn * stand), 0.22, 0.22, "rail"))
    # the roof hatch at the ladder's top: a round coaming, a lid with a bar, a hazard ring
    hp, hn = M.roof(*HATCH), M.roof_n(*HATCH)
    main.append(tube("hatch", tuple(hp - hn * 0.2), tuple(hp + hn * 0.7), 1.55, "ob_teal_dk", 12))
    main.append(HS.revolve("hatch_ring", hp + hn * 0.45, hn, [(1.55, 0.0), (1.8, 0.0), (1.8, 0.3), (1.55, 0.3)], "hz_y", 12))
    main.append(tube("hatch_lid", tuple(hp + hn * 0.7), tuple(hp + hn * 0.95), 1.3, "door", 12))
    e = (hn.cross(Vector((0, 0, 1)))).normalized()
    main.append(beam("hatch_bar", tuple(hp + hn * 1.1 - e * 0.8), tuple(hp + hn * 1.1 + e * 0.8), 0.2, 0.2, "door_fr"))


# ------------------------------------------------------------------------------------------------
# The serpent (ordos_serpent.py)


def serpent(main, moving, anchors):
    """Round 3's serpent, built where it lay then, and turned whole about the pile's axis by SERPENT_YAW."""
    own, eyes = [], []                                     # its still parts, its eyes' nodes: both turned at the end
    pile, levels, cap, turn_of = HS.pile_path(PILE, ROOF_Z)
    h, pt = math.radians(HEAD["heading"]), math.radians(HEAD["pitch"])
    d = Vector((math.cos(pt) * math.cos(h), math.cos(pt) * math.sin(h), math.sin(pt)))
    dh, up = Vector((math.cos(h), math.sin(h), 0.0)), Vector((0.0, 0.0, 1.0))
    skull = NECK[-1]
    ctrl = pile[-3:] + list(NECK) + [(skull[0] + d.x * 2.2, skull[1] + d.y * 2.2, skull[2] + d.z * 2.2, skull[3])]
    neck = HS.catmull(ctrl, 8)[2 * 8 + 1:]                 # from just after the pile's last sample
    n_pile = len(pile)

    def back(i, t):
        """The way the body's back looks: up on the pile; on the reared neck away from where the head looks (the
        tangent turned a quarter in the head's upright plane): the hood's back is behind the head."""
        if i < n_pile:
            return up
        w = min(1.0, (i - n_pile + 1) / 10.0)
        hv = up * t.dot(dh) - dh * t.z
        return up.lerp(hv.normalized(), w * w * (3.0 - 2.0 * w)) if hv.length > 1e-3 else up
    line = HS.Line(pile + neck, back)

    def hidden(s):                                         # the lower turns' inner half is never seen
        i, _ = line.index(s)
        return s > 14.0 and i < n_pile - 1 and turn_of[i] < 2.9
    parts = HS.body("serpent_body", line, hidden, BODY, ("ob_gold", "ob_gold_pale"))
    own.extend(parts)
    # ---- the lap of the top turn. The top turn is a ramp: it starts a body's height lower than it ends (the
    # coil climbs), and the pile leans. Round 3 closed it with the core's flat top and a sand floor at the height
    # of the turn's END: over the turn's low start that stood out as a dark drum with a pale lid ("a can", the
    # owner in the game - and the yaw turns that side to the player). Now sand LIES in the lap, a low heap: from the
    # inner shoulder of the turn's lowest part up to a rounded middle, banked up against the body where the turn
    # lies higher, its edge inside the body all round; the core ends under it.
    per = int(round(360.0 / PILE["step"]))
    c4 = Vector((cap[2][0], cap[2][1], 0.0))
    top = range(n_pile - per, n_pile)                      # once round the lap: the third turn's end (under the neck), the fourth turn
    z0 = min(pile[j][2] + 0.62 * pile[j][3] for j in top)
    at = [pile[j] for j in list(top)[::3]]
    zs = [max(z0, z - 0.45 * r) for (x, y, z, r) in at]
    for _ in range(2):                                     # (no step at the neck's foot, where the turn's high end meets its low start)
        zs = [max(z0, (zs[i - 1] + 2.0 * zs[i] + zs[(i + 1) % len(zs)]) / 4.0) for i in range(len(zs))]
    rim = []
    for (x, y, z, r), zq in zip(at, zs):
        q = Vector((x, y, 0.0))
        q += (c4 - q).normalized() * math.sqrt(max(0.0, (0.85 * r) ** 2 - (zq - z) ** 2))
        rim.append((q.x, q.y, zq))
    dunes = [(c4.x + rho * math.cos(math.radians(az)), c4.y + rho * math.sin(math.radians(az)), rad, hgt) for (az, rho, rad, hgt) in LAP_DUNES]

    def heap(x, y, z, f):
        px, py = c4.x + (x - c4.x) * f, c4.y + (y - c4.y) * f
        pz = z0 + (z - z0) * f ** 2.2 + 2.2 * (1.0 - f * f)
        for (dx, dy, rad, hgt) in dunes:                   # smaller heaps on it (they die out at the body)
            u = math.hypot(px - dx, py - dy) / rad
            if u < 1.0:
                pz += hgt * (1.0 - u * u) ** 2 * (1.0 - f ** 4)
        return (px, py, pz)
    rings = [[(x, y, z - 1.4) for (x, y, z) in rim]]
    for f in (1.0, 0.86, 0.72, 0.58, 0.44, 0.30, 0.15):
        rings.append([heap(x, y, z, f) for (x, y, z) in rim])
    bm = bmesh.new()
    rings_solid(bm, rings)
    own.append(new_obj("serpent_sand", bm, "ob_sand"))
    # the core inside the pile: closes it (nothing shows between the turns, a soldier in the hall stays hidden)
    rings = [K.circle(levels[0][2][0], levels[0][2][1], levels[0][0], ROOF_Z - 0.3, 28)]
    rings += [K.circle(c[0], c[1], r, min(z, z0 - 1.6), 28) for (r, z, c) in levels]
    bm = bmesh.new()
    rings_solid(bm, rings)
    own.append(new_obj("serpent_core", bm, "ob_well"))
    # ---- house-colour straps round the coils, a collar under the hood: each a band with a gold edge either side and
    # a gold buckle (the damaged model: scorched, one of them torn)
    def strap_at(tag, sv, width, at, torn=False, part=None):
        part = (9, 13) if torn else part
        own.append(K.house(HS.strap(f"strap{tag}", line, sv, width, BODY, "HOUSE", 1.075, part), 0.42 if DAMAGED else 0.9))
        for e, dv in enumerate((-width / 2, width / 2)):
            own.append(HS.strap(f"strap{tag}_e{e}", line, sv + dv, 0.36, BODY, "ob_trim", 1.115, part, rows=1))
        if not torn:
            q, t = HS.ring_at(line, sv, BODY, 1.14)[at], line.at(sv)[1]
            own.append(beam(f"strap{tag}_buckle", tuple(q - t * 0.8), tuple(q + t * 0.8), 1.2, 0.5, "ob_trim"))
    for j, (turn, width) in enumerate(STRAPS):
        i = min(range(n_pile), key=lambda q: abs(turn_of[q] - turn))
        strap_at(j, line.s[i], width, 9, DAMAGED and j == TORN_STRAP, (5, 14))       # (a coil's outer half: the rest is never seen)
    strap_at("_collar", line.length - COLLAR[0], COLLAR[1], 0)
    HS.head(own, eyes, skull[:3], d, HEAD, log)
    # ---- the whole serpent turned about the pile's axis
    spin = Matrix.Rotation(math.radians(SERPENT_YAW), 4, "Z")
    turn = Matrix.Translation((AX[0], AX[1], 0.0)) @ spin @ Matrix.Translation((-AX[0], -AX[1], 0.0))
    for o in own:
        o.data.transform(turn)
        o.data.update()
    for gems, name, origin, axis in eyes:                  # (an eye is built about its node's own origin)
        for o in gems:
            o.data.transform(spin)
            o.data.update()
        moving.append((gems, name, tuple(turn @ Vector(origin)), axis))
    main.extend(own)
    top_pile = max(z + r for (x, y, z, r) in pile)
    top = max(v.co.z for o in own if o.name.startswith("serpent") for v in o.data.vertices)
    end = turn @ Vector(pile[-1][:3])
    eye = sum((Vector(e[2]) for e in moving if e[1].startswith("eye_")), Vector()) / 2.0
    log(f"serpent: {line.length:.0f} px long, {V2.tri_count(parts)} triangles in the body; the pile's top {top_pile:.1f} px, the head's top {top:.1f} px; "
        f"turned {SERPENT_YAW:g} deg: the body leaves the pile at ({end.x:.1f}, {end.y:.1f}, {end.z:.1f}), the eyes' middle is at "
        f"({eye.x:.1f}, {eye.y:.1f}, {eye.z:.1f}), the head looks {(HEAD['heading'] + SERPENT_YAW) % 360.0:g} deg")


# ------------------------------------------------------------------------------------------------
# The flag poles on the two front lobes; each flag a chain of strips (nodes flag_K_N)


def cloth(name, length, h, t0, t1, shade, nx=6):
    """A flag's strip about its hinge (the local origin; x along the cloth, z up): two sheets back to back, each a row
    of nx flat quads. t0 / t1 = how much of the height is left at its two ends (a torn flag's ragged top edge).
    Sheets, not a box: the simplified model (reimagined_kit.export_lod) thins every node's mesh to a third - a
    12-triangle box comes out as jagged teeth, a row of coplanar quads as the same rectangle."""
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


def flags(main, moving, anchors):
    if BODY_ONLY:
        return
    F = FLAG
    for k, (x, y) in enumerate(POLES):
        z0 = MOUND.top(x, y)
        bent = DAMAGED and k == BENT_POLE
        main.append(K.cyl(f"pole{k}_socket", (x, y), 0.8, z0 - 0.8, z0 + 1.0, "ob_trim", 10, 0.6))
        if bent:
            # the damaged model: the pole is bent over above the flag's middle (the flag's hinge - every strip's
            # origin - stays where it is), the flag torn off its upper ring: what is left hangs in a ragged triangle
            zb = F["z0"] + F["h"] * 0.6
            tip = (x + 3.5, y - 1.1, zb + 3.3)
            main.append(tube(f"pole{k}", (x, y, z0 - 0.5), (x, y, zb), 0.34, "ob_pole", 8, 0.3))
            main.append(tube(f"pole{k}_bent", (x, y, zb - 0.1), tip, 0.3, "ob_pole", 8, 0.24))
            main.append(K.ball(f"pole{k}_finial", (tip[0] + 0.35, tip[1] - 0.1, tip[2] + 0.3), 0.6, "ob_trim", 8))
            main.append(K.cyl(f"pole{k}_ring{int((F['z0'] + 0.3) * 10)}", (x, y), 0.46, F["z0"] + 0.14, F["z0"] + 0.46, "ob_trim", 8))
        else:
            main.append(tube(f"pole{k}", (x, y, z0 - 0.5), (x, y, F["top"]), 0.34, "ob_pole", 8, 0.24))
            main.append(K.ball(f"pole{k}_finial", (x, y, F["top"] + 0.5), 0.6, "ob_trim", 8))
            for z in (F["z0"] + 0.3, F["z0"] + F["h"] - 0.3):       # the two rings the flag hangs from
                main.append(K.cyl(f"pole{k}_ring{int(z * 10)}", (x, y), 0.46, z - 0.16, z + 0.16, "ob_trim", 8))
        yaw = WIND
        hinge = Vector((x + 0.34 * math.cos(math.radians(yaw)), y + 0.34 * math.sin(math.radians(yaw)), F["z0"] + F["h"] / 2))
        near = 1e9                                         # how near the flag comes to the pile's axis (the coils reach 17.9 px)
        for i in range(F["n"]):
            yaw += F["wave"][i]
            near = min(near, math.hypot(hinge.x - AX[0], hinge.y - AX[1]),
                       math.hypot(hinge.x + math.cos(math.radians(yaw)) * F["strip"] - AX[0], hinge.y + math.sin(math.radians(yaw)) * F["strip"] - AX[1]))
            if bent:                                       # the torn top edge at the strip's two ends (of the flag's height); scorched
                o = cloth(f"flag{k}_{i}", F["strip"] + 0.04, F["h"], TORN[i], TORN[i + 1], 0.50 if i % 2 else 0.42)
            else:
                o = cloth(f"flag{k}_{i}", F["strip"] + 0.04, F["h"], 1.0, 1.0, 0.92 if i % 2 else 0.84)
            opt = dict(yaw=yaw)
            if i:
                opt["parent"] = f"flag_{k}_{i - 1}"
            moving.append(([o], f"flag_{k}_{i}", tuple(hinge), (0, 0, 1), opt))
            hinge = hinge + Vector((math.cos(math.radians(yaw)), math.sin(math.radians(yaw)), 0.0)) * F["strip"]
        log(f"flag {k}: its pole stands on {z0:.1f} px, the flag keeps {near - 17.9:.1f} px clear of the coils")
        if near < 18.6:
            raise SystemExit(f"flags: flag {k} cuts into the serpent's coils ({near:.1f} px from the pile's axis)")


# ------------------------------------------------------------------------------------------------
# The damaged model's rubble: chunks of enamel, stone and trim at the foot of what was hit, chips on the path


def rubble(main, moving, anchors):
    if not DAMAGED or BODY_ONLY:
        return
    import random
    rnd = random.Random(1907)
    for i, (x, y, size, material) in enumerate(RUBBLE):
        paved = (0.0 <= x <= 14.0 and y > MOUND.foot[1][1] - MARGIN) or (abs(x - DOOR["x"]) <= DOOR["width"] / 2 + 0.4 and y <= MOUND.foot[1][1] - MARGIN)
        z0 = 0.25 if paved else 0.0
        h = size * rnd.uniform(0.45, 0.8)
        if y < BLOCK[2]:                                   # on the walkable row: chips, nothing a soldier could stand on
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
# The lamp posts on the plinth


def lamps(main, moving, anchors):
    for i, k in enumerate(LAMPS):
        on = MOUND.out_normal(k)
        p = (MOUND.foot[k][0] + on.x * 0.25, MOUND.foot[k][1] + on.y * 0.25)
        lamp_post(main, anchors, f"lamp{i}", p, PLINTH - 0.05, 5.6 if i < 2 else 4.6, f"fx_light_{i + 1}")


# ------------------------------------------------------------------------------------------------
# Checks: the plan is where fitToFootprint expects it, the soldier's hall is where he appears


def check_plan(main, moving, anchors):
    def world(parts, origin, opt):
        yaw = math.radians((opt or {}).get("yaw", 0.0))
        c, s = math.cos(yaw), math.sin(yaw)
        for o in parts:
            for v in o.data.vertices:
                yield (origin[0] + v.co.x * c - v.co.y * s, origin[1] + v.co.x * s + v.co.y * c)
    pts = [(v.co.x, v.co.y, o.name) for o in main for v in o.data.vertices]
    for mv in moving:
        pts.extend((x, y, mv[1]) for (x, y) in world(mv[0], mv[2], mv[4] if len(mv) > 4 else None))
    ex = [min(pts, key=lambda p: p[0]), max(pts, key=lambda p: p[0]), min(pts, key=lambda p: p[1]), max(pts, key=lambda p: p[1])]
    x0, x1, y0, y1 = ex[0][0], ex[1][0], ex[2][1], ex[3][1]
    fit = y1 - 48.0 if y1 > 48.5 else 0.0                  # (models.cpp fitToFootprint: 64 x 96 px of cells about the origin)
    log(f"plan x {x0:.2f}..{x1:.2f}, y {y0:.2f}..{y1:.2f} ({', '.join(e[2] for e in ex)}): Graphics: 3D shows it {fit:.2f} px south; a soldier "
        f"appears at model px ({SPAWN[0]:g}, {2.0 + fit:g}), {2.0 + fit - DOOR['y']:.1f} px behind the door plane")
    bad = []
    if abs(fit - FIT_S) > 0.05:
        bad.append(f"the plan's north edge is at {y1:.2f}, not {48.0 + FIT_S}")
    if x0 < -32.5 or x1 > 32.5 or y0 < -48.0 + FIT_S:
        bad.append("the plan reaches past its cells")
    walk = [p for o in main for v in o.data.vertices for p in [v.co] if p.y < BLOCK[2] - 0.05 and p.z > 0.45]
    if walk:
        bad.append(f"{len(walk)} vertices stand on the walkable row")
    # the soldiers' way: from the back of the hall out along the path, as wide as the opening, up to the arch's springing
    hw = DOOR["width"] / 2 - 0.3
    way = [(o.name, tuple(round(c, 1) for c in v.co)) for o in main + [q for mv in moving if mv[1] == "glow" for q in mv[0]] for v in o.data.vertices
           if abs(v.co.x - DOOR["x"]) < hw and DOOR["path_to"] < v.co.y < DOOR["y"] + DOOR["depth"] - 0.4 and 0.45 < v.co.z < DOOR["spring"] - 0.2]
    if way:
        bad.append(f"{len(way)} vertices in the soldiers' way, e.g. {way[:3]}")
    if not (DOOR["y"] < SPAWN[1] < DOOR["y"] + DOOR["depth"] and abs(SPAWN[0] - DOOR["x"]) < hw):
        bad.append("the soldiers' spawn point is not inside the hall")
    if bad:
        raise SystemExit("check_plan: " + "; ".join(bad))


# ------------------------------------------------------------------------------------------------
# This building's own dirt, over building_common's shared layers and under its blown sand


def scales(T, name, cur, rough_s, metal_s):
    """The serpent's scales, drawn on the body's own coordinates ("scale_uv": x along the body in scale lengths, y
    round it in scales, z = 1 on the body - ordos_serpent.body): a lattice of small diamonds, row beside row
    staggered by half. Each scale is brightest at its free edge towards the tail (worn) and dull where it comes out
    from under the scale before it; the grooves between them are tarnished brown-olive and matt. The belly band
    (ob_gold_pale): wide plates across, a groove between them."""
    opf, remap, mix, mixf, mul = T.opf, T.remap, T.mix, T.mixf, T.mul
    at = T.nodes.new("ShaderNodeAttribute")
    at.attribute_name = "scale_uv"
    sep = T.nodes.new("ShaderNodeSeparateXYZ")
    T.links.new(at.outputs["Vector"], sep.inputs[0])
    u, v, on = sep.outputs["X"], sep.outputs["Y"], sep.outputs["Z"]
    if name == "ob_gold_pale":
        fu = opf("FRACT", opf("MULTIPLY", u, 0.5))             # a plate = two scales long
        groove = mul(remap(opf("ABSOLUTE", opf("SUBTRACT", fu, 0.5)), 0.40, 0.48, 0.0, 1.0), on)
        edge = mul(mul(remap(fu, 0.20, 0.06, 0.0, 1.0), remap(fu, 0.02, 0.06, 0.0, 1.0)), on)
        shade = remap(fu, 0.0, 1.0, 1.10, 0.86)
    else:
        fu, fv = opf("FRACT", u), opf("FRACT", v)
        a1 = opf("ADD", opf("ABSOLUTE", opf("SUBTRACT", fu, 0.5)), opf("ABSOLUTE", opf("SUBTRACT", fv, 0.5)))
        dist = opf("MINIMUM", a1, opf("SUBTRACT", 1.0, a1))    # 0 at a scale's middle, 0.5 on the grooves
        groove = mul(remap(dist, 0.35, 0.47, 0.0, 1.0), on)
        first = opf("LESS_THAN", a1, 0.5)                      # which of the two staggered lattices this point is in
        du1 = opf("SUBTRACT", fu, 0.5)
        du2 = opf("SUBTRACT", opf("FRACT", opf("ADD", u, 0.5)), 0.5)
        du = mixf(first, du2, du1)                             # -0.5 (the free edge, towards the tail) .. 0.5
        edge = mul(mul(remap(du, -0.10, -0.30, 0.0, 1.0), remap(dist, 0.36, 0.30, 0.0, 1.0)), on)
        shade = remap(du, -0.5, 0.5, 1.16, 0.80)
    cur = mix(on, cur, mix(1.0, cur, shade, "MULTIPLY"))
    cur = mix(mul(edge, 0.55), cur, T.rgb(WORN))
    rough_s = mixf(mul(edge, 0.7), rough_s, 0.26)
    cur = mix(mul(groove, 0.88), cur, T.rgb(TARNISH))
    rough_s = mixf(mul(groove, 0.9), rough_s, 0.78)
    metal_s = mixf(mul(groove, 0.6), metal_s, 0.25)
    return cur, rough_s, metal_s


def dust_and_sand(T, name, kind, ctx, cur, rough_s, metal_s, W):
    """This building's own dust and sand, over everything else: a patchy dust FILM that takes colour and gloss, sand
    LYING on whatever faces up (roofs, ledges, the coils' backs, the plinth), sand BANKED up the lower third of
    what stands on the ground - its top edge ragged, 2 to 6.5 px high."""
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
        m = mul(mul(remap(nz, 0.74, 0.94, 0.0, 1.0), remap(noise(6.5, 4.0, offset=105.0), 0.36, 0.60, 0.0, 1.0)), lie)
        cur = mix(m, cur, T.rgb(SAND))
        rough_s = mixf(m, rough_s, 0.95)
        metal_s = mixf(m, metal_s, 0.0)
    if bank:
        top = remap(noise(1.9, 2.0, offset=107.0), 0.30, 0.70, 2.2 * PX, 6.5 * PX)      # how high the sand stands here
        mr = T.nodes.new("ShaderNodeMapRange")
        T.links.new(z, mr.inputs["Value"])
        T.links.new(top, mr.inputs["From Min"])
        T.links.new(T.opf("SUBTRACT", top, 2.4 * PX), mr.inputs["From Max"])
        mr.inputs["To Min"].default_value = 0.0
        mr.inputs["To Max"].default_value = 1.0
        b = mul(mul(mr.outputs[0], remap(noise(9.0, 3.0, offset=109.0), 0.25, 0.60, 0.55, 1.0)), bank)
        cur = mix(b, cur, T.rgb(SAND))
        rough_s = mixf(b, rough_s, 0.95)
        metal_s = mixf(b, metal_s, 0.0)
    return cur, rough_s, metal_s


def surface_extra(T, name, kind, ctx, cur, rough_s, metal_s, W):
    k = min(1.0, W / 2.0)
    z = ctx["pos"].outputs["Z"]
    nz = ctx["nrm"].outputs["Z"]
    if kind == "enamel":
        leaning = T.remap(nz, 0.75, 0.35, 0.0, 1.0)            # the walls (they lean 25 deg), not the roofs
        # flaked enamel: ragged patches down to the rusty metal, more of them low and on what faces the wind
        low = T.remap(z, 15.0 * PX, 2.0 * PX, 0.35, 1.0)
        flake = T.mul(T.remap(T.noise(46.0, 4.0, offset=71.0), 0.56, 0.62, 0.0, 1.0), T.remap(T.noise(7.0, 3.0, offset=73.0), 0.36, 0.56, 0.0, 1.0))
        f = T.mul(T.mul(flake, low), 0.9 * k)
        cur = T.mix(f, cur, T.rgb(METAL))
        rough_s = T.mixf(f, rough_s, 0.7)
        metal_s = T.mixf(f, metal_s, 0.45)
        # sand-blasted lower walls: the gloss gone, the colour paler and greyer, in ragged bands up to ~9 px
        blast = T.mul(T.remap(z, 9.0 * PX, 2.0 * PX, 0.0, 1.0), T.remap(T.noise(13.0, 3.0, offset=77.0), 0.30, 0.68, 0.35, 1.0))
        b = T.mul(T.mul(blast, ctx["upright"]), 0.60 * k)
        base = V3.COL[name]
        cur = T.mix(b, cur, T.rgb(tuple(0.45 * c + 0.55 * g for c, g in zip(base, (0.400, 0.385, 0.330)))))
        rough_s = T.mixf(b, rough_s, 0.9)
        # rust run out from under the ribs' flanges and the gems' bezels: dark streaks down the walls, strongest
        # near each plate's top; dark grime in the corners beside them
        rs = T.remap(T.noise(26.0, 2.0, mapping=(1.0, 1.0, 0.04), offset=111.0), 0.52, 0.64, 0.0, 1.0)
        rs = T.mul(T.mul(rs, leaning), T.mul(T.remap(ctx["part_h"], 0.20, 0.90, 0.30, 1.0), 0.85 * k))
        cur = T.mix(rs, cur, T.rgb(RUST))
        rough_s = T.mixf(rs, rough_s, 0.85)
        so = T.mul(T.mul(ctx["near"], T.remap(T.noise(11.0, 3.0, offset=113.0), 0.30, 0.65, 0.2, 1.0)), 0.62 * k)
        cur = T.mix(so, cur, T.rgb(SOIL))
        rough_s = T.mixf(so, rough_s, 0.9)
        # run-off: narrow pale streaks down the leaning walls - dried dust washed out of the eaves
        st = T.remap(T.noise(34.0, 2.0, mapping=(1.0, 1.0, 0.045), offset=91.0), 0.60, 0.68, 0.0, 1.0)
        st = T.mul(T.mul(st, leaning), T.remap(T.noise(5.0, 2.0, offset=93.0), 0.35, 0.65, 0.2, 1.0))
        st = T.mul(st, 0.55 * k)
        cur = T.mix(st, cur, T.rgb(RUNOFF))
        rough_s = T.mixf(st, rough_s, 0.85)
    elif kind in ("gold", "trim"):
        if name in ("ob_gold", "ob_gold_pale"):
            cur, rough_s, metal_s = scales(T, name, cur, rough_s, metal_s)
        # tarnish where the rain never washes: under the coils' bellies and on what faces down, brown-olive
        under = T.remap(nz, 0.25, -0.55, 0.0, 1.0)
        pat = T.mul(T.mul(under, T.remap(T.noise(9.0, 3.0, offset=81.0), 0.30, 0.70, 0.45, 1.0)), 0.6 * k)
        cur = T.mix(pat, cur, T.rgb(TARNISH))
        rough_s = T.mixf(pat, rough_s, 0.75)
        metal_s = T.mixf(pat, metal_s, 0.3)
        # dull patches all over (the gold is old): cloudy, a little darker and browner, matt
        dull = T.mul(T.remap(T.noise(5.5, 4.0, offset=85.0), 0.36, 0.64, 0.0, 1.0), 0.42 * k)
        cur = T.mix(dull, cur, T.rgb(tuple(0.55 * c + 0.45 * t for c, t in zip(V3.COL[name], TARNISH))))
        rough_s = T.mixf(dull, rough_s, 0.68)
        # brushed, not polished: fine streaks in the gloss
        br = T.remap(T.noise(60.0, 2.0, mapping=(1.0, 1.0, 0.08), offset=83.0), 0.3, 0.7, -0.07, 0.09)
        rough_s = T.op("ADD", rough_s, br)
    cur, rough_s, metal_s = dust_and_sand(T, name, kind, ctx, cur, rough_s, metal_s, W)
    if DAMAGED:
        cur, rough_s, metal_s = damage(T, name, kind, ctx, cur, rough_s, metal_s)
    return cur, rough_s, metal_s


def damage(T, name, kind, ctx, cur, rough_s, metal_s):
    """The damaged model's burns, over the dust (they are fresh): round every SCORCH point a ragged patch - burnt
    brown at its rim, soot black at its heart, matt; cracks through the enamel where it burnt; soot streaks up the
    serpent's coils over SOOT_UP."""
    opf, remap, mix, mixf, mul, noise = T.opf, T.remap, T.mix, T.mixf, T.mul, T.noise
    px = [opf("DIVIDE", ctx["pos"].outputs[a], PX) for a in "XYZ"]
    rag = remap(noise(8.0, 4.0, offset=131.0), 0.25, 0.75, -0.5, 0.5)
    rim = heart = None
    for (x, y, z, r) in SCORCH:
        d2 = None
        for q, c in zip(px, (x, y, z)):
            dq = opf("SUBTRACT", q, c)
            d2 = opf("MULTIPLY", dq, dq) if d2 is None else opf("ADD", d2, opf("MULTIPLY", dq, dq))
        d = opf("ADD", opf("SQRT", d2), opf("MULTIPLY", rag, r * 0.55))          # (the edge wanders by a quarter of the radius)
        a, b = remap(d, r, 0.45 * r, 0.0, 1.0), remap(d, 0.62 * r, 0.22 * r, 0.0, 1.0)
        rim = a if rim is None else T.op("MAXIMUM", rim, a)
        heart = b if heart is None else T.op("MAXIMUM", heart, b)
    cur = mix(mul(rim, 0.93), cur, T.rgb(BURNT))
    cur = mix(mul(heart, 0.94), cur, T.rgb(SOOT_RGB))
    rough_s = mixf(mul(rim, 0.9), rough_s, 0.95)
    metal_s = mixf(mul(rim, 0.8), metal_s, 0.05)
    if kind == "enamel":                                       # cracked through where it burnt
        vor = T.nodes.new("ShaderNodeTexVoronoi")
        vor.feature = "DISTANCE_TO_EDGE"
        vor.inputs["Scale"].default_value = 6.5
        T.links.new(T.geo.outputs["Position"], vor.inputs["Vector"])
        crack = mul(remap(vor.outputs["Distance"], 0.012, 0.05, 1.0, 0.0), remap(rim, 0.05, 0.45, 0.0, 1.0))
        cur = mix(crack, cur, T.rgb((0.020, 0.018, 0.016)))
    if kind in ("gold", "trim"):                               # soot up the coils
        dx, dy = opf("SUBTRACT", px[0], SOOT_UP[0]), opf("SUBTRACT", px[1], SOOT_UP[1])
        hd = opf("SQRT", opf("ADD", opf("MULTIPLY", dx, dx), opf("MULTIPLY", dy, dy)))
        up = mul(mul(remap(px[2], SOOT_UP[2] - 2.0, SOOT_UP[2] + 1.5, 0.0, 1.0), remap(px[2], SOOT_UP[2] + 4.0, SOOT_UP[2] + 19.0, 1.0, 0.0)),
                 remap(hd, 11.0, 3.5, 0.0, 1.0))
        up = mul(up, remap(noise(20.0, 2.0, mapping=(1.0, 1.0, 0.06), offset=133.0), 0.34, 0.62, 0.15, 1.0))
        cur = mix(mul(up, 0.86), cur, T.rgb(SOOT_RGB))
        rough_s = mixf(mul(up, 0.9), rough_s, 0.95)
        metal_s = mixf(mul(up, 0.85), metal_s, 0.05)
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

PREVIEW_VIEWS = ((-70, 28, 4.2, (0.1, 0.5, 0.6)), (-120, 26, 4.4, (-0.1, 0.6, 0.6)), (-90, 85, 4.6, (0.0, 0.7, 0.3)),
                 (40, 28, 4.4, (0.2, 0.9, 0.6)), (150, 28, 4.4, (-0.1, 0.9, 0.6)))
REVIEW = dict(dist=6.8, target=(0.0, 0.6, 0.6),
              closeups=[("closeup_front", -75, 26, 4.2, 70, (0.1, 0.3, 0.55)), ("closeup_head", 125, 20, 2.4, 70, (-0.1, 1.35, 1.45)),
                        ("closeup_game", -90, 45, 5.6, 60, (0.0, 0.6, 0.5))])

BC.setup(KEY, [("plinth and path", plinth), ("mound", mound), ("niches", niches), ("portal", portal), ("fittings", fittings),
               ("serpent", serpent), ("flags", flags), ("lamps", lamps), ("rubble", rubble), ("checks", check_plan)],
         col=COL, spec=SPEC, emit=EMIT, uv_scale=UV_SCALE, kind=KIND, wear=WEAR, grime_w=GRIME_W,
         NODES=NODES, ANCHOR_DOC=ANCHOR_DOC, SHELL_MATS=(), SHELL_STREAKS=None, FLUE_TOP=None, POLISH=("steel", "gold", "trim"),
         STAIN=STAIN, RUNOFF=RUNOFF, LOW=LOW, DUST=DUST, SAND=SAND, CAVITY=CAVITY, GRIME=GRIME, SURFACE_EXTRA=surface_extra,
         DETAIL=DETAIL, REVIEW=REVIEW, PREVIEW_VIEWS=PREVIEW_VIEWS, PREVIEW_DIST=6.8)
BC.WEATHERING, BC.MOTTLE = 3.0, 3.0                 # the owner, round 3: "still too clean for a desert" (the refinery: 1.6 / 1.8)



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
        for sub, a, b in (("models/building", KEY + ".glb", KEY + "_damaged.glb"), ("models/building", KEY + "_lod1.glb", KEY + "_damaged_lod1.glb"),
                          ("stats", KEY + ".json", KEY + "_damaged.json")):
            src = os.path.join(tmp, sub, a)
            if os.path.exists(src):
                os.makedirs(os.path.join(out, sub), exist_ok=True)
                shutil.move(src, os.path.join(out, sub, b))
        shutil.rmtree(tmp, ignore_errors=True)
        log(f"the damaged variant: {os.path.join(out, 'models', 'building', KEY + '_damaged.glb')}")


if __name__ == "__main__":
    if DAMAGED:
        run_damaged()
    else:
        BC.main()
