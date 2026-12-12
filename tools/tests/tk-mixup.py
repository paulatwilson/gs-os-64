#!/usr/bin/env python3
"""Mixed-up copies of Tinker files, for testing a checker.

    tk-mixup.py SEED FOLDER COUNT FILE...

Writes COUNT copies into FOLDER/N/, each one of FILES with one to three
small changes that mostly still read but slip on types: a name swapped
for another from the same file, a number for a string, let for const, a
return taken out, an operator changed, a type's name changed, and so on.
Each copy keeps its file's name, and FOLDER/names.txt lists them, a line
each: the copy, then | and the file it came from.
"""
import os
import random
import re
import sys

TOKEN = re.compile(r'"(?:[^"\\\n]|\\.)*"|[A-Za-z_][A-Za-z0-9_]*|\d+(?:\.\d+)?|==|!=|<=|>=|&&|\|\||\?\?|\?\.|[-+*/%<>!]')
TYPES = ["int", "float", "bool", "string", "bytes", "error", "none", "int[]", "string[]", "Map<string, int>"]
OPS = ["+", "-", "*", "/", "%", "<", ">", "==", "!=", "&&", "||", "??", "<=", ">="]
VALUES = ["0", "1.5", "\"x\"", "true", "none", "[]", "{ }", "[1, 2]", "-1", "256", "64"]
WORDS = {"let": "const", "const": "let", "true": "1", "false": "\"no\"", "none": "0", "return": "",
         "break": "", "continue": "", "try": "", "int": "float", "float": "int", "string": "int",
         "bool": "string", "length": "size", "error": "string"}


def mix(text, rng):
    tokens = [m for m in TOKEN.finditer(text)]
    if not tokens:
        return text
    names = sorted({m.group() for m in tokens if re.match(r'[A-Za-z_]', m.group())})
    for _ in range(rng.randint(1, 3)):
        tokens = [m for m in TOKEN.finditer(text)]
        if not tokens:
            break
        m = rng.choice(tokens)
        word = m.group()
        kind = rng.random()
        if word in WORDS and kind < 0.5:
            new = WORDS[word]
        elif re.match(r'[A-Za-z_]', word):
            if kind < 0.7 and names:
                new = rng.choice(names)
            elif kind < 0.85:
                new = rng.choice(VALUES)
            else:
                new = word + rng.choice([".length", "[0]", "()", ".x", " ?? 0"])
        elif word[0] == '"':
            new = rng.choice(VALUES)
        elif word[0].isdigit():
            new = rng.choice(VALUES)
        else:
            new = rng.choice(OPS)
        if rng.random() < 0.1:
            new = rng.choice(TYPES)
        text = text[:m.start()] + new + text[m.end():]
    return text


def main():
    if len(sys.argv) < 5:
        print(__doc__)
        sys.exit(2)
    seed, folder, count = int(sys.argv[1]), sys.argv[2], int(sys.argv[3])
    files = sys.argv[4:]
    rng = random.Random(seed)
    texts = []
    for f in files:
        with open(f, encoding="utf-8", errors="replace") as fh:
            texts.append((f, fh.read()))
    out = []
    for n in range(1, count + 1):
        f, text = rng.choice(texts)
        place = os.path.join(folder, str(n))
        os.makedirs(place, exist_ok=True)
        path = os.path.join(place, os.path.basename(f))
        with open(path, "w", encoding="utf-8") as fh:
            fh.write(mix(text, rng))
        out.append(path + "|" + f)
    with open(os.path.join(folder, "names.txt"), "w") as fh:
        fh.write("\n".join(out) + "\n")


main()
