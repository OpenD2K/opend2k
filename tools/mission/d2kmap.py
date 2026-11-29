"""Dune 2000 map data for OpenD2K's own map tools (map_tool.py): the .MAP grid, TILEATRn.BIN,
TILEDATA.BIN, the tileset name of a .MIS, the tileset image (BLOX*.R16) and a picture of a
whole map.

Formats: docs/formats.md (".MAP", ".MIS", "R16"), re/notes/map-and-spawn.md (special values,
cell flags). Cross-checked with D2kEditor (_map.pas, _tileset.pas, config/misc_objects.ini;
MIT, github.com/jkoncick/D2kEditor) - used as a reference, no code taken.

Nothing in this file contains game data: tile numbers refer to the player's own tileset, and
attributes / images are read from the player's data folder when a tool runs.
"""
import os
import struct

TILES = 800
ATLAS_W = 20  # the editors show a tileset 20 tiles wide; block presets are written in that grid

# TILEATR flag bits (re/notes/map-and-spawn.md 1.3; formats/tileatr.hpp)
F_DRIVE, F_WALK, F_BUILD, F_SAND = 0x2000, 0x4000, 0x8000, 0x10000

# .MAP special values
SP_THIN, SP_THICK, SP_WORM, SP_START = 1, 2, 20, 23
SP_BLOOMS = (41, 42, 43, 44, 45)


def data_dir(start=None):
    """The player's `Dune 2000/data` folder: $D2K_DATA or game/Dune 2000/data above this file."""
    env = os.environ.get("D2K_DATA")
    if env:
        return env
    d = os.path.dirname(os.path.abspath(start or __file__))
    for _ in range(6):
        cand = os.path.join(d, "game", "Dune 2000", "data")
        if os.path.isdir(cand):
            return cand
        d = os.path.dirname(d)
    raise SystemExit("game data not found (set D2K_DATA to the 'Dune 2000/data' folder)")


class Map:
    def __init__(self, w, h, tile=0):
        self.w, self.h = w, h
        self.tile = [[tile] * w for _ in range(h)]
        self.special = [[0] * w for _ in range(h)]

    @staticmethod
    def load(path):
        with open(path, "rb") as f:
            b = f.read()
        w, h = struct.unpack_from("<HH", b, 0)
        if w == 0 or h == 0 or w > 128 or h > 128 or len(b) < 4 + w * h * 4:
            raise ValueError("%s: not a .MAP (%dx%d, %d bytes)" % (path, w, h, len(b)))
        m = Map(w, h)
        vals = struct.unpack_from("<%dH" % (w * h * 2), b, 4)
        for y in range(h):
            row = vals[y * w * 2:(y + 1) * w * 2]
            m.tile[y] = list(row[0::2])
            m.special[y] = list(row[1::2])
        return m

    def save(self, path):
        out = bytearray(struct.pack("<HH", self.w, self.h))
        for y in range(self.h):
            for x in range(self.w):
                out += struct.pack("<HH", self.tile[y][x], self.special[y][x])
        with open(path, "wb") as f:
            f.write(out)

    def inside(self, x, y):
        return 0 <= x < self.w and 0 <= y < self.h


def load_tileatr(path):
    with open(path, "rb") as f:
        b = f.read()
    return list(struct.unpack_from("<800I", b, 0))


def load_tiledata(path):
    """special value -> (side, group, is_building) or None."""
    with open(path, "rb") as f:
        b = f.read()
    out = []
    for (v,) in struct.iter_unpack("<i", b[:4000]):
        out.append(None if v == -1 else ((v >> 16) & 0xFF, v & 0xFFFF, v < 0))
    return out


def mis_tileset(path):
    """(tileset name, tileatr name) of a .MIS, upper case."""
    with open(path, "rb") as f:
        b = f.read()
    def name(off):
        s = b[off:off + 200]
        return s[:s.index(0)].decode("latin-1").upper() if 0 in s else s.decode("latin-1").upper()
    return name(66968), name(67168)


def find_ci(folder, name):
    low = name.lower()
    for n in os.listdir(folder):
        if n.lower() == low:
            return os.path.join(folder, n)
    return None


def load_tileset_image(path):
    """BLOX*.R16 -> list of 800 tiles, each a bytes object of 32*32 RGB triples (or None)."""
    with open(path, "rb") as f:
        b = f.read()
    tiles, pos = [], 0
    while pos < len(b) and len(tiles) < TILES:
        t = b[pos]
        if t == 0:
            tiles.append(None)
            pos += 1
            continue
        w, h = struct.unpack_from("<ii", b, pos + 1)
        pal_ptr = struct.unpack_from("<I", b, pos + 21)[0]
        bpp = b[pos + 25]
        pos += 29
        n = w * h * (bpp // 8)
        px = b[pos:pos + n]
        pos += n
        if t == 1 and pal_ptr and bpp == 8:
            pos += 520
        if bpp != 16 or w != 32 or h != 32:
            tiles.append(None)
            continue
        vals = struct.unpack("<%dH" % (w * h), px)
        rgb = bytearray(w * h * 3)
        for i, c in enumerate(vals):
            r, g, bl = (c >> 10) & 31, (c >> 5) & 31, c & 31
            rgb[i * 3] = (r << 3) | (r >> 2)
            rgb[i * 3 + 1] = (g << 3) | (g >> 2)
            rgb[i * 3 + 2] = (bl << 3) | (bl >> 2)
        tiles.append(bytes(rgb))
    while len(tiles) < TILES:
        tiles.append(None)
    return tiles


class Tileset:
    """A tileset of the player's data: attributes and (on demand) the image."""

    def __init__(self, name="BLOXBASE", atr="TILEATR2", data=None):
        self.data = data or data_dir()
        self.name, self.atr_name = name.upper(), atr.upper()
        p = find_ci(os.path.join(self.data, "bin"), self.atr_name + ".BIN")
        if not p:
            raise SystemExit("no %s.BIN in %s/bin" % (self.atr_name, self.data))
        self.atr = load_tileatr(p)
        self._img = None

    def image(self):
        if self._img is None:
            p = find_ci(self.data, self.name + ".R16")
            if not p:
                raise SystemExit("no %s.R16 in %s" % (self.name, self.data))
            self._img = load_tileset_image(p)
        return self._img

    # terrain classes used by the tools
    def drive(self, t):
        return bool(self.atr[t] & F_DRIVE)

    def walk(self, t):
        return bool(self.atr[t] & F_WALK)

    def build(self, t):
        return bool(self.atr[t] & F_BUILD)

    def sand(self, t):
        return bool(self.atr[t] & F_SAND)

    def terrain(self, t):
        return (self.atr[t] >> 29) & 7

    def kind(self, t):
        """'sand' (spice can lie here), 'rock' (buildable), 'pass' (drive, no build, no sand),
        'inf' (infantry only), 'cliff' (nobody)."""
        a = self.atr[t]
        if a & F_BUILD:
            return "rock"
        if a & F_SAND and a & F_DRIVE:
            return "sand"
        if a & F_DRIVE:
            return "pass"
        if a & F_WALK:
            return "inf"
        return "cliff"


def render(m, ts, path, scale=1, marks=True, tiledata=None):
    """A picture of the whole map: tiles, spice as an orange tint, special objects as marks."""
    from PIL import Image, ImageDraw
    img = Image.new("RGB", (m.w * 32, m.h * 32))
    tiles = ts.image()
    cache = {}
    for y in range(m.h):
        for x in range(m.w):
            t = m.tile[y][x] & 0xFFF
            if t not in cache:
                raw = tiles[t] if t < TILES else None
                cache[t] = Image.frombytes("RGB", (32, 32), raw) if raw else Image.new("RGB", (32, 32), (255, 0, 255))
            img.paste(cache[t], (x * 32, y * 32))
    if marks:
        ov = Image.new("RGBA", img.size, (0, 0, 0, 0))
        d = ImageDraw.Draw(ov)
        side_col = [(80, 120, 255), (255, 60, 60), (60, 220, 90), (190, 80, 255), (230, 200, 120), (150, 110, 70),
                    (200, 200, 200), (255, 255, 255)]
        for y in range(m.h):
            for x in range(m.w):
                s = m.special[y][x]
                if s == 0:
                    continue
                box = (x * 32, y * 32, x * 32 + 31, y * 32 + 31)
                if s == SP_THIN:
                    d.rectangle(box, fill=(225, 120, 30, 110))
                elif s == SP_THICK:
                    d.rectangle(box, fill=(190, 60, 10, 170))
                elif s == SP_WORM:
                    d.ellipse(box, outline=(255, 0, 255, 255), width=4)
                elif s == SP_START:
                    d.ellipse(box, outline=(0, 255, 255, 255), width=4)
                elif s in SP_BLOOMS:
                    d.ellipse(box, fill=(255, 0, 0, 200))
                elif tiledata and s < len(tiledata) and tiledata[s]:
                    side, group, bld = tiledata[s]
                    c = side_col[side & 7]
                    if bld:
                        d.rectangle((box[0], box[1], box[0] + 63, box[1] + 63), outline=c + (255,), width=5)
                        d.text((box[0] + 6, box[1] + 6), "B%d" % group, fill=(255, 255, 255, 255))
                    else:
                        d.ellipse((box[0] + 6, box[1] + 6, box[2] - 6, box[3] - 6), fill=c + (255,), outline=(0, 0, 0, 255))
                else:
                    d.rectangle(box, outline=(255, 255, 0, 255), width=2)
        img = Image.alpha_composite(img.convert("RGBA"), ov).convert("RGB")
    if scale != 1:
        img = img.resize((int(img.width * scale), int(img.height * scale)), Image.LANCZOS)
    img.save(path)


def render_atlas(ts, path, labels=True):
    """The tileset as a 20-wide sheet at 2x with tile numbers - for looking up tiles."""
    from PIL import Image, ImageDraw
    tiles = ts.image()
    S = 64
    img = Image.new("RGB", (ATLAS_W * S, (TILES // ATLAS_W) * S))
    d = ImageDraw.Draw(img)
    for t in range(TILES):
        x, y = (t % ATLAS_W) * S, (t // ATLAS_W) * S
        if tiles[t]:
            img.paste(Image.frombytes("RGB", (32, 32), tiles[t]).resize((S, S), Image.NEAREST), (x, y))
        if labels:
            k = ts.kind(t)
            col = {"sand": (255, 255, 255), "rock": (0, 255, 255), "pass": (255, 255, 0), "inf": (255, 160, 0),
                   "cliff": (255, 80, 80)}[k]
            d.text((x + 2, y + 1), str(t), fill=(0, 0, 0))
            d.text((x + 1, y), str(t), fill=col)
    img.save(path)
