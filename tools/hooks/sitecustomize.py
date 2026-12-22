"""On a Mac, folder listings leave out "._" files.

macOS puts a "._name" file next to every file on a USB stick or SD card (exFAT, FAT). The
converters list folders and would take those for game files. tools/build_cia.py puts this
folder on PYTHONPATH, so every step gets it; any other sitecustomize still runs.
"""
import importlib.util
import os
import sys

if sys.platform == "darwin":
    _scandir, _listdir = os.scandir, os.listdir

    def _ours(name):
        return name.startswith(b"._" if isinstance(name, bytes) else "._")

    class _Listing:
        def __init__(self, it):
            self.it = it

        def __iter__(self):
            return self

        def __next__(self):
            e = next(self.it)
            while _ours(e.name):
                e = next(self.it)
            return e

        def __enter__(self):
            return self

        def __exit__(self, *_):
            self.close()

        def close(self):
            self.it.close()

    os.scandir = lambda path=".": _Listing(_scandir(path))
    os.listdir = lambda path=".": [n for n in _listdir(path) if not _ours(n)]

_here = os.path.dirname(os.path.abspath(__file__))
for _d in sys.path:
    _f = os.path.join(_d or ".", "sitecustomize.py")
    if os.path.abspath(_d or ".") != _here and os.path.isfile(_f):
        _s = importlib.util.spec_from_file_location("_other_sitecustomize", _f)
        _s.loader.exec_module(importlib.util.module_from_spec(_s))
        break
