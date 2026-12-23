"""Zone backgrounds and scroll rates on a hand-built course file; SD copy."""
import os
import struct
import subprocess
import sys
import tempfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(ROOT, "tools"))
from course import layer_fog, shown_model, zone_backgrounds  # noqa: E402


def bg(eid, xi, yi, *models, y=0, x=0, zoom=0):
    return struct.pack(">xBhhhhHHHxxHxxxx", eid, xi, yi, y, x, *models, zoom)


def zone(a, b):
    z = bytearray(24)
    z[18], z[19] = a, b
    return bytes(z)


def course(blocks):
    head, body = b"", b""
    for i in range(14):
        data = blocks.get(i, b"")
        head += struct.pack(">II", 14 * 8 + len(body), len(data))
        body += data
    return head + body


d = course({4: bg(0, 4, 2, 1, 1, 1) + bg(3, 12, 0, 0xA, 7, 7, y=32, x=-8, zoom=1),
            5: bg(0, 1, 99, 2, 2, 2),
            9: zone(0, 0) + zone(3, 5)})
assert zone_backgrounds(d) == [(((1, 1, 1), 0.5, 0.25, 0, 0, 1.0), ((2, 2, 2), 0.125, 0.0, 0, 0, 1.0)),
                               (((0xA, 7, 7), 2.0, 0.0, -8, 32, 0.75), ((0xFFFF,) * 3, 0.0, 0.0, 0, 0, 1.0))]
assert shown_model((0xA, 7, 7)) == 7 and shown_model((0xA, 0xA, 0xA)) == 0xFFFF
assert zone_backgrounds(course({})) == []

with tempfile.TemporaryDirectory() as t:
    src, sd = os.path.join(t, "files"), os.path.join(t, "sd")
    os.makedirs(sd)
    cmd = [sys.executable, os.path.join(ROOT, "tools", "sdcard.py"), "--sd", sd, "--src", src]
    assert subprocess.run(cmd, capture_output=True).returncode != 0   # nothing extracted
    for n in ("Object", "Layout", "US/Layout", "WorldMap", "MovieDemo"):
        os.makedirs(os.path.join(src, n))
        open(os.path.join(src, n, "x.arc"), "wb").write(b"abc")
    assert "Object: 1 copied" in subprocess.run(cmd, capture_output=True, text=True, check=True).stdout
    assert "Object: 0 copied, 1 already" in subprocess.run(cmd, capture_output=True, text=True, check=True).stdout
    assert os.path.exists(os.path.join(sd, "nsmbw/files/US/Layout/x.arc"))
# haze: z where it starts and is complete, per layer; none for a scene without
assert layer_fog({0: (16700.0, 20000.0, (220, 255, 255))}, 0, 0) == (300, -3000, (220, 255, 255))
assert layer_fog({0: (16700.0, 20000.0, (220, 255, 255))}, 0, 1) == (1300, -2000, (220, 255, 255))
assert layer_fog({}, 5, 1) == (0, 0, (0, 0, 0))
print("course ok")
