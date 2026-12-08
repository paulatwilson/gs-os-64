#!/usr/bin/env python3
"""Tinker's linker: mistakes are refused with a clear message, and
damaged files never crash it.

  link_tests.py TKLINK CLANG WORKDIR [OBJECT_OR_LIBRARY...]

1. Small assembly programs with a known mistake: each must fail with the
   expected words.
2. Damaged copies of the given object files and libraries (bytes changed,
   cut short): each must be refused or linked; the linker is built with
   the address checker, so any bad read or write stops it, and that
   counts as a failure."""
import os
import random
import subprocess
import sys

tklink, clang, work = sys.argv[1], sys.argv[2], sys.argv[3]
samples = sys.argv[4:]
os.makedirs(work, exist_ok=True)


def obj(name, text):
    s = os.path.join(work, name + ".s")
    o = os.path.join(work, name + ".o")
    open(s, "w").write(text)
    subprocess.run([clang, "--target=aarch64-none-elf", "-c", s, "-o", o], check=True)
    return o


def link(*files, extra=()):
    r = subprocess.run([tklink, *extra, "-o", os.path.join(work, "out.elf"), *files],
                       capture_output=True, text=True, errors="replace")
    return r.returncode, r.stderr


start = obj("start", ".section .text.start,\"ax\"\n.global _start\n_start: bl helper\n ret\n")
helper = obj("helper", ".text\n.global helper\nhelper: ret\n")
weak = obj("weak", ".text\n.weak helper\nhelper: nop\n ret\n")
cases = [
    ("undefined name", [start], "undefined: helper (used by"),
    ("defined twice", [start, helper, helper], "helper is defined twice"),
    ("no start", [helper], "no _start to start from"),
    ("32-bit address too big", ["-all", obj("abs32", ".text\n.global _start\n_start: ret\n.data\n.word _start\n")],
     "a 32-bit address can't hold"),
    ("misaligned load", [obj("align", ".text\n.global _start\n_start: adrp x0, v\n ldr x0, [x0, :lo12:v]\n ret\n"
                             ".data\n.byte 1\n.global v\nv: .xword 2\n")], "isn't aligned"),
    ("an init_array", [obj("init", ".text\n.global _start\n_start: ret\n"
                           ".section .init_array,\"aw\",@init_array\n.xword _start\n")], "of a kind we don't load"),
    ("not an object", [os.path.join(work, "start.s")], "not a 64-bit ELF file"),
]
bad = 0
for what, files, expect in cases:
    flags = tuple(f for f in files if f.startswith("-"))
    code, err = link(*[f for f in files if not f.startswith("-")], extra=flags)
    if code != 1 or expect not in err or "ERROR" in err:
        print(f"FAIL {what}: exit {code}, {err.strip()}")
        bad += 1
    else:
        print(f"ok   {what}: {err.strip()}")

# A weak name is used only when nothing strong defines it.
for what, files in (("weak alone", [start, weak]), ("weak and strong", [start, weak, helper]),
                    ("strong and weak", [start, helper, weak])):
    code, err = link(*files)
    print(("ok  " if code == 0 else "FAIL"), what, err.strip())
    bad += code != 0

# Damaged files.
rng = random.Random(1)
runs = refused = 0
for path in samples:
    data = open(path, "rb").read()
    for _ in range(int(os.environ.get("ROUNDS", "150"))):
        d = bytearray(data)
        how = rng.random()
        if how < 0.15:
            d = d[:rng.randrange(len(d))]
        else:
            for _ in range(rng.randint(1, 8)):
                # Aim at the headers and tables now and then, where damage matters most.
                at = rng.randrange(min(len(d), 256)) if rng.random() < 0.3 else rng.randrange(len(d))
                d[at] = rng.randrange(256)
        damaged = os.path.join(work, "damaged" + os.path.splitext(path)[1])
        open(damaged, "wb").write(d)
        code, err = link(start, helper, damaged, extra=("-all",))
        runs += 1
        if code not in (0, 1) or "Sanitizer" in err or "runtime error" in err:
            print(f"FAIL damaged {path}: exit {code}\n{err[:2000]}")
            bad += 1
            break
        refused += code == 1
print(f"{runs} damaged files: {refused} refused, {runs - refused} linked, none crashed" if not bad else "")
print("all passed" if not bad else f"{bad} failed")
sys.exit(1 if bad else 0)
