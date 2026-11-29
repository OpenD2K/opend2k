#!/usr/bin/env python3
"""Vehicle head / tail lamps of a model pack -> models.ini lamp anchors (docs/3d-models.md "Anchors", docs/3d-mode.md
"Headlight beams": the beams, shafts and lamp flares start at these points).

  python -I tools/models/lamp_anchors.py PACK [--types A,B] [--write [--base BASEPACK]] [--preview DIR]

For every vehicle in the LAMPS table below that PACK/models/unit/KEY.glb exists for, each lamp is cast onto the
model's real mesh: a ray along the model's length (from the front for head lamps, from the rear for tail lamps) at
the lamp's lateral offset and height, through the hull's nodes (the `turret` and `barrel` subtrees are skipped - the
lamps sit on the hull); the anchor is the first surface it hits (the lamp's lens / the housing's face), so the
points stay on the geometry whatever the pack's detail pass added. The table's offsets come from the generators'
lamp parts where the design has them (the Reimagined combat tank's headlamp lenses, the siege tank's cyan lamps on
the pods' front tips, the sonic tank's pale corner lamps, the missile tank's teal rear lamps) and otherwise from the
lit-looking spots of the hull front chosen on the front elevation (--preview).

Output, in the glb's axes and units (tiles; x east, y up, z south: the model faces -z):
  anchor.fx_light_head_N = x y z size
  anchor.fx_light_tail_N = x y z size
--write puts them into PACK/models.ini (backed up as models.ini.bak-lamps), replacing the section's earlier
fx_light_head / fx_light_tail lines. An overlay pack (models-reimagined) that has no section of its own for KEY yet
gets one that copies the BASEPACK section's other lines first (an overlay section replaces the base section for
the overlay's glb as a whole: render3d/models.cpp adjustFor), so the base's muzzle anchors / scale stay as they were.
--preview DIR writes DIR/KEY_front.png / KEY_rear.png (depth elevations of the hull with the lamps marked).

Python 3.10+ with numpy (+ Pillow for --preview; the project venv).
"""
import argparse
import os
import re
import shutil
import sys

import numpy as np

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from muzzle_anchors import accessor, read_glb, world_mats  # noqa: E402

PX = 1.0 / 32.0

# KEY -> dict(head=[(x_px, y_px, size), ...], tail=[...]); x = right of the centre line when the model faces north
# (glb +x), y = height above the ground; mirrored pairs listed both. Offsets in model px (1/32 tile) of the glb as
# exported (no models.ini scale). A missing list keeps that kind of lamp out (no line written).
LAMPS = {
    # Reimagined (artpacks/models-reimagined, built by tools/models/reimagined_build.py / reimagined_combat_tank.py)
    # reimagined_combat_tank.py extras_body: headlamp lenses at v = +-1.75 (+ v0 0.5), z 4.55 on the glacis.
    "ATREIDES_COMBAT_TANK": dict(head=[(2.25, 4.55, 0.6), (-1.25, 4.55, 0.6)],
                                 tail=[(2.4, 3.8, 0.5), (-1.4, 3.8, 0.5)]),
    # atreides_trike.py: no lamp part; one lamp on the nose above the front wheel, two on the cab's rear.
    "TRIKE": dict(head=[(0.0, 6.4, 0.8)], tail=[(3.0, 5.6, 0.6), (-3.0, 5.6, 0.6)]),
    # atreides_quad.py: no lamp part; on the tub's front / rear corners.
    "QUAD": dict(head=[(3.8, 3.7, 0.7), (-3.8, 3.7, 0.7)], tail=[(3.8, 3.8, 0.6), (-3.8, 3.8, 0.6)]),
    # atreides_mcv.py: no lamp part; on the cab's front face, low on the rear.
    "MCV": dict(head=[(3.2, 8.0, 0.8), (-3.2, 8.0, 0.8)], tail=[(4.8, 3.9, 0.8), (-4.8, 3.9, 0.8)]),
    # atreides_missile_tank.py: teal lamps low on the rear corners (v 9.2..10.6, z 2.6..4.3: tail); no front lamp
    # part, the head lamps on the front of the fenders (v 5.0..10.4, z 4.8..7.4).
    "MISSILE_TANK": dict(head=[(7.7, 5.9, 0.7), (-7.7, 5.9, 0.7)], tail=[(9.9, 3.45, 0.6), (-9.9, 3.45, 0.6)]),
    # atreides_siege_tank.py: a cyan lamp on each pod cover's front tip (v 5.9..8.9, z 5.5..6.4).
    "SIEGE_TANK": dict(head=[(7.4, 5.95, 0.7), (-7.4, 5.95, 0.7)], tail=[(3.6, 6.7, 0.6), (-3.6, 6.7, 0.6)]),
    # atreides_sonic_tank.py: pale lamps at both ends of the pods (v 5.4..7.7, z 4.9..6.9): front pair = head,
    # rear pair = tail.
    "SONIC_TANK": dict(head=[(6.55, 5.9, 0.7), (-6.55, 5.9, 0.7)], tail=[(6.55, 5.9, 0.6), (-6.55, 5.9, 0.6)]),
}


def mesh_triangles(path, skip=("turret", "barrel")):
    """World-space triangles (n, 3, 3) of every mesh node outside the skipped subtrees."""
    j, b = read_glb(path)
    nodes = j.get("nodes", [])
    W, parent = world_mats(j)

    def skipped(i):
        while i is not None:
            if (nodes[i].get("name") or "").split(".")[0].lower() in skip:
                return True
            i = parent.get(i)
        return False

    tris = []
    for i, n in enumerate(nodes):
        if "mesh" not in n or skipped(i):
            continue
        for p in j["meshes"][n["mesh"]]["primitives"]:
            if p.get("mode", 4) != 4:
                continue
            v = accessor(j, b, p["attributes"]["POSITION"])
            v = (W[i] @ np.c_[v, np.ones(len(v))].T).T[:, :3]
            idx = accessor(j, b, p["indices"]).astype(np.int64).reshape(-1, 3) if "indices" in p else \
                np.arange(len(v)).reshape(-1, 3)
            tris.append(v[idx])
    return np.concatenate(tris) if tris else np.zeros((0, 3, 3))


def cast(tris, x, y, from_front=True):
    """z of the first surface a ray along z at (x, y) hits (from z = -inf for the front, +inf for the rear)."""
    a, b, c = tris[:, 0], tris[:, 1], tris[:, 2]
    v0 = b[:, :2] - a[:, :2]
    v1 = c[:, :2] - a[:, :2]
    v2 = np.array([x, y]) - a[:, :2]
    den = v0[:, 0] * v1[:, 1] - v1[:, 0] * v0[:, 1]
    ok = np.abs(den) > 1e-12
    den = np.where(ok, den, 1)
    s = (v2[:, 0] * v1[:, 1] - v1[:, 0] * v2[:, 1]) / den
    t = (v0[:, 0] * v2[:, 1] - v2[:, 0] * v0[:, 1]) / den
    hit = ok & (s >= 0) & (t >= 0) & (s + t <= 1)
    if not hit.any():
        return None
    z = a[hit, 2] + s[hit] * (b[hit, 2] - a[hit, 2]) + t[hit] * (c[hit, 2] - a[hit, 2])
    return float(z.min() if from_front else z.max())


def lamps_for(path, spec):
    tris = mesh_triangles(path)
    out = {}
    for kind in ("head", "tail"):
        pts = []
        for (xp, yp, size) in spec.get(kind, []):
            x, y = xp * PX, yp * PX
            z = cast(tris, x, y, kind == "head")
            if z is None:
                print(f"  {kind} lamp at x {xp} y {yp} px misses the mesh", file=sys.stderr)
                continue
            # a hair off the surface (0.15 px), so the flare is not inside the lens
            z += -0.15 * PX if kind == "head" else 0.15 * PX
            pts.append((x, y, z, size))
        if pts:
            out[kind] = pts
    return out, tris


def preview(tris, lamps, out_dir, key):
    from PIL import Image, ImageDraw
    S = 12  # image px per model px
    for kind, front in (("head", True), ("tail", False)):
        lo = tris.reshape(-1, 3).min(0)
        hi = tris.reshape(-1, 3).max(0)
        W = int((hi[0] - lo[0]) / PX * S) + 9
        H = int((hi[1] - lo[1]) / PX * S) + 9
        depth = np.full((H, W), np.inf)
        shade = np.zeros((H, W))
        sign = 1 if front else -1
        light = np.array([0.35, 0.55, -0.76 * sign])
        light /= np.linalg.norm(light)
        for t in tris:
            nrm = np.cross(t[1] - t[0], t[2] - t[0])
            nl = np.linalg.norm(nrm)
            if nl < 1e-12:
                continue
            nrm /= nl
            if nrm[2] * sign > 0:
                nrm = -nrm
            lit = 0.25 + 0.75 * max(0.0, float(nrm @ light))
            # front elevation: seen from the front (-z), the model's right (+x) on the image's left
            xs = ((hi[0] - t[:, 0]) if front else (t[:, 0] - lo[0])) / PX * S + 4
            ys = (hi[1] - t[:, 1]) / PX * S + 4
            zs = sign * t[:, 2]
            x0, x1 = int(max(0, np.floor(xs.min()))), int(min(W - 1, np.ceil(xs.max())))
            y0, y1 = int(max(0, np.floor(ys.min()))), int(min(H - 1, np.ceil(ys.max())))
            if x1 < x0 or y1 < y0:
                continue
            gx, gy = np.meshgrid(np.arange(x0, x1 + 1) + 0.5, np.arange(y0, y1 + 1) + 0.5)
            d = (xs[1] - xs[0]) * (ys[2] - ys[0]) - (xs[2] - xs[0]) * (ys[1] - ys[0])
            if abs(d) < 1e-9:
                continue
            s = ((gx - xs[0]) * (ys[2] - ys[0]) - (xs[2] - xs[0]) * (gy - ys[0])) / d
            u = ((xs[1] - xs[0]) * (gy - ys[0]) - (gx - xs[0]) * (ys[1] - ys[0])) / d
            m = (s >= 0) & (u >= 0) & (s + u <= 1)
            z = zs[0] + s * (zs[1] - zs[0]) + u * (zs[2] - zs[0])
            sub = depth[y0:y1 + 1, x0:x1 + 1]
            closer = m & (z < sub)
            sub[closer] = z[closer]
            shade[y0:y1 + 1, x0:x1 + 1][closer] = lit
        fin = np.isfinite(depth)
        img = np.zeros((H, W), np.uint8)
        if fin.any():
            dmin, dmax = depth[fin].min(), depth[fin].max()
            near = 1 - (depth[fin] - dmin) / max(dmax - dmin, 1e-6)
            img[fin] = np.clip((0.35 + 0.65 * near) * shade[fin] * 255, 0, 255).astype(np.uint8)
        im = Image.fromarray(img).convert("RGB")
        dr = ImageDraw.Draw(im)
        for p in lamps.get(kind, []):
            cx = ((hi[0] - p[0]) if front else (p[0] - lo[0])) / PX * S + 4
            cy = (hi[1] - p[1]) / PX * S + 4
            r = 0.5 * S
            dr.ellipse((cx - r, cy - r, cx + r, cy + r), outline=(255, 220, 0) if kind == "head" else (255, 40, 20), width=2)
        # a 1 px grid every 2 model px from the centre line and the ground
        for k in range(-40, 41, 2):
            gx = ((hi[0] - k * PX) if front else (k * PX - lo[0])) / PX * S + 4
            if 0 <= gx < W:
                dr.line((gx, H - 3, gx, H - 1), fill=(0, 160, 255) if k else (255, 0, 255))
        for k in range(0, 41, 2):
            gy = (hi[1] - k * PX) / PX * S + 4
            if 0 <= gy < H:
                dr.line((0, gy, 2, gy), fill=(0, 160, 255))
        im.save(os.path.join(out_dir, f"{key}_{'front' if front else 'rear'}.png"))


def section_lines(text, key):
    out, sec = [], None
    for raw in text.splitlines():
        m = re.match(r"\s*\[([^\]]+)\]", raw)
        if m:
            sec = m.group(1).strip()
            continue
        if sec == key:
            out.append(raw)
    return out


def write(pack, base, results):
    ini = os.path.join(pack, "models.ini")
    text = open(ini, encoding="utf-8").read() if os.path.exists(ini) else ""
    base_text = ""
    if base and os.path.exists(os.path.join(base, "models.ini")):
        base_text = open(os.path.join(base, "models.ini"), encoding="utf-8").read()
    if text:
        shutil.copyfile(ini, ini + ".bak-lamps")
    lamp_re = re.compile(r"\s*anchor\.fx_light_(head|tail)_\d+\s*=")

    def new_lines(key):
        ls = ["; lamp_anchors.py: head / tail lamps cast onto the mesh (docs/3d-mode.md \"Headlight beams\")"]
        for kind in ("head", "tail"):
            for n, p in enumerate(results[key].get(kind, [])):
                ls.append("anchor.fx_light_%s_%d = %.4f %.4f %.4f %.2f" % (kind, n, p[0], p[1], p[2], p[3]))
        return ls

    out, sec, done = [], None, set()
    for raw in text.splitlines():
        m = re.match(r"\s*\[([^\]]+)\]", raw)
        if m:
            if sec in results and sec not in done:
                while out and not out[-1].strip():
                    out.pop()
                out.extend(new_lines(sec))
                out.append("")
                done.add(sec)
            sec = m.group(1).strip()
            out.append(raw)
            continue
        if sec in results and (lamp_re.match(raw) or raw.startswith("; lamp_anchors.py")):
            continue
        out.append(raw)
    if sec in results and sec not in done:
        out.extend(new_lines(sec))
        done.add(sec)
    for key in results:
        if key in done:
            continue
        if out and out[-1].strip():
            out.append("")
        out.append(f"[{key}]")
        copied = [l for l in section_lines(base_text, key) if l.strip() and not lamp_re.match(l)]
        if copied:
            out.append(f"; copied from the base pack's [{key}] (this section replaces it for the overlay's glb)")
            out.extend(copied)
        out.extend(new_lines(key))
    open(ini, "w", encoding="utf-8").write("\n".join(out).rstrip("\n") + "\n")
    print(f"wrote {ini} ({len(results)} sections)")


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("pack")
    ap.add_argument("--types", default="")
    ap.add_argument("--write", action="store_true")
    ap.add_argument("--base", default="", help="the base pack an overlay pack's new sections copy their other lines from")
    ap.add_argument("--preview", default="")
    args = ap.parse_args()
    only = {t.strip().upper() for t in args.types.split(",") if t.strip()}
    results = {}
    for key, spec in LAMPS.items():
        if only and key not in only:
            continue
        path = os.path.join(args.pack, "models", "unit", key + ".glb")
        if not os.path.exists(path):
            continue
        lamps, tris = lamps_for(path, spec)
        results[key] = lamps
        print(f"[{key}]")
        for kind in ("head", "tail"):
            for n, p in enumerate(lamps.get(kind, [])):
                print("  anchor.fx_light_%s_%d = %.4f %.4f %.4f %.2f" % (kind, n, *p))
        if args.preview:
            os.makedirs(args.preview, exist_ok=True)
            preview(tris, lamps, args.preview, key)
    if args.write and results:
        write(args.pack, args.base, results)


if __name__ == "__main__":
    main()
