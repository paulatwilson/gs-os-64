#!/usr/bin/env python3
"""Type the Mac's clipboard into GS/OS, running in QEMU.

    make paste                      (the clipboard, British (Mac) keys)
    make paste LAYOUT=us            (if GS/OS is set to another layout)
    python3 tools/paste.py file.bas (a file instead of the clipboard)

`make run` opens a control socket for QEMU (QMP, at build/qmp.sock).
This script connects to it and presses a key for each character, as if
typed on the keyboard, into whatever is in front in GS/OS. It reads the
same layout file as GS/OS (disk/keyboards/<layout>.json), so it knows
which key and Shift or Option make each character. Characters the layout
can't type are left out, and listed at the end.

Standard library only. Ctrl-C stops typing.
"""

import argparse
import json
import os
import socket
import subprocess
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)

# USB key numbers (as in the layout files) to QEMU's key names.
QCODE = {0x28: "ret", 0x2B: "tab", 0x2C: "spc", 0x2D: "minus",
         0x2E: "equal", 0x2F: "bracket_left", 0x30: "bracket_right",
         0x31: "backslash", 0x32: "backslash", 0x33: "semicolon",
         0x34: "apostrophe", 0x35: "grave_accent", 0x36: "comma",
         0x37: "dot", 0x38: "slash", 0x64: "less"}
for i in range(26):
    QCODE[0x04 + i] = chr(ord("a") + i)
for i in range(9):
    QCODE[0x1E + i] = str(i + 1)
QCODE[0x27] = "0"

# Levels in a layout file: plain, Shift, Option, Option-Shift.
MODS = [[], ["shift"], ["alt"], ["alt", "shift"]]


def read_layout(name):
    path = os.path.join(ROOT, "disk", "keyboards", name + ".json")
    with open(path, encoding="utf-8") as f:
        keys = json.load(f)["keys"]
    how = {}
    for code, levels in keys.items():
        usb = int(code, 16)
        if usb not in QCODE:
            continue                       # keypad and others: not needed
        for level, ch in enumerate(levels):
            if isinstance(ch, str) and ch not in how:
                how[ch] = (QCODE[usb], MODS[level])
            elif isinstance(ch, str):
                # Prefer the simplest way (fewest modifiers).
                if len(MODS[level]) < len(how[ch][1]):
                    how[ch] = (QCODE[usb], MODS[level])
    return how


class Qmp:
    def __init__(self, path):
        self.s = socket.socket(socket.AF_UNIX)
        self.s.connect(path)
        self.f = self.s.makefile("rwb")
        self.f.readline()                  # QEMU's greeting
        self.call("qmp_capabilities")

    def call(self, cmd, args=None):
        msg = {"execute": cmd}
        if args:
            msg["arguments"] = args
        self.f.write(json.dumps(msg).encode() + b"\n")
        self.f.flush()
        while True:                        # skip events until the answer
            reply = json.loads(self.f.readline())
            if "return" in reply:
                return
            if "error" in reply:
                raise RuntimeError(reply["error"].get("desc", reply))

    def keys(self, names, down):
        self.call("input-send-event", {"events": [
            {"type": "key", "data": {"down": down,
                                     "key": {"type": "qcode", "data": n}}}
            for n in names]})


def main():
    ap = argparse.ArgumentParser(description="Type the clipboard into GS/OS.")
    ap.add_argument("file", nargs="?", help="a file to type, not the clipboard")
    ap.add_argument("--socket", default=os.path.join(ROOT, "build", "qmp.sock"))
    ap.add_argument("--layout", default="british-mac")
    ap.add_argument("--gap", type=float, default=0.004,
                    help="seconds between keys (default 0.004)")
    ap.add_argument("--line-gap", type=float, default=0.03,
                    help="seconds after each Return (default 0.03)")
    a = ap.parse_args()

    if a.file:
        with open(a.file, encoding="utf-8", errors="replace") as f:
            text = f.read()
    else:
        text = subprocess.run(["pbpaste"], capture_output=True).stdout.decode(
            "utf-8", errors="replace")
    text = text.replace("\r\n", "\n").replace("\r", "\n")
    text = text.replace("\n", "\r")
    # Curly quotes, from Notes or Mail, become plain ones.
    for a_, b_ in (("“", '"'), ("”", '"'), ("‘", "'"), ("’", "'")):
        text = text.replace(a_, b_)
    if not text:
        sys.exit("paste: nothing to type (the clipboard is empty)")

    how = read_layout(a.layout)
    try:
        q = Qmp(a.socket)
    except OSError:
        sys.exit("paste: QEMU isn't running (no %s). Start it with make run."
                 % a.socket)

    missing = set()
    typed = 0
    try:
        for ch in text:
            if ch not in how:
                missing.add(ch)
                continue
            key, mods = how[ch]
            q.keys(mods + [key], True)
            q.keys([key] + mods[::-1], False)
            typed += 1
            time.sleep(a.line_gap if ch == "\r" else a.gap)
    except KeyboardInterrupt:
        print("\npaste: stopped")
    print("paste: typed %d characters" % typed)
    if missing:
        print("paste: left out (not on the keyboard): " +
              " ".join(repr(c) for c in sorted(missing)))


if __name__ == "__main__":
    main()
