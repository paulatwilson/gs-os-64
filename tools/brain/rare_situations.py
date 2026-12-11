#!/usr/bin/env python3
"""List labelled situations by the number of distinct available examples."""
import argparse
import collections
import json
from pathlib import Path
from focus import WORK, examples, sha, spm


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('--output', type=Path, help='write a new report inside work/brain')
    args = p.parse_args()
    root = WORK / 'npc/situations'
    provenance = json.loads((root / 'tokenizer-provenance.json').read_text())
    if provenance['sources']['lines-situations.txt'] != sha(WORK/'lines-situations.txt'):
        raise SystemExit('Situation source changed since the prepared tokens were built')
    if provenance['tokenizer_sha256'] != sha(WORK/'tokenizer.model'):
        raise SystemExit('Tokenizer does not match the prepared situations')
    tokenizer = spm.SentencePieceProcessor(model_file=str(WORK/'tokenizer.model'))
    splits = {name: examples(root / f'{name}.bin', tokenizer, 128) for name in ('train', 'val')}
    counts = {name: collections.Counter(row[3] for row in rows) for name, rows in splits.items()}
    labels = sorted(set(counts['train']) | set(counts['val']), key=lambda x: (counts['train'][x], x))
    lines = ['# Situation coverage', '',
             'Counts are prepared examples, not a judgement of writing quality.',
             'Do not rebuild the data while a training run is reading it.', '',
             'Training | Held out | Mood | Situation', '--- | --- | --- | ---']
    for mood, situation in labels:
        lines.append(f'{counts["train"][(mood, situation)]} | {counts["val"][(mood, situation)]} | {mood} | {situation}')
    content = '\n'.join(lines) + '\n'
    low = sum(counts['train'][label] <= 4 for label in labels)
    print(f'{len(labels)} mood/situation pairs; {low} have four or fewer training examples.')
    if args.output:
        path = args.output.resolve()
        if not path.is_relative_to(WORK.resolve()): p.error('output must be inside work/brain')
        with path.open('x', encoding='utf-8') as f: f.write(content)
        print('Report:', path)
    else:
        print(content)

if __name__ == '__main__': main()
