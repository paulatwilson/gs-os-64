#!/usr/bin/env python3
"""Build a small text corpus and llama2.c-compatible tokenizer. No model training."""
import argparse, hashlib, json, math, re, struct, sys, urllib.request
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
WORK = ROOT / 'work/brain'
BOOKS = {
 'time-machine':35,'war-of-the-worlds':36,'sleeper-awakes':12163,'invisible-man':5230,'island-of-doctor-moreau':159,
 'frankenstein':84,'princess-of-mars':62,'gods-of-mars':64,'warlord-of-mars':68,'flatland':97,
 'house-on-the-borderland':10002,'night-land':10662,'lost-world':139,'poison-belt':126,
 'connecticut-yankee':86,'looking-backward':624,'martian-odyssey':23731,'last-and-first-men':79003,
 'voyage-to-arcturus':1329,'purple-cloud':11229,'angel-of-the-revolution':31324,'honeymoon-in-space':19476,
 'jekyll-and-hyde':42,'coming-race':1951,'alice-in-wonderland':11,'through-the-looking-glass':12,
 'book-of-nonsense':982,'nonsense-songs':13647,'around-the-moon':16457,'mysterious-island':1268,
 'journey-to-interior-of-earth':3748,
 # Children's classics and the other requested public-domain books.
 'jungle-book':236,'second-jungle-book':1937,'just-so-stories':2781,'treasure-island':120,
 'secret-garden':113,'little-princess':146,'railway-children':1874,'five-children-and-it':778,
 'phoenix-and-carpet':836,'story-of-the-amulet':837,'book-of-dragons':23661,
 'marvelous-land-of-oz':54,'ozma-of-oz':33361,'princess-and-goblin':708,'princess-and-curdie':709,
 'at-back-of-north-wind':225,'anne-of-green-gables':45,'black-beauty':271,
 'great-expectations':1400,'bleak-house':1023,'middlemarch':145,'wuthering-heights':768,
 'jane-eyre':1260,'pride-and-prejudice':1342,'heart-of-darkness':219,'lord-jim':5658,
 'picture-of-dorian-gray':174,'ulysses':4300,'dubliners':2814,'mrs-dalloway':71865,
 'tess-of-the-durbervilles':110,'vanity-fair':599,'gullivers-travels':829,'turn-of-the-screw':209,
 'golden-bowl':4264,'way-of-all-flesh':2084,'kim':2226,'dracula':345,
 'at-the-mountains-of-madness':70652,'call-of-cthulhu':68283,'dunwich-horror':50133,
 'boats-of-the-glen-carrig':10542,'phantastes':325,'lilith':1640,'great-god-pan':389,
 'house-of-souls':25016,'the-willows':11438,'the-wendigo':10897,'wood-beyond-the-world':3055,
 'well-at-worlds-end':169,
}

def clean(text, name):
    start = re.search(r'^\*\*\* START OF (?:THE|THIS) PROJECT GUTENBERG EBOOK.*?\*\*\*\s*$', text, re.I|re.M)
    end = re.search(r'^\*\*\* END OF (?:THE|THIS) PROJECT GUTENBERG EBOOK.*?\*\*\*\s*$', text, re.I|re.M)
    if not start or not end or start.end() >= end.start(): raise ValueError('Gutenberg markers missing')
    text = text[start.end():end.start()].replace('\r','').replace('\ufeff','')
    text = re.sub(r'\[(?:(?:Cover|Frontispiece) )?(?:Illustration|Illustrations|Illustrated|Footnote)[^\]]*\]', '', text, flags=re.I|re.S)
    text = re.sub(r'\[(?:\d+|[A-Z])\]', '', text)
    # Chapter names only when an actual numbered heading precedes them.
    chapter_names = set()
    chapter_pattern = r'(?im)^[ \t]*(?:(?:CHAPTER|PART|BOOK)[ \t]+(?:[IVXLCDM]+|\d+)[. :—-]*|[IVXLCDM]{1,7})[ \t]*\n(?:[ \t]*\n)*[ \t]*([^\n]{2,110})[ \t]*$'
    for match in re.finditer(chapter_pattern, text):
        title = match.group(1).strip()
        if title.isupper() and not re.search(r'[?!][”"\']', title):
            chapter_names.add(re.sub(r'\s+', ' ', title))
    # Never let a heading match cross a line boundary and eat story text.
    text = re.sub(r'(?im)^[ \t]*(?:CHAPTER|BOOK|PART)[ \t]+(?:[IVXLCDM]+|\d+)(?:[. \t:—-]+[^\n]*)?[ \t]*$', '', text)
    text = re.sub(r'(?im)^[ \t]*(?:\d+|[IVXLCDM]+)\.[ \t]*$', '', text)
    text = re.sub(r'(?m)^[ \t]*\*[ \t]*\*[ \t]*\*[^\n]*$', '', text)
    text = re.sub(r'(?<!\w)_(?=\w)|(?<=\w)_(?!\w)', '', text)
    paragraphs = []
    in_contents = False
    for raw in re.split(r'\n[ \t]*\n', text):
        p = re.sub(r'\s+', ' ', raw).strip()
        if not p or p in chapter_names: continue
        if name == 'flatland' and re.match(r'^§[ \t]*\d+', p): continue
        if re.fullmatch(r'(?:table of )?contents[.:]?', p, re.I):
            in_contents = True
            continue
        if in_contents:
            rows = [line.strip() for line in raw.splitlines() if line.strip()]
            items = sum(bool(re.match(r'(?:chapter|section|part|book|letter|[IVXLCDM]+[. ]|\d+[. ])', row, re.I)) for row in rows)
            if len(rows) >= 3 and items >= 2: continue
            if re.fullmatch(r'(?:illustrations|list of illustrations)[.:]?', p, re.I): continue
            in_contents = False
        if re.fullmatch(r'(?:the end|end)[. ]*', p, re.I): continue
        paragraphs.append(p)
    # These edition-specific starts were checked against the original files.
    starts = {
        'looking-backward': 'Living as we do in the closing year',
        'connecticut-yankee': 'It was in Warwick Castle',
        'flatland': 'I call our world Flatland',
        'gods-of-mars': 'Twelve years had passed since I had laid',
        'house-on-the-borderland': 'Right away in the west of Ireland',
        'island-of-doctor-moreau': 'On February the First 1887',
        'jekyll-and-hyde': 'Mr. Utterson the lawyer was a man',
        'lost-world': 'Mr. Hungerton, her father',
        'night-land': 'It was the Joy of the Sunset',
        'nonsense-songs': 'The Owl and the Pussy-Cat went to sea',
        'princess-of-mars': 'In submitting Captain Carter',
        'purple-cloud': 'About three months ago--that is to say',
        'sleeper-awakes': 'One afternoon, at low water',
        'through-the-looking-glass': 'One thing was certain, that the white kitten',
        'jungle-book': 'Now Rann the Kite brings home the night That Mang the Bat sets fr',
        'second-jungle-book': 'The stream is shrunk--the pool is dry, And we be comrades, thou a',
        'just-so-stories': 'IN the sea, once upon a time, O my Best Beloved, there was a Whal',
        'treasure-island': 'Squire Trelawney, Dr. Livesey, and the rest of these gentlemen ha',
        'secret-garden': 'When Mary Lennox was sent to Misselthwaite Manor to live with her',
        'little-princess': "Once on a dark winter's day, when the yellow fog hung so thick an",
        'railway-children': "They were not railway children to begin with. I don't suppose the",
        'five-children-and-it': 'The house was three miles from the station, but before the dusty ',
        'phoenix-and-carpet': 'It began with the day when it was almost the Fifth of November, a',
        'story-of-the-amulet': 'There were once four children who spent their summer holidays in ',
        'book-of-dragons': 'He happened to be building a Palace when the news came, and he le',
        'marvelous-land-of-oz': 'In the Country of the Gillikins, which is at the North of the Lan',
        'ozma-of-oz': 'The wind blew hard and joggled the water of the ocean, sending ri',
        'princess-and-goblin': 'There was once a little princess whose father was king over a gre',
        'princess-and-curdie': 'Curdie was the son of Peter the miner. He lived with his father a',
        'at-back-of-north-wind': 'I HAVE been asked to tell you about the back of the north wind. A',
        'anne-of-green-gables': 'MRS. Rachel Lynde lived just where the Avonlea main road dipped d',
        'black-beauty': 'The first place that I can well remember was a large pleasant mea',
        'great-expectations': 'My father’s family name being Pirrip, and my Christian name Phili',
        'bleak-house': 'London. Michaelmas term lately over, and the Lord Chancellor sitt',
        'middlemarch': 'Miss Brooke had that kind of beauty which seems to be thrown into',
        'wuthering-heights': '1801—I have just returned from a visit to my landlord—the solitar',
        'jane-eyre': 'There was no possibility of taking a walk that day. We had been w',
        'pride-and-prejudice': 'It is a truth universally acknowledged, that a single man in poss',
        'heart-of-darkness': 'The Nellie, a cruising yawl, swung to her anchor without a flutte',
        'lord-jim': 'He was an inch, perhaps two, under six feet, powerfully built, an',
        'picture-of-dorian-gray': 'The studio was filled with the rich odour of roses, and when the ',
        'ulysses': 'Stately, plump Buck Mulligan came from the stairhead, bearing a b',
        'dubliners': 'There was no hope for him this time: it was the third stroke. Nig',
        'mrs-dalloway': 'Mrs. Dalloway said she would buy the flowers herself.',
        'tess-of-the-durbervilles': 'On an evening in the latter part of May a middle-aged man was wal',
        'vanity-fair': 'As the manager of the Performance sits before the curtain on the ',
        'gullivers-travels': 'My father had a small estate in Nottinghamshire; I was the third ',
        'turn-of-the-screw': 'The story had held us, round the fire, sufficiently breathless, b',
        'golden-bowl': 'The Prince had always liked his London, when it had come to him; ',
        'way-of-all-flesh': 'When I was a small boy at the beginning of the century I remember',
        'kim': 'He sat, in defiance of municipal orders, astride the gun Zam Zamm',
        'dracula': '3 May. Bistritz._--Left Munich at 8:35 P. M., on 1st May, arrivin',
        'at-the-mountains-of-madness': 'I am forced into speech because men of science have refused to fo',
        'call-of-cthulhu': 'The most merciful thing in the world, I think, is the inability o',
        'dunwich-horror': 'When a traveler in north central Massachusetts takes the wrong fo',
        'boats-of-the-glen-carrig': 'Now we had been five days in the boats, and in all this time made',
        'phantastes': 'I awoke one morning with the usual perplexity of mind which accom',
        'lilith': 'I had just finished my studies at Oxford, and was taking a brief ',
        'great-god-pan': '“I am glad you came, Clarke; very glad indeed. I was not sure you',
        'house-of-souls': 'Edward Darnell awoke from a dream of an ancient wood, and of a cl',
        'the-willows': 'After leaving Vienna, and long before you come to Budapest, the D',
        'the-wendigo': 'A considerable number of hunting parties were out that year witho',
        'wood-beyond-the-world': 'Awhile ago there was a young man dwelling in a great and goodly c',
        'well-at-worlds-end': 'Long ago there was a little land, over which ruled a regulus or k',
        'angel-of-the-revolution': '"Victory! It flies!',
        'around-the-moon': 'A few years ago the world was suddenly astounded',
        'last-and-first-men': 'This is a work of fiction.',
        'journey-to-interior-of-earth': 'On the 24th of May, 1863',
        'to-the-lighthouse': '"Yes, of course, if it\'s fine tomorrow,"',
        'alice-in-wonderland': 'Alice was beginning to get very tired',
        'coming-race': 'I am a native of',
        'frankenstein': 'You will rejoice to hear',
        'invisible-man': 'The stranger came early in February',
        'martian-odyssey': 'Jarvis stretched himself',
        'mysterious-island': '“Are we rising again?',
        'time-machine': 'The Time Traveller (for so it will be convenient',
        'voyage-to-arcturus': 'On a March evening',
        'war-of-the-worlds': 'No one would have believed',
        'warlord-of-mars': 'In the shadows of the forest',
        'honeymoon-in-space': "About eight o'clock on the morning",
        'poison-belt': 'It is imperative that now at once',
    }
    if name in starts:
        matches = [i for i, row in enumerate(paragraphs) if row.startswith(starts[name])]
        if len(matches) != 1: raise ValueError(f'Expected one story start in {name}, got {len(matches)}')
        paragraphs = paragraphs[matches[0]:]
    if name == 'last-and-first-men':
        paragraphs = [row for row in paragraphs if not (
            row == 'T H E C H R O N I C L E' or
            (len(row) < 90 and re.match(r'^(?:[IVXLCDM]+ [A-Z]|[0-9]+\. [A-Z])', row)))]
    if name == 'looking-backward':
        paragraphs = [row for row in paragraphs if row not in ('JTABLE 5 28 1', "MR. BARTON'S SERMON")]
    if name == 'voyage-to-arcturus':
        paragraphs = [row for row in paragraphs if row != 'PANAWE’S STORY']
    if name in ('invisible-man', 'honeymoon-in-space'):
        paragraphs = [row for row in paragraphs if row not in ('EPILOGUE', 'THE EPILOGUE')]
    if name == 'book-of-nonsense':
        first = next((i for i, row in enumerate(paragraphs) if row.startswith('There was an Old Derry down Derry')), None)
        second = next((i for i, row in enumerate(paragraphs) if row.startswith('There was an Old Man with a beard')), None)
        if first is None or second is None: raise ValueError('Cannot find nonsense poems')
        paragraphs = [paragraphs[first]] + paragraphs[second:]
    ends_by_book = {'flatland': 'PREFACE TO THE SECOND AND REVISED EDITION, 1884. BY THE EDITOR', 'angel-of-the-revolution': 'MORRISON AND GIBB PRINTERS, EDINBURGH.', 'house-on-the-borderland': 'FOOTNOTES:'}
    if name in ends_by_book:
        matches = [i for i, row in enumerate(paragraphs) if row == ends_by_book[name]]
        if len(matches) != 1: raise ValueError(f'Cannot find end marker in {name}')
        paragraphs = paragraphs[:matches[0]]
    if name == 'island-of-doctor-moreau':
        indices = [i for i, row in enumerate(paragraphs) if row == 'NOTE.']
        if len(indices) == 1: paragraphs = paragraphs[:indices[0]]
    if name == 'last-and-first-men':
        ends = [i for i, row in enumerate(paragraphs) if row == 'TRANSCRIBER NOTES']
        if len(ends) != 1: raise ValueError('Cannot find transcriber notes')
        paragraphs = paragraphs[:ends[0]]
    if name == 'martian-odyssey':
        paragraphs = [row for row in paragraphs if not row.startswith('End of Project Gutenberg')]
    # These editions have extra Gutenberg notices or notes inside the wrapper.
    tail_markers = {
        'mrs-dalloway': 'Transcriber’s note',
        'book-of-dragons': "Transcriber's Notes:",
        'gullivers-travels': 'FOOTNOTES:',
    }
    if name in tail_markers:
        matches = [i for i, row in enumerate(paragraphs) if row == tail_markers[name]]
        if len(matches) != 1: raise ValueError(f'Cannot find notes in {name}')
        paragraphs = paragraphs[:matches[0]]
    if name in ('princess-and-curdie', 'second-jungle-book', 'little-princess', 'five-children-and-it'):
        paragraphs = [row for row in paragraphs if not re.match(
            r"(?i)^\*?(?:End of )?Project Gutenberg(?:’s|'s| Etext of )", row)]
    # Standalone section numbers in these editions are headings, not prose.
    roman_heading_books = {'boats-of-the-glen-carrig', 'golden-bowl', 'heart-of-darkness',
                           'house-of-souls', 'phantastes', 'tess-of-the-durbervilles',
                           'the-wendigo', 'turn-of-the-screw'}
    if name in roman_heading_books:
        paragraphs = [row for row in paragraphs if not re.fullmatch(r'[IVXLCDM]{1,8}', row)]
    if name == 'treasure-island':
        paragraphs = [row for row in paragraphs if not re.fullmatch(r'PART (?:ONE|TWO|THREE|FOUR|FIVE|SIX)--[^\n]+', row)]
    if name == 'well-at-worlds-end':
        paragraphs = [row for row in paragraphs if not re.fullmatch(r'BOOK (?:ONE|TWO|THREE|FOUR)', row)]
    # These editions put chapter titles on separate all-capital lines.
    heading_books = {'house-on-the-borderland', 'night-land', 'jekyll-and-hyde',
                     'war-of-the-worlds', 'warlord-of-mars', 'island-of-doctor-moreau',
                     'nonsense-songs', 'connecticut-yankee'}
    if name in heading_books:
        paragraphs = [row for row in paragraphs if not (
            len(row) <= 100 and re.fullmatch(r'[A-Z0-9 \t.,;:\-—?!’“”\'"()]+', row)
            and sum(ch.isalpha() for ch in row) >= 2 and not row.startswith(('\"', '“')))]
    return '\n'.join(paragraphs)+'\n' 

def main():
    p=argparse.ArgumentParser();p.add_argument('--download',action='store_true');a=p.parse_args()
    for name in ('books','clean'): (WORK/name).mkdir(parents=True,exist_ok=True)
    for name,number in BOOKS.items():
        raw=WORK/'books'/f'{name}.txt'; dest=WORK/'clean'/f'{name}.txt'
        if not raw.exists() and a.download:
            url=f'https://www.gutenberg.org/cache/epub/{number}/pg{number}.txt'
            with urllib.request.urlopen(url,timeout=60) as response: raw.write_bytes(response.read())
        if not raw.exists(): raise SystemExit(f'Missing {raw}; run with --download')
        data=clean(raw.read_text(encoding='utf-8-sig'), name); dest.write_text(data,encoding='utf-8')
        print(f'{name}: {dest.stat().st_size:,} bytes',flush=True)
    # Gutenberg Australia uses a different wrapper from the US site.
    other = WORK/'books'/'to-the-lighthouse.txt'
    if not other.exists() and a.download:
        with urllib.request.urlopen('https://gutenberg.net.au/ebooks01/0100101.txt', timeout=60) as response:
            other.write_bytes(response.read())
    if not other.exists(): raise SystemExit(f'Missing {other}; run with --download')
    story = other.read_text(encoding='utf-8-sig').replace('\r', '')
    start = re.search(r'(?m)^THE WINDOW[ \t]*$', story)
    end = re.search(r'(?m)^THE END[ \t]*$', story)
    if not start or not end or start.end() >= end.start(): raise ValueError('To the Lighthouse markers missing')
    wrapped = '*** START OF THE PROJECT GUTENBERG EBOOK LIGHTHOUSE ***\n' + story[start.end():end.start()] + '\n*** END OF THE PROJECT GUTENBERG EBOOK LIGHTHOUSE ***\n'
    lighthouse = clean(wrapped, 'to-the-lighthouse')
    (WORK/'clean'/'to-the-lighthouse.txt').write_text(lighthouse, encoding='utf-8')
    print(f'to-the-lighthouse: {(WORK/"clean"/"to-the-lighthouse.txt").stat().st_size:,} bytes',flush=True)
    subtitle=WORK/'books'/'tears-of-steel.srt'
    if not subtitle.exists() and a.download:
        with urllib.request.urlopen('https://download.blender.org/demo/movies/ToS/subtitles/TOS-en.srt', timeout=60) as response:
            subtitle.write_bytes(response.read())
    if not subtitle.exists(): raise SystemExit(f'Missing {subtitle}; run with --download')
    cues=[]
    for block in re.split(r'\n\s*\n', subtitle.read_text(encoding='utf-8-sig').replace('\r','')):
        rows=[row.strip() for row in block.splitlines() if row.strip()]
        if len(rows)>=3 and '-->' in rows[1]:
            cue=re.sub(r'<[^>]+>', '', ' '.join(rows[2:])).strip()
            if cue: cues.append(cue)
    if not cues: raise ValueError('No subtitle cues found')
    (WORK/'clean'/'tears-of-steel.txt').write_text('\n'.join(cues)+'\n',encoding='utf-8')
    print(f'tears-of-steel subtitles: {(WORK/"clean"/"tears-of-steel.txt").stat().st_size:,} bytes',flush=True)
    lines=WORK/'lines.txt'
    if not lines.exists(): lines.write_text('# Write one character line per line below. Lines starting with # are ignored.\n')
    personal=[x.strip() for x in lines.read_text().splitlines() if x.strip() and not x.lstrip().startswith('#')]
    # Hold out complete paragraphs before repeating personal lines, so validation never overlaps.
    train, val = [], []
    # Keep each book in order; take the final one percent as a separate check.
    for name in list(BOOKS) + ['to-the-lighthouse', 'tears-of-steel']:
        rows = (WORK/'clean'/f'{name}.txt').read_text().splitlines()
        n = max(1, len(rows)//100)
        train.extend(rows[:-n]); val.extend(rows[-n:])
    # Repeated stock lines must not leak into the check set.
    held = set(val)
    train = [row for row in train if row not in held]
    personal_size=sum(len(x)+1 for x in personal)
    repeats=math.ceil(2*sum(len(x)+1 for x in train)/personal_size) if personal_size else 0
    train += personal*repeats
    (WORK/'train.txt').write_text('\n'.join(train)+'\n'); (WORK/'val.txt').write_text('\n'.join(val)+'\n')
    sys.path.insert(0,str(WORK/'python'))
    import sentencepiece as spm
    spm.SentencePieceTrainer.train(input=str(WORK/'train.txt'),model_prefix=str(WORK/'tokenizer'),vocab_size=4000,model_type='bpe',max_sentence_length=65536,byte_fallback=True,unk_id=0,bos_id=1,eos_id=2,pad_id=-1,character_coverage=1.0,num_threads=4)
    sp=spm.SentencePieceProcessor(model_file=str(WORK/'tokenizer.model'))
    pieces=[('\n<s>\n' if i==1 else '\n</s>\n' if i==2 else sp.id_to_piece(i).replace('▁',' ')).encode() for i in range(sp.vocab_size())]
    with (WORK/'tokenizer.bin').open('wb') as f:
        f.write(struct.pack('<i',max(map(len,pieces))))
        for i, piece in enumerate(pieces):
            f.write(struct.pack('<fi',sp.get_score(i),len(piece)));f.write(piece)
    counts={}
    for name,rows in [('train',train),('val',val)]:
        count=0
        with (WORK/f'{name}.bin').open('wb') as f:
            for row in rows:
                ids=[1]+sp.encode(row)+[2]; f.write(struct.pack('<'+'H'*len(ids),*ids)); count+=len(ids)
        counts[name]=count
    digest = hashlib.sha256((WORK/'tokenizer.model').read_bytes()).hexdigest()
    (WORK/'tokenizer-provenance.json').write_text(json.dumps({'tokenizer_sha256': digest})+'\n')
    print('RESULT',json.dumps({'clean_bytes':sum((WORK/'clean'/f'{x}.txt').stat().st_size for x in BOOKS)+(WORK/'clean'/'tears-of-steel.txt').stat().st_size+(WORK/'clean'/'to-the-lighthouse.txt').stat().st_size,'tokenizer_bin_bytes':(WORK/'tokenizer.bin').stat().st_size,'tokenizer_model_bytes':(WORK/'tokenizer.model').stat().st_size,'tokens':counts,'personal_lines':len(personal)}))
if __name__=='__main__': main()
