#!/usr/bin/env python3
"""The builder (tools/build_cia.py and its helpers) in made-up folders. No game data."""
import contextlib
import io
import json
import os
import shutil
import subprocess
import sys
import tempfile
import time
import unittest
from unittest import mock

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(ROOT, "tools"))
import build_cia  # noqa: E402
import check_disc  # noqa: E402
import ciafiles  # noqa: E402
import fresh  # noqa: E402
import host  # noqa: E402
import vault  # noqa: E402


def put(root, path, text="x"):
    p = os.path.join(root, *path.split("/"))
    os.makedirs(os.path.dirname(p), exist_ok=True)
    with open(p, "w") as f:
        f.write(text)
    return p


class Folder(unittest.TestCase):
    def setUp(self):
        t = tempfile.TemporaryDirectory()
        self.addCleanup(t.cleanup)
        self.root = t.name


class Fresh(Folder):
    def setUp(self):
        super().setUp()
        put(self.root, "tools/one.py", "import two\n")
        put(self.root, "tools/two.py", "V = 1\n")
        steps = {"a": (["tools/one.py"], ["build/a.stamp"], ["build/a"]), "program": (["source"], ["build/x.elf"], [])}
        put(self.root, "source/main.c")
        self.enterContext(mock.patch.object(fresh, "STEPS", steps)) if hasattr(self, "enterContext") else self.old(steps)

    def old(self, steps):
        p = mock.patch.object(fresh, "STEPS", steps)
        p.start()
        self.addCleanup(p.stop)

    def made(self):
        for p in ("build/a.stamp", "build/a/file", "build/x.elf", "build/main.o"):
            put(self.root, p)

    def now(self, disc="d"):
        return fresh.fingerprints(disc, "gcc", self.root)

    def has(self, p):
        return os.path.exists(os.path.join(self.root, *p.split("/")))

    def test_kept_when_nothing_changed(self):
        self.made()
        self.assertEqual(fresh.finished(self.now(), self.root), [])
        self.assertEqual(fresh.prepare(self.now(), self.root), [])
        self.assertTrue(self.has("build/a.stamp") and self.has("build/a/file") and self.has("build/main.o"))

    def test_an_imported_module_with_an_old_time_counts(self):
        self.made()
        fresh.finished(self.now(), self.root)
        os.utime(put(self.root, "tools/two.py", "V = 2\n"), (1, 1))       # a zip keeps old times
        self.assertEqual(fresh.prepare(self.now(), self.root), ["a"])
        self.assertFalse(self.has("build/a.stamp") or self.has("build/a"))
        self.assertTrue(self.has("build/x.elf"))

    def test_changed_source_drops_the_objects(self):
        self.made()
        fresh.finished(self.now(), self.root)
        os.utime(put(self.root, "source/main.c", "y"), (1, 1))
        self.assertEqual(fresh.prepare(self.now(), self.root), ["program"])
        self.assertFalse(self.has("build/main.o") or self.has("build/x.elf"))

    def test_another_disc(self):
        self.made()
        fresh.finished(self.now(), self.root)
        self.assertEqual(fresh.prepare(self.now("other"), self.root), ["a"])

    def test_empty_or_unrecorded_results_are_made_again(self):
        self.made()
        self.assertEqual(fresh.prepare(self.now(), self.root), ["a", "program"])     # by a builder without records
        self.made()
        put(self.root, "build/a/file", "")
        self.assertEqual(fresh.finished(self.now(), self.root), ["a"])
        self.assertEqual(fresh.prepare(self.now(), self.root), ["a"])

    def test_an_interrupted_step_starts_clean(self):
        put(self.root, "build/a/half")
        fresh.prepare(self.now(), self.root)
        self.assertFalse(self.has("build/a/half"))

    def test_damaged_record(self):
        put(self.root, fresh.RECORD, "{")
        self.assertEqual(fresh.read(self.root), {})

    def test_times_in_the_future_are_corrected(self):
        t = time.time() + 9000
        p = put(self.root, "tools/two.py", "V = 1\n")
        os.utime(p, (t, t))
        fresh.prepare(self.now(), self.root)
        self.assertLessEqual(os.path.getmtime(p), time.time())

    def test_line_endings_do_not_matter(self):
        a = self.now()
        with open(os.path.join(self.root, "tools", "two.py"), "wb") as f:
            f.write(b"V = 1\r\n")
        self.assertEqual(a, self.now())


class Steps(unittest.TestCase):
    def test_every_script_is_there(self):
        for step, (items, marks, _) in fresh.STEPS.items():
            for i in items:
                self.assertTrue(os.path.exists(os.path.join(ROOT, i)), f"{step}: {i}")
        with open(os.path.join(ROOT, "Makefile")) as f:
            make = f.read().replace("$(BUILD)", "build").replace("$(GEN)", "build/gen").replace("$(TARGET)", "nsmbw3ds")
        for _, (_, marks, _) in fresh.STEPS.items():
            for m in marks:
                self.assertIn(m, make)


class Disc(Folder):
    def disc(self, **files):
        for p, t in {"Stage/01-01.arc": "a", "Sound/s": "b", "opening.bnr": "c", **files}.items():
            put(self.root, "extracted/files/" + p, t)
        return os.path.join(self.root, "extracted")

    def known(self, out):
        files = os.path.join(out, "files")
        k = put(self.root, "known.json", json.dumps({"2": check_disc.digests(files, check_disc.listing(files))}))
        p = mock.patch.object(check_disc, "KNOWN", k)
        p.start()
        self.addCleanup(p.stop)

    def test_right_changed_and_missing(self):
        out = self.disc()
        self.known(out)
        put(self.root, "extracted/files/Stage/._01-01.arc")            # macOS adds these
        self.assertEqual(check_disc.write_receipt(out, 2), (2, []))
        self.assertEqual(check_disc.write_receipt(out, None), (2, []))
        self.assertEqual(check_disc.receipt(out)["revision"], 2)
        os.remove(os.path.join(out, "files", "Sound", "s"))
        self.assertIsNone(check_disc.receipt(out))                     # a file went away
        self.disc(**{"Stage/01-01.arc": "mod"})
        self.assertEqual(check_disc.write_receipt(out, 2), (2, ["Stage"]))
        self.assertEqual(check_disc.write_receipt(out, 1), (None, []))  # a revision nobody has measured

    def test_a_modded_disc_stops_and_another_image_is_asked_for(self):
        out = self.disc()
        self.known(out)
        self.disc(**{"Stage/01-01.arc": "mod"})
        with mock.patch.object(build_cia, "ROOT", self.root), contextlib.redirect_stdout(io.StringIO()):
            with self.assertRaisesRegex(SystemExit, "Different: Stage"):
                build_cia.checked(out, 2)
            self.assertFalse(build_cia.unpacked())

    def test_partly_deleted_disc_is_not_unpacked(self):
        out = self.disc(**{d + "/f": "x" for d in build_cia.DIRS})
        self.known(out)
        with mock.patch.object(build_cia, "ROOT", self.root), contextlib.redirect_stdout(io.StringIO()):
            self.assertTrue(build_cia.unpacked())                      # by an older builder: no receipt yet
            build_cia.checked(out, 2)
            self.assertTrue(build_cia.unpacked())
            os.remove(os.path.join(out, "files", "Stage", "01-01.arc"))
            self.assertFalse(build_cia.unpacked())


class Computer(Folder):
    def test_places(self):
        for bad in ("/Users/a/Library/CloudStorage/OneDrive-X/N", "/Users/a/Dropbox/N", r"C:\Users\a\OneDrive - B\N"):
            with self.assertRaisesRegex(SystemExit, "synced"):
                build_cia.check_place(bad)
        build_cia.check_place("/Users/a/NSMBW-3DS")

    def test_missing_packages(self):
        with mock.patch("importlib.util.find_spec", side_effect=lambda n: None if n == "Crypto" else 1):
            with self.assertRaisesRegex(SystemExit, "Crypto"):
                build_cia.check_packages()

    def test_curl_steps_in(self):
        ok = subprocess.CompletedProcess([], 0, b"file", b"")
        with mock.patch("urllib.request.urlopen", side_effect=OSError("CERTIFICATE_VERIFY_FAILED")), \
                mock.patch("shutil.which", return_value="curl"), contextlib.redirect_stdout(io.StringIO()):
            with mock.patch("subprocess.run", return_value=ok):
                self.assertEqual(build_cia.download("https://x"), b"file")
            with mock.patch("subprocess.run", return_value=subprocess.CompletedProcess([], 6, b"", b"no host")):
                with self.assertRaises(OSError):
                    build_cia.download("https://x")

    def test_a_wrong_download_is_not_used(self):
        with mock.patch.object(build_cia, "ROOT", self.root), mock.patch.object(build_cia, "download", return_value=b"?"), \
                mock.patch("shutil.which", return_value=None), contextlib.redirect_stdout(io.StringIO()):
            with self.assertRaisesRegex(SystemExit, "not the expected file"):
                build_cia.fetch_tool("makerom", {build_cia.host(): ["https://x", "0" * 64, "makerom"]})
        self.assertFalse(os.path.exists(os.path.join(self.root, "tools", "bin")))

    def test_old_libctru(self):
        self.assertTrue(build_cia.outdated(self.root))
        put(self.root, "libctru/include/3ds/types.h", "#define CTR_ALIGN(n)")
        self.assertFalse(build_cia.outdated(self.root))

    def get_make(self, there):
        """there: what looking for make finds, time after time. Returns the pacman lines."""
        ran = []
        with mock.patch.object(build_cia, "has_make", side_effect=there), contextlib.redirect_stdout(io.StringIO()), \
                mock.patch("subprocess.run", side_effect=lambda cmd, **k: ran.append(cmd[2].split("; ")[1])):
            try:
                build_cia.get_make(self.root, lambda _: "")
            finally:
                self.ran = ran
        return ran

    def test_devkitpro_without_make(self):
        self.assertEqual(self.get_make([True]), [])
        self.assertEqual(self.get_make([False, True]), ["pacman -S --noconfirm make"])
        with self.assertRaisesRegex(SystemExit, "pacman -Syu make"):
            self.get_make([False] * 4)
        self.assertEqual(len(self.ran), 3)

    @unittest.skipUnless(os.environ.get("NSMBW_TEST_MSYS2"), "needs an MSYS2 that may be changed")
    def test_make_is_really_installed(self):
        kit = os.environ["NSMBW_TEST_MSYS2"]
        cmd, env = build_cia.msys(kit, "pacman -R --noconfirm -dd make; rm -f /usr/bin/make.exe")
        subprocess.run(cmd, env=env, cwd=ROOT)
        self.assertFalse(build_cia.has_make(kit))
        build_cia.get_make(kit, lambda _: "")
        self.assertTrue(build_cia.has_make(kit))
        put(self.root, "Makefile", "cia:\n\t@echo made with $(PY)\n")
        cmd, env = build_cia.make_command(kit, "cia", 2)
        r = subprocess.run(cmd, env=env, cwd=self.root, capture_output=True, text=True, errors="replace")
        self.assertIn("made with", r.stdout, r.stderr)

    def test_memory(self):
        with mock.patch.object(host, "free_memory", return_value=1 << 30), mock.patch("os.cpu_count", return_value=32):
            self.assertEqual(host.workers(400), 2)
            self.assertEqual(host.workers(4000), 1)
        with mock.patch.object(host, "free_memory", return_value=None), mock.patch("os.cpu_count", return_value=32):
            self.assertEqual(host.workers(400), 4)
        self.assertGreater(host.free_memory() or 1, 0)

    def test_locked_file(self):
        tries = iter([PermissionError(), PermissionError(), None])

        def do():
            e = next(tries)
            if e:
                raise e
            return "done"
        with mock.patch("time.sleep"):
            self.assertEqual(host.patiently(do), "done")
            with self.assertRaises(PermissionError):
                host.patiently(mock.Mock(side_effect=PermissionError()))

    @unittest.skipUnless(sys.platform == "darwin", "macOS only")
    def test_listing_leaves_out_mac_files(self):
        put(self.root, "a.png")
        put(self.root, "._a.png")
        env = dict(os.environ, PYTHONPATH=os.path.join(ROOT, "tools", "hooks"))
        out = subprocess.run([sys.executable, "-c", "import os,glob; print(os.listdir('.'), glob.glob('*'), [e.name for e in os.scandir('.')])"],
                             cwd=self.root, env=env, capture_output=True, text=True)
        self.assertEqual(out.stdout.strip(), "['a.png'] ['a.png'] ['a.png']", out.stderr)


class Consoles(Folder):
    A, B, C, D = (vault.code_of(x * 32) for x in "abcd")

    def choose(self, given=(), typed=(), cards=()):
        answers = iter(typed)
        with mock.patch.object(build_cia, "ROOT", self.root), mock.patch.object(vault, "cards", return_value=list(cards)), \
                contextlib.redirect_stdout(io.StringIO()):
            build_cia.choose_consoles(given, lambda _: next(answers))
        return vault.load_codes(self.root)

    def test_typed_with_a_mistake_first(self):
        wrong = self.A[:-1] + ("0" if self.A[-1] != "0" else "1")
        self.assertEqual(self.choose(typed=[wrong, self.A.lower(), self.B, ""]), [self.A, self.B])
        self.assertEqual(self.choose(typed=[""]), [self.A, self.B])         # as last time
        self.assertEqual(self.choose(typed=[self.C, ""]), [self.C])

    def test_from_the_sd_card(self):
        os.makedirs(os.path.join(self.root, "card", "Nintendo 3DS", "A" * 32))
        self.assertEqual(self.choose(cards=[os.path.join(self.root, "card")]), [self.A])
        os.makedirs(os.path.join(self.root, "card", "Nintendo 3DS", "b" * 32))
        self.assertEqual(self.choose(typed=[self.B, ""], cards=[os.path.join(self.root, "card")]), [self.B])

    def test_limits(self):
        self.assertEqual(self.choose(typed=[self.A, self.B, self.C]), [self.A, self.B, self.C])
        with self.assertRaisesRegex(SystemExit, "3 consoles at most"):
            self.choose(given=[self.A, self.B, self.C, self.D])
        with self.assertRaisesRegex(SystemExit, "isn't a 3DS code"):
            self.choose(given=["nonsense"])

    def test_nobody_to_ask(self):
        with self.assertRaisesRegex(SystemExit, "without a 3DS's code"):
            self.choose(typed=[""])

    def test_only_the_first_course_stays_readable(self):
        for n in ("lv/01-01-1.lvl", "lv/01-02-1.lvl", "spr.t3x"):
            put(self.root, "romfs/" + n, "contents of " + n)
        for d in ciafiles.DIRS:
            put(self.root, f"files/{d}/x.arc", "contents of x")
        put(self.root, "files/Object/Mario.arc", "contents of Mario")
        out, key = os.path.join(self.root, "out"), vault.load_key(self.root)
        self.assertEqual(key, vault.load_key(self.root))
        ciafiles.gather(os.path.join(self.root, "romfs"), os.path.join(self.root, "files"), out, key, [self.A])
        plain = set()
        for d, _, names in os.walk(out):
            for n in names:
                with open(os.path.join(d, n), "rb") as f:
                    if b"contents" in f.read():
                        plain.add(os.path.relpath(os.path.join(d, n), out).replace(os.sep, "/"))
        self.assertEqual(plain, {"lv/01-01-1.lvl", "spr.t3x", "files/Object/Mario.arc", "files/Layout/x.arc"})
        with open(os.path.join(self.root, "romfs", "lv", "01-02-1.lvl")) as f:      # the originals are untouched
            self.assertEqual(f.read(), "contents of lv/01-02-1.lvl")


class Build(Folder):
    def run_build(self, results):
        def make(dkp, jobs, every=120):
            ok = results.pop(0)
            self.jobs.append(jobs)
            if ok:
                put(self.root, "build/nsmbw3ds.cia")
            return ok
        self.jobs = []
        sdk = os.path.join(self.root, "sdk")
        for lib in build_cia.LIBS:
            put(sdk, lib)
        with mock.patch.object(build_cia, "ROOT", self.root), mock.patch.object(build_cia, "run_make", make), \
                mock.patch.object(fresh, "prepare", return_value=[]), mock.patch.object(fresh, "finished", return_value=[]), \
                mock.patch("subprocess.run", return_value=subprocess.CompletedProcess([], 0, "gcc 1", "")), \
                mock.patch.object(build_cia, "need_space"), contextlib.redirect_stdout(io.StringIO()):
            return build_cia.build(sdk, 8)

    def test_a_failed_step_is_tried_once_more_alone(self):
        self.assertTrue(self.run_build([False, True]).endswith("nsmbw3ds.cia"))
        self.assertEqual(self.jobs, [8, 1])

    def test_an_old_cia_is_never_passed_off_as_new(self):
        put(self.root, "build/nsmbw3ds.cia", "old")
        with self.assertRaisesRegex(SystemExit, "a step failed.*out of date"):
            self.run_build([False, False])
        self.assertFalse(os.path.exists(os.path.join(self.root, "build", "nsmbw3ds.cia")))


@unittest.skipUnless(os.name == "nt" and shutil.which("powershell"), "Windows only")
class Launcher(Folder):
    def test_the_log_keeps_the_exit_code(self):
        with open(os.path.join(ROOT, "Build NSMBW CIA.bat")) as f:
            line = next(x for x in f if "$LASTEXITCODE" in x).strip()
        command = line.split('-Command "', 1)[1][:-1]
        probe = put(self.root, "probe.py", "import sys\nprint('a warning', file=sys.stderr)\nprint('the end')\nsys.exit(int(sys.argv[1]))\n")
        original = "& '.venv\\Scripts\\python.exe' @a"
        self.assertIn(original, command)
        for code in (0, 7):
            r = subprocess.run(["powershell", "-NoProfile", "-Command",
                                command.replace(original, f"& '{sys.executable}' '{probe}' {code}")],
                               cwd=self.root, capture_output=True, text=True, errors="replace", timeout=60)
            self.assertEqual(r.returncode, code, r.stdout + r.stderr)
            with open(os.path.join(self.root, "build-log.txt"), encoding="utf-8-sig") as f:
                log = f.read()
            self.assertIn("a warning", log)
            self.assertIn("the end", log)


if __name__ == "__main__":
    unittest.main()
