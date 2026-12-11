#!/usr/bin/env python3
"""Prepare labelled character lines and a separate non-commercial dialogue set."""
import argparse
import csv
import hashlib
import io
import json
import re
import struct
import sys
import tarfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
WORK = ROOT / 'work/brain'
sys.path.insert(0, str(WORK / 'python'))
import sentencepiece as spm

PATTERN = re.compile(r'^\[Mood: ([^\]]+)\] \[Situation: ([^\]]+)\] -> "(.+)"$')
ARCHIVE_SHA256 = '56f234d77b7dd1f005fd365bb17769cfe346c3c84295b69bc069c8ccb83be03d'

def digest(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()

def split_situations(groups, frozen=None):
    """Split by whole reply, optionally retaining an exact held-out set."""
    ordered = sorted(groups, key=lambda x: hashlib.sha256(x.encode()).digest())
    if len(ordered) < 10: raise ValueError('At least ten distinct responses required')
    if frozen is None:
        val_responses = set(ordered[:max(1, len(ordered) // 10)])
        splits = {'train': [], 'val': []}
        for response in ordered:
            splits['val' if response in val_responses else 'train'].extend(sorted(groups[response]))
        return splits
    frozen_rows = frozen['validation_rows']
    if not frozen_rows or len(frozen_rows) != len(set(frozen_rows)):
        raise ValueError('Frozen validation rows are empty or duplicated')
    selected = set(frozen_rows)
    all_rows = {row for rows in groups.values() for row in rows}
    if not selected <= all_rows:
        raise ValueError('A frozen held-out line was removed or changed; restore it or create a new experiment')
    for rows in groups.values():
        if rows & selected and not rows <= selected:
            raise ValueError('A held-out reply also has a new label; do not put that reply in training')
    return {'train': [row for response in ordered for row in sorted(groups[response]) if row not in selected],
            'val': frozen_rows}

def write_set(folder, splits, tokenizer, sources):
    folder.mkdir(parents=True, exist_ok=True)
    counts = {}
    for split, rows in splits.items():
        if not rows: raise ValueError(f'No {split} examples for {folder}')
        with (folder / f'{split}.bin').open('wb') as f:
            for row in rows:
                ids = [1] + tokenizer.encode(row) + [2]
                f.write(struct.pack('<' + 'H' * len(ids), *ids))
        counts[split] = len(rows)
    (folder / 'tokenizer-provenance.json').write_text(json.dumps({
        'tokenizer_sha256': digest(WORK / 'tokenizer.model'), 'sources': sources,
        'token_sha256': {name: digest(folder / f'{name}.bin') for name in splits},
        'examples': counts}, indent=2) + '\n')
    print(folder.relative_to(WORK), counts)

def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--holdout', type=Path, help='preserve an existing held-out split from a frozen manifest')
    args = parser.parse_args()
    tokenizer = spm.SentencePieceProcessor(model_file=str(WORK / 'tokenizer.model'))
    source = WORK / 'lines-situations.txt'
    groups = {}
    for number, line in enumerate(source.read_text(encoding='utf-8').splitlines(), 1):
        if not line.strip() or line.lstrip().startswith('#'): continue
        match = PATTERN.fullmatch(line.strip())
        if not match: raise ValueError(f'{source}:{number}: invalid labelled line')
        response = match.group(3).strip()
        if not response: raise ValueError(f'{source}:{number}: empty response')
        groups.setdefault(response, set()).add(line.strip())
    frozen = json.loads(args.holdout.read_text(encoding='utf-8')) if args.holdout else None
    if frozen and frozen['tokenizer_sha256'] != digest(WORK / 'tokenizer.model'):
        raise ValueError('Frozen validation uses a different tokenizer')
    splits = split_situations(groups, frozen)
    if frozen:
        # Check the exact token stream before writing either split.
        import io
        buf = io.BytesIO()
        for row in splits['val']:
            ids = [1] + tokenizer.encode(row) + [2]
            buf.write(struct.pack('<' + 'H' * len(ids), *ids))
        if hashlib.sha256(buf.getvalue()).hexdigest() != frozen['validation_sha256']:
            raise ValueError('Frozen validation token stream changed; refusing to rebuild')
    sources = {'lines-situations.txt': digest(source)}
    if args.holdout:
        sources['holdout_manifest_sha256'] = digest(args.holdout)
    write_set(WORK / 'npc/situations', splits, tokenizer, sources)

    archive = WORK / 'noncommercial/datasets/empatheticdialogues.tar.gz'
    if not archive.exists():
        print('EmpatheticDialogues archive missing; only personal situations prepared')
        return
    if digest(archive) != ARCHIVE_SHA256:
        raise ValueError('EmpatheticDialogues archive checksum does not match the published file')
    dialogue_splits = {}
    with tarfile.open(archive, 'r:gz') as tar:
        for split, filename in [('train', 'train.csv'), ('val', 'valid.csv')]:
            f = tar.extractfile('empatheticdialogues/' + filename)
            if f is None: raise ValueError(f'Missing {filename} in archive')
            groups = {}
            for row in csv.DictReader(io.TextIOWrapper(f, encoding='utf-8')):
                text = row['utterance'].replace('_comma_', ',').strip()
                if text:
                    groups.setdefault(row['conv_id'], []).append((int(row['utterance_idx']), text))
            examples = []
            for conversation in groups.values():
                conversation.sort()
                for (a, prompt), (b, response) in zip(conversation, conversation[1:]):
                    if b == a + 1:
                        examples.append(f'[User] {prompt} [Reply] {response}')
            dialogue_splits[split] = examples
    write_set(WORK / 'noncommercial/npc-dialogue', dialogue_splits, tokenizer,
              {'empatheticdialogues.tar.gz': ARCHIVE_SHA256})

if __name__ == '__main__': main()
