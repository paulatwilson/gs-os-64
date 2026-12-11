#!/usr/bin/env python3
"""Save the current situation holdout for fair future comparisons."""
import argparse
import hashlib
import json
import struct
from pathlib import Path
from focus import WORK, examples, sha, spm


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('output', type=Path, help='new manifest inside work/brain')
    args = p.parse_args()
    output = args.output.resolve()
    if not output.is_relative_to(WORK.resolve()): p.error('output must be inside work/brain')
    if output.exists(): raise SystemExit(f'{output} exists; left unchanged')
    base = WORK / 'npc/situations'
    record = json.loads((base / 'tokenizer-provenance.json').read_text())
    if record['sources']['lines-situations.txt'] != sha(WORK/'lines-situations.txt'):
        raise SystemExit('Situation source differs from prepared data')
    tokenizer_path = WORK/'tokenizer.model'
    if record['tokenizer_sha256'] != sha(tokenizer_path): raise SystemExit('Tokenizer differs from prepared data')
    tokenizer = spm.SentencePieceProcessor(model_file=str(tokenizer_path))
    rows = examples(base/'val.bin', tokenizer, 128)
    training = examples(base/'train.bin', tokenizer, 128)
    if {x[2] for x in rows} & {x[2] for x in training}: raise SystemExit('Held-out replies overlap training')
    source_rows = {x.strip() for x in (WORK/'lines-situations.txt').read_text(encoding='utf-8').splitlines()}
    val_rows = [f'[Mood: {mood}] [Situation: {situation}] -> "{reply}"' for _, _, reply, (mood, situation) in rows]
    if not set(val_rows) <= source_rows: raise SystemExit('Prepared held-out lines differ from source')
    digest = hashlib.sha256()
    for row in val_rows:
        ids = [1] + tokenizer.encode(row) + [2]
        digest.update(struct.pack('<' + 'H' * len(ids), *ids))
    if digest.hexdigest() != sha(base/'val.bin'): raise SystemExit('Could not reproduce the exact held-out token file')
    result = {'version': 1, 'tokenizer_sha256': sha(tokenizer_path),
              'validation_sha256': digest.hexdigest(), 'validation_rows': val_rows}
    with output.open('x', encoding='utf-8') as f: json.dump(result, f, ensure_ascii=False, indent=2); f.write('\n')
    print(f'Froze {len(val_rows)} held-out examples in {output}. The source and token files are unchanged.')

if __name__ == '__main__': main()
