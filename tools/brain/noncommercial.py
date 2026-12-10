#!/usr/bin/env python3
"""Prepare Cory Doctorow's CC BY-NC-SA stories for a separate hobby experiment."""
import argparse
import hashlib
import json
import re
import struct
import sys
from machine_of_death import extract as extract_anthology
import urllib.request
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
WORK = ROOT / 'work/brain/noncommercial'
sys.path.insert(0, str(ROOT / 'work/brain/python'))
BOOKS = {
    'makers': ('https://craphound.com/makers/Cory_Doctorow_-_Makers.txt', r'(?m)^PART I[ \t]*$', r'(?m)^Acknowledgements:[ \t]*$'),
    'down-and-out': ('https://craphound.com/down/Cory_Doctorow_-_Down_and_Out_in_the_Magic_Kingdom.txt', r'(?m)^PROLOGUE[ \t]*$', r'(?m)^Acknowledgements:[ \t]*$'),
    'little-brother': ('https://craphound.com/littlebrother/Cory_Doctorow_-_Little_Brother.txt', r'(?m)^Chapter 1\s*$', r'(?m)^Afterword by Bruce Schneier\s*$'),
    'for-the-win': ('https://craphound.com/ftw/Cory_Doctorow_-_For_the_Win.txt', r'(?m)^Part I: The gamers and their games, the workers at their work\s*$', r'(?m)^Acknowledgements:\s*$'),
}

def main():
    parser = argparse.ArgumentParser()
    parser.add_argument('--download', action='store_true')
    args = parser.parse_args()
    for folder in ('books', 'clean'):
        (WORK / folder).mkdir(parents=True, exist_ok=True)
    train, val = [], []
    for name, (url, start_pattern, end_pattern) in BOOKS.items():
        path = WORK / 'books' / (name + '.txt')
        if not path.exists() and args.download:
            with urllib.request.urlopen(url, timeout=60) as response:
                path.write_bytes(response.read())
        if not path.exists():
            raise SystemExit(f'Missing {path}. Run again with --download.')
        text = path.read_text(encoding='utf-8-sig').replace('\r', '')
        start, end = re.search(start_pattern, text), re.search(end_pattern, text)
        if not start or not end or start.end() >= end.start():
            raise ValueError(f'Cannot find story boundaries in {path}')
        text = text[start.end():end.start()]
        text = re.sub(r'\[\[.*?\]\]', '', text, flags=re.S)
        text = re.sub(r'(?<!\w)\*([^*\n]+)\*(?!\w)', r'\1', text)
        paragraphs = []
        for part in re.split(r'\n\s*\n', text):
            part = re.sub(r'\s+', ' ', part).strip()
            if not part or re.fullmatch(r'[&$=\-]{2,}', part) or re.fullmatch(r'PART\s+[IVX]+', part, re.I) or re.fullmatch(r'Chapter\s+\d+', part, re.I) or re.fullmatch(r'Part\s+[IVX]+:.*', part, re.I):
                continue
            paragraphs.append(part)
        output = WORK / 'clean' / (name + '.txt')
        output.write_text('\n'.join(paragraphs) + '\n', encoding='utf-8')
        print(f'{name}: {output.stat().st_size:,} bytes, {len(paragraphs):,} paragraphs')
        n = max(1, len(paragraphs)//100)
        train.extend(paragraphs[:-n]); val.extend(paragraphs[-n:])
    anthology = WORK / 'books' / 'machine-of-death-reference.pdf'
    if not anthology.exists() and args.download:
        with urllib.request.urlopen('https://machineofdeath.net/pdf/MachineofDeath_FINAL.pdf', timeout=60) as response:
            anthology.write_bytes(response.read())
    if not anthology.exists(): raise SystemExit(f'Missing {anthology}; run again with --download')
    credits = []
    for number, story in enumerate(extract_anthology(anthology), 1):
        paragraphs = story['rows']
        output = WORK / 'clean' / f'machine-of-death-{number:02}.txt'
        output.write_text('\n'.join(paragraphs) + '\n', encoding='utf-8')
        credits.append({'file':output.name, 'title':story['title'], 'author':story['author'],
                        'licence':'CC BY-NC-SA', 'source':'https://machineofdeath.net/ebook'})
        if len(paragraphs) == 1:
            train.extend(paragraphs)
        else:
            n = max(1,len(paragraphs)//100)
            train.extend(paragraphs[:-n]); val.extend(paragraphs[-n:])
    (WORK/'machine-of-death-credits.json').write_text(json.dumps(credits,indent=2,ensure_ascii=False)+'\n')
    print(f'Machine of Death: {len(credits)} licensed stories')
    held = set(val)
    train = [row for row in train if row not in held]
    sys.path.insert(0, str(ROOT / 'work/brain/python'))
    import sentencepiece as spm
    sp = spm.SentencePieceProcessor(model_file=str(ROOT / 'work/brain/tokenizer.model'))
    for name, rows in [('train', train), ('val', val)]:
        count = 0
        with (WORK / (name + '.bin')).open('wb') as output:
            for row in rows:
                ids = [1] + sp.encode(row) + [2]
                output.write(struct.pack('<' + 'H' * len(ids), *ids))
                count += len(ids)
        print(f'{name}: {count:,} tokens')
    tokenizer = ROOT / 'work/brain/tokenizer.model'
    digest = hashlib.sha256(tokenizer.read_bytes()).hexdigest()
    (WORK / 'tokenizer-provenance.json').write_text(json.dumps({'tokenizer_sha256': digest}) + '\n')

if __name__ == '__main__':
    main()
