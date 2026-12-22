"""Is the unpacked disc complete, and the unmodified game?

disc_usa.json has a digest of every folder of the USA disc, per revision: numbers only,
nothing of the game. A disc with changed files (a mod, a bad dump) would fail somewhere in
the middle of the conversion with a message that says nothing.
"""
import hashlib
import json
import os

KNOWN = os.path.join(os.path.dirname(os.path.abspath(__file__)), "disc_usa.json")
RECEIPT = "disc.json"


def listing(files):
    """{path: size} of what is under files/, without what the computer added."""
    out = {}
    for d, _, names in os.walk(files):
        for n in names:
            if not n.startswith("._") and n not in (".DS_Store", "Thumbs.db", "desktop.ini"):
                p = os.path.join(d, n)
                out[os.path.relpath(p, files).replace(os.sep, "/")] = os.path.getsize(p)
    return out


def digests(files, paths):
    """{top folder: digest over its files' names and contents}"""
    h = {}
    for p in sorted(paths):
        f = hashlib.sha256()
        with open(os.path.join(files, *p.split("/")), "rb") as src:
            for b in iter(lambda: src.read(1 << 20), b""):
                f.update(b)
        top = p.split("/")[0] if "/" in p else "."
        h.setdefault(top, hashlib.sha256()).update(p.encode() + b"\0" + f.digest())
    return {k: v.hexdigest()[:32] for k, v in h.items()}


def compare(got, revision, known):
    """(revision it is, or None; folders that differ from the nearest one)"""
    if revision is None:                     # unpacked by something else: it may be any
        for r, want in known.items():
            if got == want:
                return int(r), []
        revision = min(known, key=lambda r: sum(got.get(k) != v for k, v in known[r].items()), default=None)
    want = known.get(str(revision))
    if want is None:
        return None, []
    return int(revision), sorted(k for k in set(want) | set(got) if want.get(k) != got.get(k))


def write_receipt(out, revision):
    """After unpacking: which revision, every file's size, and a number for the lot.
    Returns (revision or None if it is not a known one, folders that differ)."""
    files = os.path.join(out, "files")
    sizes = listing(files)
    got = digests(files, sizes)
    with open(KNOWN, encoding="utf-8") as f:
        known = json.load(f)
    is_, bad = compare(got, revision, known)
    r = {"revision": revision if revision is not None else is_, "digest": hashlib.sha256(json.dumps(got, sort_keys=True).encode()).hexdigest()[:24],
         "files": sizes}
    if not bad:
        to = os.path.join(out, RECEIPT)
        with open(to + ".part", "w", encoding="utf-8") as f:
            json.dump(r, f)
        os.replace(to + ".part", to)
    return is_, bad


def receipt(out):
    """The receipt, if every file is still there at its size; else None."""
    try:
        with open(os.path.join(out, RECEIPT), encoding="utf-8") as f:
            r = json.load(f)
        have = listing(os.path.join(out, "files"))
        return r if r["files"] and all(have.get(p) == n for p, n in r["files"].items()) else None
    except (OSError, ValueError, KeyError, TypeError, AttributeError):
        return None
