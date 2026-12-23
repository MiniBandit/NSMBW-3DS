"""The light maps of every kind of area and of every world's map (Env/Env_course.arc,
Env_world.arc): small pictures of a lit ball, laid over the models by where each face
looks. lv/lmap.bin: "LMAP", scenes, maps, size, then the pictures (RGB, top row first);
the scenes of the courses by theme, then worlds 1 to 9. A map a scene has not is black."""
import os
import struct
import numpy as np
from arealight import HEAD, MAP, light_map, scene_lights
from course import SCENES
from u8 import read_archive

# as source/brres.c numbers them
NAMES = ("01m 02m 01mo 02mo 03mo 04mo 01p 02p 01e 02e 03e 04e 05e 06e 01b 02b 03b 04b 01i 02i").split()
SIZE = 32


def ball():
    """The normal under each pixel; outside the ball, that of the nearest edge."""
    a = (np.arange(SIZE) + 0.5) * 2 / SIZE - 1
    x, y = np.meshgrid(a, -a)
    r = np.maximum(np.sqrt(x * x + y * y), 1)
    x, y = x / r, y / r
    return np.stack([x, y, np.sqrt(np.maximum(0, 1 - x * x - y * y))], -1).reshape(-1, 3)


DOWN = np.radians(28)            # the camera of the maps


def scene(files, name, down=0.0):
    out = np.zeros((len(NAMES), SIZE, SIZE, 3), np.uint8)
    if name + ".blight" not in files or name + ".blmap" not in files:
        return out
    lights, amb = scene_lights(files[name + ".blight"], down)
    maps, normals = files[name + ".blmap"], ball()
    for o in range(0x20, len(maps) - MAP + 1, MAP):
        nm = maps[o + 0x14:o + 0x34].split(b"\0")[0].decode("latin1")
        if nm[3:] in NAMES:
            px = light_map(maps, o, lights, amb, normals)
            out[NAMES.index(nm[3:])] = (px.reshape(SIZE, SIZE, 3) * 255 + 0.5).astype(np.uint8)
    return out


def files_of(path):
    arc, blob = read_archive(path)
    return {n: blob[a:a + size] for t, n, a, size in arc.nodes if t == "file"}


def write(env_dir, path):
    course = files_of(os.path.join(env_dir, "Env_course.arc"))
    world = files_of(os.path.join(env_dir, "Env_world.arc"))
    out = [scene(course, s + "Scene") for s in SCENES] + [scene(world, "W%d" % w, DOWN) for w in range(1, 10)]
    with open(path, "wb") as f:
        f.write(struct.pack("<4s3H", b"LMAP", len(out), len(NAMES), SIZE))
        for s in out:
            f.write(s.tobytes())


if __name__ == "__main__":
    write("extracted/files/Env", "build/romfs/lv/lmap.bin")
