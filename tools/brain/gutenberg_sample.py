#!/usr/bin/env python3
"""Pick and download a genre sample of English Project Gutenberg books.

Books land in work/brain/gutenberg/<genre>/<id>-<slug>.txt with the Gutenberg
wrapper kept, so build.py's clean() can strip it later. A manifest.csv lists
every book kept. Re-running skips books already on disk.

  python3 tools/brain/gutenberg_sample.py --list     # choose books, no download
  python3 tools/brain/gutenberg_sample.py            # download 50 per genre
"""
import argparse, csv, gzip, random, re, sys, time, urllib.request
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
WORK = ROOT / 'work/brain'
CATALOG = WORK / 'pg_catalog.csv.gz'
CATALOG_URL = 'https://www.gutenberg.org/cache/epub/feeds/pg_catalog.csv.gz'
BOOK_URL = 'https://www.gutenberg.org/cache/epub/{0}/pg{0}.txt'
AGENT = 'brain-corpus-sampler/1.0'

# Fiction only. Each genre matches the catalog's Subjects (and some Bookshelves).
GENRES = {
    '01_childrens_stories': r"Juvenile fiction|Children's Fiction|Children's Literature|Children's Picture Books",
    '02_fairy_tales_myths': r"Fairy tales|Folklore|Legends|Mythology",
    '03_fantasy_ghosts': r"Fantasy fiction|Ghost stories|Horror tales|Fairies -- Fiction|Magic -- Fiction"
                         r"|Witches -- Fiction|Supernatural -- Fiction|Dragons -- Fiction",
    '04_science_fiction': r"Science fiction|Time travel|Space flight -- Fiction|Interplanetary voyages"
                          r"|Imaginary voyages|Utopias|Dystopias",
    '05_humour': r"Humorous stories|Humorous fiction|Humorous poetry|Wit and humor",
    '06_plays': r"\bDrama\b|Comedies|Tragedies|One-act plays|Children's plays",
    '07_mystery_detective': r"Detective and mystery stories|Mystery fiction|Detective stories",
    '08_short_stories': r"Short stories",
}
# Study guides, criticism, magazines and reference books are not stories.
EXCLUDE = re.compile(r"History and criticism|Periodicals|Biography|Bibliography|Study and teaching"
                     r"|Indexes|Dictionaries|Punch, or the London Charivari", re.I)
START = re.compile(r'^\*\*\* START OF (?:THE|THIS) PROJECT GUTENBERG EBOOK', re.I | re.M)
END = re.compile(r'^\*\*\* END OF (?:THE|THIS) PROJECT GUTENBERG EBOOK', re.I | re.M)


def fetch(url):
    request = urllib.request.Request(url, headers={'User-Agent': AGENT})
    with urllib.request.urlopen(request, timeout=60) as response:
        return response.read()


def load_catalog():
    if not CATALOG.exists():
        print('Downloading catalog...', flush=True)
        CATALOG.write_bytes(fetch(CATALOG_URL))
    with gzip.open(CATALOG, 'rt', encoding='utf-8') as f:
        return [r for r in csv.DictReader(f) if r['Type'] == 'Text' and r['Language'] == 'en']


def existing_ids():
    """Gutenberg numbers build.py already uses, so the sample does not repeat them."""
    text = (ROOT / 'tools/brain/build.py').read_text(encoding='utf-8')
    block = text[text.index('BOOKS = {'):text.index('}', text.index('BOOKS = {'))]
    return set(re.findall(r"'[\w-]+':\s*(\d+)", block))


def slug(title):
    first = title.splitlines()[0] if title else 'untitled'
    return re.sub(r'[^a-z0-9]+', '-', first.lower()).strip('-')[:60] or 'untitled'


def main():
    p = argparse.ArgumentParser()
    p.add_argument('--per-genre', type=int, default=50)
    p.add_argument('--delay', type=float, default=2.0, help='seconds between downloads')
    p.add_argument('--max-bytes', type=int, default=3_000_000, help='skip books bigger than this')
    p.add_argument('--out', type=Path, default=WORK / 'gutenberg')
    p.add_argument('--seed', type=int, default=42)
    p.add_argument('--list', action='store_true', help='choose books and write links only')
    a = p.parse_args()

    rows = load_catalog()
    used = existing_ids()
    rng = random.Random(a.seed)
    a.out.mkdir(parents=True, exist_ok=True)
    manifest = []

    for genre, pattern in GENRES.items():
        rx = re.compile(pattern, re.I)
        pool = [r for r in rows if r['Text#'] not in used
                and rx.search(r['Subjects'] + ' | ' + r['Bookshelves'])
                and not EXCLUDE.search(r['Subjects'] + ' | ' + r['Bookshelves'] + ' | ' + r['Title'])]
        rng.shuffle(pool)
        folder = a.out / genre
        folder.mkdir(exist_ok=True)
        kept = []
        for r in pool:
            if len(kept) == a.per_genre:
                break
            book = r['Text#']
            dest = folder / f'{book}-{slug(r["Title"])}.txt'
            if not a.list and not dest.exists():
                try:
                    data = fetch(BOOK_URL.format(book))
                except Exception as e:
                    print(f'  skip {book}: {e}', flush=True)
                    time.sleep(a.delay)
                    continue
                time.sleep(a.delay)
                text = data.decode('utf-8-sig', errors='replace')
                if len(data) > a.max_bytes or not START.search(text) or not END.search(text):
                    print(f'  skip {book}: too big or no Gutenberg markers', flush=True)
                    continue
                dest.write_bytes(data)
                print(f'  {genre} {len(kept) + 1}/{a.per_genre}: {r["Title"].splitlines()[0][:70]}', flush=True)
            used.add(book)
            kept.append(r)
            manifest.append({'genre': genre, 'id': book, 'title': r['Title'].replace('\n', ' '),
                             'authors': r['Authors'], 'url': BOOK_URL.format(book),
                             'file': str(dest.relative_to(a.out)) if not a.list else ''})
        (folder / 'links.txt').write_text('\n'.join(BOOK_URL.format(r['Text#']) for r in kept) + '\n')
        print(f'{genre}: {len(kept)} books (pool {len(pool)})', flush=True)

    with open(a.out / 'manifest.csv', 'w', newline='', encoding='utf-8') as f:
        w = csv.DictWriter(f, fieldnames=['genre', 'id', 'title', 'authors', 'url', 'file'])
        w.writeheader()
        w.writerows(manifest)
    print(f'Done: {len(manifest)} books in {a.out}')


if __name__ == '__main__':
    sys.exit(main())
