#!/usr/bin/env python3
"""Compare saved brain checkpoints with fixed prompts and validation batches."""
import argparse
import hashlib
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
WORK = ROOT / 'work/brain'
sys.path[:0] = [str(WORK / 'python'), str(ROOT / 'tools/brain/llama2c')]

import numpy as np
import sentencepiece as spm
import torch
from model import ModelArgs, Transformer

PROMPTS = [
    ('Happy', 'Greeting the user'), ('Sad', 'User is leaving'),
    ('Curious', 'Hearing something unfamiliar'), ('Annoyed', 'Being interrupted'),
    ('Tired', 'Late at night'), ('Scared', 'Facing an unknown threat'),
    ('Proud', 'Helping the user succeed'), ('Confused', 'Nonsensical user input'),
]

def sha(path):
    h = hashlib.sha256()
    with path.open('rb') as f:
        for block in iter(lambda: f.read(1024 * 1024), b''): h.update(block)
    return h.hexdigest()

def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('checkpoint', type=Path, help='checkpoint.pt or a numbered checkpoint')
    parser.add_argument('--batches', type=int, default=10)
    args = parser.parse_args()
    if args.batches < 1: parser.error('batches must be positive')
    run = args.checkpoint.parent
    torch.set_num_threads(2)
    checkpoint = torch.load(args.checkpoint, map_location='cpu', weights_only=False)
    provenance = checkpoint['provenance']
    tokenizer_path = run / 'tokenizer.model'
    if sha(tokenizer_path) != provenance['tokenizer_sha256']:
        raise SystemExit('Run tokenizer does not match checkpoint')
    tokenizer = spm.SentencePieceProcessor(model_file=str(tokenizer_path))
    model = Transformer(ModelArgs(**checkpoint['model_args']))
    model.load_state_dict(checkpoint['model']); model.eval()
    context = checkpoint['model_args']['max_seq_len']
    print('Checkpoint:', args.checkpoint)
    print('Validation: mean loss per source, fixed random batches; lower is better')
    with torch.inference_mode():
        for relative, expected in provenance['inputs'].items():
            if not relative.endswith('/val.bin') and relative != 'val.bin': continue
            path = WORK / relative
            if relative == 'npc/situations/val.bin' and (not path.exists() or sha(path) != expected):
                path = run / 'situation-data/val.bin'
            if not path.exists() or sha(path) != expected:
                print(f'  {relative}: skipped, matching validation data unavailable')
                continue
            data = np.memmap(path, dtype='<u2', mode='r')
            rng = np.random.default_rng(123)
            scores = []
            for _ in range(args.batches):
                offsets = rng.integers(0, len(data)-context-1, size=4)
                x = torch.tensor(np.stack([np.asarray(data[i:i+context], dtype=np.int64) for i in offsets]))
                y = torch.tensor(np.stack([np.asarray(data[i+1:i+context+1], dtype=np.int64) for i in offsets]))
                model(x, y); scores.append(model.last_loss.item())
            print(f'  {relative}: {sum(scores)/len(scores):.3f}')
        print('\nSample replies, seed 1, temperature 0.8, top 40:')
        for mood, situation in PROMPTS:
            prefix = f'[Mood: {mood}] [Situation: {situation}] -> "'
            ids = [1] + tokenizer.encode(prefix); output = []
            torch.manual_seed(1)
            for _ in range(40):
                logits = model(torch.tensor([ids[-context:]]))[0, -1] / 0.8
                top = torch.topk(logits, min(40, len(logits)))
                token = top.indices[torch.multinomial(torch.softmax(top.values, dim=-1), 1)].item()
                if token == 2: break
                ids.append(token); output.append(token)
            print(f'  {mood} / {situation}: {tokenizer.decode(output)!r}')

if __name__ == '__main__': main()
