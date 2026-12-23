"""Makes the files vault_test.c reads, and checks tools/vault.py itself."""
import os
import random
import sys

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "tools"))
import vault

out = sys.argv[1]
os.makedirs(os.path.join(out, "Nintendo 3DS", "0123456789abcdef0123456789abcdef"), exist_ok=True)
os.makedirs(os.path.join(out, "Nintendo 3DS", "Private"), exist_ok=True)
code = vault.code_of("0123456789ABCDEF0123456789abcdef")
assert vault.codes_on(out) == [code] and vault.codes_on(out + "/no") == []
assert vault.read_code(code.lower().replace("-", " ")) == code
for i, c in enumerate(code):                 # every single wrong letter that the check letter can notice
    if c != "-":
        wrong = code[:i] + ("2" if c != "2" else "3") + code[i + 1:]
        assert vault.read_code(wrong) != code
assert vault.read_code("") is None and vault.read_code(code[:-1]) is None
rng = random.Random(1)
key, data = rng.randbytes(32), rng.randbytes(150001)
two = vault.lock_file(key, [vault.code_of("f" * 32), code])
secret = vault.scramble(key, "lv/x", data)
assert secret == vault.scramble(key, "lv/x", data) and data[:64] not in secret and len(secret) == len(data) + 16
assert b"0123456789abcdef" not in two.lower() and code.encode() not in two
for name, d in (("code.txt", code.encode()), ("lock.bin", two), ("plain.bin", data), ("secret.bin", secret),
                ("tampered.bin", two[:60] + bytes([two[60] ^ 1]) + two[61:]), ("cut.bin", two[:-5])):
    with open(os.path.join(out, name), "wb") as f:
        f.write(d)
