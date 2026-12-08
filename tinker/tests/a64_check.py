#!/usr/bin/env python3
"""Checks Tinker's instruction writer against clang's assembler.

Run from the folder holding a64_list.s and a64_list.bin (made by
a64_list): clang assembles the text, and every instruction must match
ours, byte for byte. Usage: a64_check.py CLANG OBJCOPY
"""
import subprocess
import sys

clang, objcopy = sys.argv[1], sys.argv[2]
subprocess.run([clang, "--target=aarch64-none-elf", "-c", "a64_list.s", "-o", "a64_list.o"], check=True)
subprocess.run([objcopy, "-O", "binary", "--only-section=.text", "a64_list.o", "a64_clang.bin"], check=True)

ours = open("a64_list.bin", "rb").read()
theirs = open("a64_clang.bin", "rb").read()

lines = [l.strip() for l in open("a64_list.s") if l.strip() and l.strip() != ".text" and not l.strip().endswith(":")]

bad = 0
for i in range(0, max(len(ours), len(theirs)), 4):
    a, b = ours[i:i + 4], theirs[i:i + 4]
    if a != b:
        bad += 1
        what = lines[i // 4] if i // 4 < len(lines) else "?"
        print(f"instruction {i // 4}: ours {a.hex()} clang {b.hex()}  ({what})")
        if bad > 20:
            break

if len(ours) != len(theirs):
    print(f"sizes differ: ours {len(ours)} bytes, clang {len(theirs)}")
    bad += 1

print(f"{len(ours) // 4} instructions checked, {bad} different")
sys.exit(1 if bad else 0)
