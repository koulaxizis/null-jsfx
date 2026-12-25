#!/usr/bin/env python3
"""Tests of tools/catalog_sign.py (Bible B20): the RFC 8032 test vectors, an OpenSSH key made by
ssh-keygen (when it is installed), the signature file format, a changed catalog, a wrong key,
and the vector that hub/core/src/signature.rs checks too (the same bytes on both sides)."""

import base64
import contextlib
import io
import os
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT / "tools"))
import catalog_sign as cs  # noqa: E402

fails = 0


def check(cond, what):
    global fails
    if not cond:
        fails += 1
        print(f"FAIL: {what}")


# RFC 8032, 7.1, tests 1, 2 and 3: (secret, public, message, signature)
VECTORS = [
    ("9d61b19deffd5a60ba844af492ec2cc44449c5697b326919703bac031cae7f60",
     "d75a980182b10ab7d54bfed3c964073a0ee172f3daa62325af021a68f707511a",
     "",
     "e5564300c360ac729086e2cc806e828a84877f1eb8e5d974d873e065224901555fb8821590a33bacc61e39701cf9b46bd25bf5f0595bbe24655141438e7a100b"),
    ("4ccd089b28ff96da9db6c346ec114e0f5b8a319f35aba624da8cf6ed4fb8a6fb",
     "3d4017c3e843895a92b70aa74d1b7ebc9c982ccf2ec4968cc0cd55f12af4660c",
     "72",
     "92a009a9f0d4cab8720e820b5f642540a2b27b5416503f8fb3762223ebdb69da085ac1e43e15996e458f3613d0f11d8c387b2eaeb4302aeeb00d291612bb0c00"),
    ("c5aa8df43f9f837bedb7442f31dcb7b166d38535076f094b85ce3a2e0b4458f7",
     "fc51cd8e6218a1a38da47ed00230f0580816ed13ba3303ac5deb911548908025",
     "af82",
     "6291d657deec24024827e69c3abe01a30ce548a284743a445e3680d7db5ac3ac18ff9b538d16f290ae67f760984dc6594a7c15e9716ed28dc027beceea1ec40a"),
]

for sk, pk, msg, sig in VECTORS:
    sk, pk, msg, sig = (bytes.fromhex(x) for x in (sk, pk, msg, sig))
    check(cs.public_key(sk) == pk, f"RFC 8032 public key {pk.hex()[:8]}")
    check(cs.sign(sk, msg) == sig, f"RFC 8032 signature {pk.hex()[:8]}")
    check(cs.verify(pk, msg, sig), f"RFC 8032 verify {pk.hex()[:8]}")
    check(not cs.verify(pk, msg + b"x", sig), f"changed message refused {pk.hex()[:8]}")
    bad = bytearray(sig)
    bad[5] ^= 1
    check(not cs.verify(pk, msg, bytes(bad)), f"changed signature refused {pk.hex()[:8]}")

# the vector hub/core/src/signature.rs checks: test 1's key on a small catalog text
seed = bytes.fromhex(VECTORS[0][0])
catalog = b'{"layout": 1, "version": "4.7"}\n'
shared = cs.sig_text(cs.sign(seed, catalog))
# the same text is pinned in hub/core/src/signature.rs (test shared_vector)
check(shared == "ed25519 VhY8VlL2tKT2IMu61UTaQbYogyqHoiqDgUXBXFxjw0Z72gQ2ELWnulcQ9HqWQyc/S5u/g4DxM4jrCiZj2CzMDw==\n",
      "shared vector")

# the signature file round trip
check(cs.parse_sig(shared) == cs.sign(seed, catalog), "sig text round trip")
for broken in ("", "ed25519", "rsa AAAA", "ed25519 " + base64.b64encode(b"x" * 63).decode()):
    try:
        cs.parse_sig(broken)
        check(False, f"bad sig text accepted: {broken!r}")
    except ValueError:
        pass
    except Exception as e:  # base64 errors are ValueError subclasses (binascii.Error)
        check(False, f"bad sig text {broken!r}: {type(e).__name__}")

# public key lines
pub = cs.public_key(seed)
line = cs.public_line(pub)
check(line.startswith("ssh-ed25519 AAAAC3NzaC1lZDI1NTE5AAAAI"), "public line looks like ssh-keygen's")
check(cs.public_from_line(line) == pub, "public line round trip")
check(cs.public_from_line(base64.b64encode(pub).decode()) == pub, "bare base64 public key")
check(cs.seed_from_text(base64.b64encode(seed).decode()) == seed, "base64 seed")

# the command line, with a temporary keys file
with tempfile.TemporaryDirectory() as tmp:
    tmp = Path(tmp)
    cat = tmp / "NULL-JSFX-Catalog.json"
    sigf = tmp / "NULL-JSFX-Catalog.json.sig"
    cat.write_bytes(catalog)
    keys = tmp / "catalog-keys.txt"
    keys.write_text("# comment\n\n", encoding="utf-8")
    cs.KEYS_FILE = keys
    check(cs.built_in_keys(keys) == [], "empty keys file")

    def run(argv, key=None):
        env_old = os.environ.get("CATALOG_SIGNING_KEY")
        if key is None:
            os.environ.pop("CATALOG_SIGNING_KEY", None)
        else:
            os.environ["CATALOG_SIGNING_KEY"] = key
        out, err = io.StringIO(), io.StringIO()
        try:
            with contextlib.redirect_stdout(out), contextlib.redirect_stderr(err):
                try:
                    code = cs.main(argv)
                except SystemExit as e:
                    code = e.code if isinstance(e.code, int) else 1
                    err.write(str(e.code))
        finally:
            if env_old is None:
                os.environ.pop("CATALOG_SIGNING_KEY", None)
            else:
                os.environ["CATALOG_SIGNING_KEY"] = env_old
        return code, out.getvalue(), err.getvalue()

    b64seed = base64.b64encode(seed).decode()
    check(run(["sign", str(cat), str(sigf)])[0] != 0, "sign without a key fails")
    code, out, _ = run(["sign", str(cat), str(sigf)], b64seed)
    check(code == 0 and sigf.exists(), "sign with an empty keys file")
    check(b64seed not in out and b64seed not in sigf.read_text(), "the private key is never printed")
    check(run(["verify", str(cat), str(sigf)])[0] != 0, "verify without any key fails")
    check(run(["verify", str(cat), str(sigf), "--key", line])[0] == 0, "verify with --key")
    keys.write_text(line + "\n", encoding="utf-8")
    check(run(["keys"])[1].strip() == "1", "keys counts 1")
    check(run(["verify", str(cat), str(sigf)])[0] == 0, "verify with the keys file")
    cat.write_bytes(catalog.replace(b"4.7", b"4.8"))
    check(run(["verify", str(cat), str(sigf)])[0] == 1, "a changed catalog is refused")
    cat.write_bytes(catalog)
    other = base64.b64encode(bytes.fromhex(VECTORS[1][0])).decode()
    check(run(["sign", str(cat), str(sigf)], other)[0] != 0, "sign with a key the Hub does not know fails")
    code, out, _ = run(["public"], b64seed)
    check(code == 0 and out.strip() == line, "public prints the public line")

    # a real ssh-keygen key, as Christos makes it
    if shutil.which("ssh-keygen"):
        kf = tmp / "null-jsfx-catalog"
        subprocess.run(["ssh-keygen", "-q", "-t", "ed25519", "-N", "", "-C", "null-jsfx-catalog", "-f", str(kf)], check=True)
        text = kf.read_text()
        publine = (tmp / "null-jsfx-catalog.pub").read_text().strip()
        s = cs.seed_from_text(text)
        check(cs.public_line(cs.public_key(s)) == publine, "ssh-keygen key: same public line")
        keys.write_text(publine + "\n", encoding="utf-8")
        check(run(["sign", str(cat), str(sigf)], text)[0] == 0, "sign with the ssh-keygen key")
        check(run(["verify", str(cat), str(sigf)])[0] == 0, "verify the ssh-keygen signature")
        enc = tmp / "with-pass"
        subprocess.run(["ssh-keygen", "-q", "-t", "ed25519", "-N", "secret-words", "-f", str(enc)], check=True)
        try:
            cs.seed_from_text(enc.read_text())
            check(False, "a key with a passphrase is accepted")
        except ValueError:
            pass
    else:
        print("note: ssh-keygen not installed, the OpenSSH key test was skipped")

if fails:
    print(f"{fails} check(s) failed")
    sys.exit(1)
print("catalog_sign: all checks passed")
