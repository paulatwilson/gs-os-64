#!/usr/bin/env python3
"""Encode the downloaded Gutenberg and local writing with the existing tokenizer."""
import argparse
import csv
import json
import random
import re
from collections import Counter, defaultdict
from pathlib import Path

from build import BOOKS, clean
from focus import WORK, np, sha, spm


def documents():
    folder = WORK / 'gutenberg'
    with (folder / 'manifest.csv').open(encoding='utf-8', newline='') as source:
        for row in csv.DictReader(source):
            path = (folder / row['file']).resolve()
            if not path.is_relative_to(folder.resolve()) or not row['file']:
                raise ValueError(f"Invalid source path for Gutenberg {row['id']}")
            if int(row['id']) in BOOKS.values():
                raise ValueError(f"Gutenberg {row['id']} is already in the base build list")
            yield row['genre'], row['id'], row['title'], path, clean(
                path.read_text(encoding='utf-8-sig'), '')

    path = WORK / 'little-code-person-stories-source-v1.txt'
    text = path.read_text(encoding='utf-8-sig')
    stories = re.findall(r'^Player: (.+)\nStory: (.+)$', text, re.M)
    if len(stories) != len(re.findall(r'^Player:', text, re.M)):
        raise ValueError('Could not read every short story')
    for index, (title, body) in enumerate(stories, 1):
        yield 'short_story', str(index), title, path, body

    for path in sorted((WORK / 'stories').glob('[0-9]*.txt')):
        text = path.read_text(encoding='utf-8-sig')
        body = re.sub(r'^Tags:.*$', '', text, count=1, flags=re.M)
        yield 'long_story', path.stem, text.splitlines()[0], path, body

    path = WORK / 'little-code-person-songs-source-v1.txt'
    text = path.read_text(encoding='utf-8-sig')
    headings = list(re.finditer(r'^# --- (\d+)\. (.+) \([^)]+\) ---$', text, re.M))
    for index, heading in enumerate(headings):
        end = headings[index + 1].start() if index + 1 < len(headings) else len(text)
        body = '\n'.join(line for line in text[heading.end():end].splitlines()
                         if not line.startswith('#'))
        yield 'lyrics', heading[1], heading[2], path, body


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--output', type=Path, default=WORK / 'extra-corpus-v1')
    args = parser.parse_args()
    output = args.output.resolve()
    if not output.is_relative_to(WORK.resolve()) or output.exists():
        parser.error('output must be a new folder inside work/brain')
    tokenizer_path = WORK / 'tokenizer.model'
    tokenizer = spm.SentencePieceProcessor(model_file=str(tokenizer_path))
    groups = defaultdict(list)
    seen = set()
    hashes = {}
    for kind, identifier, title, path, text in documents():
        lines = [line.strip() for line in text.splitlines() if line.strip()]
        key = '\n'.join(lines)
        if not key or key in seen:
            raise ValueError(f'Empty or duplicate text: {title}')
        seen.add(key)
        if path not in hashes:
            hashes[path] = sha(path)
        meta = dict(kind=kind, id=identifier, title=title,
                    source=str(path.relative_to(WORK)), source_sha256=hashes[path])
        groups[kind].append((meta, lines))

    rng = random.Random(64)
    splits = {'train': [], 'val': []}
    for group in groups.values():
        rng.shuffle(group)
        cutoff = max(1, len(group) // 20)
        splits['val'].extend(group[:cutoff])
        splits['train'].extend(group[cutoff:])

    output.mkdir()
    counts = {}
    for split, works in splits.items():
        counts[split] = Counter()
        with (output / f'{split}.bin').open('xb') as out:
            for meta, lines in works:
                count = 0
                for offset in range(0, len(lines), 256):
                    batch = tokenizer.encode(lines[offset:offset + 256], add_bos=True,
                                             add_eos=True, num_threads=2)
                    tokens = np.asarray([token for line in batch for token in line], dtype='<u2')
                    out.write(tokens.tobytes())
                    count += tokens.size
                meta['tokens'] = count
                counts[split][meta['kind']] += count
        print(f'{split}: {len(works)} works, {sum(counts[split].values()):,} tokens', flush=True)

    manifest = {
        'notice': 'Non-commercial experiment under the rights advice reported by Paul.',
        'tokenizer_sha256': sha(tokenizer_path),
        'token_sha256': {split: sha(output / f'{split}.bin') for split in splits},
        'tokens_by_kind': counts,
        'works': {split: [meta for meta, _ in works] for split, works in splits.items()},
        'note': 'Held out by complete work within each group. No check for overlap across different editions.',
    }
    (output / 'manifest.json').write_text(json.dumps(manifest, ensure_ascii=False, indent=2) + '\n')
    print(f'Prepared {output}. No training started.')


if __name__ == '__main__':
    main()
