# Damaged copies of Tinker files, for tools/tests/tk-reader.sh fuzz: each
# has 1 to 4 changes (bytes cut, a piece of Tinker or a stray byte put in,
# a run of bytes doubled), and is read as a program, or as a library if it
# was one (and one in five of the rest).
#   python3 tk-damage.py SEED FOLDER COUNT FILE...   writes FOLDER/f0.tnkr ...
# and FOLDER/names.txt, one a line.
import random
import sys

seed, folder, count, sources = int(sys.argv[1]), sys.argv[2], int(sys.argv[3]), sys.argv[4:]
random.seed(seed)
pieces = [b"(", b")", b"{", b"}", b"[", b"]", b";", b",", b":", b"`", b"${", b'"', b"\\", b"=>", b"?", b".",
          b"...", b"<", b">", b">>", b"|", b"let ", b"if ", b"function ", b"case ", b"\n", b"/*", b"*/", b"//",
          b"0x", b"1e", b"++", b"'", b"\\u{", b"\xc3\xa9", b"\xff", b"export ", b"type ", b"import ", b"=", b"??",
          b"?.", b"&", b"return "]
names = []
for i in range(count):
    source = random.choice(sources)
    data = bytearray(open(source, "rb").read())
    for _ in range(random.randint(1, 4)):
        kind, at = random.random(), random.randrange(len(data) + 1)
        if kind < 0.35 and data:
            del data[at:at + random.randint(1, 8)]
        elif kind < 0.75:
            data[at:at] = random.choice(pieces)
        else:
            a, b = sorted((at, random.randrange(len(data) + 1)))
            data[a:a] = data[a:min(b, a + 40)]
    ending = ".tnkl" if source.endswith(".tnkl") or random.random() < 0.2 else ".tnkr"
    name = f"{folder}/f{i}{ending}"
    open(name, "wb").write(data)
    names.append(name)
open(f"{folder}/names.txt", "w").write("\n".join(names) + "\n")
