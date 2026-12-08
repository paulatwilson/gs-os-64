#!/usr/bin/env python3
"""Compares two GS/OS 64 program files: Tinker's linker against ld.lld.

  link_check.py OURS THEIRS

What's loaded must be the same: the start address, and each loaded part
(its address, flags, size in memory and every byte). Headers that don't
reach memory (section tables, symbols) don't count."""
import struct
import sys


def loaded(path):
    d = open(path, "rb").read()
    entry, phoff = struct.unpack_from("<QQ", d, 24)
    phentsize, phnum = struct.unpack_from("<HH", d, 54)
    parts = []
    for i in range(phnum):
        t, flags, off, vaddr, _, filesz, memsz, _ = struct.unpack_from("<IIQQQQQQ", d, phoff + i * phentsize)
        if t == 1 and memsz:
            parts.append((vaddr, flags, memsz, d[off:off + filesz]))
    return entry, parts


ours, theirs = loaded(sys.argv[1]), loaded(sys.argv[2])
bad = 0
if ours[0] != theirs[0]:
    print(f"start: ours {ours[0]:#x}, ld.lld {theirs[0]:#x}")
    bad += 1
if len(ours[1]) != len(theirs[1]):
    print(f"loaded parts: ours {len(ours[1])}, ld.lld {len(theirs[1])}")
    bad += 1
for a, b in zip(ours[1], theirs[1]):
    if a[:3] != b[:3]:
        print(f"part at {a[0]:#x}: ours {a[0]:#x} flags {a[1]} size {a[2]}, ld.lld {b[0]:#x} flags {b[1]} size {b[2]}")
        bad += 1
    if a[3] != b[3]:
        for i in range(0, max(len(a[3]), len(b[3])), 4):
            if a[3][i:i + 4] != b[3][i:i + 4]:
                print(f"  {a[0] + i:#x}: ours {a[3][i:i+4].hex()} ld.lld {b[3][i:i+4].hex()}")
                bad += 1
                if bad > 20:
                    break
total = sum(len(p[3]) for p in ours[1])
print(f"{total} loaded bytes compared, {bad} differences")
sys.exit(1 if bad else 0)
