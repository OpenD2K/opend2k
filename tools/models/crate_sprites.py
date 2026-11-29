"""Render the crate model (assets/models/prop/CRATE.glb) into the four crate frames of a 2D art pack
(Graphics: Enhanced uses DATA/102..105.png instead of the original's crate sprites; Original is untouched).

  blender -b --factory-startup --python tools/models/crate_sprites.py -- --out artpacks/opend2k-redesign \
      [--model assets/models/prop/CRATE.glb] [--samples 64] [--scale 4]

The original's camera (docs/art-pipeline.md "The original's camera"): orthographic, looking north, elevation 45 deg,
32 px per tile (x scale px per original px), key sun from azimuth -25 / elevation 58, soft sky. The frames are 1.5
tiles square (the crate's shadow may leave the 1-tile cell) with the model's ground centre in the middle; hotspots.txt
gets "<frame> <x> <y>" = the texel that lands on the cell's top-left corner (the original draws crates at the cell
corner). Frame 102 + image: 0 teal, 1 red, 2 green, 3 purple lid (the original's four crate colours, baked: crates
are drawn without a house colour). DATA/<frame>.png = colour + alpha, DATA/<frame>.shadow.png = the ground shadow (the
engine halves the pixels under it), as the other redesign frames. Frames 106..109 (spice blooms) are not touched.
"""
import math
import os
import sys

import bpy
import numpy as np
from mathutils import Vector

TINT = [(0.20, 0.66, 0.70), (0.85, 0.24, 0.20), (0.50, 0.68, 0.26), (0.68, 0.30, 0.74)]  # = ModelRenderer::addCrates
FIRST_FRAME = 102


def args():
    a = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
    o = dict(out=None, model=None, samples=64, scale=4)
    i = 0
    while i < len(a):
        k = a[i].lstrip("-")
        if k in o:
            o[k] = type(o[k])(a[i + 1]) if o[k] is not None else a[i + 1]
            i += 1
        i += 1
    if not o["out"]:
        raise SystemExit("--out DIR (the art pack) required")
    if not o["model"]:
        o["model"] = os.path.join(os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__)))),
                                  "assets", "models", "prop", "CRATE.glb")
    return o


def px(img):
    w, h = img.size
    return np.array(img.pixels[:], dtype=np.float32).reshape(h, w, 4)[::-1]  # top row first


def render(scene, path):
    scene.render.filepath = path
    bpy.ops.render.render(write_still=True)
    img = bpy.data.images.load(path)
    img.colorspace_settings.name = "Non-Color"
    img.alpha_mode = "STRAIGHT"
    a = px(img)
    bpy.data.images.remove(img)
    return a


def save(arr, path):
    h, w = arr.shape[:2]
    img = bpy.data.images.new("o", w, h, alpha=True)
    img.colorspace_settings.name = "Non-Color"
    img.alpha_mode = "STRAIGHT"
    img.pixels[:] = arr[::-1].reshape(-1)
    img.filepath_raw = path
    img.file_format = "PNG"
    img.save()
    bpy.data.images.remove(img)


def main():
    o = args()
    S = o["scale"]
    size = int(32 * 1.5 * S)  # 1.5 tiles
    ddir = os.path.join(o["out"], "DATA")
    os.makedirs(ddir, exist_ok=True)
    tmp = os.path.join(o["out"], "_crate_tmp")
    os.makedirs(tmp, exist_ok=True)
    bpy.ops.wm.read_factory_settings(use_empty=True)
    sc = bpy.context.scene
    bpy.ops.import_scene.gltf(filepath=o["model"])
    sc.render.engine = "CYCLES"
    sc.cycles.device = "CPU"
    sc.cycles.samples = o["samples"]
    sc.cycles.use_denoising = False
    sc.render.resolution_x = sc.render.resolution_y = size
    sc.render.resolution_percentage = 100
    sc.render.film_transparent = True
    sc.render.image_settings.file_format = "PNG"
    sc.render.image_settings.color_mode = "RGBA"
    sc.view_settings.view_transform = "Standard"
    sc.view_settings.look = "None"
    # camera
    e = math.radians(45.0)
    cd = bpy.data.cameras.new("cam")
    cd.type = "ORTHO"
    cd.ortho_scale = 1.5
    cd.clip_start, cd.clip_end = 0.01, 200
    cam = bpy.data.objects.new("cam", cd)
    sc.collection.objects.link(cam)
    sc.camera = cam
    cam.location = 50 * Vector((0, -math.cos(e), math.sin(e)))
    cam.rotation_euler = (math.pi / 2 - e, 0, 0)
    # lights: the pipeline's key sun + sky
    az, el = math.radians(-25.0), math.radians(58.0)
    ld = Vector((math.cos(az) * math.cos(el), math.sin(az) * math.cos(el), -math.sin(el)))
    sd = bpy.data.lights.new("sun", "SUN")
    sd.energy, sd.angle, sd.color = 4.0, math.radians(3.0), (1.0, 0.96, 0.9)
    sun = bpy.data.objects.new("sun", sd)
    sc.collection.objects.link(sun)
    sun.rotation_euler = ld.to_track_quat("-Z", "Y").to_euler()
    world = bpy.data.worlds.new("sky")
    world.use_nodes = True
    bg = world.node_tree.nodes["Background"]
    bg.inputs["Color"].default_value = (0.55, 0.62, 0.75, 1.0)
    bg.inputs["Strength"].default_value = 0.55
    sc.world = world
    # shadow catcher ground
    bpy.ops.mesh.primitive_plane_add(size=20, location=(0, 0, 0))
    ground = bpy.context.active_object
    ground.is_shadow_catcher = True
    gm = bpy.data.materials.new("ground")
    gm.use_nodes = True
    gm.node_tree.nodes["Principled BSDF"].inputs["Base Color"].default_value = (0.45, 0.33, 0.2, 1)
    ground.data.materials.append(gm)
    house = [m for m in bpy.data.materials if m.name.split(".")[0].upper().startswith("HOUSE")]
    hot = {}
    for k, tint in enumerate(TINT):
        # HOUSE parts: the game multiplies the material's luminance by the colour; here the base colour itself
        for m in house:
            mix = next(n for n in m.node_tree.nodes if n.bl_idname == "ShaderNodeMix")  # (vertex colour AO) x factor
            mix.inputs[7].default_value = tuple(c ** 2.2 * 0.8 for c in tint) + (1.0,)
        ground.hide_render = True
        a0 = render(sc, os.path.join(tmp, f"c{k}_0.png"))
        ground.hide_render = False
        a1 = render(sc, os.path.join(tmp, f"c{k}_1.png"))
        body = a0[..., 3]
        sh = np.clip(a1[..., 3] - body, 0, 1)
        sh = np.where(body > 0.02, 0, sh)
        m = sh.max()
        sh = np.clip(sh / m, 0, 1) if m > 1e-4 else sh
        rgb = a0[..., :3]
        out = np.concatenate([rgb, body[..., None]], axis=2)
        frame = FIRST_FRAME + k
        save(out, os.path.join(ddir, f"{frame}.png"))
        g = np.stack([sh, sh, sh, np.ones_like(sh)], axis=2)
        save(g, os.path.join(ddir, f"{frame}.shadow.png"))
        # the cell's top-left corner is 0.5 tile (16 px x S) left of and above the tile centre = the frame centre
        hot[frame] = (size // 2 - 16 * S, size // 2 - 16 * S)
        print(f"frame {frame}: {size}x{size}, hotspot {hot[frame]}", flush=True)
    for f in os.listdir(tmp):
        os.remove(os.path.join(tmp, f))
    os.rmdir(tmp)
    hp = os.path.join(ddir, "hotspots.txt")
    lines = open(hp).read().splitlines() if os.path.exists(hp) else ["# <frame> <x> <y>: the texel corner of DATA/<frame>.png that lands on the frame's anchor"]
    lines = [l for l in lines if not (l.split() and l.split()[0] in {str(f) for f in hot})]
    lines += [f"{f} {x} {y}" for f, (x, y) in hot.items()]
    open(hp, "w").write("\n".join(lines) + "\n")


main()
