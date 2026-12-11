#!/usr/bin/env python3
"""Prepare or run a reply-focused experiment from an existing brain checkpoint."""
import argparse
import hashlib
import json
import os
import re
import shutil
import sys
import time
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
WORK = ROOT / 'work/brain'
sys.path[:0] = [str(WORK / 'python'), str(ROOT / 'tools/brain/llama2c')]

import numpy as np
import sentencepiece as spm
import torch
from model import ModelArgs, Transformer
from export import model_export

PATTERN = re.compile(r'^\[Mood: ([^\]]+)\] \[Situation: ([^\]]+)\] -> "(.+)"$')


def sha(path):
    h = hashlib.sha256()
    with path.open('rb') as f:
        for block in iter(lambda: f.read(1024 * 1024), b''): h.update(block)
    return h.hexdigest()


def examples(path, tokenizer, context):
    """Read whole examples, keeping the prompt but scoring only the reply."""
    data = np.fromfile(path, dtype='<u2').tolist()
    rows, current = [], None
    for token in data:
        if token == 1:
            if current is not None: raise ValueError(f'Nested BOS in {path}')
            current = [1]
        elif token == 2:
            if current is None: raise ValueError(f'EOS without BOS in {path}')
            current.append(2)
            text = tokenizer.decode(current[1:-1])
            match = PATTERN.fullmatch(text)
            if not match: raise ValueError(f'Bad situation example in {path}')
            prefix = f'[Mood: {match[1]}] [Situation: {match[2]}] -> "'
            prefix_ids = [1] + tokenizer.encode(prefix)
            if current[:len(prefix_ids)] != prefix_ids:
                raise ValueError('Tokenizer joined a prompt token to a reply; refusing to guess the boundary')
            if len(current) > context + 1: raise ValueError(f'Example exceeds context in {path}')
            if len(current) <= len(prefix_ids) + 1: raise ValueError(f'Empty response in {path}')
            rows.append((current, len(prefix_ids), match[3], (match[1], match[2])))
            current = None
        elif current is None:
            raise ValueError(f'Token outside an example in {path}')
        else:
            current.append(token)
    if current is not None or not rows: raise ValueError(f'Incomplete or empty {path}')
    return rows


def batch(rows, context, device):
    x = np.zeros((len(rows), context), dtype=np.int64)
    y = np.full((len(rows), context), -1, dtype=np.int64)
    for i, (ids, prefix_len, _, _) in enumerate(rows):
        n = len(ids) - 1
        x[i, :n] = ids[:-1]
        y[i, prefix_len - 1:n] = ids[prefix_len:]
    return torch.from_numpy(x).to(device), torch.from_numpy(y).to(device)


def situation_groups(rows):
    groups = {}
    for index, row in enumerate(rows):
        groups.setdefault(row[3], []).append(index)
    return [groups[key] for key in sorted(groups)]


def balanced_indices(groups, count, rng):
    # Choose a label pair uniformly, then an example within that pair.
    picks = rng.integers(0, len(groups), size=count)
    return [group[int(rng.integers(0, len(group)))] for group in (groups[i] for i in picks)]


def reply_loss(model, rows, context, batch_size, device):
    model.eval(); total = count = 0
    with torch.no_grad():
        for offset in range(0, len(rows), batch_size):
            x, y = batch(rows[offset:offset + batch_size], context, device)
            model(x, y)
            n = int((y != -1).sum().item())
            total += model.last_loss.item() * n; count += n
    return total / count


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('checkpoint', type=Path, help='source checkpoint.pt or numbered checkpoint')
    p.add_argument('--start', action='store_true', help='run training; otherwise print the plan')
    p.add_argument('--measure', action='store_true', help='measure all held-out replies without training')
    p.add_argument('--balanced', action='store_true', help='sample mood/situation pairs evenly rather than individual examples')
    p.add_argument('--steps', type=int, default=600)
    p.add_argument('--batch', type=int, default=8)
    p.add_argument('--learning-rate', type=float, default=0.00003)
    p.add_argument('--checkpoint-every', type=int, default=200)
    p.add_argument('--seed', type=int, default=64)
    args = p.parse_args()
    if args.steps < 1 or args.batch < 1 or args.learning_rate <= 0 or args.checkpoint_every < 1:
        p.error('steps, batch, learning rate and checkpoint interval must be positive')
    if args.start and args.measure: p.error('use either --start or --measure')
    if not args.checkpoint.is_file(): p.error('checkpoint does not exist')
    # Only load checkpoints we created ourselves. PyTorch checkpoint files can run code.
    ck = torch.load(args.checkpoint, map_location='cpu', weights_only=False)
    parent = ck['provenance']; inputs = parent['inputs']; folder = args.checkpoint.parent
    if parent.get('notice') not in ('Non-commercial corpus; do not use commercially', 'Base corpus'):
        raise SystemExit('Unknown source provenance')
    tokenizer_path = folder / 'tokenizer.model'
    if sha(tokenizer_path) != parent['tokenizer_sha256']: raise SystemExit('Checkpoint tokenizer does not match')
    data_paths = {}
    for split in ('train', 'val'):
        key = f'npc/situations/{split}.bin'
        path = WORK / key
        if not path.exists() or sha(path) != inputs.get(key):
            path = folder / 'situation-data' / f'{split}.bin'
        if not path.exists() or sha(path) != inputs.get(key):
            raise SystemExit(f'{key} differs from the source run. Restore the matching data before this experiment.')
        data_paths[split] = path
    tokenizer = spm.SentencePieceProcessor(model_file=str(tokenizer_path))
    context = ck['model_args']['max_seq_len']
    sets = {k: examples(v, tokenizer, context) for k, v in data_paths.items()}
    train_responses = {row[2] for row in sets['train']}
    val_responses = {row[2] for row in sets['val']}
    if train_responses & val_responses: raise SystemExit('A held-out response also appears in situation training')
    train_labels = {row[3] for row in sets['train']}
    unseen_labels = sum(row[3] not in train_labels for row in sets['val'])
    print('Source:', args.checkpoint)
    print('Examples:', len(sets['train']), 'training,', len(sets['val']), 'held out;', unseen_labels, 'held-out examples with unseen labels')
    print('Training scores replies only; full prompts are supplied. Books are not sampled during this experiment.')
    print('Sampling:', 'uniform mood/situation pairs' if args.balanced else 'uniform examples')
    print(f'Steps: {args.steps}; batch: {args.batch}; learning rate: {args.learning_rate}; validation and checkpoints every {args.checkpoint_every} steps')
    print('Source terms:', parent['notice'])
    if not args.start and not args.measure:
        print('Plan only. No training started. Add --start to run.')
        return
    torch.manual_seed(args.seed)
    model = Transformer(ModelArgs(**ck['model_args']))
    model.load_state_dict(ck['model'])
    if args.measure:
        torch.set_num_threads(2)
        score = reply_loss(model, sets['val'], context, args.batch, 'cpu')
        print(f'Full held-out reply loss: {score:.4f} (lower is better). No training started.')
        return
    rng = np.random.default_rng(args.seed)
    groups = situation_groups(sets['train']) if args.balanced else None
    device = 'mps' if torch.backends.mps.is_available() else 'cpu'
    model.to(device)
    optimiser = torch.optim.AdamW(model.parameters(), lr=args.learning_rate, weight_decay=0.01)
    # A fresh optimizer is intentional: this is a new reply-focused experiment.
    noncommercial = parent['notice'] == 'Non-commercial corpus; do not use commercially'
    root = WORK / ('runs-noncommercial' if noncommercial else 'runs')
    root.mkdir(parents=True, exist_ok=True)
    run = root / (time.strftime('%Y%m%d-%H%M%S') + '-focus-' + str(os.getpid()))
    run.mkdir(exist_ok=False)
    provenance = {'args': vars(args) | {'checkpoint': str(args.checkpoint)}, 'device': device,
                  'parameters': sum(x.numel() for x in model.parameters()), 'tokenizer_sha256': parent['tokenizer_sha256'],
                  'inputs': inputs, 'notice': parent['notice'], 'parent_checkpoint_sha256': sha(args.checkpoint),
                  'objective': 'reply tokens and EOS only; complete labelled prompts'}
    (run / 'manifest.json').write_text(json.dumps(provenance, indent=2) + '\n')
    shutil.copyfile(tokenizer_path, run / 'tokenizer.model')
    shutil.copyfile(folder / 'tokenizer.bin', run / 'tokenizer.bin')
    (run / 'situation-data').mkdir()
    for split, path in data_paths.items(): shutil.copyfile(path, run / 'situation-data' / (split + '.bin'))
    print('Device:', device, '\nRun directory:', run, flush=True)

    start = time.monotonic()
    history = []
    def check(step):
        score = reply_loss(model, sets['val'], context, args.batch, device)
        history.append({'step': step, 'reply_validation_loss': score})
        (run / 'focus-validation.json').write_text(json.dumps(history, indent=2) + '\n')
        print(f'step {step}/{args.steps} held-out reply loss {score:.3f}, {time.monotonic()-start:.1f}s', flush=True)
    check(0)
    for step in range(1, args.steps + 1):
        model.train()
        indices = balanced_indices(groups, args.batch, rng) if groups is not None else rng.integers(0, len(sets['train']), size=args.batch)
        x, y = batch([sets['train'][i] for i in indices], context, device)
        optimiser.zero_grad(set_to_none=True); model(x, y); loss = model.last_loss
        loss.backward(); torch.nn.utils.clip_grad_norm_(model.parameters(), 1.0); optimiser.step()
        if step % args.checkpoint_every == 0 or step == args.steps:
            check(step)
            if step < args.steps:
                torch.save({'model': model.state_dict(), 'optimizer': optimiser.state_dict(), 'model_args': ck['model_args'],
                            'step': step, 'provenance': provenance}, run / f'checkpoint-{step:06d}.pt')
    torch.save({'model': model.state_dict(), 'model_args': ck['model_args'], 'provenance': provenance}, run / 'checkpoint.pt')
    model_export(model, str(run / 'model.bin'), version=0)
    print('Model:', run / 'model.bin', flush=True)

if __name__ == '__main__': main()
