#!/usr/bin/env python3
"""Prepare extra labelled lines in a new directory, preserving the old holdout."""
import argparse
import hashlib
import json
import struct
from pathlib import Path

from npc_data import WORK, PATTERN, digest, split_situations, write_set, spm


def read_rows(path):
    rows = []
    for number, line in enumerate(path.read_text(encoding='utf-8').splitlines(), 1):
        if not line.strip() or line.lstrip().startswith('#'): continue
        m = PATTERN.fullmatch(line.strip())
        if not m: raise ValueError(f'{path}:{number}: invalid labelled line')
        rows.append((line.strip(), m[1], m[2], m[3]))
    return rows


def token_hash(rows, tokenizer):
    h = hashlib.sha256()
    for row in rows:
        ids = [1] + tokenizer.encode(row) + [2]
        h.update(struct.pack('<' + 'H' * len(ids), *ids))
    return h.hexdigest()


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('--extra', type=Path, default=WORK/'lines-situations-extra.txt')
    p.add_argument('--output', type=Path, default=WORK/'npc/situations-expanded')
    args = p.parse_args()
    output = args.output.resolve()
    if not output.is_relative_to(WORK.resolve()): p.error('output must be inside work/brain')
    extra_path = args.extra.resolve()
    if not extra_path.is_relative_to(WORK.resolve()): p.error('extra lines must be inside work/brain')
    if output.exists(): raise SystemExit(f'{output} already exists; left unchanged')
    source = WORK/'lines-situations.txt'; base = WORK/'npc/situations'
    frozen_path = base/'heldout-frozen.json'
    record = json.loads((base/'tokenizer-provenance.json').read_text())
    frozen = json.loads(frozen_path.read_text())
    tokenizer_path = WORK/'tokenizer.model'; tokenizer_sha = digest(tokenizer_path)
    if record['sources']['lines-situations.txt'] != digest(source): raise SystemExit('Original lines do not match prepared data')
    if record['tokenizer_sha256'] != tokenizer_sha or frozen['tokenizer_sha256'] != tokenizer_sha:
        raise SystemExit('Tokenizer mismatch')
    tokenizer = spm.SentencePieceProcessor(model_file=str(tokenizer_path))
    original = read_rows(source); extra = read_rows(extra_path)
    if not extra: raise SystemExit('No extra lines')
    labels = {(mood, situation) for _, mood, situation, _ in original}
    if any((mood, situation) not in labels for _, mood, situation, _ in extra):
        raise SystemExit('Extra lines include a new label; this experiment uses existing labels only')
    known = {response for _, _, _, response in original}
    if any(response in known for _, _, _, response in extra) or len({row[3] for row in extra}) != len(extra):
        raise SystemExit('An extra reply duplicates an existing or another extra reply')
    groups = {}
    for row, _, _, response in original:
        groups.setdefault(response, set()).add(row)
    previous = split_situations(groups, frozen)
    for split in ('train', 'val'):
        if token_hash(previous[split], tokenizer) != digest(base/f'{split}.bin'):
            raise SystemExit(f'Original {split} tokens do not match the frozen split')
    for row, _, _, response in extra:
        groups.setdefault(response, set()).add(row)
    expanded = split_situations(groups, frozen)
    if token_hash(expanded['val'], tokenizer) != frozen['validation_sha256']:
        raise SystemExit('Held-out token stream changed')
    if len(expanded['train']) != len(previous['train']) + len(extra):
        raise SystemExit('Unexpected expanded training count')
    output.mkdir(parents=True, exist_ok=False)
    write_set(output, expanded, tokenizer, {'lines-situations.txt': digest(source),
              'extra_path': str(extra_path.relative_to(WORK.resolve())),
              'extra_lines_sha256': digest(extra_path), 'frozen_holdout_sha256': digest(frozen_path)})
    print(f'Added {len(extra)} draft replies across {len({(r[1], r[2]) for r in extra})} existing situations.')
    print('Original files remain unchanged. The 302 held-out examples are byte-for-byte identical.')

if __name__ == '__main__': main()
