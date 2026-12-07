#!/usr/bin/env python3
"""Renders the short looping clips of the Options hover popover (docs/option-clips.md):
assets/option-clips/<key>.jpg (a JPEG sprite sheet of 360 x 225 frames) + <key>.txt (the sidecar).

    render_option_clips.py [--build DIR] [--data DIR] [--ps1 CUE] [--out DIR] [--only KEY,KEY] [--contact PNG]
                           [--probe] [--keep DIR]

Every clip is one or more runs of the game's own recorder (`d2k --record DIR --record-fps 20 --frames N`, frames
picked with D2K_RECORD_FROM / D2K_RECORD_EVERY) of a demo scene (--vfx-demo / D2K_VFX_DEMO, the mission start, ...)
with the option's command-line value. A clip that compares (Off / On, Classic / Modern, ...) records one run per
value and shows the values one after the other, each frame labelled with its value. The table CLIPS below is the
whole specification: scene, camera, crop, values, timing. --probe renders one still per value (framing check).
The game data's own art may appear in the clips (the same exception as assets/previews, owner decision 2026-12-05).
Needs Pillow (the project venv), the game data, the OpenD2K art pack in artpacks/ (3D clips) and, for the PS1 models
clip, a PS1 disc image (--ps1; without one that clip is skipped).
"""
import argparse
import glob
import math
import os
import shutil
import subprocess
import sys
import tempfile

from PIL import Image, ImageDraw, ImageFont

REPO = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
W, H = 1280, 800           # the recorded window
FW, FH = 360, 225          # one clip frame (the popover draws it 360 units wide: ui.cpp Ui::endFrame)
MAX_SHEET = 4096           # a sheet's side in pixels (the GPU texture limit): at most 11 x 18 = 198 frames
FPS_REC = 20               # --record-fps: game time per recorded frame = 1/20 s
BYTES_PER_FRAME = 24_000    # the JPEG budget: quality lowered from 85 until the sheet is at most this per frame
MAX_BYTES = 1_600_000      # ... and at most this per clip (the whole folder ~30-35 MB, owner 2026-12-05: it ships in the app / APK)

# Scenes: map + flags + environment shared by the clips that use them. "at" is the camera tile (--at);
# D2K_VFX_DEMO_SITE is the scene's tile when it differs from the camera's. Every site is a spot of H5V1 where the scene
# fits the ground: buildings on free buildable rock, units on cells they can use, routes over open ground (the
# scenes check it themselves - sim_test.cpp demoAddBuilding / demoAddUnit / demoMove - and log "demo: WARNING" for
# an object they had to move or skip; the script stops on such a warning). The layouts were found with
# D2K_VFX_DEMO_DUMP=1 (the map's ground as text).
SITE = "D2K_VFX_DEMO_SITE"
SCENES = {
    # Two tank groups fighting on the rock south of the centre (hits, wrecks, a building's death): effects, wrecks,
    # health bars. The other side's wind trap and barracks stand on buildable rock behind its tanks; the tanks start at
    # 30 % health (D2K_VFX_DEMO_HP), so the first wrecks come within seconds.
    "fight": dict(map="H5V1.MAP", at=(52, 74), args=["--vfx-demo", "--reveal"],
                  env={"D2K_VFX_DEMO": "tankfight", SITE: "50,75", "D2K_VFX_DEMO_HP": "30"}),
    # A vehicle column driving east over open sand, firing, turning about: vehicle motion options.
    "column": dict(map="H5V1.MAP", at=(30, 45), args=["--vfx-demo", "--reveal"], env={"D2K_VFX_DEMO": "column"}),
    # Tanks shuttling round a wall (on the rock south of the centre; corners, diagonals): smooth driving / unit movement.
    "route": dict(map="H5V1.MAP", at=(48, 73), args=["--vfx-demo", "--reveal"], env={"D2K_VFX_DEMO": "route", SITE: "48,74"}),
    # A small base with parked units on buildable rock (south of the centre of H5V1).
    "base": dict(map="H5V1.MAP", at=(49, 73), args=["--vfx-demo", "--reveal"],
                 env={"D2K_VFX_DEMO": "base-units", SITE: "48,74"}),
    # The 3D model scene: a base on the rock plateau of the south-west and a block of tanks driving a slow loop on the
    # sand east of it.
    "models": dict(map="H5V1.MAP", at=(17, 58), args=["--vfx-demo", "--reveal"],
                   env={"D2K_VFX_DEMO": "reimagined", SITE: "17,57"}),
    # Infantry of every type, on open sand.
    "infantry": dict(map="H5V1.MAP", at=(26, 40), args=["--vfx-demo", "--reveal"], env={"D2K_VFX_DEMO": "infantry"}),
    # The mission start with its shroud (no --reveal): shroud options.
    "start": dict(map="H5V1.MAP", at=None, args=[], env={}),
    # The north-west corner of the map (the world beyond it).
    "corner": dict(map="H5V1.MAP", at=(2, 2), args=["--reveal"], env={}),
    # Buildings going up (the D2K_BUILDUP gallery of docs/3d-mode.md "Building placement").
    "buildup": dict(map="H5V1.MAP", at=(44, 71), args=["--reveal"],
                    env={"D2K_BUILDUP": "0g", "D2K_BUILDUP_AT": "41,69", "D2K_BUILDUP_ROW": "REFINERY,HEAVY FACTORY",
                         "D2K_BUILDUP_HOUSES": "1"}),
}

PACK = "opend2k-redesign"   # the redesign art pack (artpacks/<PACK>): Enhanced clips draw our own art
ENH = ["--graphics-preset", "enhanced", "--art-pack", PACK]
ENH_NOPACK = ["--graphics-preset", "enhanced"]
# A value whose picture shows the original 1998 art gets the watermark of assets/previews (assets/LICENSES.md
# "Preview images"): its label ends with this mark, which the packer strips.
ORIG = "*"
D3 = ["--graphics-preset", "3d", "--render-resolution", "full"]
REIM = D3 + ["--reimagined", "on"]
MAP3D = (0, 150, 1040, 650)   # the battlefield part of the window (left of the side panel)


def clip(key, scene, values, base=(), crop=None, start=40, every=2, zoom=None, extra_env=None, tilt=None, yaw=None,
         per_value=28, fps=10, at=None, needs=None):
    """values: [(label, [flags])]; label None = a single run without a label. crop: (x, y, w, h) of the window.
    per_value: frames per value; fps: the clip's playback rate (per value per_value / fps seconds; game time per
    frame every / 20 s: every = 20 / fps plays in real time). at: the camera tile instead of the scene's.
    needs: a path under artpacks/ the clip cannot show without (an optional pack); missing = the clip is skipped."""
    return dict(key=key, scene=scene, values=values, base=list(base), crop=crop, start=start, every=every, zoom=zoom,
                env=extra_env or {}, tilt=tilt, yaw=yaw, per_value=per_value, fps=fps, at=at, needs=needs)


def offon(flag):
    return [("Off", [flag, "off"]), ("On", [flag, "on"])]


# Timing preset LOOK: a comparison of a look (the scene barely changes): 12 frames at 4 fps, real time = 3 s per
# value. Motion / effect clips set their own: 26-32 frames at 8-10 fps = 3-3.3 s per value (game time: every / 20 s
# a frame, so every = 20 / fps is real time).
LOOK = dict(per_value=12, fps=4, every=5)

FIGHT = dict(zoom=2.0, crop=(260, 180, 704, 440))     # both tank groups and the building that dies
BASE2D = dict(zoom=1.6, crop=(260, 230, 720, 450))
BASE2D_NEAR = dict(zoom=1.6, crop=(300, 230, 560, 350))
START = dict(crop=(0, 200, 576, 360))
MODELS = dict(zoom=1.7, tilt=50, crop=MAP3D)
MODELS_NEAR = dict(zoom=3.0, tilt=50, crop=(200, 200, 640, 400))

CLIPS = [
    # --- Enhanced (2D) -----------------------------------------------------------------------------------------
    clip("effects", "fight", [("Classic" + ORIG, ["--effects", "classic"]), ("Modern", ["--effects", "modern"])], ENH,
         start=150, every=3, per_value=26, fps=8, **FIGHT),
    clip("effects-intensity", "fight", [("Clean", ["--effects-intensity", "clean"]),
                                        ("Cinematic", ["--effects-intensity", "cinematic"])], ENH, start=150, every=3,
         per_value=26, fps=8, **FIGHT),
    clip("vehicle-wrecks", "fight", offon("--vehicle-wrecks"), ENH, start=100, every=5, per_value=26, fps=8, **FIGHT),
    clip("health-bars", "fight", [("Selected", ["--health-bars", "selected"]), ("Always", ["--health-bars", "always"])], ENH,
         start=40, every=4, per_value=18, fps=6, **FIGHT),
    clip("smooth-unit-motion", "route", offon("--smooth-motion"), ENH + ["--game-speed", "25"], every=1, per_value=30, zoom=3.0,
         crop=(240, 100, 800, 500), at=(44, 73)),
    clip("unit-movement", "route", [("Original", ["--movement", "original"]), ("Modern", ["--movement", "modern"])], ENH,
         every=4, per_value=26, fps=8, zoom=2.0, crop=(120, 150, 880, 550)),
    clip("infantry-size", "infantry", [("Normal", ["--infantry-scale", "1"]), ("1.5x", ["--infantry-scale", "1.5"])], ENH,
         every=3, per_value=24, fps=8, zoom=2.4, crop=(240, 100, 800, 500)),
    clip("time-of-day", "base", [("Day", ["--time-of-day", "day"]), ("Dawn", ["--time-of-day", "dawn"]),
                                 ("Dusk", ["--time-of-day", "dusk"]), ("Night", ["--time-of-day", "night"])], ENH,
         **LOOK, **BASE2D),
    clip("lighting", "base", [("Classic", ["--lighting", "classic"]), ("Modern", ["--lighting", "modern"])],
         ENH + ["--time-of-day", "dusk"], **LOOK, **BASE2D),
    clip("terrain", "base", [("Original" + ORIG, ["--terrain2d", "original"]), ("Upscaled" + ORIG, ["--terrain2d", "upscaled"]),
                             ("Designed", ["--terrain2d", "faithful"])], ENH, **LOOK, **BASE2D_NEAR),
    clip("art", "base", [("Original" + ORIG, ["--art-pack", "original"]), ("Upscaled" + ORIG, ["--art-pack", "upscaled"]),
                         ("Art pack", ["--art-pack", PACK])], ENH_NOPACK, **LOOK, **BASE2D_NEAR),
    clip("classic-view", "base", [("Enhanced", []), ("1998 view" + ORIG, ["--classic-peek"])], ENH, **LOOK, **BASE2D),
    clip("display-adjust", "base", [("Normal", ["--display", "0,0,100,0"]), ("Brightness", ["--display", "30,0,100,0"]),
                                    ("Contrast", ["--display", "0,35,100,0"]), ("Saturation", ["--display", "0,0,100,-45"])],
         ENH, **LOOK, **BASE2D),
    clip("graphics-mode", "base", [("Original" + ORIG, ["--graphics-preset", "original"]), ("Enhanced", ["--graphics-preset", "enhanced", "--art-pack", PACK]),
                                   ("3D", ["--graphics-preset", "3d", "--render-resolution", "full"])], [], **LOOK, **BASE2D),
    clip("shroud-edge", "start", [("Classic", ["--shroud", "classic"]), ("Soft", ["--shroud", "soft"])], ENH, **LOOK, **START),
    clip("shroud-look", "start", [("Black", ["--shroud-look", "black"]), ("Sandstorm", ["--shroud-look", "sandstorm"])], ENH,
         every=2, per_value=26, fps=8, **START),
    clip("panel-transparency", "base", [("Off", ["--panel-transparency", "off"]), ("Medium", ["--panel-transparency", "medium"])],
         ENH, zoom=1.6, crop=(800, 400, 480, 300), **LOOK),
    clip("frame-time", "base", [(None, ["--perf-overlay"])], ENH, zoom=1.6, crop=(0, 0, 480, 300), start=120, per_value=16, fps=4, every=5),
    clip("ui-scale", "base", [("100%", ["--ui-scale", "100"]), ("150%", ["--ui-scale", "150"])], ENH, zoom=1.6,
         crop=(720, 0, 560, 350), **LOOK),
    clip("hud-size", "base", [("Tiny", ["--ui-size", "tiny"]), ("Normal", ["--ui-size", "normal"])], ENH + ["--phone-layout"],
         zoom=1.6, crop=(0, 600, 320, 200), **LOOK),
    # --- 3D ----------------------------------------------------------------------------------------------------
    clip("models-3d", "models", [("Art pack", ["--models3d", "new"]), ("PS1" + ORIG, ["--models3d", "ps1", "--ps1", "@PS1"])], D3,
         **LOOK, **MODELS),
    clip("infantry-3d", "infantry", [("Models", ["--infantry3d", "models"]), ("Sprites" + ORIG, ["--infantry3d", "sprites"])], D3,
         every=3, per_value=24, fps=8, zoom=3.0, tilt=50, crop=(280, 120, 752, 470)),
    clip("terrain-3d", "models", [("Tiles" + ORIG, ["--terrain3d", "tiles"]), ("Designed", ["--terrain3d", "designed"])], D3,
         **LOOK, **MODELS),
    clip("sun-shadows", "models", offon("--shadows3d"), D3, **LOOK, **MODELS),
    clip("ambient-occlusion", "base", offon("--ambient-occlusion"), D3, zoom=2.0, tilt=50, crop=(280, 160, 720, 450), **LOOK),
    clip("anti-aliasing", "models", [("Off", ["--msaa", "1"]), ("4x", ["--msaa", "4"])], D3, zoom=3.0, tilt=50,
         crop=(410, 260, 360, 225), **LOOK),   # 1:1 pixels: the edges are the point
    clip("vehicle-animation", "column", [("Original", ["--vehicle-animation", "original"]),
                                         ("Modern", ["--vehicle-animation", "modern"])], D3, start=190, every=3, per_value=26, fps=8,
         zoom=2.2, tilt=50, crop=(300, 250, 640, 400)),
    clip("smooth-driving", "route", offon("--smooth-driving"), D3, start=90, every=3, per_value=26, fps=8, zoom=2.0, tilt=50,
         crop=(300, 200, 640, 400)),
    clip("building-placement", "buildup", [("Rise", ["--building-placement", "rise"]), ("Drop in", ["--building-placement", "dropin"]),
                                           ("Assemble", ["--building-placement", "assemble"])], D3 + ["--effects", "modern"],
         start=2, every=3, per_value=20, fps=7, zoom=3.2, tilt=50, crop=(280, 120, 800, 500)),
    clip("reimagined", "models", offon("--reimagined"), D3, **LOOK, **MODELS),
    clip("realistic-grade", "models", [("Vivid", ["--natural-grade", "off"]), ("Realistic", ["--natural-grade", "on"])], REIM,
         **LOOK, **MODELS),
    clip("aerial-haze", "models", offon("--aerial-haze"), REIM, zoom=1.2, tilt=66, crop=(0, 0, 1040, 650), **LOOK),
    # Ground detail needs the ground clutter pack (artpacks/ground-clutter), photo terrain the photo terrain pack
    # (artpacks/photo-terrain); both only on the Reimagined Faithful 3D terrain (docs/3d-mode.md).
    clip("ground-detail", "models", [("Off", ["--ground-detail", "off"]), ("Dense", ["--ground-detail", "dense"])],
         REIM + ["--terrain3d", "faithful"], needs="ground-clutter/clutter/clutter.ini", **LOOK, **MODELS_NEAR),
    clip("photo-terrain", "models", offon("--photo-terrain"), REIM + ["--terrain3d", "faithful"], needs="photo-terrain",
         **LOOK, **MODELS_NEAR),
    clip("ground-dust", "column", offon("--ground-dust"), REIM, start=190, every=3, per_value=26, fps=8, zoom=2.2, tilt=50,
         crop=(300, 250, 640, 400)),
    clip("world-beyond-map", "corner", offon("--map-surroundings"), D3, zoom=1.2, tilt=50, crop=MAP3D, **LOOK),
]
# Not recorded (the popover shows the text only): input behaviour a picture cannot show, or a state the demo scenes
# cannot set up.
SKIPPED = {
    # input behaviour a picture cannot show
    "attack-move": "an order given with the A key", "drag-keeps-selection": "a mouse drag", "mouse-controls": "mouse buttons",
    "smooth-camera": "camera input", "production-queue": "build orders in the side panel", "rally-points": "a rally order",
    # a state the demo scenes do not reach
    "group-numbers": "units in control groups", "upgrade-reminder": "an affordable upgrade (none at the H5V1 start)",
    "minimap-nav": "both values draw the same dark minimap", "storm-lightning": "flashes are rare (none in 5 s)",
    "wildlife": "animals are rare and tiny at clip size", "sand-drift": "gusts are rare (none in 5 s)",
    # no visible difference at clip size in the 3D demo scene
    "texture-filtering": "no visible difference at clip size", "dust-haze": "too faint to see at clip size",
}

# -------------------------------------------------------------------------------------------------------------------


def run_game(exe, data, ps1, spec, scene, flags, outdir, nframes, start):
    total = start + spec["every"] * nframes + 1
    flags = [ps1 if f == "@PS1" else f for f in flags]
    cmd = [exe, "--data", data, "--map", scene["map"], "--window", "%dx%d" % (W, H), "--mute",
           "--record", outdir, "--record-fps", str(FPS_REC), "--frames", str(total)] + scene["args"] + spec["base"] + flags
    at = spec["at"] or scene["at"]   # (a clip's own camera tile: D2K_VFX_DEMO_SITE then keeps the scene in place)
    if at:
        cmd += ["--at", str(at[0]), str(at[1])]
    if spec["zoom"]:
        cmd += ["--zoom", str(spec["zoom"])]
    if spec["tilt"] is not None:
        cmd += ["--camera-tilt", str(spec["tilt"])]
    if spec["yaw"] is not None:
        cmd += ["--camera-yaw", str(spec["yaw"])]
    env = dict(os.environ)
    env.update(scene["env"])
    env.update(spec["env"])
    env["D2K_RECORD_FROM"] = str(start)
    env["D2K_RECORD_EVERY"] = str(spec["every"])
    env.setdefault("D2K_PREF_DIR", tempfile.mkdtemp(prefix="d2k-clips-pref-"))
    r = subprocess.run(cmd, env=env, cwd=REPO, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, errors="replace")
    frames = sorted(f for f in os.listdir(outdir) if f.endswith(".bmp")) if os.path.isdir(outdir) else []
    if r.returncode != 0 or len(frames) < nframes:
        sys.stderr.write("  %s: d2k exit %d, %d frames\n%s\n" % (spec["key"], r.returncode, len(frames), r.stdout[-2000:]))
        raise SystemExit(1)
    bad = [l for l in r.stdout.splitlines() if "demo: WARNING" in l]
    if bad:  # a scene object off valid ground (sim_test.cpp demoAddBuilding / demoAddUnit / demoMove): fix the site
        sys.stderr.write("  %s: the scene does not fit its site:\n%s\n" % (spec["key"], "\n".join(bad)))
        raise SystemExit(1)
    return [os.path.join(outdir, f) for f in frames[:nframes]], r.stdout


def font(size, bold=True):
    path = os.path.join(REPO, "third_party", "fonts", "play", "Play-Bold.ttf" if bold else "Play-Regular.ttf")
    return ImageFont.truetype(path, size) if os.path.exists(path) else ImageFont.load_default()


WATERMARK = "Dune 2000 © Westwood Studios / EA"


def frame_image(path, crop, label, watermark=False):
    im = Image.open(path).convert("RGB")
    if im.size != (W, H):
        im = im.resize((W, H), Image.LANCZOS)
    if crop:
        x, y, w, h = crop
        im = im.crop((x, y, x + w, y + h))
    im = im.resize((FW, FH), Image.LANCZOS)
    if label:
        d = ImageDraw.Draw(im, "RGBA")
        f = font(18)
        tw = d.textlength(label, font=f)
        d.rectangle((5, 5, 5 + tw + 14, 5 + 26), fill=(16, 12, 8, 190))
        d.text((12, 7), label, font=f, fill=(240, 214, 150, 255))
    if watermark:  # as preset_previews.cpp drawWatermark: bottom right, light text on a faint dark box
        d = ImageDraw.Draw(im, "RGBA")
        f = font(12, bold=False)
        tw = d.textlength(WATERMARK, font=f)
        x, y = FW - tw - 6, FH - 18
        d.rectangle((x - 4, y - 1, x + tw + 4, y + 15), fill=(0, 0, 0, 90))
        d.text((x + 1, y + 1), WATERMARK, font=f, fill=(0, 0, 0, 150))
        d.text((x, y), WATERMARK, font=f, fill=(235, 225, 205, 200))
    return im


def render(exe, data, ps1, spec, work, probe=False):
    scene = SCENES[spec["scene"]]
    n = 1 if probe else spec["per_value"]
    start = spec["start"] + (spec["every"] * spec["per_value"] // 2 if probe else 0)
    images, raw = [], []
    for label, flags in spec["values"]:
        d = os.path.join(work, spec["key"], (label or "only").replace(" ", "_").replace("%", "pc").replace(ORIG, ""))
        shutil.rmtree(d, ignore_errors=True)
        os.makedirs(d)
        paths, _ = run_game(exe, data, ps1, spec, scene, flags, d, n, start)
        raw += paths
        mark = bool(label) and label.endswith(ORIG)
        shown = label[:-len(ORIG)] if mark else label
        images += [frame_image(p, spec["crop"], shown if len(spec["values"]) > 1 else None, mark) for p in paths]
    return images, raw


def sheet_cols(n):
    """Columns of a sheet of n frames: about square (a texture's sides both stay small), within MAX_SHEET."""
    cols = max(1, min(n, MAX_SHEET // FW, math.ceil(math.sqrt(n * FH / FW))))
    while math.ceil(n / cols) * FH > MAX_SHEET:
        cols += 1
    if cols * FW > MAX_SHEET:
        raise SystemExit("%d frames do not fit a %d px sheet" % (n, MAX_SHEET))
    return cols


def save_sheet(images, out_dir, key, fps):
    cols = sheet_cols(len(images))
    rows = (len(images) + cols - 1) // cols
    sheet = Image.new("RGB", (cols * FW, rows * FH))
    for i, im in enumerate(images):
        sheet.paste(im, ((i % cols) * FW, (i // cols) * FH))
    jpg = os.path.join(out_dir, key + ".jpg")
    budget = min(MAX_BYTES, BYTES_PER_FRAME * len(images))
    for q in (85, 82, 80, 78, 75, 72, 70):
        sheet.save(jpg, "JPEG", quality=q, optimize=True, progressive=True)
        if os.path.getsize(jpg) <= budget:
            break
    with open(os.path.join(out_dir, key + ".txt"), "w", newline="\n") as f:
        f.write("frames=%d cols=%d w=%d h=%d fps=%d\n" % (len(images), cols, FW, FH, fps))
    return sheet, os.path.getsize(jpg), q


def contact(sheets, path, per=6):
    """Every clip as a strip of `per` frames spread over it (full size), each with its key - for review."""
    f = font(16)
    pad = 24
    tiles = []
    for k, (sheet, n, cols) in sheets:
        strip = Image.new("RGB", (per * FW, FH))
        for j in range(per):
            i = min(n - 1, j * n // per)
            fr = sheet.crop(((i % cols) * FW, (i // cols) * FH, (i % cols + 1) * FW, (i // cols + 1) * FH))
            strip.paste(fr, (j * FW, 0))
        tiles.append((k, strip))
    tw = max(t.size[0] for _, t in tiles)
    ncol = 2
    per = (len(tiles) + ncol - 1) // ncol
    cols = [tiles[i * per:(i + 1) * per] for i in range(ncol)]
    height = max(sum(t.size[1] + pad for _, t in c) for c in cols)
    out = Image.new("RGB", (ncol * (tw + 16), height + 8), (24, 20, 16))
    d = ImageDraw.Draw(out)
    for ci, c in enumerate(cols):
        y = 4
        for k, t in c:
            d.text((ci * (tw + 16) + 4, y), k, font=f, fill=(240, 214, 150))
            out.paste(t, (ci * (tw + 16), y + pad - 4))
            y += t.size[1] + pad
    out.save(path)


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--build", default=os.path.join(REPO, "build"))
    ap.add_argument("--data", default=os.path.join(REPO, "game", "Dune 2000", "data"))
    ap.add_argument("--ps1", default="", help="PS1 disc image (.cue) for the models-3d clip; default the first game/ps1*/*.cue")
    ap.add_argument("--out", default=os.path.join(REPO, "assets", "option-clips"))
    ap.add_argument("--only", default="")
    ap.add_argument("--contact", default="")
    ap.add_argument("--probe", action="store_true", help="one still per value into --keep (framing check), no sheets")
    ap.add_argument("--keep", default="", help="work folder (kept); default a temporary one")
    ap.add_argument("--list-original", action="store_true",
                    help="print the clip keys whose pictures show the original art (assets/option-clips/original-art.txt)")
    a = ap.parse_args()
    if a.list_original:
        for c in CLIPS:
            if any((label or "").endswith(ORIG) for label, _ in c["values"]):
                print(c["key"])
        return
    exe = next((p for p in (os.path.join(a.build, "d2k.exe"), os.path.join(a.build, "d2k")) if os.path.isfile(p)), None)
    if not exe:
        raise SystemExit("d2k not found in %s" % a.build)
    if not os.path.isdir(a.data):
        raise SystemExit("game data not found: %s" % a.data)
    ps1 = a.ps1 or next(iter(sorted(glob.glob(os.path.join(REPO, "game", "ps1*", "*.cue")))), "")
    only = set(k for k in a.only.split(",") if k)
    todo = [c for c in CLIPS if not only or c["key"] in only]
    work = a.keep or tempfile.mkdtemp(prefix="d2k-option-clips-")
    os.makedirs(work, exist_ok=True)
    os.makedirs(a.out, exist_ok=True)
    sheets = []
    for spec in todo:
        if spec["needs"] and not os.path.exists(os.path.join(REPO, "artpacks", spec["needs"])):
            print("%-22s skipped: artpacks/%s not installed" % (spec["key"], spec["needs"]))
            continue
        if not ps1 and any("@PS1" in f for _, fl in spec["values"] for f in fl):
            print("%-22s skipped: no PS1 disc image (--ps1)" % spec["key"])
            continue
        images, raw = render(exe, a.data, ps1, spec, work, probe=a.probe)
        if a.probe:
            for i, p in enumerate(raw):
                im = Image.open(p).convert("RGB")
                im.resize((W // 2, H // 2), Image.LANCZOS).save(os.path.join(work, "probe-%s-%d.png" % (spec["key"], i)))
            print("%-22s probe: %d stills" % (spec["key"], len(raw)), flush=True)
            continue
        sheet, size, q = save_sheet(images, a.out, spec["key"], spec["fps"])
        sheets.append((spec["key"], (sheet, len(images), sheet_cols(len(images)))))
        print("%-22s %3d frames %2d fps %4.1f s  %6.1f KB  q%d" % (spec["key"], len(images), spec["fps"],
                                                                 len(images) / spec["fps"], size / 1024, q), flush=True)
    if a.contact and sheets:
        contact(sheets, a.contact)
        print("contact sheet:", a.contact)
    if not a.keep:
        shutil.rmtree(work, ignore_errors=True)


if __name__ == "__main__":
    main()
