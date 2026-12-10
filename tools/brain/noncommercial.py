#!/usr/bin/env python3
"""Prepare Cory Doctorow's CC BY-NC-SA stories for a separate hobby experiment."""
import argparse
import re
import urllib.request
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
WORK = ROOT / 'work/brain/noncommercial'
BOOKS = {
    'little-brother': ('https://craphound.com/littlebrother/Cory_Doctorow_-_Little_Brother.txt', r'(?m)^Chapter 1\s*$', r'(?m)^Afterword by Bruce Schneier\s*$'),
    'for-the-win': ('https://craphound.com/ftw/Cory_Doctorow_-_For_the_Win.txt', r'(?m)^Part I: The gamers and their games, the workers at their work\s*$', r'(?m)^Acknowledgements:\s*$'),
}

def main():
    parser = argparse.ArgumentParser()
    parser.add_argument('--download', action='store_true')
    args = parser.parse_args()
    for folder in ('books', 'clean'):
        (WORK / folder).mkdir(parents=True, exist_ok=True)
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
        paragraphs = []
        for part in re.split(r'\n\s*\n', text):
            part = re.sub(r'\s+', ' ', part).strip()
            if not part or part == '&&&' or re.fullmatch(r'Chapter\s+\d+', part, re.I):
                continue
            paragraphs.append(part)
        output = WORK / 'clean' / (name + '.txt')
        output.write_text('\n'.join(paragraphs) + '\n', encoding='utf-8')
        print(f'{name}: {output.stat().st_size:,} bytes, {len(paragraphs):,} paragraphs')

if __name__ == '__main__':
    main()
