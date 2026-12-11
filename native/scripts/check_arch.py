#!/usr/bin/env python3
"""Check that every VST3, CLAP and LV2 binary of a native package is built for the CPU the
package is named for, and that each VST3 bundle keeps it in the folder that CPU needs.

    check_arch.py <dist or package dir> --os Windows|Linux --arch x64|arm64

Release 4.2.2's Windows-ARM64 package held x64 binaries in Contents/x86_64-win (Git Bash on
Windows on Arm runs emulated and reported AMD64, 2026-12-08), and nothing failed until a
validator ran on an ARM64 runner. This check runs right after the build, on every OS but
macOS (universal), and fails on the first wrong file. Only the headers are read: the PE
machine field on Windows, the ELF e_machine field on Linux.
"""
import argparse
import pathlib
import struct
import sys

# PE IMAGE_FILE_MACHINE_* and ELF e_machine values
PE_MACHINE = {"x64": 0x8664, "arm64": 0xAA64}
ELF_MACHINE = {"x64": 62, "arm64": 183}
# the VST3 bundle folder (Steinberg's "Plugin Format" page) for each OS and CPU
VST3_DIR = {("Windows", "x64"): "x86_64-win", ("Windows", "arm64"): "arm64-win",
            ("Linux", "x64"): "x86_64-linux", ("Linux", "arm64"): "aarch64-linux"}


def pe_machine(path):
    with open(path, "rb") as f:
        head = f.read(64)
        if len(head) < 64 or head[:2] != b"MZ":
            return None
        (pe_off,) = struct.unpack_from("<I", head, 0x3C)
        f.seek(pe_off)
        sig = f.read(6)
        if len(sig) < 6 or sig[:4] != b"PE\0\0":
            return None
        return struct.unpack_from("<H", sig, 4)[0]


def elf_machine(path):
    with open(path, "rb") as f:
        head = f.read(20)
    if len(head) < 20 or head[:4] != b"\x7fELF":
        return None
    endian = "<" if head[5] == 1 else ">"
    return struct.unpack_from(endian + "H", head, 18)[0]


def binaries(root, os_name):
    """(kind, bundle, binary path) of every plugin under root."""
    ext = ".dll" if os_name == "Windows" else ".so"
    for bundle in sorted(root.rglob("*.clap")):
        # a CLAP is one file on Windows and Linux
        if bundle.is_file():
            yield "CLAP", bundle, bundle
    for bundle in sorted(root.rglob("*.vst3")):
        if bundle.is_dir():
            files = [p for p in (bundle / "Contents").rglob("*") if p.is_file() and p.suffix in (".vst3", ".so")]
            if not files:
                yield "VST3", bundle, None
            for p in files:
                yield "VST3", bundle, p
    for bundle in sorted(root.rglob("*.lv2")):
        if bundle.is_dir():
            for p in sorted(bundle.glob("*" + ext)):
                yield "LV2", bundle, p


def main():
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("root", type=pathlib.Path)
    ap.add_argument("--os", required=True, choices=["Windows", "Linux"])
    ap.add_argument("--arch", required=True, choices=["x64", "arm64"])
    a = ap.parse_args()

    read = pe_machine if a.os == "Windows" else elf_machine
    want = (PE_MACHINE if a.os == "Windows" else ELF_MACHINE)[a.arch]
    want_dir = VST3_DIR[(a.os, a.arch)]
    counts, bad = {}, []
    for kind, bundle, path in binaries(a.root, a.os):
        if path is None:
            bad.append(f"{bundle}: VST3 bundle without a binary")
            continue
        m = read(path)
        if m != want:
            bad.append(f"{path}: machine {m if m is None else hex(m)}, want {hex(want)} ({a.arch})")
        if kind == "VST3" and path.parent.name != want_dir:
            bad.append(f"{path}: in Contents/{path.parent.name}, want Contents/{want_dir}")
        counts[kind] = counts.get(kind, 0) + 1
    if not counts.get("CLAP") or not counts.get("VST3"):
        bad.append(f"no plugins found under {a.root} (found {counts})")
    if bad:
        print(f"check_arch: {len(bad)} problem(s) for {a.os} {a.arch}:", file=sys.stderr)
        for b in bad[:20]:
            print("  " + b, file=sys.stderr)
        sys.exit(1)
    print(f"check_arch: {a.os} {a.arch}: " + ", ".join(f"{n} {k}" for k, n in sorted(counts.items()))
          + f" binaries, all {hex(want)}, VST3 in Contents/{want_dir}")


if __name__ == "__main__":
    main()
