#!/usr/bin/env python3
"""Explore label-length and example-count patterns in a held-out label test."""
import argparse
import collections
import json
from pathlib import Path

from focus import WORK, examples, sha, spm, torch


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('checkpoint', type=Path)
    p.add_argument('report', type=Path, help='JSON report made by label_test.py for this checkpoint')
    args = p.parse_args()
    # Only use locally created, trusted checkpoint files.
    ck = torch.load(args.checkpoint, map_location='cpu', weights_only=False)
    report = json.loads(args.report.read_text(encoding='utf-8'))
    if report['checkpoint_sha256'] != sha(args.checkpoint): raise SystemExit('Report and checkpoint differ')
    prov = ck['provenance']; run = args.checkpoint.parent
    key = 'npc/situations/train.bin'
    path = WORK / key
    if not path.is_file() or sha(path) != prov['inputs'].get(key): path = run / 'situation-data/train.bin'
    if not path.is_file() or sha(path) != prov['inputs'].get(key): raise SystemExit('Matching situation training data unavailable')
    tokenizer_path = run / 'tokenizer.model'
    if sha(tokenizer_path) != prov['tokenizer_sha256'] or report['tokenizer_sha256'] != prov['tokenizer_sha256']:
        raise SystemExit('Tokenizer does not match')
    if report['validation_sha256'] != prov['inputs'].get('npc/situations/val.bin'):
        raise SystemExit('Report validation data does not match')
    tokenizer = spm.SentencePieceProcessor(model_file=str(tokenizer_path))
    rows = examples(path, tokenizer, ck['model_args']['max_seq_len'])
    counts = collections.Counter(row[3] for row in rows)
    by_length, by_frequency = {}, {}
    for item in report['examples']:
        label = item['mood'], item['situation']
        if label not in counts: raise SystemExit(f'Label {label!r} is missing from training data')
        tokens = len(tokenizer.encode(item['situation']))
        length_group = '1–4 tokens' if tokens <= 4 else '5–7 tokens' if tokens <= 7 else '8+ tokens'
        frequency = counts[label]
        freq_group = '1–4 lines' if frequency <= 4 else '5–9 lines' if frequency <= 9 else '10+ lines'
        for groups, group in ((by_length, length_group), (by_frequency, freq_group)):
            values = groups.setdefault(group, [0, 0, 0.0])
            values[0] += 1; values[1] += item['margin'] > 1e-6; values[2] += item['margin']
    for heading, groups in [('Situation length', by_length), ('Training lines for the label', by_frequency)]:
        print(heading + ':')
        for key, (n, wins, margins) in groups.items():
            print(f'  {key}: original label preferred {wins}/{n}; mean margin {margins / n:.3f}')
    print('Observational groups: different situations and alternatives may explain differences.')
    print('This test scores supplied replies; it does not judge whether generated replies fit.')

if __name__ == '__main__': main()
