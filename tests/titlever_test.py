"""Every release, and the full build and the quick update of each, has its own number."""
import os
import sys

sys.path.insert(0, os.path.join(os.path.dirname(__file__), "..", "tools"))
import titlever  # noqa: E402

seen, last = set(), {}
for v in ("0.3.1", "0.3.2", "0.3.7", "0.4.0", "0.19.7", "1.0.0", "1.2.3", "3.3.7"):
    for kind in ("update", "full"):
        n = titlever.numbers(v, kind)
        code = n[0] << 10 | n[1]
        assert code and code not in seen and code > last.get(kind, 0), (v, kind)
        seen.add(code)
        last[kind] = code
for bad in ("0.20.0", "0.3.8", "3.4.0"):
    try:
        titlever.numbers(bad, "full")
    except ValueError:
        continue
    raise AssertionError(bad)
print("titlever ok")
