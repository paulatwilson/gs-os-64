#!/usr/bin/env python3
"""Compare saved brain checkpoints with fixed prompts and validation batches."""
import argparse
import hashlib
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
WORK = ROOT / 'work/brain'
sys.path[:0] = [str(WORK / 'python'), str(ROOT / 'tools/brain/llama2c')]

import numpy as np
import sentencepiece as spm
import torch
from model import ModelArgs, Transformer

# Legacy prompts remain unchanged for comparisons with earlier reports.
PROMPTS = [
    ('Happy', 'Greeting the user'), ('Sad', 'User is leaving'),
    ('Curious', 'Hearing something unfamiliar'), ('Annoyed', 'Being interrupted'),
    ('Tired', 'Late at night'), ('Scared', 'Facing an unknown threat'),
    ('Proud', 'Helping the user succeed'), ('Confused', 'Nonsensical user input'),
]
KNOWN_PROMPTS = [
    ('Happy', 'Greeting the user'), ('Sad', 'User is leaving'),
    ('Curious', 'Finding something strange'), ('Annoyed', 'Being rushed'),
    ('Tired', 'Late at night'), ('Scared', 'Strange program approaching'),
    ('Proud', 'Teaching the user something'), ('Confused', "Doesn't understand what was typed"),
]

def sha(path):
    h = hashlib.sha256()
    with path.open('rb') as f:
        for block in iter(lambda: f.read(1024 * 1024), b''): h.update(block)
    return h.hexdigest()

def situation_replies(checkpoint, run, tokenizer):
    """Read only the exact situation training tokens used by this checkpoint."""
    relative = 'npc/situations/train.bin'
    expected = checkpoint['provenance']['inputs'].get(relative)
    if expected is None: return None
    path = WORK / relative
    if not path.exists() or sha(path) != expected:
        path = run / 'situation-data/train.bin'
    if not path.exists() or sha(path) != expected: return None
    ids = np.fromfile(path, dtype='<u2')
    replies = {}
    start = None
    for i, token in enumerate(ids):
        if token == 1:
            start = i + 1
        elif token == 2 and start is not None:
            row = tokenizer.decode(ids[start:i].tolist())
            match = re.fullmatch(r'\[Mood: ([^\]]+)\] \[Situation: ([^\]]+)\] -> "(.*)"', row)
            if match: replies.setdefault(match.group(3), set()).add((match.group(1), match.group(2)))
            start = None
    return replies

def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('checkpoint', type=Path, help='checkpoint.pt or a numbered checkpoint')
    parser.add_argument('--batches', type=int, default=10)
    parser.add_argument('--samples', type=int, default=1, help='repeatable replies per prompt')
    parser.add_argument('--seed', type=int, default=1, help='first sampling seed')
    parser.add_argument('--prompts', choices=('legacy', 'known', 'both'), default='legacy',
                        help='legacy prompts, known training labels, or both')
    args = parser.parse_args()
    if args.batches < 1 or args.samples < 1: parser.error('batches and samples must be positive')
    run = args.checkpoint.parent
    torch.set_num_threads(2)
    checkpoint = torch.load(args.checkpoint, map_location='cpu', weights_only=False)
    provenance = checkpoint['provenance']
    tokenizer_path = run / 'tokenizer.model'
    if sha(tokenizer_path) != provenance['tokenizer_sha256']:
        raise SystemExit('Run tokenizer does not match checkpoint')
    tokenizer = spm.SentencePieceProcessor(model_file=str(tokenizer_path))
    known_replies = situation_replies(checkpoint, run, tokenizer)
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
            if relative == 'npc/conversations/val.bin' and (not path.exists() or sha(path) != expected):
                path = run / 'conversation-data/val.bin'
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
        print(f'\nSample replies, seeds {args.seed} to {args.seed + args.samples - 1}, temperature 0.8, top 40:')
        if known_replies is None:
            print('  Exact-match check unavailable: matching situation training data not found.')
        prompts = PROMPTS if args.prompts == 'legacy' else KNOWN_PROMPTS if args.prompts == 'known' else PROMPTS + KNOWN_PROMPTS
        print('  Prompt set:', args.prompts)
        for mood, situation in prompts:
            prefix = f'[Mood: {mood}] [Situation: {situation}] -> "'
            for seed in range(args.seed, args.seed + args.samples):
                ids = [1] + tokenizer.encode(prefix); output = []
                torch.manual_seed(seed)
                for _ in range(40):
                    logits = model(torch.tensor([ids[-context:]]))[0, -1] / 0.8
                    top = torch.topk(logits, min(40, len(logits)))
                    token = top.indices[torch.multinomial(torch.softmax(top.values, dim=-1), 1)].item()
                    if token == 2: break
                    ids.append(token); output.append(token)
                text = tokenizer.decode(output)
                # Only mark a complete quoted reply, not a partial or similar one.
                complete = text.endswith('"')
                reply = text[:-1] if complete else text
                marker = ''
                if complete and known_replies is not None and reply in known_replies:
                    labels = known_replies[reply]
                    marker = ' [exact situation training line]'
                    if (mood, situation) in labels:
                        marker += ' [same labels]'
                    else:
                        marker += ' [different labels: ' + '; '.join(f'{m} / {s}' for m, s in sorted(labels)) + ']'
                print(f'  {mood} / {situation} (seed {seed}): {text!r}{marker}')

if __name__ == '__main__': main()
