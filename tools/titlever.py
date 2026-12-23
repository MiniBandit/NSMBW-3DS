#!/usr/bin/env python3
"""The version number the 3DS sees.

  titlever.py full|update               makerom's options for this VERSION
  titlever.py full|update <file.cia>    fails unless the CIA carries that number

The HOME Menu keeps an icon for each title and version, and only reads it again when the
version differs. makerom loses the middle one of its three numbers, so 0.2.0 and 0.3.0 both
came out as 0 and the old icon stayed. Here a release goes into the first (6 bits) and the
last (4 bits), and a full build and a quick update, which has a plain icon, never share one.
"""
import os
import struct
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))


def numbers(version, kind):
    major, minor, patch = (int(x) for x in version.strip().split("."))
    first, last = major * 20 + minor, patch * 2 + (kind == "full")
    if minor > 19 or first > 63 or last > 15:
        raise ValueError(f"{version} doesn't fit: at most 3.3, 19 for the second number and 7 for the third")
    return first, last


def of_cia(path):
    """The title version in a CIA's ticket and in its title metadata."""
    def pad(n):
        return (n + 63) & ~63
    with open(path, "rb") as f:
        head, _, _, certs, ticket, tmd = struct.unpack("<IHHIII", f.read(20))
        at = pad(head) + pad(certs)
        f.seek(at + 0x1E6)
        a = struct.unpack(">H", f.read(2))[0]
        f.seek(at + pad(ticket) + 0x1DC)
        return a, struct.unpack(">H", f.read(2))[0]


def main():
    with open(os.path.join(ROOT, "VERSION")) as f:
        first, last = numbers(f.read(), sys.argv[1])
    if len(sys.argv) < 3:
        print(f"-major {first} -minor 0 -micro {last}")
    elif of_cia(sys.argv[2]) != (first << 10 | last,) * 2:
        os.remove(sys.argv[2])
        sys.exit(f"error: {sys.argv[2]} doesn't carry the version {first}.0.{last}; the HOME Menu would keep an old icon")


if __name__ == "__main__":
    main()
