#!/usr/bin/env python3
"""The ed25519 signature of the Hub catalog, NULL-JSFX-Catalog.json (Bible B20, II.4).

The release signs the exact bytes of the catalog with a private key that lives only in the
secret CATALOG_SIGNING_KEY of the GitHub environment "release" (so only a run that Christos
approved can use it). NULL JSFX Hub checks the signature with the public keys in
hub/catalog-keys.txt, built into the app, and refuses a catalog that is not signed by one of
them once that file holds a key.

The key is an ed25519 key made by `ssh-keygen -t ed25519 -N "" -C null-jsfx-catalog -f <file>`
(on Windows 10/11, Linux and macOS without installing anything): the secret holds the whole
private key file, the public key goes into hub/catalog-keys.txt as `ssh-ed25519 AAAA...`.
A base64 32-byte seed works as the private key too (tests).

Python's standard library only: the ed25519 code is the reference implementation of RFC 8032,
section 6 (slow, but a release signs one small file). The private key is never printed.

Usage:
  catalog_sign.py sign <catalog> <sig>      key from $CATALOG_SIGNING_KEY; checks the result
                                            against hub/catalog-keys.txt when it holds keys
  catalog_sign.py verify <catalog> <sig>    against hub/catalog-keys.txt (or --key <public>)
  catalog_sign.py public                    the public key line of $CATALOG_SIGNING_KEY
  catalog_sign.py keys                      how many keys hub/catalog-keys.txt holds
"""
import argparse
import base64
import hashlib
import os
import struct
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
KEYS_FILE = ROOT / "hub" / "catalog-keys.txt"
SIG_PREFIX = "ed25519 "

# --- RFC 8032, section 6 -------------------------------------------------------------------
p = 2**255 - 19
L = 2**252 + 27742317777372353535851937790883648493
d = -121665 * pow(121666, p - 2, p) % p
SQRT_M1 = pow(2, (p - 1) // 4, p)


def _sha512(b):
    return hashlib.sha512(b).digest()


def _add(P, Q):
    A, B = (P[1] - P[0]) * (Q[1] - Q[0]) % p, (P[1] + P[0]) * (Q[1] + Q[0]) % p
    C, D = 2 * P[3] * Q[3] * d % p, 2 * P[2] * Q[2] % p
    E, F, G, H = B - A, D - C, D + C, B + A
    return (E * F % p, G * H % p, F * G % p, E * H % p)


def _mul(s, P):
    Q = (0, 1, 1, 0)
    while s > 0:
        if s & 1:
            Q = _add(Q, P)
        P = _add(P, P)
        s >>= 1
    return Q


def _equal(P, Q):
    return (P[0] * Q[2] - Q[0] * P[2]) % p == 0 and (P[1] * Q[2] - Q[1] * P[2]) % p == 0


def _recover_x(y, sign):
    if y >= p:
        return None
    x2 = (y * y - 1) * pow(d * y * y + 1, p - 2, p)
    if x2 == 0:
        return None if sign else 0
    x = pow(x2, (p + 3) // 8, p)
    if (x * x - x2) % p != 0:
        x = x * SQRT_M1 % p
    if (x * x - x2) % p != 0:
        return None
    if (x & 1) != sign:
        x = p - x
    return x


_gy = 4 * pow(5, p - 2, p) % p
_gx = _recover_x(_gy, 0)
G = (_gx, _gy, 1, _gx * _gy % p)


def _compress(P):
    zinv = pow(P[2], p - 2, p)
    x, y = P[0] * zinv % p, P[1] * zinv % p
    return int.to_bytes(y | ((x & 1) << 255), 32, "little")


def _decompress(s):
    if len(s) != 32:
        return None
    y = int.from_bytes(s, "little")
    sign = y >> 255
    y &= (1 << 255) - 1
    x = _recover_x(y, sign)
    return None if x is None else (x, y, 1, x * y % p)


def _expand(seed):
    if len(seed) != 32:
        raise ValueError("an ed25519 private key is 32 bytes")
    h = _sha512(seed)
    a = int.from_bytes(h[:32], "little")
    a &= (1 << 254) - 8
    a |= 1 << 254
    return a, h[32:]


def public_key(seed):
    a, _ = _expand(seed)
    return _compress(_mul(a, G))


def sign(seed, msg):
    a, prefix = _expand(seed)
    A = _compress(_mul(a, G))
    r = int.from_bytes(_sha512(prefix + msg), "little") % L
    R = _compress(_mul(r, G))
    h = int.from_bytes(_sha512(R + A + msg), "little") % L
    s = (r + h * a) % L
    return R + int.to_bytes(s, 32, "little")


def verify(public, msg, signature):
    if len(public) != 32 or len(signature) != 64:
        return False
    A = _decompress(public)
    R = _decompress(signature[:32])
    if A is None or R is None:
        return False
    s = int.from_bytes(signature[32:], "little")
    if s >= L:
        return False
    h = int.from_bytes(_sha512(signature[:32] + public + msg), "little") % L
    return _equal(_mul(s, G), _add(R, _mul(h, A)))


# --- keys ----------------------------------------------------------------------------------
def _ssh_string(b, i):
    (n,) = struct.unpack(">I", b[i:i + 4])
    return b[i + 4:i + 4 + n], i + 4 + n


def seed_from_text(text):
    """The 32-byte seed of an OpenSSH ed25519 private key file, or of a base64 seed."""
    text = text.strip()
    if "BEGIN OPENSSH PRIVATE KEY" in text:
        body = "".join(l for l in text.splitlines() if l and not l.startswith("-----"))
        b = base64.b64decode(body)
        magic = b"openssh-key-v1\0"
        if not b.startswith(magic):
            raise ValueError("not an OpenSSH private key")
        i = len(magic)
        cipher, i = _ssh_string(b, i)
        _kdf, i = _ssh_string(b, i)
        _kdfopts, i = _ssh_string(b, i)
        if cipher != b"none":
            raise ValueError("the key has a passphrase: make it with ssh-keygen -N \"\"")
        (count,) = struct.unpack(">I", b[i:i + 4])
        i += 4
        if count != 1:
            raise ValueError("the key file holds more than one key")
        _pub, i = _ssh_string(b, i)
        priv, _ = _ssh_string(b, i)
        j = 8  # two check integers
        kind, j = _ssh_string(priv, j)
        if kind != b"ssh-ed25519":
            raise ValueError(f"not an ed25519 key ({kind.decode(errors='replace')})")
        pub, j = _ssh_string(priv, j)
        both, j = _ssh_string(priv, j)
        seed = both[:32]
        if public_key(seed) != pub:
            raise ValueError("the key file is damaged (its public key does not match)")
        return seed
    seed = base64.b64decode(text)
    if len(seed) != 32:
        raise ValueError("a base64 seed must be 32 bytes")
    return seed


def public_from_line(line):
    """32 bytes from `ssh-ed25519 AAAA... comment`, or from a bare base64 32-byte key."""
    parts = line.split()
    if parts and parts[0] == "ssh-ed25519":
        b = base64.b64decode(parts[1])
        kind, i = _ssh_string(b, 0)
        key, _ = _ssh_string(b, i)
        if kind != b"ssh-ed25519" or len(key) != 32:
            raise ValueError("not an ed25519 public key")
        return key
    key = base64.b64decode(parts[0])
    if len(key) != 32:
        raise ValueError("a public key is 32 bytes")
    return key


def public_line(key, comment="null-jsfx-catalog"):
    blob = struct.pack(">I", 11) + b"ssh-ed25519" + struct.pack(">I", 32) + key
    return f"ssh-ed25519 {base64.b64encode(blob).decode()} {comment}"


def built_in_keys(path=None):
    path = KEYS_FILE if path is None else path
    keys = []
    if path.exists():
        for line in path.read_text(encoding="utf-8").splitlines():
            line = line.strip()
            if line and not line.startswith("#"):
                keys.append(public_from_line(line))
    return keys


def sig_text(signature):
    return SIG_PREFIX + base64.b64encode(signature).decode() + "\n"


def parse_sig(text):
    text = text.strip()
    if not text.startswith(SIG_PREFIX):
        raise ValueError("not a NULL JSFX catalog signature")
    signature = base64.b64decode(text[len(SIG_PREFIX):].strip())
    if len(signature) != 64:
        raise ValueError("a signature is 64 bytes")
    return signature


def _key_from_env():
    text = os.environ.get("CATALOG_SIGNING_KEY", "")
    if not text.strip():
        sys.exit("CATALOG_SIGNING_KEY is not set")
    return seed_from_text(text)


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    sub = ap.add_subparsers(dest="cmd", required=True)
    s = sub.add_parser("sign")
    s.add_argument("catalog")
    s.add_argument("sig")
    v = sub.add_parser("verify")
    v.add_argument("catalog")
    v.add_argument("sig")
    v.add_argument("--key", help="a public key line instead of hub/catalog-keys.txt")
    sub.add_parser("public")
    sub.add_parser("keys")
    a = ap.parse_args(argv)

    if a.cmd == "keys":
        print(len(built_in_keys()))
        return 0
    if a.cmd == "public":
        print(public_line(public_key(_key_from_env())))
        return 0
    if a.cmd == "sign":
        seed = _key_from_env()
        msg = Path(a.catalog).read_bytes()
        signature = sign(seed, msg)
        keys = built_in_keys()
        if keys and public_key(seed) not in keys:
            sys.exit("CATALOG_SIGNING_KEY is not one of the keys in hub/catalog-keys.txt: "
                     "the Hub would refuse this catalog")
        assert verify(public_key(seed), msg, signature)
        Path(a.sig).write_text(sig_text(signature), encoding="ascii")
        print(f"signed {a.catalog} ({len(msg)} bytes) with {public_line(public_key(seed))}")
        return 0
    keys = [public_from_line(a.key)] if a.key else built_in_keys()
    if not keys:
        sys.exit("no public key: hub/catalog-keys.txt is empty and --key was not given")
    msg = Path(a.catalog).read_bytes()
    signature = parse_sig(Path(a.sig).read_text(encoding="ascii"))
    if any(verify(k, msg, signature) for k in keys):
        print(f"{a.catalog}: signature good")
        return 0
    print(f"{a.catalog}: signature BAD", file=sys.stderr)
    return 1


if __name__ == "__main__":
    sys.exit(main())
