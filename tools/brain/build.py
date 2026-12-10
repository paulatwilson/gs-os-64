#!/usr/bin/env python3
"""Build a small text corpus and llama2.c-compatible tokenizer. No model training."""
import argparse, json, math, random, re, struct, sys, urllib.request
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
}

def clean(text):
    start = re.search(r'^\*\*\* START OF (?:THE|THIS) PROJECT GUTENBERG EBOOK.*?\*\*\*\s*$', text, re.I|re.M)
    end = re.search(r'^\*\*\* END OF (?:THE|THIS) PROJECT GUTENBERG EBOOK.*?\*\*\*\s*$', text, re.I|re.M)
    if not start or not end or start.end() >= end.start(): raise ValueError('Gutenberg markers missing')
    text = text[start.end():end.start()].replace('\r','').replace('\ufeff','')
    text = re.sub(r'\[(?:(?:Cover|Frontispiece) )?(?:Illustration|Illustrations|Illustrated|Footnote)[^\]]*\]', '', text, flags=re.I|re.S)
    text = re.sub(r'\[(?:\d+|[A-Z])\]', '', text)
    text = re.sub(r'(?m)^\s*(?:CHAPTER|BOOK|PART)\s+(?:[IVXLCDM]+|\d+)(?:[.\s:—-]+[^\n]*)?\s*$', '', text, flags=re.I)
    text = re.sub(r'(?m)^\s*(?:\d+|[IVXLCDM]+)\.\s*$', '', text)
    text = re.sub(r'(?m)^\s*\*\s*\*\s*\*.*$', '', text)
    text = re.sub(r'(?<!\w)_(?=\w)|(?<=\w)_(?!\w)', '', text)
    paragraphs = []
    in_contents = False
    for p in re.split(r'\n\s*\n', text):
        p = re.sub(r'\s+', ' ', p).strip()
        if re.fullmatch(r'(?:table of )?contents[.:]?', p, re.I):
            in_contents = True
            continue
        if in_contents:
            if len(re.findall(r'\b[IVXLCDM]{1,6}\b', p)) >= 4: continue
            if len(p) < 300 or re.search(r'\b(?:chapter|section|illustration)\b', p, re.I): continue
            in_contents = False
        if p: paragraphs.append(p)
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
        data=clean(raw.read_text(encoding='utf-8-sig')); dest.write_text(data,encoding='utf-8')
        print(f'{name}: {dest.stat().st_size:,} bytes',flush=True)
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
    paras=[]
    for name in BOOKS: paras.extend((WORK/'clean'/f'{name}.txt').read_text().splitlines())
    paras.extend((WORK/'clean'/'tears-of-steel.txt').read_text().splitlines())
    random.Random(64).shuffle(paras); n=max(1,len(paras)//100)
    personal_size=sum(len(x)+1 for x in personal)
    repeats=math.ceil(2*sum(len(x)+1 for x in paras[n:])/personal_size) if personal_size else 0
    train=paras[n:]+personal*repeats; val=paras[:n]
    (WORK/'train.txt').write_text('\n'.join(train)+'\n'); (WORK/'val.txt').write_text('\n'.join(val)+'\n')
    sys.path.insert(0,str(WORK/'python'))
    import sentencepiece as spm
    spm.SentencePieceTrainer.train(input=str(WORK/'train.txt'),model_prefix=str(WORK/'tokenizer'),vocab_size=4000,model_type='bpe',byte_fallback=True,unk_id=0,bos_id=1,eos_id=2,pad_id=-1,character_coverage=1.0,num_threads=4)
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
    print('RESULT',json.dumps({'clean_bytes':sum((WORK/'clean'/f'{x}.txt').stat().st_size for x in BOOKS)+(WORK/'clean'/'tears-of-steel.txt').stat().st_size,'tokenizer_bin_bytes':(WORK/'tokenizer.bin').stat().st_size,'tokenizer_model_bytes':(WORK/'tokenizer.model').stat().st_size,'tokens':counts,'personal_lines':len(personal)}))
if __name__=='__main__': main()
