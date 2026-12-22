"""What the converters need to know about the computer they run on."""
import os
import subprocess
import sys
import time


def free_memory():
    """Bytes of memory to be had, or None if it can't be told."""
    try:
        if sys.platform == "win32":
            import ctypes

            class Status(ctypes.Structure):
                _fields_ = [("length", ctypes.c_ulong), ("load", ctypes.c_ulong)] + [
                    (n, ctypes.c_ulonglong) for n in ("total", "free", "pages", "free_pages", "space", "free_space", "more")]
            s = Status()
            s.length = ctypes.sizeof(s)
            return s.free if ctypes.windll.kernel32.GlobalMemoryStatusEx(ctypes.byref(s)) else None
        if sys.platform == "darwin":       # it hands cached memory back when asked: count most of it all
            return int(subprocess.run(["sysctl", "-n", "hw.memsize"], capture_output=True, text=True).stdout) * 6 // 10
        with open("/proc/meminfo") as f:
            for line in f:
                if line.startswith("MemAvailable:"):
                    return int(line.split()[1]) * 1024
    except (OSError, ValueError, AttributeError):
        pass
    return None


def workers(each_mb, most=4):
    """How many to run at once when each takes this much memory: a computer with many
    cores and little memory would otherwise run out."""
    n = min(most, os.cpu_count() or 1)
    free = free_memory()
    return n if free is None else max(1, min(n, int(free * 0.8) // (each_mb << 20)))


def patiently(do, tries=6):
    """Windows' virus scanner holds a new file for a moment; wait for it to let go."""
    for k in range(tries):
        try:
            return do()
        except PermissionError:
            if k == tries - 1:
                raise
            time.sleep(0.25 * 2 ** k)
