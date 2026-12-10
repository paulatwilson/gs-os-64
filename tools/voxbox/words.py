#!/usr/bin/env python3
"""VoxBox's word list, made from Britfone (userland/third_party/britfone, MIT
licence, Jose Llarena 2017): British English pronunciations, 16,000 words.

    python3 tools/voxbox/words.py OUT

Each line of OUT is a word, a tab, and its phonemes as voxbox.h writes them
(a 1 after a stressed vowel), sorted by the word's bytes so VoxBox can find
one by halving (voxtext.h, vox_use_words). Where Britfone gives a word
several ways, the first with a stress is taken. Words with anything but letters and
apostrophes are left out."""
import re, sys

SOUNDS = {
    'iː': 'IY', 'i': 'IY', 'ɪ': 'IH', 'ɛ': 'EH', 'æ': 'AE', 'ɐ': 'AH', 'ɑː': 'AA', 'ɒ': 'OH', 'ɔː': 'AO',
    'ʊ': 'UH', 'uː': 'UW', 'ɜː': 'ER', 'ə': 'AX', 'eɪ': 'EY', 'aɪ': 'AY', 'ɔɪ': 'OY', 'aʊ': 'AW',
    'əʊ': 'OW', 'ɪə': 'IA', 'ɛə': 'EA', 'ʊə': 'UA',
    'p': 'P', 'b': 'B', 't': 'T', 'd': 'D', 'k': 'K', 'g': 'G', 'f': 'F', 'v': 'V', 'θ': 'TH', 'ð': 'DH',
    's': 'S', 'z': 'Z', 'ʃ': 'SH', 'ʒ': 'ZH', 'h': 'HH', 'm': 'M', 'n': 'N', 'ŋ': 'NG', 'l': 'L', 'ɹ': 'R',
    'w': 'W', 'j': 'Y', 'tʃ': 'CH', 'dʒ': 'JH',
}

words = {}
for line in open('userland/third_party/britfone/britfone.main.3.0.1.csv', encoding='utf-8'):
    word, _, said = line.strip().partition(', ')
    word = re.sub(r'\(\d+\)$', '', word).lower()
    # The first way that has a stress: a word said on its own. Britfone puts
    # weak ways first for some ("just" as "jst"); VoxBox's own short list
    # has the small words it says weakly.
    if not re.fullmatch(r"[a-z][a-z']*", word) or (word in words and '1' in words[word]):
        continue
    out = []
    for sound in said.split():
        stress = sound[0] == 'ˈ'                # ˌ, the lighter stress, is left unstressed
        code = SOUNDS.get(sound.lstrip('ˈˌ'))
        if code is None:
            sys.exit(f'{word}: a sound this script does not know: {sound}')
        out.append(code + ('1' if stress else ''))
    words[word] = ' '.join(out)

with open(sys.argv[1], 'wb') as f:
    for word in sorted(words, key=lambda w: w.encode()):
        f.write(f'{word}\t{words[word]}\n'.encode())
print(f'{len(words)} words')
