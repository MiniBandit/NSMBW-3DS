"""The guard that keeps the game's files out of a quick update (tools/checkupdate.py)."""
import os
import struct
import sys

sys.path.insert(0, os.path.join(os.path.dirname(__file__), "..", "tools"))
from checkupdate import is_level, is_tune

for w, h, sw, sh in ((464, 49, 512, 512), (112, 33, 256, 128), (2048, 1024, 1024, 1024)):
    assert is_level(b"NLV6" + struct.pack("<8H", w, h, sw, sh, 15, 198, 300, 22) + bytes(4))
# the program's own copy of the mark, as it is and as the packer left it once
assert not is_level(bytes.fromhex("4e4c5636ffff0000bc7c180018001800707c1800847c1800"))
assert not is_level(bytes.fromhex("4e4c5636ff05ff0000bc05001800b9079001008411007 26f".replace(" ", "")))
assert is_tune(b"MUS1" + struct.pack("<5I", 32000, 14000, 0, 0, 8000))
assert not is_tune(b"MUS1" + bytes(20))
print("checkupdate ok")
