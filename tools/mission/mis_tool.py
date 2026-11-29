#!/usr/bin/env python3
"""Mission text spec <-> Dune 2000 .MIS (the mission script: sides, computer players, diplomacy,
events, conditions). Written for OpenD2K's own missions (campaigns/), which are authored as text
and compiled; docs/emperor-campaign.md "Mission files" describes the workflow.

    mis_tool.py compile   SPEC.mis.txt OUT.MIS
    mis_tool.py decompile IN.MIS [OUT.mis.txt]
    mis_tool.py build     DIR...        compile every *.mis.txt in DIR to the .MIS next to it
    mis_tool.py check     DIR...        ... and fail if a committed .MIS differs from its spec
    mis_tool.py roundtrip PATH...       every .MIS under PATH: decompile -> compile -> same bytes?

File layout: docs/formats.md ".MIS" (68066 bytes) and docs/extended-events.md (the 1.06p+
extended format: 143014 bytes, up to 1024 events / 256 conditions, more event types). Layouts
cross-checked with D2kEditor (_mission.pas, config/event_types.ini, condition_types.ini; MIT,
github.com/jkoncick/D2kEditor).

The text spec (one statement per line, '#' starts a comment):

    format vanilla|extended
    tileset NAME TILEATR
    timer TICKS                     the mission clock (-1 = none)
    side N house=H tech=T credits=C
    diplomacy N = A E N ...         how side N sees sides 0..7: Ally / Enemy / Neutral
    ai N                            computer player of side N: the InitAI defaults, then
        Field = value               named fields (tools/mission/ai_fields.py),
        Field[i] = value            array elements,
        raw 0x0123 = aabbcc         and raw bytes (decompiled files only)
    end
    condition NAME Type key=value ...
    event Type [if NAME !NAME ...] key=value ... [once] [blocked] [anyof]

Units and buildings are written by number or by this tool's own names for the stock type table
(UNITS / BUILDINGS below). A decompiled file always compiles back to the same bytes: whatever
has no readable form is written as raw hex (`event raw=...`, `slot ...`, `unknown40 ...`).

Interval conditions: the game fires them first at tick start+1 and then every next+1 ticks
(vanilla code and the extended system's default rule alike). `first=` / `every=` state the
real ticks and are converted; `start=` / `next=` are the stored values.
"""
import os
import struct
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import ai_fields  # noqa: E402

ORIG_SIZE = 68066
EXT_SIZE = 143014
AI_SIZE = ai_fields.AI_SIZE
OFF_TECH, OFF_MONEY, OFF_UNKNOWN, OFF_HOUSE, OFF_AI = 0, 8, 40, 80, 88
OFF_DIPLOMACY, OFF_EVENTS, OFF_CONDS = 60952, 61016, 65624
OFF_TILESET, OFF_TILEATR, OFF_COUNTS, OFF_TIMER, OFF_MESSAGES = 66968, 67168, 67368, 67370, 67374
EVENT_SIZE, COND_SIZE = 72, 28
ORIG_EVENTS, ORIG_CONDS, MAX_EVENTS, MAX_CONDS = 64, 48, 1024, 256
NAME_FIELD, MESSAGE_BYTES = 200, 692

HOUSES = ["Atreides", "Harkonnen", "Ordos", "Emperor", "Fremen", "Smugglers", "Mercenaries", "Sandworm"]

# This tool's names for the stock type table (bin/Templates.bin of the original game, by index).
UNITS = ["light_infantry", "trooper", "engineer", "thumper", "sardaukar", "trike", "raider", "quad", "harvester",
         "combat_tank_a", "combat_tank_h", "combat_tank_o", "mcv", "missile_tank", "deviator", "siege_tank",
         "sonic_tank", "devastator", "carryall", "carryall_2", "ornithopter", "fremen", "fremen_plain", "saboteur",
         "death_hand", "sandworm", "frigate", "grenadier", "stealth_raider", "mp_sardaukar"]
BUILDINGS = ["yard_a", "yard_h", "yard_o", "yard_imperial", "concrete_a", "concrete_h", "concrete_o", "concrete2_a",
             "concrete2_h", "concrete2_o", "windtrap_a", "windtrap_h", "windtrap_o", "barracks_a", "barracks_h",
             "barracks_o", "sietch", "wall_a", "wall_h", "wall_o", "refinery_a", "refinery_h", "refinery_o",
             "turret_a", "turret_h", "turret_o", "outpost_a", "outpost_h", "outpost_o", "large_turret_a",
             "large_turret_h", "large_turret_o", "hightech_a", "hightech_h", "hightech_o", "light_factory_a",
             "light_factory_h", "light_factory_o", "silo_a", "silo_h", "silo_o", "heavy_factory_a",
             "heavy_factory_h", "heavy_factory_o", "heavy_factory_merc", "heavy_factory_imperial", "starport_a",
             "starport_h", "starport_o", "starport_smuggler", "repair_pad_a", "repair_pad_h", "repair_pad_o",
             "research_a", "research_h", "research_o", "palace_a", "palace_h", "palace_o", "palace_imperial",
             "special_outpost_h", "special_outpost_o"]

STANCE = ["ally", "enemy", "neutral"]
DEPLOY = ["guard", "attack", "retreat", "stay"]
TIMER_OPS = [">", "<", "=", "%"]
# ValueOperation (event-utils.c): the first few (cap = not above the value, floor = not below);
# others by number.
VALUE_OPS = ["set", "add", "sub", "mul", "percent", "div", "mod", "cap", "floor"]
TRANSFER_OPS = ["all_to_cash", "all_to_storage", "all_to_spice", "value_to_cash", "value_to_storage", "value_to_spice"]
VIEW_MODES = ["center", "topleft"]
FLAG_WORDS = {"once": 1, "blocked": 2, "anyof": 4}

EVENT_TYPES = {
    0: "Reinforcement", 1: "StarportDelivery", 2: "Allegiance", 3: "Leave", 4: "Berserk", 5: "PlaySound",
    6: "SetBuildRate", 7: "SetAttackBuildingRate", 8: "SetCash", 9: "SetTech", 10: "Win", 11: "Lose",
    12: "SwitchMySide", 13: "HideMap", 14: "RevealMap", 15: "SetTimer", 16: "HideTimer", 17: "ShowMessage",
    18: "UnitSpawn", 19: "SetFlag", 20: "UnblockEvent", 21: "PlayMusic", 22: "DamageTiles", 23: "AddUnit",
    24: "AddBuilding", 25: "AddBullet", 26: "AddExplosion", 27: "AddCrate", 28: "AddConcrete", 29: "SpiceBloom",
    30: "ShakeScreen", 31: "ChangeViewport", 32: "ChangeMapBlock", 33: "TransformTiles",
    34: "AddBuildingDestruction", 35: "AddHomingBullet", 36: "ActivateTimer", 37: "RemoveMessage",
    40: "TransferCredits", 41: "SetBuildingUpgrades", 42: "SetStarportStock", 43: "SetStarportCost",
    44: "ChangeStarportUnit", 46: "SetAIProperty", 50: "DestroyUnit", 51: "DamageHealUnit", 52: "ChangeUnitOwner",
    53: "ChangeUnitType", 60: "DestroyBuilding", 61: "DamageHealBuilding", 62: "ChangeBuildingOwner",
    63: "ChangeBuildingType",
}
COND_TYPES = {
    0: "BuildingExists", 1: "UnitExists", 2: "Interval", 3: "Timer", 4: "Casualties", 5: "BaseDestroyed",
    6: "UnitsDestroyed", 7: "TileRevealed", 8: "Credits", 9: "Flag", 10: "RandomChance", 11: "RandomInterval",
    12: "Diplomacy", 13: "Difficulty", 14: "CheckUnits", 15: "CheckBuildings", 16: "CheckCrates", 17: "CheckTiles",
    18: "SpiceInArea", 19: "DamageInArea", 20: "Power", 21: "BuildingUpgrades", 22: "StarportStock",
    23: "StarportCost", 24: "StarportPick", 25: "StarportDelivery",
}
UNIT_LIST_EVENTS = (0, 1, 18)

# Readable names for the generic record fields, per type: alias -> (generic key, value names).
EVENT_ALIASES = {
    0: {"tag": ("item", None), "deploy": ("bool", DEPLOY), "delay": ("value", None)},
    1: {"tag": ("item", None), "deploy": ("bool", DEPLOY), "delay": ("value", None)},
    2: {"target": ("item", None), "stance": ("enum", STANCE), "both": ("bool", None)},
    6: {"op": ("enum", VALUE_OPS)},
    7: {"op": ("enum", VALUE_OPS)},
    8: {"op": ("enum", VALUE_OPS)},
    9: {"op": ("enum", VALUE_OPS), "immediate": ("bool", None)},
    14: {"radius": ("amount", None)},
    15: {"op": ("enum", VALUE_OPS)},
    17: {"ref": ("side", None), "pos": ("amount", None), "colour": ("item", None), "sound_mode": ("enum", None),
         "type_on": ("bool", None), "duration": ("value", None)},
    18: {"facing": ("enum", None), "tag": ("value", None)},
    19: {"flag": ("side", "cond")},
    20: {"block": ("bool", None), "event": ("value", None)},
    24: {"building": ("item", BUILDINGS), "method": ("enum", None), "facing": ("bool", None), "tag": ("value", None),
         "props": ("amount", None)},
    31: {"speed": ("item", None), "mode": ("enum", VIEW_MODES), "pixels": ("bool", None), "lock": ("value", None)},
    36: {"timer": ("value", "cond")},
    40: {"op": ("enum", TRANSFER_OPS)},
    41: {"group": ("item", None), "op": ("enum", VALUE_OPS)},
    42: {"unit": ("item", UNITS), "op": ("enum", VALUE_OPS)},
    43: {"unit": ("item", UNITS), "op": ("enum", VALUE_OPS), "default": ("bool", None)},
    44: {"slot": ("amount", None), "unit": ("item", UNITS)},
    52: {"to": ("item", None)},
    62: {"to": ("item", None)},
}
COND_ALIASES = {
    0: {"building": ("arg1", BUILDINGS)},
    1: {"unit": ("arg2", UNITS)},
    2: {"start": ("val1", None), "next": ("val2", None), "runs": ("val3", None), "inactive": ("arg1", None)},
    3: {"op": ("arg2", TIMER_OPS), "ticks": ("val2", None), "shift": ("val3", None), "inactive": ("arg1", None)},
    4: {"threshold": ("val3", None)},
    7: {"runs": ("val3", None)},
    8: {"credits": ("val3", None), "check": ("arg1", None), "specific": ("arg2", None)},
    9: {"value": ("val3", None)},
    12: {"target": ("arg1", None), "stance": ("arg2", STANCE)},
    13: {"level": ("val3", None)},
    22: {"unit": ("arg1", UNITS), "total": ("arg2", None), "value": ("val3", None), "exact": ("val1", None)},
    24: {"unit": ("arg1", UNITS), "total": ("arg2", None), "value": ("val3", None), "exact": ("val1", None)},
}

# generic key -> (offset, struct format)
EVENT_FIELDS = {
    "x": (0, "B"), "x1": (1, "B"), "x2": (2, "B"), "x3": (3, "B"), "y": (4, "B"), "y1": (5, "B"), "y2": (6, "B"),
    "y3": (7, "B"), "value": (8, "<i"), "amount": (14, "B"), "side": (15, "B"), "item": (16, "B"), "enum": (17, "B"),
    "bool": (18, "B"), "coordvars": (31, "B"), "argvars": (32, "B"), "skip": (45, "B"), "flags": (46, "B"),
}
EVENT_ORDER = ["side", "amount", "item", "enum", "bool", "value", "x1", "y1", "x2", "y2", "x3", "y3", "skip",
               "coordvars", "argvars"]
COND_FIELDS = {
    "val2": (0, "<i"), "val1": (4, "<i"), "val3": (8, "<i"), "x": (12, "B"), "x1": (13, "B"), "coordvars": (14, "B"),
    "argvars": (15, "B"), "y": (16, "B"), "y1": (17, "B"), "val4": (20, "<i"), "side": (24, "B"), "arg1": (26, "B"),
    "arg2": (27, "B"),
}
COND_ORDER = ["side", "arg1", "arg2", "val1", "val2", "val3", "x1", "y1", "coordvars", "argvars"]
EV_DATA, EV_NCOND, EV_TYPE, EV_CIDX, EV_CNEG, EV_FLAGS = 47, 12, 13, 19, 33, 46
CD_TYPE = 25


class SpecError(Exception):
    pass


# ---- small helpers ---------------------------------------------------------------------------

def cstr(b):
    return bytes(b).split(b"\0")[0].decode("latin-1")


def name_or_number(table, v):
    return table[v] if table and v < len(table) else str(v)


def lookup(table, text, what):
    """A number, or a name of `table` (case-insensitive)."""
    try:
        return int(text, 0)
    except ValueError:
        pass
    if table:
        low = text.lower()
        for i, n in enumerate(table):
            if n.lower() == low:
                return i
    raise SpecError("unknown %s '%s'" % (what, text))


def type_name(table, t):
    return table.get(t, "Type%d" % t)


def type_number(table, text, what):
    for t, n in table.items():
        if n.lower() == text.lower():
            return t
    if text.lower().startswith("type") and text[4:].isdigit():
        return int(text[4:])
    raise SpecError("unknown %s type '%s'" % (what, text))


def units_text(types):
    out, i = [], 0
    while i < len(types):
        j = i
        while j < len(types) and types[j] == types[i]:
            j += 1
        n = name_or_number(UNITS, types[i])
        out.append(n if j - i == 1 else "%s*%d" % (n, j - i))
        i = j
    return ",".join(out)


def units_parse(text):
    out = []
    for part in text.split(","):
        if not part:
            continue
        name, _, count = part.partition("*")
        out += [lookup(UNITS, name, "unit")] * (int(count) if count else 1)
    if len(out) > 25:
        raise SpecError("a unit list holds at most 25 units (%d given)" % len(out))
    return out


def put(rec, fields, key, value):
    off, fmt = fields[key]
    if fmt == "B":
        if not 0 <= value <= 255:
            raise SpecError("%s=%d does not fit a byte" % (key, value))
        rec[off] = value
    else:
        if value > 0x7fffffff:
            value -= 1 << 32
        struct.pack_into(fmt, rec, off, value)


def get(rec, fields, key):
    off, fmt = fields[key]
    return rec[off] if fmt == "B" else struct.unpack_from(fmt, rec, off)[0]


# ---- model -----------------------------------------------------------------------------------

class Mission:
    def __init__(self):
        self.extended = False
        self.tech = [0] * 8
        self.credits = [0] * 8
        self.house = list(range(8))
        self.unknown40 = bytes(40)
        self.ai = [bytes(ai_fields.defaults(s)) for s in range(8)]
        self.diplomacy = [[0 if a == b else 1 for b in range(8)] for a in range(8)]
        self.events = []       # 72-byte records in use
        self.conditions = []   # 28-byte records in use
        self.tileset = bytes(NAME_FIELD)
        self.tileatr = bytes(NAME_FIELD)
        self.counts8 = None    # (events, conditions) bytes at 67368 when not the expected values
        self.timer = -1
        self.messages = bytes(MESSAGE_BYTES)
        self.slots = {}        # ("event" | "condition", index) -> record bytes beyond the counts
        self.tail = None       # raw bytes after 68066 of a file with a non-standard size

    # -- binary --
    @staticmethod
    def from_bytes(d):
        if len(d) < ORIG_SIZE:
            raise SpecError("not a .MIS file: %d bytes (at least %d expected)" % (len(d), ORIG_SIZE))
        m = Mission()
        m.tech = list(d[OFF_TECH:OFF_TECH + 8])
        m.credits = list(struct.unpack_from("<8I", d, OFF_MONEY))
        m.unknown40 = bytes(d[OFF_UNKNOWN:OFF_UNKNOWN + 40])
        m.house = list(d[OFF_HOUSE:OFF_HOUSE + 8])
        m.ai = [bytes(d[OFF_AI + s * AI_SIZE:OFF_AI + (s + 1) * AI_SIZE]) for s in range(8)]
        m.diplomacy = [list(d[OFF_DIPLOMACY + s * 8:OFF_DIPLOMACY + s * 8 + 8]) for s in range(8)]
        m.tileset = bytes(d[OFF_TILESET:OFF_TILESET + NAME_FIELD])
        m.tileatr = bytes(d[OFF_TILEATR:OFF_TILEATR + NAME_FIELD])
        m.timer = struct.unpack_from("<i", d, OFF_TIMER)[0]
        m.messages = bytes(d[OFF_MESSAGES:OFF_MESSAGES + MESSAGE_BYTES])
        ev = [bytes(d[OFF_EVENTS + i * EVENT_SIZE:OFF_EVENTS + (i + 1) * EVENT_SIZE]) for i in range(ORIG_EVENTS)]
        co = [bytes(d[OFF_CONDS + i * COND_SIZE:OFF_CONDS + (i + 1) * COND_SIZE]) for i in range(ORIG_CONDS)]
        ne8, nc8 = d[OFF_COUNTS], d[OFF_COUNTS + 1]
        if len(d) == EXT_SIZE:
            m.extended = True
            ne, nc = struct.unpack_from("<HH", d, ORIG_SIZE)
            o = ORIG_SIZE + 4
            co += [bytes(d[o + i * COND_SIZE:o + (i + 1) * COND_SIZE]) for i in range(MAX_CONDS - ORIG_CONDS)]
            o += (MAX_CONDS - ORIG_CONDS) * COND_SIZE
            ev += [bytes(d[o + i * EVENT_SIZE:o + (i + 1) * EVENT_SIZE]) for i in range(MAX_EVENTS - ORIG_EVENTS)]
            if (ne8, nc8) != (ne & 255, nc & 255):
                m.counts8 = (ne8, nc8)
            if ne > MAX_EVENTS or nc > MAX_CONDS:
                raise SpecError("extended counts out of range: %d events, %d conditions" % (ne, nc))
        else:
            ne, nc = ne8, nc8
            if ne > ORIG_EVENTS or nc > ORIG_CONDS:  # the game clamps; keep the stored bytes
                m.counts8 = (ne8, nc8)
                ne, nc = min(ne, ORIG_EVENTS), min(nc, ORIG_CONDS)
            if len(d) > ORIG_SIZE:
                m.tail = bytes(d[ORIG_SIZE:])
        m.events, m.conditions = ev[:ne], co[:nc]
        for i in range(ne, len(ev)):
            if any(ev[i]):
                m.slots[("event", i)] = ev[i]
        for i in range(nc, len(co)):
            if any(co[i]):
                m.slots[("condition", i)] = co[i]
        return m

    def to_bytes(self):
        ne, nc = len(self.events), len(self.conditions)
        max_e, max_c = (MAX_EVENTS, MAX_CONDS) if self.extended else (ORIG_EVENTS, ORIG_CONDS)
        if ne > max_e or nc > max_c:
            raise SpecError("%d events / %d conditions: the %s format holds %d / %d" % (
                ne, nc, "extended" if self.extended else "vanilla", max_e, max_c))
        ev = list(self.events) + [bytes(EVENT_SIZE)] * (max_e - ne)
        co = list(self.conditions) + [bytes(COND_SIZE)] * (max_c - nc)
        for (kind, i), rec in self.slots.items():
            arr, used, cap = (ev, ne, max_e) if kind == "event" else (co, nc, max_c)
            if i < used or i >= cap:
                raise SpecError("slot %s %d is in use or outside the format" % (kind, i))
            arr[i] = rec
        out = bytearray(ORIG_SIZE)
        out[OFF_TECH:OFF_TECH + 8] = bytes(self.tech)
        struct.pack_into("<8I", out, OFF_MONEY, *self.credits)
        out[OFF_UNKNOWN:OFF_UNKNOWN + 40] = self.unknown40
        out[OFF_HOUSE:OFF_HOUSE + 8] = bytes(self.house)
        for s in range(8):
            out[OFF_AI + s * AI_SIZE:OFF_AI + (s + 1) * AI_SIZE] = self.ai[s]
            out[OFF_DIPLOMACY + s * 8:OFF_DIPLOMACY + s * 8 + 8] = bytes(self.diplomacy[s])
        for i in range(ORIG_EVENTS):
            out[OFF_EVENTS + i * EVENT_SIZE:OFF_EVENTS + (i + 1) * EVENT_SIZE] = ev[i]
        for i in range(ORIG_CONDS):
            out[OFF_CONDS + i * COND_SIZE:OFF_CONDS + (i + 1) * COND_SIZE] = co[i]
        out[OFF_TILESET:OFF_TILESET + NAME_FIELD] = self.tileset
        out[OFF_TILEATR:OFF_TILEATR + NAME_FIELD] = self.tileatr
        ne8, nc8 = self.counts8 if self.counts8 else (ne & 255, nc & 255)
        out[OFF_COUNTS], out[OFF_COUNTS + 1] = ne8, nc8
        struct.pack_into("<i", out, OFF_TIMER, self.timer)
        out[OFF_MESSAGES:OFF_MESSAGES + MESSAGE_BYTES] = self.messages
        if self.extended:
            out += struct.pack("<HH", ne, nc)
            out += b"".join(co[ORIG_CONDS:]) + b"".join(ev[ORIG_EVENTS:])
            assert len(out) == EXT_SIZE
        elif self.tail is not None:
            out += self.tail
        return bytes(out)


# ---- records <-> text ------------------------------------------------------------------------

def split_kv(tokens, where):
    out = []
    for t in tokens:
        k, eq, v = t.partition("=")
        if not eq or not k:
            raise SpecError("%s: expected key=value, got '%s'" % (where, t))
        out.append((k.lower(), v))
    return out


def encode_event(type_text, cond_refs, tokens, cond_index):
    for k, v in split_kv([t for t in tokens if "=" in t], "event"):
        if k == "raw":
            rec = bytes.fromhex(v)
            if len(rec) != EVENT_SIZE:
                raise SpecError("event raw= needs %d bytes" % EVENT_SIZE)
            return rec
    t = type_number(EVENT_TYPES, type_text, "event")
    rec = bytearray(EVENT_SIZE)
    rec[EV_TYPE] = t
    if len(cond_refs) > 12:
        raise SpecError("an event has at most 12 conditions")
    rec[EV_NCOND] = len(cond_refs)
    for k, ref in enumerate(cond_refs):
        neg = ref.startswith("!")
        rec[EV_CIDX + k] = cond_ref(ref.lstrip("!"), cond_index)
        rec[EV_CNEG + k] = 1 if neg else 0
    aliases = EVENT_ALIASES.get(t, {})
    amount_given = False
    for tok in tokens:
        if tok.lower() in FLAG_WORDS:
            rec[EV_FLAGS] |= FLAG_WORDS[tok.lower()]
            continue
        (k, v), = split_kv([tok], "event " + type_text)
        if k == "at":
            xs, _, ys = v.partition(",")
            put(rec, EVENT_FIELDS, "x", int(xs, 0))
            put(rec, EVENT_FIELDS, "y", int(ys, 0))
        elif k == "units":
            types = units_parse(v)
            rec[EV_DATA:EV_DATA + len(types)] = bytes(types)
            if not amount_given:
                rec[14] = len(types)
        elif k == "data":
            raw = bytes.fromhex(v)
            if len(raw) > 25:
                raise SpecError("event data holds 25 bytes")
            rec[EV_DATA:EV_DATA + len(raw)] = raw
        elif k == "text":
            struct.pack_into("<I", rec, EV_DATA + 21, int(v, 0))
        elif k == "sound":
            struct.pack_into("<I", rec, EV_DATA + 1, int(v, 0))
        elif k in aliases:
            key, names = aliases[k]
            put(rec, EVENT_FIELDS, key, cond_ref(v, cond_index) if names == "cond" else lookup(names, v, k))
        elif k in EVENT_FIELDS:
            put(rec, EVENT_FIELDS, k, lookup(None, v, k))
            amount_given = amount_given or k == "amount"
        else:
            raise SpecError("event %s: unknown key '%s'" % (type_text, k))
    return bytes(rec)


def cond_ref(text, cond_index):
    if text in cond_index:
        return cond_index[text]
    try:
        v = int(text, 0)
    except ValueError:
        raise SpecError("unknown condition '%s'" % text)
    if not 0 <= v <= 255:
        raise SpecError("condition index %d out of range" % v)
    return v


def decode_event(rec, cond_names):
    """Spec text of an event record (after the word `event`); raw hex when it has no exact form."""
    t = rec[EV_TYPE]
    n = rec[EV_NCOND]
    parts = [type_name(EVENT_TYPES, t)]
    if n <= 12:
        refs = []
        for k in range(n):
            ci = rec[EV_CIDX + k]
            refs.append(("!" if rec[EV_CNEG + k] else "") + (cond_names[ci] if ci < len(cond_names) else str(ci)))
        if refs:
            parts += ["if"] + refs
    aliases = {key: (alias, names) for alias, (key, names) in EVENT_ALIASES.get(t, {}).items()}
    if rec[0] or rec[4]:
        parts.append("at=%d,%d" % (rec[0], rec[4]))
    for key in EVENT_ORDER:
        v = get(rec, EVENT_FIELDS, key)
        if key == "amount" and t in UNIT_LIST_EVENTS:
            continue
        if not v:
            continue
        alias, names = aliases.get(key, (key, None))
        if names == "cond":
            parts.append("%s=%s" % (alias, cond_names[v] if v < len(cond_names) else v))
        else:
            parts.append("%s=%s" % (alias, name_or_number(names, v) if v >= 0 else v))
    data = rec[EV_DATA:EV_DATA + 25]
    if t in UNIT_LIST_EVENTS:
        if rec[14]:
            parts.append("units=" + units_text(list(data[:min(rec[14], 25)])))
    elif t == 17:
        if struct.unpack_from("<I", data, 1)[0]:
            parts.append("sound=%d" % struct.unpack_from("<I", data, 1)[0])
        parts.append("text=%d" % struct.unpack_from("<I", data, 21)[0])
    elif any(data):
        parts.append("data=" + bytes(data).rstrip(b"\0").hex())
    for word, bit in FLAG_WORDS.items():
        if rec[EV_FLAGS] & bit:
            parts.append(word)
    text = " ".join(parts)
    try:
        cond_index = {nm: i for i, nm in enumerate(cond_names)}
        toks = text.split()
        refs, rest = split_if(toks[1:])
        if encode_event(toks[0], refs, rest, cond_index) == bytes(rec):
            return text
    except (SpecError, ValueError):
        pass
    return "raw=" + bytes(rec).hex()


def split_if(tokens):
    """[if a !b ...] rest -> (condition refs, rest)."""
    if not tokens or tokens[0].lower() != "if":
        return [], tokens
    i = 1
    while i < len(tokens) and "=" not in tokens[i] and tokens[i].lower() not in FLAG_WORDS:
        i += 1
    return tokens[1:i], tokens[i:]


def encode_condition(type_text, tokens):
    for k, v in split_kv(tokens, "condition"):
        if k == "raw":
            rec = bytes.fromhex(v)
            if len(rec) != COND_SIZE:
                raise SpecError("condition raw= needs %d bytes" % COND_SIZE)
            return rec
    t = type_number(COND_TYPES, type_text, "condition")
    rec = bytearray(COND_SIZE)
    rec[CD_TYPE] = t
    aliases = COND_ALIASES.get(t, {})
    for k, v in split_kv(tokens, "condition " + type_text):
        if k == "at":
            xs, _, ys = v.partition(",")
            put(rec, COND_FIELDS, "x", int(xs, 0))
            put(rec, COND_FIELDS, "y", int(ys, 0))
        elif k == "ratio":
            rec[20:24] = ai_fields.float_bytes(v)
        elif k == "pad":
            rec[18:20] = bytes.fromhex(v)
        elif k == "first" and t == 2:   # real tick of the first run (see the module text)
            put(rec, COND_FIELDS, "val1", int(v, 0) - 1)
        elif k == "every" and t == 2:
            put(rec, COND_FIELDS, "val2", int(v, 0) - 1)
        elif k in aliases:
            key, names = aliases[k]
            put(rec, COND_FIELDS, key, lookup(names, v, k))
        elif k in COND_FIELDS:
            put(rec, COND_FIELDS, k, int(v, 0))
        else:
            raise SpecError("condition %s: unknown key '%s'" % (type_text, k))
    return bytes(rec)


def decode_condition(rec):
    t = rec[CD_TYPE]
    parts = [type_name(COND_TYPES, t)]
    aliases = {key: (alias, names) for alias, (key, names) in COND_ALIASES.get(t, {}).items()}
    if rec[12] or rec[16]:
        parts.append("at=%d,%d" % (rec[12], rec[16]))
    for key in COND_ORDER:
        v = get(rec, COND_FIELDS, key)
        if not v:
            continue
        alias, names = aliases.get(key, (key, None))
        parts.append("%s=%s" % (alias, name_or_number(names, v) if v >= 0 else v))
    if any(rec[20:24]):
        parts.append("ratio=" + ai_fields.float_text(rec[20:24]) if t == 4 else "val4=%d" % get(rec, COND_FIELDS, "val4"))
    if any(rec[18:20]):
        parts.append("pad=" + bytes(rec[18:20]).hex())
    text = " ".join(parts)
    try:
        toks = text.split()
        if encode_condition(toks[0], toks[1:]) == bytes(rec):
            return text
    except (SpecError, ValueError):
        pass
    return "raw=" + bytes(rec).hex()


# ---- text spec -------------------------------------------------------------------------------

def name_field(text):
    raw = text.encode("latin-1")
    if len(raw) >= NAME_FIELD:
        raise SpecError("name too long: " + text)
    return raw + bytes(NAME_FIELD - len(raw))


def to_text(m, title=None):
    out = []
    if title:
        out.append("# " + title)
    out.append("format " + ("extended" if m.extended else "vanilla"))
    ts, ta = cstr(m.tileset), cstr(m.tileatr)
    out.append("tileset %s %s" % (ts or "-", ta or "-"))
    if m.tileset != name_field(ts):
        out.append("tilesetraw " + m.tileset.hex())
    if m.tileatr != name_field(ta):
        out.append("tileatrraw " + m.tileatr.hex())
    out.append("timer %d" % m.timer)
    out.append("")
    for s in range(8):
        out.append("side %d house=%s tech=%d credits=%d" % (s, name_or_number(HOUSES, m.house[s]), m.tech[s], m.credits[s]))
    out.append("")
    for s in range(8):
        out.append("diplomacy %d = %s" % (s, " ".join("AEN"[v] if v < 3 else str(v) for v in m.diplomacy[s])))
    if any(m.unknown40):
        out.append("unknown40 " + m.unknown40.hex())
    if any(m.messages):
        out.append("messages " + m.messages.rstrip(b"\0").hex())
    if m.counts8:
        out.append("counts8 %d %d" % m.counts8)
    for s in range(8):
        lines = ai_fields.describe(m.ai[s], s)
        if lines:
            out += ["", "ai %d" % s] + ["    " + l for l in lines] + ["end"]
    out.append("")
    names = ["c%d" % i for i in range(len(m.conditions))]
    for i, rec in enumerate(m.conditions):
        out.append("condition %s %s" % (names[i], decode_condition(rec)))
    out.append("")
    for i, rec in enumerate(m.events):
        out.append("event %s    # e%d" % (decode_event(rec, names), i))
    for (kind, i), rec in sorted(m.slots.items()):
        out.append("slot %s %d %s" % (kind, i, rec.hex()))
    if m.tail is not None:
        out.append("tail " + m.tail.hex())
    return "\n".join(out) + "\n"


def from_text(text):
    m = Mission()
    cond_index = {}
    pending_events = []  # (line number, tokens): encoded after every condition is known
    ai_side = None
    ai_block = None
    for ln, raw in enumerate(text.splitlines(), 1):
        line = raw.split("#", 1)[0].strip()
        if not line:
            continue
        tok = line.split()
        key = tok[0].lower()
        try:
            if ai_side is not None:
                if key == "end":
                    m.ai[ai_side] = bytes(ai_block)
                    ai_side = None
                elif key == "raw":
                    if len(tok) != 4 or tok[2] != "=":
                        raise SpecError("expected: raw 0xOFFSET = hexbytes")
                    off, data = int(tok[1], 0), bytes.fromhex(tok[3])
                    if off < 0 or off + len(data) > AI_SIZE:
                        raise SpecError("raw bytes outside the block")
                    ai_block[off:off + len(data)] = data
                else:
                    name, eq, value = line.partition("=")
                    if not eq:
                        raise SpecError("expected: Field = value")
                    name, value, index = name.strip(), value.strip(), 0
                    if name.endswith("]"):
                        name, _, idx = name[:-1].partition("[")
                        index = int(idx, 0)
                    if name not in ai_fields.FIELDS:
                        raise SpecError("unknown computer player field '%s'" % name)
                    ai_fields.set_field(ai_block, name, index, value)
                continue
            if key == "format":
                if tok[1] not in ("vanilla", "extended"):
                    raise SpecError("format is vanilla or extended")
                m.extended = tok[1] == "extended"
            elif key == "tileset":
                m.tileset = name_field("" if tok[1] == "-" else tok[1])
                m.tileatr = name_field("" if tok[2] == "-" else tok[2])
            elif key == "tilesetraw":
                m.tileset = bytes.fromhex(tok[1])
            elif key == "tileatrraw":
                m.tileatr = bytes.fromhex(tok[1])
            elif key == "timer":
                m.timer = int(tok[1], 0)
            elif key == "side":
                s = int(tok[1])
                for k, v in split_kv(tok[2:], "side"):
                    if k == "house":
                        m.house[s] = lookup(HOUSES, v, "house")
                    elif k == "tech":
                        m.tech[s] = int(v, 0)
                    elif k == "credits":
                        m.credits[s] = int(v, 0)
                    else:
                        raise SpecError("side: unknown key '%s'" % k)
            elif key == "diplomacy":
                s = int(tok[1])
                if tok[2] != "=" or len(tok) != 11:
                    raise SpecError("expected: diplomacy N = <8 values>")
                m.diplomacy[s] = ["AEN".index(v.upper()) if v.upper() in ("A", "E", "N") else int(v) for v in tok[3:]]
            elif key == "unknown40":
                m.unknown40 = bytes.fromhex(tok[1]).ljust(40, b"\0")
            elif key == "messages":
                m.messages = bytes.fromhex(tok[1]).ljust(MESSAGE_BYTES, b"\0")
            elif key == "counts8":
                m.counts8 = (int(tok[1]), int(tok[2]))
            elif key == "ai":
                ai_side = int(tok[1])
                ai_block = ai_fields.defaults(ai_side)
            elif key == "condition":
                name = tok[1]
                if name in cond_index or name.lower() in FLAG_WORDS or name.lower() == "if" or "=" in name:
                    raise SpecError("condition name '%s' is taken or not usable" % name)
                rec = bytes.fromhex(tok[2][4:]) if tok[2].startswith("raw=") else encode_condition(tok[2], tok[3:])
                if len(rec) != COND_SIZE:
                    raise SpecError("condition raw= needs %d bytes" % COND_SIZE)
                cond_index[name] = len(m.conditions)
                m.conditions.append(rec)
            elif key == "event":
                pending_events.append((ln, tok[1:]))
            elif key == "slot":
                m.slots[(tok[1], int(tok[2]))] = bytes.fromhex(tok[3])
            elif key == "tail":
                m.tail = bytes.fromhex(tok[1]) if len(tok) > 1 else b""
            else:
                raise SpecError("unknown statement '%s'" % tok[0])
        except (SpecError, ValueError, IndexError) as e:
            raise SpecError("line %d: %s\n    %s" % (ln, e, raw.strip()))
    if ai_side is not None:
        raise SpecError("ai %d: missing 'end'" % ai_side)
    for ln, tok in pending_events:
        try:
            if tok[0].startswith("raw="):
                rec = bytes.fromhex(tok[0][4:])
                if len(rec) != EVENT_SIZE:
                    raise SpecError("event raw= needs %d bytes" % EVENT_SIZE)
            else:
                refs, rest = split_if(tok[1:])
                rec = encode_event(tok[0], refs, rest, cond_index)
            m.events.append(rec)
        except (SpecError, ValueError, IndexError) as e:
            raise SpecError("line %d: %s\n    event %s" % (ln, e, " ".join(tok)))
    return m


# ---- commands --------------------------------------------------------------------------------

def compile_file(spec_path):
    with open(spec_path, encoding="utf-8") as f:
        return from_text(f.read()).to_bytes()


def spec_targets(dirs):
    for d in dirs:
        for name in sorted(os.listdir(d)):
            if name.lower().endswith(".mis.txt"):
                yield os.path.join(d, name), os.path.join(d, name[:-len(".mis.txt")] + ".MIS")


def cmd_build(dirs, check):
    bad = 0
    count = 0
    for spec, target in spec_targets(dirs):
        count += 1
        data = compile_file(spec)
        if check:
            old = open(target, "rb").read() if os.path.exists(target) else None
            if old != data:
                bad += 1
                print("STALE %s: run tools/mission/mis_tool.py build %s" % (target, os.path.dirname(target)))
            else:
                print("ok    %s (%d bytes)" % (target, len(data)))
        else:
            with open(target, "wb") as f:
                f.write(data)
            print("wrote %s (%d bytes)" % (target, len(data)))
    if count == 0:
        print("no *.mis.txt in %s" % ", ".join(dirs))
    return 1 if bad else 0


def cmd_roundtrip(paths):
    files = []
    for p in paths:
        if os.path.isdir(p):
            for root, _, names in os.walk(p):
                files += [os.path.join(root, n) for n in names if n.lower().endswith(".mis")]
        else:
            files.append(p)
    bad = 0
    raw_events = raw_conds = events = conds = 0
    for path in sorted(files):
        d = open(path, "rb").read()
        try:
            m = Mission.from_bytes(d)
            text = to_text(m)
            back = from_text(text).to_bytes()
        except SpecError as e:
            print("FAIL %s: %s" % (path, e))
            bad += 1
            continue
        events += len(m.events)
        conds += len(m.conditions)
        raw_events += text.count("\nevent raw=")
        raw_conds += sum(1 for l in text.splitlines() if l.startswith("condition ") and " raw=" in l)
        if back != d:
            at = next((i for i in range(min(len(back), len(d))) if back[i] != d[i]), min(len(back), len(d)))
            print("FAIL %s: differs at byte %d (%d -> %d bytes)" % (path, at, len(d), len(back)))
            bad += 1
    print("%d files, %d identical after decompile + compile; %d events (%d raw), %d conditions (%d raw)" % (
        len(files), len(files) - bad, events, raw_events, conds, raw_conds))
    return 1 if bad else 0


def main(argv):
    if len(argv) < 2:
        print(__doc__)
        return 2
    cmd, args = argv[1], argv[2:]
    try:
        if cmd == "compile" and len(args) == 2:
            data = compile_file(args[0])
            with open(args[1], "wb") as f:
                f.write(data)
            print("wrote %s (%d bytes)" % (args[1], len(data)))
            return 0
        if cmd == "decompile" and len(args) in (1, 2):
            m = Mission.from_bytes(open(args[0], "rb").read())
            text = to_text(m, "decompiled from %s (type names assume the stock Templates.bin)" % os.path.basename(args[0]))
            if len(args) == 2:
                with open(args[1], "w", encoding="utf-8") as f:
                    f.write(text)
            else:
                sys.stdout.write(text)
            return 0
        if cmd in ("build", "check") and args:
            return cmd_build(args, cmd == "check")
        if cmd == "roundtrip" and args:
            return cmd_roundtrip(args)
    except SpecError as e:
        print("error: %s" % e, file=sys.stderr)
        return 1
    print(__doc__)
    return 2


if __name__ == "__main__":
    sys.exit(main(sys.argv))
