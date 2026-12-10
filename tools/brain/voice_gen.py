import random, re, sys

random.seed(64)
TARGET = 300

SLOTS = {
    "place": ["zero page", "stack", "frame buffer", "keyboard buffer", "boot sector", "Core Room",
              "interrupt table", "free list", "heap", "cache", "disk directory", "character ROM"],
    "chip": ["6502", "65C816", "Z80", "6510", "68000", "SID chip", "VIC-II", "ULA", "6522 VIA"],
    "machine": ["Apple II", "Apple IIe", "Apple IIc", "Apple IIGS", "BBC Micro", "Acorn Electron",
                "ZX Spectrum", "ZX81", "Commodore 64", "VIC-20", "Amstrad CPC", "Dragon 32", "Oric-1",
                "Atari 800", "MSX", "Sinclair QL", "Amiga", "Atari ST", "TRS-80"],
    "part": ["capacitor", "resistor", "diode", "transistor", "crystal", "voltage regulator", "ribbon cable",
             "edge connector", "EPROM", "solder joint", "keyboard membrane", "tape head", "heat sink", "fuse"],
    "opcode": ["LDA", "STA", "JMP", "JSR", "RTS", "NOP", "BRK", "BNE", "INX", "PHA", "TAX", "CLC"],
}

def fill(s):
    return re.sub(r"\{(\w+)\}", lambda m: random.choice(SLOTS[m.group(1)]), s)

def fix_articles(s):
    def rep(m):
        art, word = m.group(1), m.group(2)
        if word.upper() in ("ULA", "ONE") or word.startswith("U"):
            return m.group(0)
        return ("an " if art == "a" else "An ") + word
    return re.sub(r"\b([Aa]) ([AEIOaeio]\w*|EPROM|MSX)", rep, s)

CATS = {}
def cat(name, openers, tails, lines):
    CATS[name] = (openers, tails, [l.strip() for l in lines.strip().splitlines() if l.strip()])

exec(open(sys.argv[1] if len(sys.argv) > 1 else "tools/brain/voice_lines.py").read())

def first_word(s):
    return re.sub(r"[^a-z]", "", s.split()[0].lower())

out = ["# Write one character line per line below. Lines starting with # are ignored.",
       "# Little Code Person: voice lines. Sections are by mood.",
       "# Hand-written lines, plus mixes of them with set openers, endings and swapped retro words.",
       ""]
total = 0
for name, (openers, tails, cores) in CATS.items():
    seen, picked = set(), []
    pools = []
    for c in cores:
        cands = []
        has_slot = "{" in c
        for _ in range(6 if has_slot else 1):
            cands.append(fill(c))
        for o in openers:
            if first_word(o) != first_word(c):
                cands.append(o + " " + fill(c))
        for t in tails:
            if t.rstrip(".!?").lower() not in c.lower():
                cands.append(fill(c) + " " + t)
        for o in openers:
            for t in tails:
                if first_word(o) != first_word(c) and o.rstrip(".!?").lower() != t.rstrip(".!?").lower() \
                        and t.rstrip(".!?").lower() not in c.lower():
                    cands.append(o + " " + fill(c) + " " + t)
        base = cands[: (6 if has_slot else 1)]
        rest = cands[len(base):]
        random.shuffle(rest)
        pools.append(base + rest)
    # bare lines first, then round-robin variants
    i = 0
    while len(picked) < TARGET and any(pools):
        for p in pools:
            if not p:
                continue
            line = fix_articles(p.pop(0))
            if line not in seen:
                seen.add(line); picked.append(line)
            if len(picked) >= TARGET:
                break
        i += 1
    random.shuffle(picked)
    out.append(f"# ===== {name} ({len(picked)} lines, {len(cores)} written) =====")
    out.extend(picked)
    out.append("")
    total += len(picked)
    print(name, len(cores), len(picked))

open(sys.argv[2] if len(sys.argv) > 2 else "work/brain/lines.txt", "w").write("\n".join(out))
print("total", total)
