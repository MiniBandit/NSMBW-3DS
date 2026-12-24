#!/usr/bin/env python3
"""Build the installable game from your own disc image, on macOS, Windows or Linux.

    python3 tools/build_cia.py "New Super Mario Bros. Wii.iso"

"Build NSMBW CIA.command" (macOS, Linux) and "Build NSMBW CIA.bat" (Windows) run this.
Steps: check the tools, unpack the disc, convert the game's files and compile (make cia).
Finished steps are kept (fresh.py), so a build that stopped can simply be started again.
"""
import argparse
import hashlib
import importlib.util
import io
import json
import os
import platform
import re
import shutil
import subprocess
import sys
import threading
import time
import urllib.request
import zipfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(ROOT, "tools"))
import check_disc  # noqa: E402
import disc  # noqa: E402
import fresh  # noqa: E402
from host import patiently  # noqa: E402
from sdcard import DIRS  # noqa: E402

WINDOWS = os.name == "nt"
EXE = ".exe" if WINDOWS else ""
NEEDS = ("devkitARM/bin/arm-none-eabi-gcc", "tools/bin/tex3ds", "tools/bin/3dsxtool", "tools/bin/picasso",
         "tools/bin/smdhtool")
PACKAGES = ("numpy", "PIL", "Crypto")
SYNCED = ("onedrive", "icloud", "dropbox", "google drive", "googledrive", "cloudstorage", "mobile documents")
LIBS = ("libctru/lib/libctru.a", "libctru/lib/libcitro3d.a", "libctru/lib/libcitro2d.a")


def say(*a):
    print(">>", *a, flush=True)


def stop(text):
    sys.exit(f"\nThe build can't go on: {text}")


def keep_running():
    """A click in a Windows console starts selecting text, and the build stands still until
    the selection is gone. Turn that off for this window."""
    if not WINDOWS:
        return
    import ctypes
    k = ctypes.WinDLL("kernel32")
    k.GetStdHandle.restype = ctypes.c_void_p
    k.GetConsoleMode.argtypes = [ctypes.c_void_p, ctypes.POINTER(ctypes.c_uint32)]
    k.SetConsoleMode.argtypes = [ctypes.c_void_p, ctypes.c_uint32]
    console, mode = k.GetStdHandle(-10), ctypes.c_uint32()
    if k.GetConsoleMode(console, ctypes.byref(mode)):
        k.SetConsoleMode(console, (mode.value | 0x80) & ~0x40)


def check_place(root=ROOT):
    """Folders the build can't work in."""
    if any(p.lower().startswith(SYNCED) for p in re.split(r"[/\\]", root)):
        stop(f"this folder is inside a synced one ({root}), and syncing locks files while they are being "
             "made. Move it somewhere that isn't synced, like " + ("C:\\NSMBW-3DS" if WINDOWS else "your home folder")
             + ", and start again.")
    if WINDOWS and not root.isascii():
        stop("some of the tools can't open a folder whose path has accented or other non-English "
             "letters. Move this folder somewhere like C:\\NSMBW-3DS and start again.")


def check_packages():
    missing = [m for m in PACKAGES if importlib.util.find_spec(m) is None]
    if missing:
        stop(f"Python packages are missing ({', '.join(missing)}). Delete the .venv folder and start again, "
             f"or run: \"{sys.executable}\" -m pip install -r requirements.txt")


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


def msys(dkp, line):
    """A command line for the shell devkitPro brings, and its environment. Its programs come
    first, whatever the computer's own Path says."""
    env = dict(os.environ, PYTHONUTF8="1", PYTHONUNBUFFERED="1", DEVKITPRO="/opt/devkitpro",
               DEVKITARM="/opt/devkitpro/devkitARM", CHERE_INVOKING="1", MSYSTEM="MSYS")
    return [os.path.join(dkp, "msys2", "usr", "bin", "bash.exe"), "-lc", "export PATH=/usr/bin:$PATH; " + line], env


def has_make(dkp):
    cmd, env = msys(dkp, "make --version")
    try:
        return subprocess.run(cmd, cwd=ROOT, env=env, stdin=subprocess.DEVNULL, capture_output=True).returncode == 0
    except OSError:
        return False


def get_make(dkp, ask=input):
    """devkitPro's Windows installer unpacks an old msys2 and then updates it from the
    internet. If that is cut short, make can be missing although the 3DS tools are there."""
    if has_make(dkp):
        return
    say("devkitPro is there, but its 'make' program is missing. It can be installed now, with devkitPro's own pacman.")
    try:
        ask("Press Enter to install it, or close this window to stop: ")
        # as it is first; if its lists are too old for that, the update its installer didn't finish
        lines = ("pacman -S --noconfirm make", "pacman -Syu --noconfirm make", "pacman -Syu --noconfirm make")
    except EOFError:           # nobody there to agree
        lines = ()
    for line in lines:
        cmd, env = msys(dkp, line)
        try:
            subprocess.run(cmd, cwd=ROOT, env=env, stdin=subprocess.DEVNULL)
        except OSError as e:
            say(f"pacman could not be started: {e}")
        if has_make(dkp):
            say("make is installed")
            return
    stop("'make' could not be installed. In the Start menu open devkitPro, right-click MSys2 and run it as "
         "administrator, type  pacman -Syu make  and press Enter. If that window closes itself, do it once more. "
         "Then start the builder again.")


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
        get_make(dkp)
    elif not shutil.which("make"):
        stop("'make' is missing. " + ("In a terminal: xcode-select --install" if sys.platform == "darwin"
                                      else "Install it with your package manager."))
    return dkp


def outdated(dkp):
    """An older libctru than this was written for: it may lack what the code uses."""
    try:
        with open(os.path.join(dkp, "libctru", "include", "3ds", "types.h"), "rb") as f:
            return b"CTR_ALIGN" not in f.read()
    except OSError:
        return True


UPDATE = ("Update devkitPro: " + ("run its installer again, or dkp-pacman -Syu in its MSYS2 window." if WINDOWS
                                  else "in a terminal: sudo dkp-pacman -Syu"))


def host():
    system = {"Darwin": "darwin", "Windows": "windows", "Linux": "linux"}.get(platform.system(), "?")
    cpu = "arm64" if platform.machine().lower() in ("arm64", "aarch64") else "x86_64"
    if system == "windows":
        cpu = "x86_64"             # Windows on ARM runs x64 programs too
    return f"{system}-{cpu}"


def download(url):
    try:
        with urllib.request.urlopen(url, timeout=60) as r:
            return r.read()
    except OSError as e:
        # Python from python.org trusts no certificate on a Mac until its "Install
        # Certificates" has run; curl uses the system's. What arrives is checked either way.
        if not shutil.which("curl"):
            raise
        print(f"   Python could not download it ({getattr(e, 'reason', e)}); trying curl", flush=True)
        r = subprocess.run(["curl", "-fsSL", "--max-time", "300", url], capture_output=True)
        if r.returncode:
            raise OSError(r.stderr.decode(errors="replace").strip() or "curl failed") from e
        return r.stdout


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
        blob = download(url)
    except OSError as e:
        stop(f"{name} could not be downloaded ({e}). Check the internet connection and start again.")
    if hashlib.sha256(blob).hexdigest() != want:
        stop(f"the {name} that was downloaded is not the expected file, so it is not used.")
    os.makedirs(os.path.dirname(to), exist_ok=True)
    with zipfile.ZipFile(io.BytesIO(blob)) as z, open(to + ".part", "wb") as o:
        o.write(z.read(member))
    os.chmod(to + ".part", 0o755)
    patiently(lambda: os.replace(to + ".part", to))


def need_space(gb):
    if shutil.disk_usage(ROOT).free < gb * (1 << 30):
        stop(f"this drive needs {gb} GB of free space.")


def checked(out, revision):
    """Compares what is unpacked with the known disc; its receipt says it was fine."""
    is_, bad = check_disc.write_receipt(out, revision)
    if bad:
        open(os.path.join(out, "unfinished"), "w").close()     # so that another image is asked for
        stop("the disc's files are not those of an unmodified New Super Mario Bros. Wii (USA) disc. Different: "
             + ", ".join("the files outside folders" if b == "." else b for b in bad)
             + ". Use a clean dump of your disc, without mods.")
    say(f"disc checked: every file is right (revision {is_})" if is_ is not None else
        f"this is revision {revision} of the disc; only revision 2 has been tried, so please report anything that is off")


def unpacked():
    """The disc is there, whole. Files unpacked by an older builder are checked now."""
    out = os.path.join(ROOT, "extracted")
    if os.path.exists(os.path.join(out, "unfinished")):
        return False
    if check_disc.receipt(out):
        return True
    return not os.path.exists(os.path.join(out, check_disc.RECEIPT)) and \
        all(os.path.isdir(os.path.join(out, "files", d)) for d in DIRS + ["Stage", "Sound"])


def unpack(image):
    out = os.path.join(ROOT, "extracted")
    if unpacked():
        say("the disc is already unpacked")
        if not check_disc.receipt(out):
            checked(out, None)
        return
    if not image:
        stop("give the path to your disc image: New Super Mario Bros. Wii (USA), as ISO, WBFS, RVZ or NKit.")
    if not os.path.isfile(image):
        stop(f"there is no disc image at {image}")
    need_space(3)
    say("unpacking your disc")
    os.makedirs(out, exist_ok=True)
    mark = os.path.join(out, "unfinished")
    open(mark, "w").close()
    if os.path.isdir(os.path.join(out, "files")):      # of an attempt that stopped, or another image
        patiently(lambda: shutil.rmtree(os.path.join(out, "files")))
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
    except OSError as e:
        stop(f"the disc could not be unpacked: {e}")
    say(f"unpacked {n} files (USA disc, revision {rev})")
    checked(out, rev)
    os.remove(mark)


def choose_consoles(given=(), ask=input):
    """Which 3DSes the build is for: from the command line, the SD card, or typed in. Only
    their codes are kept (vault.py), in build/consoles.txt."""
    import vault
    codes = []

    def add(new):
        codes.extend(c for c in new if c not in codes)
    for text in given:
        code = vault.read_code(text)
        if not code:
            stop(f"{text} isn't a 3DS code. It has 16 letters and digits, like the 3DS shows it.")
        add([code])
    if not codes:
        for card in vault.cards():
            found = vault.codes_on(card)
            if len(found) == 1:
                say(f"found a 3DS's SD card at {card}; its code is {found[0]}")
                add(found)
            else:
                say(f"the SD card at {card} has been in {len(found)} consoles, so type the code of yours")
    before = vault.load_codes(ROOT)
    if not codes:
        say("the game is made to run on your own 3DS only (up to 3), so it needs that 3DS's code.")
        if before:
            say("Press Return to build for the same as last time:", ", ".join(before))
        else:
            say("Put its SD card in this computer and start again, or see the code on the 3DS: install")
            say("NSMBW-3DS-Update.cia from the project's Releases page and start it.")
        while len(codes) < vault.MOST:
            try:
                text = ask("Code of your 3DS: " if not codes else "Another 3DS? Its code, or just Return: ").strip()
            except EOFError:
                text = ""
            if not text:
                break
            code = vault.read_code(text)
            if code:
                add([code])
            else:
                say("that isn't right: it has 16 letters and digits. Check it and type it again.")
    codes = codes or before
    if not codes:
        stop("without a 3DS's code there is nothing to build.")
    if len(codes) > vault.MOST:
        stop(f"a build is for {vault.MOST} consoles at most.")
    if codes != before:
        vault.save_codes(ROOT, codes)
    say("building for", ", ".join(codes))


def scrub():
    """macOS puts "._" files next to every file on USB sticks and SD cards (exFAT, FAT)."""
    if sys.platform != "darwin":
        return
    for top in ("extracted", "build", "source", "tools"):
        for d, _, names in os.walk(os.path.join(ROOT, top)):
            for n in names:
                if n.startswith("._"):
                    os.remove(os.path.join(d, n))


def make_command(dkp, target, jobs):
    """The make command and its environment. Windows uses the shell devkitPro brings."""
    env = dict(os.environ, PYTHONUTF8="1", PYTHONUNBUFFERED="1")
    if sys.platform == "darwin":               # on Windows make's own shell would garble the path
        env["PYTHONPATH"] = os.pathsep.join(p for p in (os.path.join(ROOT, "tools", "hooks"), env.get("PYTHONPATH")) if p)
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
    return msys(dkp, " ".join('"' + a.replace('"', '\\"') + '"' for a in args))


def run_make(dkp, jobs, every=120):
    """True if it worked. Says now and then that it is still going."""
    cmd, env = make_command(dkp, "cia", jobs)
    began, over = time.monotonic(), threading.Event()

    def pulse():
        while not over.wait(every):
            say(f"still working ({int((time.monotonic() - began) / 60)} minutes so far)")
    threading.Thread(target=pulse, daemon=True).start()
    try:
        return subprocess.run(cmd, cwd=ROOT, env=env).returncode == 0
    except OSError as e:
        stop(f"make could not be started: {e}")
    finally:
        over.set()


def build(dkp, jobs):
    need_space(2)
    scrub()
    tools = subprocess.run([os.path.join(dkp, NEEDS[0] + EXE), "--version"], capture_output=True, text=True,
                           errors="replace").stdout
    for lib in LIBS:
        with open(os.path.join(dkp, lib), "rb") as f:
            tools += hashlib.sha256(f.read()).hexdigest()
    now = fresh.fingerprints((check_disc.receipt(os.path.join(ROOT, "extracted")) or {}).get("digest", ""), tools)
    again = patiently(lambda: fresh.prepare(now))
    if again:
        say("changed since the last build, so done again:", ", ".join(again))
    say("converting the game's files and compiling (a few minutes on a fast computer, longer on others)")
    cia = os.path.join(ROOT, "build", "nsmbw3ds.cia")
    if os.path.exists(cia):
        patiently(lambda: os.remove(cia))      # what is there at the end is from this build
    ok = run_make(dkp, jobs)
    if not ok:
        # one at a time: files held by a virus scanner are free by now, too little memory is
        # enough, and if it is a real fault its message is the last thing shown
        say("a step failed; trying once more, one step at a time")
        ok = run_make(dkp, 1)
    empty = fresh.finished(now)
    if not ok:
        stop("a step failed; the lines above say which." + (f" devkitPro looks out of date. {UPDATE}" if outdated(dkp) else ""))
    if empty:
        stop(f"a step made nothing: {', '.join(empty)}. Start again; if it stays, share build-log.txt.")
    if not fresh.filled(cia):
        stop("no CIA came out of the build.")
    return cia


def main():
    ap = argparse.ArgumentParser(description="Build the installable game from your own disc image.")
    ap.add_argument("image", nargs="?", help="New Super Mario Bros. Wii (USA): ISO, WBFS, RVZ or NKit")
    ap.add_argument("--jobs", type=int, default=max(1, min(os.cpu_count() or 1, 8)))
    ap.add_argument("--check", action="store_true", help="only check that the tools are there")
    ap.add_argument("--unpacked", action="store_true", help="leave with 0 if the disc is unpacked, else 1")
    ap.add_argument("--console", action="append", default=[], metavar="CODE", help="a 3DS to build for, by its code (up to 3)")
    args = ap.parse_args()
    if args.unpacked:
        sys.exit(not unpacked())
    keep_running()
    check_place()
    check_packages()
    dkp = check_tools()
    say(f"devkitPro: {dkp}")
    if outdated(dkp):
        say(f"devkitPro is older than the one this was made with; if the build fails, that may be why. {UPDATE}")
    if args.check:
        return
    unpack(args.image)
    choose_consoles(args.console)
    with open(os.path.join(ROOT, "tools", "toolchain.json"), encoding="utf-8") as f:
        for name, spec in json.load(f).items():
            fetch_tool(name, spec)
    cia = build(dkp, max(1, args.jobs))
    say(f"done: {cia} ({os.path.getsize(cia) / 1e6:.0f} MB)")
    say("Copy it to your SD card and install it with FBI. It only runs on the 3DS it was made for, and holds files from your disc: don't share it.")


if __name__ == "__main__":
    main()
