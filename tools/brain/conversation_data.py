#!/usr/bin/env python3
"""Prepare the separately drafted user-and-character conversation experiment."""
import argparse
import hashlib
import json
import re
import struct
from pathlib import Path
from focus import WORK, sha, spm


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('--source', type=Path, default=WORK/'conversations-draft.jsonl')
    p.add_argument('--output', type=Path, default=WORK/'npc/conversations-draft-v1')
    args = p.parse_args()
    source = args.source.resolve(); out = args.output.resolve(); root = WORK.resolve()
    if not source.is_relative_to(root) or not out.is_relative_to(root): p.error('source and output must be inside work/brain')
    if out.exists(): raise SystemExit(f'{out} already exists; left unchanged')
    tokenizer_path = WORK/'tokenizer.model'; tokenizer = spm.SentencePieceProcessor(model_file=str(tokenizer_path))
    splits = {'train': [], 'val': []}; labels = {'train': set(), 'val': set()}; users = {'train': set(), 'val': set()}; replies = {'train': set(), 'val': set()}
    original = WORK/'lines-situations.txt'
    known = set()
    for line in original.read_text(encoding='utf-8').splitlines():
        m = re.match(r'^\[Mood: ([^\]]+)\] \[Situation: ([^\]]+)\] -> ', line)
        if m: known.add((m[1], m[2]))
    original_replies = set()
    for line in original.read_text(encoding='utf-8').splitlines():
        m = re.match(r'^\[Mood: [^\]]+\] \[Situation: [^\]]+\] -> "(.*)"$', line)
        if m: original_replies.add(m[1])
    original_replies.update(x.strip() for x in (WORK/'lines.txt').read_text(encoding='utf-8').splitlines() if x.strip() and not x.lstrip().startswith('#'))
    for n, line in enumerate(source.read_text(encoding='utf-8').splitlines(), 1):
        if not line.strip(): continue
        row = json.loads(line)
        if set(row) != {'mood','situation','user','reply','split'} or row['split'] not in splits:
            raise ValueError(f'{source}:{n}: invalid fields or split')
        if any(not isinstance(row[k], str) or not row[k].strip() or row[k] != row[k].strip() for k in row):
            raise ValueError(f'{source}:{n}: empty or invalid text')
        if any(any(c in row[k] for c in '[]"\n\r') for k in ('mood','situation','user','reply')):
            raise ValueError(f'{source}:{n}: reserved character')
        pair = row['mood'], row['situation']; split = row['split']
        if pair not in known: raise ValueError(f'{source}:{n}: unknown mood and situation')
        prompt = f'[Mood: {row["mood"]}] [Situation: {row["situation"]}] [User: {row["user"]}] -> "'
        full = prompt + row['reply'] + '"'; ids = [1]+tokenizer.encode(full)+[2]; prefix = [1]+tokenizer.encode(prompt)
        if len(ids) > 129 or ids[:len(prefix)] != prefix: raise ValueError(f'{source}:{n}: prompt or context does not fit')
        if row['user'].casefold() in users[split] or row['reply'].casefold() in replies[split]:
            raise ValueError(f'{source}:{n}: duplicate user text or reply in {split}')
        splits[split].append(ids); labels[split].add(pair); users[split].add(row['user'].casefold()); replies[split].add(row['reply'].casefold())
    if not splits['train'] or not splits['val'] or not labels['val'] <= labels['train']:
        raise ValueError('Both splits need examples and all held-out labels must appear in training')
    if users['train'] & users['val'] or replies['train'] & replies['val']:
        raise ValueError('User text or replies overlap between training and validation')
    if replies['val'] & {x.casefold() for x in original_replies}:
        raise ValueError('A held-out reply exactly matches an earlier character line')
    out.mkdir(parents=True, exist_ok=False)
    hashes = {}
    for split, rows in splits.items():
        path = out/f'{split}.bin'
        with path.open('xb') as f:
            for ids in rows: f.write(struct.pack('<'+'H'*len(ids), *ids))
        hashes[split] = sha(path)
    meta = {'tokenizer_sha256': sha(tokenizer_path), 'source': str(source.relative_to(root)),
            'source_sha256': sha(source), 'token_sha256': hashes,
            'examples': {key:len(rows) for key,rows in splits.items()},
            'note': 'Assistant-drafted conversation examples; holdout is familiar situations with different words.'}
    (out/'provenance.json').write_text(json.dumps(meta,ensure_ascii=False,indent=2)+'\n')
    print('Prepared', meta['examples'], 'across',len(labels['train']),'situations in',out)
    print('Original lines and existing tokens unchanged. No training started.')

if __name__ == '__main__': main()
