"""The computer player's parameter block of a .MIS file (8 x 7608 bytes, one per side).

The game copies each block over its CAI object when a mission loads (Mission__LoadObjectives
0x44f8e0), so a block is a complete parameter set. A block written by this tool is

    the InitAI defaults  +  the named fields of the text spec  +  raw byte patches

`defaults()` mirrors World::aiDefaults in src/game/ai.cpp (our port of InitAI 0x41af50) - keep the
two in step; tests/formats_test.cpp compares a compiled default block with the engine's.
Field names and offsets: re/notes/ai.md section 2 (names as in D2kEditor's game_structs.ini [AI],
MIT, github.com/jkoncick/D2kEditor).
"""
import struct

AI_SIZE = 7608

# name -> (offset, type, count); type: 'b' u8, 'd' u32, 'i' i32, 'f' f32.
FIELDS = {
    "Enabled": (0x01, "b", 1),
    "EnablePractice": (0x03, "b", 1),
    "BuyUnits": (0x04, "b", 1),
    "UpgradeBuildings": (0x05, "b", 1),
    "DontSell": (0x07, "b", 1),
    "AutoBerserkMode": (0x19f5, "b", 1),  # community patch: 0 practice AIs only, 1 never, 2 every AI
    "BuildUnitChoiceRandomPercentage": (0x0a, "b", 1),
    "SquishRange": (0x14, "d", 1),
    "SquishInfantry": (0x1c, "b", 1),
    "GuardBase": (0x1d, "b", 1),
    "FreePercentage": (0xf0d, "b", 1),
    "FirstAttackBuildingDelay": (0xf10, "d", 1),
    "TimeBetweenBuildingAttacks": (0xf14, "d", 1),
    "FirstAttackUnitDelay": (0xf1c, "d", 1),      # not implemented by the original
    "TimeBetweenUnitAttacks": (0xf20, "d", 1),    # not implemented by the original
    "EmergencyBuildRate": (0xf28, "d", 1),
    "AttackUnitStrength": (0xf3c, "b", 1),        # not implemented by the original
    "AttackBuildingStrength": (0xf3d, "b", 1),
    "ProtectStrength": (0xf3e, "b", 1),
    "DefendStrength": (0xf3f, "b", 1),
    "ApproacherStrength": (0xf40, "b", 1),
    "MaxAttackUnitGroups": (0xf41, "b", 1),
    "MaxAttackBuildingGroups": (0xf42, "b", 1),
    "MaxProtectGroups": (0xf43, "b", 1),
    "MaxDefendGroups": (0xf44, "b", 1),
    "MaxGuardGroups": (0xf45, "b", 1),
    "NoDetourChance": (0xf47, "b", 1),
    "MinBaseStrength": (0xf48, "d", 1),
    "MaxBaseStrength": (0xf4c, "d", 1),
    "BaseDefenceRadius": (0xf50, "d", 1),
    "NeedHarvesters": (0xf54, "b", 1),
    "GuardBuildings": (0xf56, "b", 1),
    "GuardGroupSize": (0xf5c, "d", 1),
    "UnitDistanceWeight": (0xf60, "f", 1),
    "BuildingDistanceWeight": (0xf64, "f", 1),
    "AttackBuildingRandomPercentage": (0xf6c, "b", 1),
    "BuildUnitRandomPercentage": (0xf6d, "b", 1),
    "TimingRandomPercentage": (0xf6e, "b", 1),
    "GroupSizeRandomPercentage": (0xf6f, "b", 1),
    "SpeedWeight": (0xf70, "f", 19),              # per group task
    "HPWeight": (0xfbc, "f", 19),
    "FirePowerWeight": (0x1008, "f", 19),
    "CashStash": (0x1054, "d", 9),                # per job: 4 carryalls, 5 buildings, 6 units, 8 starport
    "Morale": (0x1078, "b", 19),
    "DefendBuildingPriority": (0x108c, "f", 100),  # per building type
    "AttackBuildingPriority": (0x121c, "f", 100),
    "BuildingRepairValue": (0x13ac, "f", 100),
    "TimeBeforeRebuilding": (0x153c, "d", 100),
    "BuildRatio": (0x16cc, "f", 100),             # per building group
    "MaxBuildings": (0x185c, "d", 100),
    "UnitBuildPriority": (0x19f8, "f", 60),       # per unit type
    "UnitRepairValue": (0x1ae8, "f", 60),
    "AttackUnitPriority": (0x1bd8, "f", 60),
    "ProtectUnit": (0x1cc8, "b", 60),
    "HarvestersPerRefinery": (0x1d04, "b", 1),
    "CarryallsPerRefinery": (0x1d05, "b", 1),
    "MaxRepairUnits": (0x1d08, "b", 1),
    "BuildingRepairTicks": (0x1d0c, "d", 1),
    "UnitRepairTicks": (0x1d10, "d", 1),
    "RepairUnits": (0x1d14, "b", 1),
    "RepairGuardingUnits": (0x1d15, "b", 1),
    "SpecialWeaponDelay": (0x1d18, "d", 1),
    "MoraleModifier": (0x1d1c, "b", 1),
    "MinMorale": (0x1d1e, "b", 1),
    "AirliftPercentage": (0x1d1f, "b", 1),
    "UnitBuildRate": (0x1d2c, "d", 1),            # ticks between units: smaller is faster
    "ProtectTicks": (0x1d34, "d", 1),
    "DefendTicks": (0x1d38, "d", 1),
    "AirliftAndAttack": (0x1d44, "b", 1),
    "RebuildBuildings": (0x1d45, "b", 1),
}

_SIZE = {"b": 1, "d": 4, "i": 4, "f": 4}
_FMT = {"b": "<B", "d": "<I", "i": "<i", "f": "<f"}


def defaults(side):
    """InitAI for one side (World::aiDefaults)."""
    a = bytearray(AI_SIZE)

    def b(o, v):
        a[o] = v & 0xff

    def d(o, v):
        struct.pack_into("<I", a, o, v & 0xffffffff)

    def f(o, v):
        struct.pack_into("<f", a, o, v)

    b(0, side)
    b(1, 0)
    for i in range(19):
        f(0xf70 + i * 4, 1.0)
        f(0xfbc + i * 4, 1.0)
        f(0x1008 + i * 4, 1.0)
    b(0x1d22, 0xff)
    b(0x1d23, 0xff)
    for i in range(100):
        f(0x108c + i * 4, 1.0)
        f(0x121c + i * 4, 1.0)
        f(0x13ac + i * 4, 0.66)
        d(0x153c + i * 4, 850)
        f(0x16cc + i * 4, 1.0)
        d(0x185c + i * 4, 1)
    for i in range(60):
        f(0x19f8 + i * 4, 1.0)
        f(0x1ae8 + i * 4, 0.5)
        f(0x1bd8 + i * 4, 0.0)
        b(0x1cc8 + i, 0)
    for i in range(9):
        d(0x1054 + i * 4, 0x708)
    d(0x1d2c, 1000)
    d(0x1d28, 0)
    b(0x1d1f, 0x19)
    d(0xf10, 6000)
    d(0xf14, 5000)
    d(0xf1c, 6000)
    d(0xf20, 5000)
    d(0x1d0c, 8)
    d(0x1d10, 32)
    d(0x10, 0)
    d(0x1d34, 4)
    d(0x1d38, 25)
    d(0xf50, 64)
    f(0xf60, 1.0)
    f(0xf64, 1.0)
    b(0x1d45, 0)
    b(0x1d44, 0)
    b(0x1d14, 0)
    b(0x1d15, 0)
    b(0x1d08, 5)
    for i in range(19):
        b(0x1078 + i, 100)
    for i in range(0xf3c, 0xf41):
        b(i, 0xf)
    for i in range(0xf41, 0xf46):
        b(i, 2)
    d(0x1d18, 0)
    b(0x1d1c, 0)
    b(0x1d1e, 0x19)
    b(0xf56, 0)
    b(0xf54, 0)
    b(0xf55, 0)
    b(0x1d04, 2)
    b(0x1d05, 1)
    b(0xf6c, 0x32)
    b(0xf6d, 0x32)
    b(0xf6e, 0x19)
    b(0xf46, 10)
    b(0xf47, 10)
    b(0xf6f, 0x14)
    b(0x1d51, 0)
    b(0x1d49, 0)
    b(2, 0xff)
    d(0x18, 1)
    b(0x1e, 0)
    b(3, 0)
    b(4, 0)
    b(5, 1)
    b(0x1f, 0)
    b(0x1d, 1)
    d(0x28, 0xffffffff)
    d(0x24, 0xffffffff)
    b(0x1c, 0)
    d(0x14, 9)
    d(0xf5c, 1000)
    d(0xc, 0)
    b(6, 0)
    b(10, 0x14)
    b(0xb, 0)
    b(7, 0)
    b(0xf0d, 0)
    b(0x19ec, 1)
    b(0x1d07, 0xff)
    b(0x1d3d, 0xff)
    d(0xf28, 1)
    b(0x1d1d, 0)
    return a


def float_text(raw4):
    """Shortest decimal text that packs back to exactly these 4 bytes; else a hex bit pattern."""
    v = struct.unpack("<f", raw4)[0]
    if v == v and v not in (float("inf"), float("-inf")):
        for digits in range(1, 10):
            s = "%.*g" % (digits, v)
            if struct.pack("<f", float(s)) != bytes(raw4):
                continue
            if "e" in s:  # plain decimals where they are exact too ("100", not "1e+02")
                plain = ("%.10f" % float(s)).rstrip("0").rstrip(".")
                if struct.pack("<f", float(plain)) == bytes(raw4):
                    return plain
            return s
    return "bits:0x%08x" % struct.unpack("<I", raw4)[0]


def float_bytes(text):
    if text.startswith("bits:"):
        return struct.pack("<I", int(text[5:], 0))
    return struct.pack("<f", float(text))


def field_at(name, index):
    off, typ, count = FIELDS[name]
    if index < 0 or index >= count:
        raise ValueError("%s[%d]: index out of range (0..%d)" % (name, index, count - 1))
    return off + index * _SIZE[typ], typ


def set_field(block, name, index, text):
    off, typ = field_at(name, index)
    if typ == "f":
        block[off:off + 4] = float_bytes(text)
    else:
        v = int(text, 0)
        if typ == "b" and not 0 <= v <= 255:
            raise ValueError("%s = %s: a byte value is 0..255" % (name, text))
        struct.pack_into(_FMT[typ], block, off, v & 0xffffffff if typ == "d" else v)


def describe(block, side):
    """Spec lines for a block: the named fields and raw runs that differ from the defaults."""
    base = defaults(side)
    lines = []
    covered = bytearray(AI_SIZE)
    for name, (off, typ, count) in FIELDS.items():
        size = _SIZE[typ]
        for i in range(count):
            o = off + i * size
            for k in range(size):
                covered[o + k] = 1
            if block[o:o + size] == base[o:o + size]:
                continue
            label = name if count == 1 else "%s[%d]" % (name, i)
            if typ == "f":
                lines.append("%s = %s" % (label, float_text(block[o:o + 4])))
            else:
                lines.append("%s = %d" % (label, struct.unpack_from(_FMT[typ], block, o)[0]))
    o = 0
    while o < AI_SIZE:
        if covered[o] or block[o] == base[o]:
            o += 1
            continue
        e = o
        while e < AI_SIZE and e - o < 32 and not covered[e] and block[e] != base[e]:
            e += 1
        lines.append("raw 0x%04x = %s" % (o, bytes(block[o:e]).hex()))
        o = e
    return lines
