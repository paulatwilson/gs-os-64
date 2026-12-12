#!/usr/bin/env python3
"""British phonemes for tiny-voca, from Britfone (non-rhotic, MIT licence).

    python3 brit_phonemes.py "Some words to try."     show the phonemes
    python3 brit_phonemes.py --file book.txt          list words it can't find

phonemize(text) gives the same Phonemized as tiny_voca.text, so training
data can be prepared with British phonemes in place of American ones.

tiny-voca has 76 fixed sounds. British sounds it lacks borrow a symbol it
has (below, TO_TINY). The symbol is only a label: training on British
voices teaches the model what it should sound like. Keeping the 76 means
we can start from tiny-voca's own weights and its aligner still works.

Fixing a word: add a line to brit_fixes.txt (word, then its sounds the way
Britfone writes them), or write the sounds in the text in [brackets]:
"I live on the Isle of [w ˈaɪ t]."
"""
import re, sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]
sys.path.insert(0, str(HERE / "tiny-voca" / "src"))
try:
    from tiny_voca import text as tv  # noqa: E402
except ImportError:  # no PyTorch here: load just the text part
    import importlib.util
    _spec = importlib.util.spec_from_file_location("tiny_voca_text", HERE / "tiny-voca/src/tiny_voca/text.py")
    tv = importlib.util.module_from_spec(_spec)
    _spec.loader.exec_module(tv)

BRITFONE = ROOT / "userland/third_party/britfone/britfone.main.3.0.1.csv"
FIXES = HERE / "brit_fixes.txt"

# Britfone sound -> tiny-voca symbol. Everything else is the same symbol.
TO_TINY = {
    "ɒ": "ɔ",     # LOT (tiny-voca's American voices hardly use ɔ)
    "əʊ": "oʊ",   # GOAT
    "ɛə": "ɛɹ",   # SQUARE, said without the r
    "ɪə": "iə",   # NEAR
    "ʊə": "ʊɹ",   # CURE, said without the r
    "ɐ": "ʌ",     # STRUT
    "g": "ɡ",
}
# Small words said weakly in running speech: Britfone lists the weak way first.
WEAK = {"a", "an", "and", "are", "as", "at", "can", "for", "had", "has", "have", "her",
        "his", "of", "than", "the", "them", "to", "was", "you", "your"}
VOWEL_START = re.compile(r"[aeiou]")


def parse(said):
    """'h ˈɛə' -> [('ɛɹ', 1), ...] in tiny-voca symbols."""
    out = []
    for sound in said.split():
        stress = 1 if sound[0] == "ˈ" else 2 if sound[0] == "ˌ" else 0
        sound = sound.lstrip("ˈˌ")
        sound = TO_TINY.get(sound, sound)
        if sound not in tv.PHONE_SET:
            raise ValueError(f"not a sound tiny-voca knows: {sound}")
        out.append((sound, stress))
    return out


def load():
    words, ways = {}, {}
    for line in open(BRITFONE, encoding="utf-8"):
        word, _, said = line.strip().partition(", ")
        word = re.sub(r"\(\d+\)$", "", word).lower()
        ways.setdefault(word, []).append(said)
    for word, said in ways.items():
        if word in WEAK:
            pick = said[0]
        else:
            pick = next((s for s in said if "ˈ" in s), said[0])
        words[word] = parse(pick)
    if FIXES.exists():
        for line in open(FIXES, encoding="utf-8"):
            line = line.split("#")[0].strip()
            if line:
                word, said = line.split(None, 1)
                words[word.lower()] = parse(said)
    return words


WORDS = load()


def american(word):
    """Last resort for a word Britfone lacks: tiny-voca's own American
    phonemiser, with the r taken out where British drops it. None if the
    phonemiser isn't installed."""
    import os
    os.environ.setdefault("DIZIONE_DATA", str(HERE / "tiny-voca/weights/phonemizer"))
    try:
        units = [u for w in tv._dizione().pieces(word) if not w[0] for u in w[1]][0]
    except Exception:
        return None
    swap = {"ɑːɹ": "ɑː", "ɔːɹ": "ɔː", "oːɹ": "ɔː", "ɚ": "ə", "ɪɹ": "iə", "aɪɚ": "aɪə", "oʊ": "oʊ"}
    out = []
    for i, (p, s) in enumerate(units):
        if p == "ɹ" and (i + 1 == len(units) or units[i + 1][0] not in tv.VOWEL_SET):
            continue
        out.append((swap.get(p, p), s))
    return out


SIBILANT = ("s", "z", "ʃ", "ʒ", "tʃ", "dʒ")
CONTRACTIONS = {"n't": [("n", 0), ("t", 0)], "'m": [("m", 0)], "'ve": [("v", 0)],
                "'ll": [("l", 0)], "'re": [("ə", 0)], "'d": [("d", 0)]}
ONES = "zero one two three four five six seven eight nine ten eleven twelve thirteen fourteen fifteen sixteen seventeen eighteen nineteen".split()
TENS = "_ _ twenty thirty forty fifty sixty seventy eighty ninety".split()


def number_words(n):
    if n < 20:
        return ONES[n]
    if n < 100:
        return TENS[n // 10] + ("" if n % 10 == 0 else " " + ONES[n % 10])
    if n < 1000:
        rest = n % 100
        return ONES[n // 100] + " hundred" + ("" if rest == 0 else " and " + number_words(rest))
    if n < 1000000:
        rest = n % 1000
        joiner = " and " if 0 < rest < 100 else " "
        return number_words(n // 1000) + " thousand" + ("" if rest == 0 else joiner + number_words(rest))
    return " ".join(ONES[int(d)] for d in str(n))


def ends_s(stem):
    last = stem[-1][0]
    return stem + ([("ɪ", 0), ("z", 0)] if last in SIBILANT else
                   [("s", 0)] if last in tv.VOICELESS else [("z", 0)])


def ends_ed(stem):
    last = stem[-1][0]
    return stem + ([("ɪ", 0), ("d", 0)] if last in ("t", "d") else
                   [("t", 0)] if last in tv.VOICELESS else [("d", 0)])


def stems(base):
    """Ways the word may have been spelt before an ending was added."""
    yield base
    yield base + "e"                              # hope -> hoping
    if len(base) > 2 and base[-1] == base[-2]:
        yield base[:-1]                           # stop -> stopping
    if base.endswith("i"):
        yield base[:-1] + "y"                     # cry -> cried


def find_stem(base, vowel_next):
    for stem in stems(base):
        if stem in WORDS:
            sounds = list(WORDS[stem])
            # tremble + ing: the l takes the ending, "trem-bling", not "trem-bel-ing"
            if vowel_next and stem.endswith("le") and len(sounds) > 2 and sounds[-2][0] == "ə" and sounds[-1][0] == "l":
                del sounds[-2]
            return sounds
    return None


# Endings tried on a word Britfone lacks: (spelling, how to add the sound).
ENDINGS = (
    ("'s", ends_s), ("s'", lambda st: st), ("es", ends_s), ("s", ends_s),
    ("ed", ends_ed), ("d", ends_ed),
    ("ing", lambda st: st + [("ɪ", 0), ("ŋ", 0)]),
    ("ly", lambda st: st + [("l", 0), ("i", 0)]),
    ("ily", lambda st: st + [("ɪ", 0), ("l", 0), ("i", 0)]),
    ("ness", lambda st: st + [("n", 0), ("ə", 0), ("s", 0)]),
    ("ers", lambda st: st + [("ə", 0), ("z", 0)]),
    ("er", lambda st: st + [("ə", 0)]),
    ("est", lambda st: st + [("ɪ", 0), ("s", 0), ("t", 0)]),
    ("ful", lambda st: st + [("f", 0), ("ə", 0), ("l", 0)]),
)


def word_sounds(word, following=""):
    """Sounds for one word, or None: the word itself, then a known word
    with an ending, a contraction, a number or a hyphenated pair."""
    w = re.sub(r"[^a-z0-9'\-]", "", word.lower()).strip("'-")
    if not w:
        return []
    if w == "the" and VOWEL_START.match(following.lower().lstrip("_\"'")):
        return [("ð", 0), ("i", 0)]
    if w in WORDS:
        return WORDS[w]
    if w.isdigit() and len(w) == 4 and 1100 <= int(w) <= 1999 and w[2] != "0":
        said = number_words(int(w[:2])) + " " + number_words(int(w[2:]))   # a year
        return [u for part in said.split() for u in WORDS[part]]
    if w.isdigit():
        return [u for part in number_words(int(w)).split() for u in WORDS[part]]
    for spelling, sound in CONTRACTIONS.items():
        if w.endswith(spelling) and w[:-len(spelling)] in WORDS:
            return WORDS[w[:-len(spelling)]] + sound
    if "-" in w:
        parts = [word_sounds(p) for p in w.split("-") if p]
        if parts and all(parts):
            return [u for p in parts for u in p]
    for spelling, add in ENDINGS:
        if w.endswith(spelling) and len(w) > len(spelling) + 1:
            stem = find_stem(w[:-len(spelling)], spelling[0] in "eiy")
            if stem:
                return add(stem)
    return None


def pieces(text):
    """Text -> tiny-voca pieces: (True, mark) or (False, [word units...])."""
    out, missing = [], []
    for bit in re.split(r"(\[[^\]]*\])", text):
        if bit.startswith("["):
            try:  # sounds written by hand; if not, ordinary words in brackets
                out.append((False, [parse(bit[1:-1])]))
                continue
            except ValueError:
                bit = bit[1:-1]
        if not bit.strip():
            continue
        for punctuation, piece in tv.chunks(tv.normalize_text(bit)):
            if punctuation:
                out.append((True, piece))
                continue
            tokens = piece.split()
            units = []
            for i, token in enumerate(tokens):
                following = tokens[i + 1] if i + 1 < len(tokens) else ""
                sounds = word_sounds(token, following)
                if sounds is None:
                    sounds = american(token)
                if sounds == []:
                    continue
                if sounds is None:
                    missing.append(token)
                    sounds = [("<unk>", 0)]
                units.append(sounds)
            out.append((False, units))
    return out, missing


def phonemize(text):
    """Like tiny_voca.text.phonemize, in British. Raises on a word it can't say."""
    found, missing = pieces(text)
    if missing:
        raise KeyError(f"no British phonemes for: {' '.join(missing)} (add them to brit_fixes.txt)")
    return tv.tokenize(found)


def show(text):
    found, missing = pieces(text)
    for punctuation, value in found:
        if punctuation:
            print(value)
        else:
            for word in value:
                print(" ".join(("ˈ" if s == 1 else "ˌ" if s == 2 else "") + p for p, s in word))
    if missing:
        print("not found:", " ".join(missing))


if __name__ == "__main__":
    if sys.argv[1:2] == ["--file"]:
        from collections import Counter
        miss = Counter()
        for line in open(sys.argv[2], encoding="utf-8"):
            miss.update(pieces(line)[1])
        for word, n in miss.most_common():
            print(n, word)
    else:
        show(" ".join(sys.argv[1:]) or "The quick brown fox.")
