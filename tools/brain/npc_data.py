#!/usr/bin/env python3
"""Prepare labelled character lines and a separate non-commercial dialogue set."""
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
        'examples': counts}, indent=2) + '\n')
    print(folder.relative_to(WORK), counts)

def main():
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
    # Hold out whole responses, including any with more than one label.
    ordered = sorted(groups, key=lambda x: hashlib.sha256(x.encode()).digest())
    n = max(1, len(ordered) // 10)
    if len(ordered) < 10: raise ValueError('At least ten distinct responses required')
    val_responses = set(ordered[:n])
    splits = {'train': [], 'val': []}
    for response in ordered:
        splits['val' if response in val_responses else 'train'].extend(sorted(groups[response]))
    write_set(WORK / 'npc/situations', splits, tokenizer, {'lines-situations.txt': digest(source)})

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
