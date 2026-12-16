#!/usr/bin/env python3
"""
u8.py — clean-room reader for the Wii "U8" archive format (.arc files).

Format per the public NSMBW modding documentation
(horizon.miraheze.org/wiki/Wii_U8_Archive) and the tockdom ARC page:

    header (0x20 bytes):
        u32 magic            0x55AA382D  ("U.8-")
        u32 rootnode_offset  always 0x20
        u32 header_size      root node .. end of string table
        u32 data_offset      rootnode_offset + header_size, aligned 0x40
        u8  zeroes[16]

    nodes (12 bytes each, big-endian), starting at rootnode_offset:
        u16 type             0x0000 file, 0x0100 directory
        u16 name_offset      offset into the string table
        u32 data_offset      file: absolute offset from archive start;
                             dir (NSMBWii): parent dir node number (1-based)
        u32 size             file: byte size; dir: node number of the last
                             child-included file (root counts as node 1)

    string table: NUL-terminated names, starts right after the last node.

All integers are big-endian (the Wii is big-endian).

This module is a format reader only — no Nintendo data is stored here.
"""

import struct

MAGIC = 0x55AA382D
TYPE_FILE = 0x0000
TYPE_DIR = 0x0100
NODE_SIZE = 12


class U8Error(Exception):
    pass


class U8File:
    __slots__ = ("name", "data_offset", "size")

    def __init__(self, name, data_offset, size):
        self.name = name
        self.data_offset = data_offset
        self.size = size

    def read(self, blob):
        """Return the file's bytes from the raw archive blob."""
        return blob[self.data_offset:self.data_offset + self.size]


class U8Archive:
    def __init__(self, blob):
        if len(blob) < 0x20:
            raise U8Error("archive too small")
        (magic, root_off, header_size, data_off) = struct.unpack_from(">4I", blob, 0)
        if magic != MAGIC:
            raise U8Error(f"bad magic {magic:#010x} (not a U8 archive)")
        self.root_off = root_off
        self.header_size = header_size
        self.data_off = data_off
        self.nodes = []          # list of (type, name, data_offset, size)
        self._parse(blob)

    def _parse(self, blob):
        # The root node tells us how many nodes exist: its size field is the
        # node number of the last node (root counts as 1), so node_count = size.
        (rtype, rname_off, rdata, rsize) = struct.unpack_from(">HHII", blob, self.root_off)
        if rtype != TYPE_DIR:
            raise U8Error(f"root node is not a directory (type {rtype:#06x})")
        node_count = rsize if rsize >= 1 else 1
        strtab_start = self.root_off + node_count * NODE_SIZE
        strtab_end = self.root_off + self.header_size
        strtab = blob[strtab_start:strtab_end]

        def name_at(off):
            end = strtab.find(b"\x00", off)
            if end < 0:
                end = len(strtab)
            return strtab[off:end].decode("ascii", "replace")

        for i in range(node_count):
            base = self.root_off + i * NODE_SIZE
            ntype, nname_off, ndata, nsize = struct.unpack_from(">HHII", blob, base)
            name = name_at(nname_off) if nname_off < len(strtab) else ""
            if ntype == TYPE_FILE:
                self.nodes.append(("file", name, ndata, nsize))
            elif ntype == TYPE_DIR:
                self.nodes.append(("dir", name, ndata, nsize))
            else:
                self.nodes.append(("?", name, ndata, nsize))

    def files(self):
        """Yield (name, data_offset, size) for every file node, in node order."""
        for kind, name, ndata, nsize in self.nodes:
            if kind == "file":
                yield name, ndata, nsize

    def get(self, name):
        """Return a U8File for the first file node with this exact name."""
        for kind, fname, ndata, nsize in self.nodes:
            if kind == "file" and fname == name:
                return U8File(fname, ndata, nsize)
        return None

    def tree(self):
        """Return a flat listing string: kind, name, size (for dirs: child range)."""
        lines = []
        for kind, name, ndata, nsize in self.nodes:
            if kind == "dir":
                lines.append(f"DIR  {name or '<root>'}  (parent={ndata}, last_child_node={nsize})")
            elif kind == "file":
                lines.append(f"FILE {name}  size={nsize}")
            else:
                lines.append(f"???? {name}  type={ndata:#x} size={nsize:#x}")
        return "\n".join(lines)


def read_archive(path):
    with open(path, "rb") as fh:
        blob = fh.read()
    return U8Archive(blob), blob