#!/usr/bin/env python3
"""Embed a picasso .shbin as a C array: shbin2h.py in.shbin out.h symbol"""
import sys
from pathlib import Path

data = Path(sys.argv[1]).read_bytes()
sym = sys.argv[3]
body = ",".join(str(b) for b in data)
Path(sys.argv[2]).write_text(
    f"static const unsigned char {sym}[] __attribute__((aligned(4))) = {{{body}}};\n"
    f"static const unsigned {sym}_size = sizeof({sym});\n")
