"""Character poses for the detailed infantry. Units are model pixels.

A wrist pivots at the end of the sleeve. The glove mesh is in this frame, with
Y towards the knuckles and Z towards the palm. Paired animation uses two fixed
contacts on a carried prop so changing camera direction never swaps the hands.
The other characters retain their independent arm gestures.
"""

import math

import numpy as np

import infantry_kit as K

PAIRED = ("LIGHT_INF", "FREMEN", "SARDAUKAR", "TROOPER", "THUMPER")
SIDES = ((".L", -1), (".R", 1))


def wrist_bind(s):
    """The wrist's local transform at bind, shared with the hanging cases."""
    return K.translate((0, FieldRig.cuff, 0)) @ K.rot_y(-s * 90)


def grasp(key, s):
    if key not in PAIRED:
        if key == "ENGINEER":
            return "closed"
        if key == "GRENADIER" and s > 0:
            return "round"
        return "resting" if s > 0 else "loose"
    if s < 0 and key not in ("TROOPER", "THUMPER", "LIGHT_INF"):
        return "cup"
    return "closed"


def contact(key, s):
    # Centre of the negative space inside the curved glove in wrist coordinates.
    y, z = (.88, .75) if grasp(key, s) == "cup" else (.89, .53)
    return np.array([0., y, z])


def socket(key, s):
    if key == "THUMPER":
        basis = K.rot_y(5 if s > 0 else 21) @ K.rot_z(-s*90) @ K.rot_x(90)
        centre = (0, -2.57 if s > 0 else -.12, -.77)
    elif key == "LIGHT_INF" and s < 0:
        from infantry_props import CROSS_GRIP, GRIP_ANGLE
        basis = K.rot_z(-GRIP_ANGLE) @ K.rot_y(180) @ K.rot_x(-10)
        centre = CROSS_GRIP
    elif grasp(key, s) == "cup":
        basis = K.rot_z(-90) @ K.rot_x(10 if key == "SARDAUKAR" else 22)
        centre = (0, 3.14, .258)
    else:
        spin, tilt = (-30, 30) if key == "TROOPER" else (-40, 45)
        if s < 0:
            spin, tilt = -59, -21
        basis = K.rot_z(spin) @ K.rot_y(-s * 90) @ K.rot_z(-tilt)
        z = -.51 if key == "TROOPER" else -.801
        centre = (0, -.05 if s > 0 else 2.9, z)
        if key == "LIGHT_INF":
            basis = K.rot_z(-27) @ K.rot_y(-90) @ K.rot_z(-6)
            centre = (0, -.23, -.72)
    return K.translate(centre) @ basis @ K.translate(-contact(key, s))


def sling(m, bind=False):
    """Cable between the underbody and belt. Match InfantryRig::feed after IK."""
    from infantry_props import FEED_IN, FEED_OUT, LINK_STEP, LINKS
    prop = m["rifle"]
    if np.linalg.norm(prop[:3, 0]) < .02:
        for name in LINKS:
            m[name] = prop
        return
    a = (prop @ [*FEED_IN, 1])[:3]
    b = (m["chest"] @ [*FEED_OUT, 1])[:3]
    low = np.clip((9.6 - min(a[2], b[2])) / 6.7, 0., 1.)
    bow = np.array([2.17 + low * (3.62 - 1.49 * low), .84 - .33 * low, -3.88 + 3.24 * low])
    if prop[2, 3] < 1.2:
        # The prop in a fall lands on its side. Leave the loose end curled
        # on the sand instead of stretching it after the moving body.
        fwd = K.unit(prop[:3, 1] * [1, 1, 0])
        side = -K.unit(prop[:3, 2] * [1, 1, 0])
        b = a - fwd * 7.23 + side * 2.71
        b[2] = .49
        bow = side * 3.65
    elif np.linalg.norm(b-a) > 10.45:
        b = a + K.unit(b-a)*10.45
    # Space the links by distance along the curve. Crouching lays the
    # loop out beside the soldier, away from the floor and the elbows.
    t = np.linspace(0, 1, 33)[:, None]
    curve = a + t * (b-a) + (4*t*(1-t)) * bow
    curve[:, 2] = np.maximum(.49, curve[:, 2])
    dist = np.r_[0, np.cumsum(np.linalg.norm(np.diff(curve, axis=0), axis=1))]
    steps = np.linspace(0, dist[-1], len(LINKS))
    p = np.column_stack([np.interp(steps, dist, xyz) for xyz in curve.T])
    normal = np.cross(b-a, bow)
    for i, name in enumerate(LINKS):
        # The unrotated bind keeps +Y along the link irrespective of stance.
        if bind:
            m[name] = K.translate(p[i])
        else:
            j = min(i, len(p)-2)
            v = p[j+1] - p[j]
            m[name] = K.frame(p[i], v, normal)
            m[name][:3, 1] = v / LINK_STEP


class FieldRig:
    cuff = 2.60

    def __init__(self, base, key):
        self.base = base
        self.key = key
        self.paired = key in PAIRED
        self.bones = list(base.bones)
        self.parent = dict(base.parent)
        if key == "LIGHT_INF":
            self.bones.append("rotor")
            self.parent["rotor"] = "rifle"
            from infantry_props import LINKS
            self.bones.extend(LINKS)
            self.parent.update(dict.fromkeys(LINKS, "root"))
        self.sockets = {}
        for suffix, s in SIDES:
            self.bones.append("wrist" + suffix)
            self.parent["wrist" + suffix] = "forearm" + suffix
            if self.paired:
                self.sockets[s] = socket(key, s)

    def hands(self, m, bind=False):
        if self.key == "LIGHT_INF":
            m["rotor"] = m["rifle"]
            sling(m, bind)
        for suffix, side in SIDES:
            m["wrist" + suffix] = m["forearm" + suffix] @ wrist_bind(side)
        return m

    def rest(self):
        return self.hands(self.base.rest(), bind=True)

    def free(self, pose, clip, n, low):
        # The cases hang outside the legs. Hands at rest follow the seam of
        # the trousers, with a much smaller bend at the elbow than in a reach.
        tools = self.key == "ENGINEER"
        throwing = self.key == "GRENADIER" and clip == "fire"
        if throwing:
            yaw = (0, -19, 13, 19, 0)[n]
            pose["chest"]["rot"] = [yaw, (5, -5, 6, 14, 5)[n], (0, -7, -4, 1, 0)[n]]
            pose["head"]["rot"] = [-yaw*.9, -5, 0]
        m = self.base.solve(pose)
        chest = m["chest"]
        for suffix, s in SIDES:
            sh = m["upper_arm" + suffix][:3, 3]
            if low:
                # The elbows and palms come forward to either side of the
                # head. The case follows the forearm instead of obscuring it.
                target = sh + (s*(2.08 if tools else .68), 4.65, -1.02)
                pole = np.array([s*.94, 0, -.92])
            else:
                rise = 0. if tools else .10 - .085*s
                reach = .58 if tools else .99 - .59*s
                span = 2.34 if tools else 1.39 - .078*s
                if tools and clip in ("stand", "fire"):
                    # Stagger the cases with the shoulders. Once the shoulders are
                    # .9 px apart in depth the two handles already clear each other.
                    lead = s * (m["upper_arm.R"][1, 3] - m["upper_arm.L"][1, 3])
                    stagger = 4 * lead * max(0, .9 - abs(lead))
                    reach += stagger
                    rise += .24 * max(0, stagger)
                if self.key == "GRENADIER" and s > 0:
                    span, reach = 2.12, .68
                if clip == "walk":
                    phase = math.cos(n*math.pi/3) * s
                    reach += 1.63*phase
                    rise = .44 * phase**2
                if clip == "kneel":
                    reach, rise = 2.73, 1.63
                if clip == "fidget0" and not tools and s > 0:
                    reach = 1.45 + 1.76*math.sin(math.pi*n/7)
                    rise = 5.37*math.sin(math.pi*n/7)**2
                offset = (s*span, reach, (-5.44 if tools else -5.53) + rise)
                if throwing:
                    offset = ((2.54, 2.17, -2.28), (2.7, .42, 1.22), (1.09, 3.98, 1.64),
                              (.58, 3.77, -1.95), (2.54, 2.17, -2.28))[n] if s > 0 else (-1.33, 2.18, -3.76)
                target = sh + chest[:3, :3] @ offset
                pole = chest[:3, :3] @ (s*.52, -.83, -.74)
            elbow, end, outward = K.ik2_ground(sh, target, self.base.B["upper_arm"], self.cuff, pole, .82)
            roll = chest[:3, 1] if throwing and s > 0 else outward
            m["upper_arm" + suffix] = K.frame(sh, elbow-sh, roll)
            # Keep the thumb on the same side as the hand passes through
            # horizontal. A forward guide flips the sleeve here.
            guide = (0, 0, 1) if low else np.cross(chest[:3, 0], end-elbow)
            m["forearm" + suffix] = K.frame(elbow, end-elbow, guide)
        self.hands(m)
        if tools and not low:
            for suffix, side in SIDES:
                end = m["wrist" + suffix][:3, 3]
                m["wrist" + suffix] = K.frame(end, (.083*side, .046, -1), (-side, 0, 0))
        if self.key == "SABOTEUR" and not low:
            for suffix, side in SIDES:
                wrist = m["wrist" + suffix]
                m["wrist" + suffix] = wrist @ K.rot_y(-side*(18 + side*6)) @ K.rot_x(-6 + side*3)
        return m

    def effect_tip(self, parts):
        """Centre of the forward rim for flat frames, just as InfantryRig measures it in 3D."""
        if not self.paired or self.key == "THUMPER":
            return None
        points = np.concatenate([K.part_mesh(p)[0] for p in parts if p["bone"] == "rifle" and not p.get("fx")])
        end = points[:, 1].max()
        rim = points[points[:, 1] >= end - .16]
        centre = .5 * (rim.min(axis=0) + rim.max(axis=0))
        return np.array([centre[0], end, centre[2], 1.])

    def frame(self, spec, first=None):
        clip = spec["anim"].split(".")[0]
        if clip.startswith("death"):
            fall = self.base.solve(spec["pose"])
            prop = fall["rifle"]
            if self.key == "LIGHT_INF" and np.linalg.norm(prop[:3, 0]) > .02:
                prop[2, 3] = max(1.06, prop[2, 3])
            return self.hands(fall)
        n = spec["index"]
        active = clip in ("fire", "pronefire")
        pose = K.merge({}, spec["pose"])
        if active and first:
            # Keep the stance planted over the whole cycle and match the
            # last body pose to the first. Light cues have their own timing.
            if n == 4:
                pose = K.merge(first["pose"], {"flash": pose["flash"], "fx": pose["fx"]})
            for suffix, _ in SIDES:
                pose["foot" + suffix] = first["pose"]["foot" + suffix]
        low = clip in ("prone", "crawl", "pronefire")
        if not self.paired:
            return self.free(pose, clip, n, low)
        scout = self.key == "THUMPER"
        heavy = self.key == "TROOPER"
        # A small gather, sharp give and slower recovery over the five
        # authored keys. Leave both hands on their prop and both feet planted.
        accent = (0., -.08, 1., .29, 0.)[n] if active else 0
        if heavy and active:
            # One cue on entry, a quick give, then settle before the loop.
            # The first key coincides with the game's effect event.
            pose["flash"] = (.98, .36, 0., 0., 0.)[n]
            accent = (0., 1., .42, .08, 0.)[n]
        if scout and active:
            accent = (0., .74, -.14, .94, 0.)[n]
        if clip == "fire" and not scout:
            b = self.base.B
            pose["pelvis"] = dict(pos=[0., -.12, b["hip_z"] - .69], rot=[0., 6., 0.])
            for suffix, side in SIDES:
                pose["foot" + suffix] = dict(pos=[side * b["stance"], -1.87 * side, b["ankle_z"]],
                                              rot=[-9 if side < 0 else 21, 0., 0.])
            twist = 21 if heavy else 43
            kick = accent * (1 if heavy else .74)
            pose["chest"]["rot"] = [twist + 2.4 * kick, 4 - 6.8 * kick, -4]
            pose["head"]["rot"] = [-twist + 1, -8 + 4 * kick, -5 if heavy else 5]
        elif clip == "pronefire" and not scout:
            pose["chest"]["rot"] = [0., -25.5 - 4.7 * accent, 0.]
            pose["head"]["rot"] = [0., -54 + 1.8 * accent, -5 if heavy else 0.]
        if clip == "fire" and scout:
            pose["pelvis"]["pos"][2] -= 1.61 + .31 * accent
        m = self.base.solve(pose)
        chest = m["chest"]
        if low:
            mid = (m["upper_arm.L"][:3, 3] + m["upper_arm.R"][:3, 3]) / 2
            # The actors reach from alternating elbows in the crawl.
            draw = (-.29, .16, -.26)[n] if clip == "crawl" else 0
            if scout:
                offset, rot = (.27, 4.32, .03), (-81, 4, 53)
            elif heavy:
                offset, rot = (2.96, 1.48, 1.27), (-7, 1 - 4 * accent, -2)
            else:
                offset, rot = (1.06, 4.12, .09), (-59, -1, 4)
            if self.key == "LIGHT_INF":
                offset, rot = (2.9, 3.19, -.08), (-10, -12.0 if active else -6.5, -51)
                draw *= .45
            if self.key == "SARDAUKAR":
                draw += .22
            off = np.array(offset) + [0, draw - (.11 if scout else .31) * accent, .13 * accent]
            at = K.translate(mid + off) @ K.euler(rot)
        elif clip == "fire" and scout:
            # The scout plants the beacon and follows it down on the pulse.
            at = K.translate((-.15, 5.63, 5.32 - .3 * accent)) @ K.euler((0, 90, -14))
        else:
            if heavy:
                # The long silhouette rests above the shoulder pad. The actor
                # straightens and the head tips clear through the strong key.
                pos = (2.72 if active else 2.92, 1.96 - .46 * accent, 5.29 + .09 * accent)
                rot = (-22 if active else -14, -10 + 3 * accent if active else -14, -3)
            elif self.key == "LIGHT_INF":
                pos = (-.12, 4.77 - .55 * accent, 2.03 + .13 * accent) if active else (1.06, 3.70, 1.69)
                rot = (-45, -8.5 - 2*accent, 2) if active else (-60, 9, 5)
            elif active:
                pos = (1.22, 3.93 - .36 * accent, 3.59 + .14 * accent)
                rot = (-51, -7 - 2 * accent, 6)
            elif scout:
                pos, rot = (.58, 4.36, 1.87), (-75, 19, 51)
            else:
                pos, rot = (1.04, 3.47, 2.87), (-63, 12, 12)
            if self.key == "SARDAUKAR":
                pos = (pos[0] + .12, pos[1] + .21, pos[2])
            if clip == "kneel" and not heavy and not scout:
                pos = (pos[0], pos[1], pos[2] + .36)
                if self.key == "LIGHT_INF":
                    pos = (pos[0]+.43, pos[1]+.14, pos[2]+.16)
            at = chest @ K.translate(pos) @ K.euler(rot)
        m["flash"] = at @ np.linalg.inv(m["rifle"]) @ m["flash"]
        if self.key == "LIGHT_INF":
            from infantry_props import ROTARY_TIP
            # One full turn in a firing loop, also on the prone strip.
            pivot = np.array(ROTARY_TIP)
            m["rotor"] = at @ K.translate(pivot) @ K.rot_y(90*n if active else 0) @ K.translate(-pivot)
            m["flash"][:3, 3] = (at @ np.append(pivot, 1))[:3]
        m["rifle"] = at
        for suffix, s in SIDES:
            wrist = at @ self.sockets[s]
            shoulder = m["upper_arm" + suffix][:3, 3]
            if low:
                pole = np.array([s * .97, -.3, -1.6])
            else:
                pole = chest[:3, :3] @ np.array([s * .77, -.28, -1.1])
            pole = pole * (.79 if low else .72) - wrist[:3, 1]
            if self.key == "LIGHT_INF":
                if low:
                    pole = np.array([-1., -.65, -2.35]) if s < 0 else np.array([1., -.28, -1.19])
                elif s < 0:
                    pole = chest[:3, :3] @ [-1., .13, -.63]
            if scout and clip == "fire":
                pole = np.array([.92 * s, -.48, -1.])
            elbow, end, outward = K.ik2_ground(shoulder, wrist[:3, 3], self.base.B["upper_arm"],
                                               self.cuff, pole, .82)
            m["upper_arm" + suffix] = K.frame(shoulder, elbow - shoulder, outward)
            m["forearm" + suffix] = K.frame(elbow, end - elbow, outward)
            m["wrist" + suffix] = wrist
        if self.key == "LIGHT_INF":
            if low:
                # The upper hand reaches across the weapon. Square the bore
                # with the facing by turning the shoulders about the waist.
                at = chest[:3, 3]
                aim = K.translate(at) @ K.rot_z(-10) @ K.translate(-at)
                for name in ("chest", "head", "rifle", "rotor", "flash", "upper_arm.L", "upper_arm.R",
                             "forearm.L", "forearm.R", "wrist.L", "wrist.R"):
                    m[name] = aim @ m[name]
                m["head"] = m["head"] @ K.rot_y(5.)
            sling(m)
        return m
