#!/usr/bin/env python3
"""Build the installable game from your own disc image, on macOS, Windows or Linux.

    python3 tools/build_cia.py "New Super Mario Bros. Wii.iso"

"Build NSMBW CIA.command" (macOS, Linux) and "Build NSMBW CIA.bat" (Windows) run this.
Steps: check the tools, unpack the disc, convert the game's files and compile (make cia).
Finished steps are kept, so a build that stopped can simply be started again.
"""
import argparse
import hashlib
import io
import json
import os
import platform
import re
import shutil
import subprocess
import sys
import urllib.request
import zipfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(ROOT, "tools"))
import disc  # noqa: E402
from sdcard import DIRS  # noqa: E402

WINDOWS = os.name == "nt"
EXE = ".exe" if WINDOWS else ""
NEEDS = ("devkitARM/bin/arm-none-eabi-gcc", "tools/bin/tex3ds", "tools/bin/3dsxtool", "tools/bin/picasso",
         "tools/bin/smdhtool")
LIBS = ("libctru/lib/libctru.a", "libctru/lib/libcitro3d.a", "libctru/lib/libcitro2d.a")


def say(*a):
    print(">>", *a, flush=True)


def stop(text):
    sys.exit(f"\nThe build can't go on: {text}")


def devkitpro():
    """devkitPro's folder. Its Windows installer sets DEVKITPRO to a path only its own
    shell understands, so there the folder is looked for on every drive."""
    env = os.environ.get("DEVKITPRO", "")
    places = [os.environ.get("DEVKITPRO_WIN", "")]
    if not WINDOWS:
        places += [env, "/opt/devkitpro"]
    else:
        m = re.match(r"^/([a-zA-Z])/(.*)$", env)
        places += [f"{m[1]}:/{m[2]}" if m else "" if env.startswith("/") else env]
        places += [f"{d}:/{n}" for d in "CDEFGHIJ" for n in ("devkitPro", "devkitpro")]
    for p in places:
        if p and os.path.isdir(os.path.join(p, "devkitARM")):
            return p
    stop("devkitPro is not installed. Get it with its 3DS tools (3ds-dev): https://devkitpro.org/wiki/Getting_Started")


def check_tools():
    dkp = devkitpro()
    missing = [n for n in NEEDS if not os.path.isfile(os.path.join(dkp, n + EXE))]
    missing += [n for n in LIBS if not os.path.isfile(os.path.join(dkp, n))]
    if missing:
        stop(f"devkitPro in {dkp} lacks {', '.join(missing)}. "
             + ("Run its installer again and tick '3DS Development'." if WINDOWS
                else "In a terminal: sudo dkp-pacman -S 3ds-dev"))
    if WINDOWS:
        if not os.path.isfile(os.path.join(dkp, "msys2/usr/bin/bash.exe")):
            stop(f"devkitPro in {dkp} lacks its msys2 folder: run its installer again.")
        if not ROOT.isascii():
            stop("some of the tools can't open a folder whose path has accented or other non-English "
                 "letters. Move this folder somewhere like C:\\NSMBW-3DS and start again.")
    elif not shutil.which("make"):
        stop("'make' is missing. " + ("In a terminal: xcode-select --install" if sys.platform == "darwin"
                                      else "Install it with your package manager."))
    return dkp


def host():
    system = {"Darwin": "darwin", "Windows": "windows", "Linux": "linux"}.get(platform.system(), "?")
    cpu = "arm64" if platform.machine().lower() in ("arm64", "aarch64") else "x86_64"
    if system == "windows":
        cpu = "x86_64"             # Windows on ARM runs x64 programs too
    return f"{system}-{cpu}"


def fetch_tool(name, spec):
    """makerom and bannertool: devkitPro has neither. Downloaded once and checked."""
    to = os.path.join(ROOT, "tools", "bin", name + EXE)
    if os.path.isfile(to) or shutil.which(name):
        return
    if host() not in spec:
        stop(f"there is no ready-made {name} for this computer ({host()}). Put one in tools/bin.")
    url, want, member = spec[host()]
    say(f"downloading {name}: {url}")
    try:
        with urllib.request.urlopen(url, timeout=60) as r:
            blob = r.read()
    except OSError as e:
        stop(f"{name} could not be downloaded ({e}). Check the internet connection and start again.")
    if hashlib.sha256(blob).hexdigest() != want:
        stop(f"the {name} that was downloaded is not the expected file, so it is not used.")
    os.makedirs(os.path.dirname(to), exist_ok=True)
    with zipfile.ZipFile(io.BytesIO(blob)) as z, open(to + ".part", "wb") as o:
        o.write(z.read(member))
    os.chmod(to + ".part", 0o755)
    os.replace(to + ".part", to)


def unpacked():
    files = os.path.join(ROOT, "extracted", "files")
    return all(os.path.isdir(os.path.join(files, d)) for d in DIRS + ["Stage", "Sound"]) \
        and not os.path.exists(os.path.join(ROOT, "extracted", "unfinished"))


def unpack(image):
    if unpacked():
        say("the disc is already unpacked")
        return
    if not image:
        stop("give the path to your disc image: New Super Mario Bros. Wii (USA), as ISO, WBFS, RVZ or NKit.")
    if not os.path.isfile(image):
        stop(f"there is no disc image at {image}")
    if shutil.disk_usage(ROOT).free < 3 << 30:
        stop("this drive needs 3 GB of free space.")
    say("unpacking your disc")
    out = os.path.join(ROOT, "extracted")
    os.makedirs(out, exist_ok=True)
    mark = os.path.join(out, "unfinished")
    open(mark, "w").close()
    shown = [-1]

    def progress(done, total):
        p = done * 10 // max(total, 1)
        if p != shown[0]:
            shown[0] = p
            print(f"   {p * 10}%", flush=True)
    try:
        rev, n, _ = disc.extract(image, out, progress)
    except disc.DiscError as e:
        stop(str(e))
    os.remove(mark)
    say(f"unpacked {n} files (USA disc, revision {rev})")


def make_command(dkp, target, jobs):
    """The make command and its environment. Windows uses the shell devkitPro brings."""
    env = dict(os.environ, PYTHONUTF8="1", PYTHONUNBUFFERED="1")
    try:
        python = os.path.relpath(sys.executable, ROOT).replace(os.sep, "/")
    except ValueError:                         # on another drive
        python = sys.executable.replace(os.sep, "/")
    if python.startswith("../") or os.path.isabs(python) or " " in python:
        python = "'" + sys.executable.replace(os.sep, "/") + "'"
    args = ["make", f"-j{jobs}", target, f"PY={python}"]
    if not WINDOWS:
        env["DEVKITPRO"] = dkp
        return args, env
    env.update(DEVKITPRO="/opt/devkitpro", DEVKITARM="/opt/devkitpro/devkitARM", CHERE_INVOKING="1", MSYSTEM="MSYS")
    line = " ".join('"' + a.replace('"', '\\"') + '"' for a in args)
    return [os.path.join(dkp, "msys2", "usr", "bin", "bash.exe"), "-lc", line], env


def main():
    ap = argparse.ArgumentParser(description="Build the installable game from your own disc image.")
    ap.add_argument("image", nargs="?", help="New Super Mario Bros. Wii (USA): ISO, WBFS, RVZ or NKit")
    ap.add_argument("--jobs", type=int, default=max(1, min(os.cpu_count() or 1, 8)))
    ap.add_argument("--check", action="store_true", help="only check that the tools are there")
    args = ap.parse_args()
    dkp = check_tools()
    say(f"devkitPro: {dkp}")
    if args.check:
        return
    unpack(args.image)
    with open(os.path.join(ROOT, "tools", "toolchain.json"), encoding="utf-8") as f:
        for name, spec in json.load(f).items():
            fetch_tool(name, spec)
    say("converting the game's files and compiling (a few minutes on a fast computer, longer on others)")
    cmd, env = make_command(dkp, "cia", args.jobs)
    if subprocess.run(cmd, cwd=ROOT, env=env).returncode:
        stop("a step failed; the lines above say which.")
    cia = os.path.join(ROOT, "build", "nsmbw3ds.cia")
    if not os.path.isfile(cia):
        stop("no CIA came out of the build.")
    say(f"done: {cia} ({os.path.getsize(cia) / 1e6:.0f} MB)")
    say("Copy it to your SD card and install it with FBI. It holds files from your disc: don't share it.")


if __name__ == "__main__":
    main()
