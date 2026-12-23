"""How each kind of area lights its actors (Env/Env_course.arc): a cave makes coins,
enemies and Mario bluish, lava makes them orange. The game paints small light maps from
these lights; we keep one colour per area and kind of actor, against the open air's."""
import struct
import numpy as np
from u8 import read_archive
from course import SCENES

KINDS = ("mo", "p", "e", "b", "i")        # objects, players, enemies, bosses, items
ALBEDO = {"mo": (0.89, 0.82, 0.28)}       # what the light falls on: gold, else a middle grey
SHINE = 0.5                               # how much of the highlights the materials add
HEAD, LIGHT, AMB, MAP = 0x28, 0x50, 8, 0x448


def ramp(kind, d):
    """The game's 14 brightness curves (0x802cb930) for the cosine d; 64 steps wide."""
    lo, hi = {1: (1, 63), 2: (17, 63), 7: (5, 35), 8: (11, 41), 9: (14, 44)}.get(kind, (33, 63))
    t = np.clip(((0.5 + 0.484375 * d) * 64 - lo) / (hi - lo), 0, 1)
    curve = {3: 1, 4: 2, 5: 3, 6: 4, 8: 5, 9: 5}.get(kind, 0)
    return 1 - (t - 1) ** 2 if curve == 5 else t ** (1 << curve)


def scene_lights(blob, down=0.0):
    """down: how far (radians) the camera looks down. What a light's direction is measured
    in (0x802c9c40): 0 the world, 1 the camera's heading, 2 the camera, 3 always from the
    camera, 4 always from straight behind (a glow around the edge)."""
    n, amb = struct.unpack_from(">HH", blob, 0x10)
    lights = []
    for i in range(n):
        o = HEAD + i * LIGHT
        flags = struct.unpack_from(">H", blob, o + 0x16)[0]
        pos = np.array(struct.unpack_from(">3f", blob, o + 0x18)) - struct.unpack_from(">3f", blob, o + 0x24)
        space = blob[o + 0x12]
        if space == 0:
            c, s = np.cos(down), np.sin(down)
            pos = np.array([pos[0], pos[1] * c - pos[2] * s, pos[1] * s + pos[2] * c])
        elif space >= 3:
            pos = np.array([0, 0, 1.0 if space == 3 else -1.0])
        power = struct.unpack_from(">f", blob, o + 0x30)[0]
        rgb = np.array(list(blob[o + 0x34:o + 0x37])) / 255 * power
        lights.append((bool(flags & 1) and bool(flags & 0x20), pos / max(np.linalg.norm(pos), 1e-6), rgb))
    o = HEAD + n * LIGHT
    return lights, [np.array(list(blob[o + AMB * i:o + AMB * i + 3])) / 255 for i in range(amb)]


def light_map(blob, at, lights, amb, normals):
    """What a light map of the file holds for these normals."""
    count = struct.unpack_from(">H", blob, at + 0x10)[0]
    out = np.zeros((len(normals), 3))
    if blob[at + 0x12] & 1:
        out += amb[blob[at + 0x13]] * struct.unpack_from(">f", blob, at + 0x3C)[0]
    for i in range(min(count, len(lights))):
        size, kind, on = struct.unpack_from(">fBB", blob, at + 0x48 + 8 * i)
        if on & 1 and lights[i][0]:
            out += ramp(kind, normals @ lights[i][1])[:, None] * lights[i][2] * size
    return np.clip(out, 0, 1)


def facing_normals():
    """Normals of a ball as seen from the front, evenly over its picture."""
    a = (np.arange(24) + 0.5) / 12 - 1
    x, y = np.meshgrid(a, a)
    in_it = x * x + y * y < 1
    x, y = x[in_it], y[in_it]
    return np.stack([x, y, np.sqrt(1 - x * x - y * y)], 1)


def area_colours(env_arc):
    """[theme][kind] = (r, g, b), 1 as in the open air."""
    arc, blob = read_archive(env_arc)
    files = {n: blob[a:a + size] for t, n, a, size in arc.nodes if t == "file"}
    normals = facing_normals()

    def look(scene):
        lights, amb = scene_lights(files[scene + "Scene.blight"])
        maps = files[scene + "Scene.blmap"]
        at = {maps[o + 0x14:o + 0x34].split(b"\0")[0].decode(): o for o in range(0x20, len(maps) - MAP + 1, MAP)}
        out = []
        for k in KINDS:
            base = light_map(maps, at["lm_01" + k], lights, amb, normals)
            shine = light_map(maps, at["lm_02" + k], lights, amb, normals)
            skin = np.array(ALBEDO.get(k, (0.6, 0.6, 0.6)))
            out.append(np.clip(base * skin + shine * SHINE, 0, 1).mean(0))
        return np.array(out)

    air = look("Main")
    return [np.clip(look(s) / air, 0, 2) if s + "Scene.blight" in files else np.ones((len(KINDS), 3)) for s in SCENES]


def write(env_arc, path):
    data = np.array(area_colours(env_arc), "<f4")
    with open(path, "wb") as f:
        f.write(struct.pack("<HH", *data.shape[:2]) + data.tobytes())


if __name__ == "__main__":
    for s, c in zip(SCENES, area_colours("extracted/files/Env/Env_course.arc")):
        print("%-14s" % s, *("%s %s " % (k, " ".join("%.2f" % v for v in c[i])) for i, k in enumerate(KINDS)))
