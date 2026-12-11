#!/usr/bin/env python3
"""Check labelled situation data and optionally print it grouped for review."""
import argparse
import collections
import json
import re
from pathlib import Path
from focus import WORK, PATTERN, examples, sha, spm


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('--review', action='store_true', help='print each example grouped by mood and situation')
    args = p.parse_args()
    source = WORK / 'lines-situations.txt'
    provenance = json.loads((WORK / 'npc/situations/tokenizer-provenance.json').read_text())
    if provenance['sources']['lines-situations.txt'] != sha(source):
        raise SystemExit('Situation source changed; the prepared tokens do not match')
    if provenance['tokenizer_sha256'] != sha(WORK / 'tokenizer.model'):
        raise SystemExit('Prepared tokens do not match the tokenizer')
    rows = []
    for line_no, line in enumerate(source.read_text(encoding='utf-8').splitlines(), 1):
        if not line.strip() or line.lstrip().startswith('#'): continue
        match = PATTERN.fullmatch(line.strip())
        if not match: raise SystemExit(f'Invalid situation line {line_no}')
        rows.append((line_no, *match.groups()))
    groups = collections.Counter((mood, situation) for _, mood, situation, _ in rows)
    replies = collections.Counter(text for _, _, _, text in rows)
    tokenizer = spm.SentencePieceProcessor(model_file=str(WORK / 'tokenizer.model'))
    splits = {key: examples(WORK / f'npc/situations/{key}.bin', tokenizer, 128) for key in ('train', 'val')}
    prepared = collections.Counter((item[3][0], item[3][1], item[2]) for group in splits.values() for item in group)
    original = collections.Counter((mood, situation, text) for _, mood, situation, text in rows)
    if prepared != original:
        raise SystemExit('Prepared examples do not match the situation source')
    train = {x[2] for x in splits['train']}; val = {x[2] for x in splits['val']}
    base = {x.strip() for x in (WORK / 'lines.txt').read_text(encoding='utf-8').splitlines() if x.strip() and not x.lstrip().startswith('#')}
    labels = {x[3] for x in splits['train']}
    unusual = [(n, text) for n, _, _, text in rows if any(x in text for x in ('{', '}', '[', ']', '<', '>', '_comma_'))]
    print(f'{len(rows)} valid examples, {len(set(x[1] for x in rows))} moods, {len(groups)} mood/situation pairs')
    print(f'{sum(n > 1 for n in replies.values())} duplicated response texts; {len(unusual)} responses with possible markup')
    print(f'{len(splits["train"])} training and {len(splits["val"])} held-out examples')
    print(f'{len(train & val)} exact replies in both splits; {len(base & val)} held-out replies also in lines.txt')
    print(f'{sum(row[3] not in labels for row in splits["val"])} held-out examples have an unseen mood/situation pair')
    print(f'All examples fit the 128-token context and preserve the prompt boundary.')
    print('These checks do not decide whether a reply actually fits its label.')
    if args.review:
        last = None
        for number, mood, situation, text in sorted(rows, key=lambda r: (r[1], r[2], r[0])):
            if (mood, situation) != last:
                print(f'\n[{mood}] {situation}')
                last = mood, situation
            print(f'  {number}: {text}')

if __name__ == '__main__': main()
