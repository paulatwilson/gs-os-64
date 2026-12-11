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
CONVERSATION_PATTERN = re.compile(r'^\[Mood: ([^\]]+)\] \[Situation: ([^\]]+)\] \[User: ([^\]]+)\] -> "(.+)"$')


def sha(path):
    h = hashlib.sha256()
    with path.open('rb') as f:
        for block in iter(lambda: f.read(1024 * 1024), b''): h.update(block)
    return h.hexdigest()


def examples(path, tokenizer, context, conversation=False):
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
            match = (CONVERSATION_PATTERN if conversation else PATTERN).fullmatch(text)
            if not match: raise ValueError(f'Bad situation example in {path}')
            prefix = (f'[Mood: {match[1]}] [Situation: {match[2]}] [User: {match[3]}] -> "'
                      if conversation else f'[Mood: {match[1]}] [Situation: {match[2]}] -> "')
            reply = match[4] if conversation else match[3]
            prefix_ids = [1] + tokenizer.encode(prefix)
            if current[:len(prefix_ids)] != prefix_ids:
                raise ValueError('Tokenizer joined a prompt token to a reply; refusing to guess the boundary')
            if len(current) > context + 1: raise ValueError(f'Example exceeds context in {path}')
            if len(current) <= len(prefix_ids) + 1: raise ValueError(f'Empty response in {path}')
            rows.append((current, len(prefix_ids), reply, (match[1], match[2])))
            current = None
        elif current is None:
            raise ValueError(f'Token outside an example in {path}')
        else:
            current.append(token)
    if current is not None or not rows: raise ValueError(f'Incomplete or empty {path}')
    return rows


def game_role_examples(source, tokenizer, context):
    rows = []
    messages = set()
    for filename in ('game-role-draft-v1.json', 'game-role-language-draft-v1.json'):
        for case in json.loads((WORK / filename).read_bytes()):
            user = case['prompt'].split('[User: ', 1)[1].split(']', 1)[0]
            messages.add(user.casefold())
    prompts = set()
    for row in json.loads(source)['examples']:
        prompt, target, user = row['prompt'], row['target'], row['user']
        if (f'[User: {user}]' not in prompt or user.casefold() in messages
                or prompt in prompts or not target.strip()):
            raise ValueError('Invalid, duplicate or held-out game-role example')
        prompts.add(prompt)
        prefix = [1] + tokenizer.encode(prompt)
        ids = [1] + tokenizer.encode(prompt + target) + [2]
        if len(ids) > context + 1 or ids[:len(prefix)] != prefix or len(ids) <= len(prefix) + 1:
            raise ValueError('Game-role example exceeds context or has an invalid target boundary')
        rows.append((ids, len(prefix), target, row['task']))
    if not rows:
        raise ValueError('Empty game-role training set')
    return rows


def state_preferences(source, tokenizer, context):
    groups = {}
    for row in json.loads(source)['examples']:
        if row['task'] == 'state_pair':
            key = re.sub(r' \[State: [^\]]+\]', '', row['prompt'], count=1)
            if key == row['prompt']:
                raise ValueError('A state pair needs a State field')
            groups.setdefault(key, []).append(row)
    pairs = []
    for first, second in groups.values():
        if first['target'] == second['target']:
            raise ValueError('A state pair needs different replies')
        rows = []
        for current, other in ((first, second), (second, first)):
            prefix = [1] + tokenizer.encode(current['prompt'])
            for reply in (current['target'], other['target']):
                ids = [1] + tokenizer.encode(current['prompt'] + reply) + [2]
                if ids[:len(prefix)] != prefix or len(ids) > context + 1:
                    raise ValueError('Invalid state preference token boundary or context')
                rows.append((ids, len(prefix), reply, 'state_pair'))
        pairs.append(rows)
    if not pairs:
        raise ValueError('No state pairs found')
    return pairs


def preference_margins(model, pairs, context, device):
    rows = [row for pair in pairs for row in pair]
    x, y = batch(rows, context, device)
    logits = model(x, y)
    present = y != -1
    token_scores = logits.log_softmax(dim=-1).gather(-1, y.clamp_min(0).unsqueeze(-1)).squeeze(-1)
    reply_scores = (token_scores * present).sum(dim=1) / present.sum(dim=1)
    return reply_scores[::2] - reply_scores[1::2]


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


def sample_training_rows(base, groups, extra, fraction, count, rng, extra_rng):
    # Always draw the original batch first, so the same seed reproduces the
    # earlier experiment wherever an extra example is not substituted.
    indices = balanced_indices(groups, count, rng) if groups is not None else rng.integers(0, len(base), size=count)
    rows = [base[i] for i in indices]
    if extra:
        for i in range(count):
            if extra_rng.random() < fraction:
                rows[i] = extra[int(extra_rng.integers(0, len(extra)))]
    return rows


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
    p.add_argument('--situations', type=Path, help='use a verified expanded situation set inside work/brain')
    p.add_argument('--conversation', type=Path, help='mix in a verified conversation set inside work/brain')
    p.add_argument('--game-role', type=Path, help='mix in game-role training drafts inside work/brain')
    p.add_argument('--stories-only', action='store_true',
                    help='train only on the stories in --game-role')
    p.add_argument('--state-preference', action='store_true', help='also reward the fitting reply over its paired alternative')
    p.add_argument('--extra-fraction', type=float, default=0.1, help='fraction of batch examples replaced with additions (default: 0.1)')
    p.add_argument('--steps', type=int, default=600)
    p.add_argument('--batch', type=int, default=8)
    p.add_argument('--learning-rate', type=float, default=0.00003)
    p.add_argument('--checkpoint-every', type=int, default=200)
    p.add_argument('--seed', type=int, default=64)
    args = p.parse_args()
    if args.steps < 1 or args.batch < 1 or args.learning_rate <= 0 or args.checkpoint_every < 1:
        p.error('steps, batch, learning rate and checkpoint interval must be positive')
    if not 0 < args.extra_fraction < 1: p.error('extra fraction must be greater than 0 and less than 1')
    if args.start and args.measure: p.error('use either --start or --measure')
    if sum(path is not None for path in (args.situations, args.conversation, args.game_role)) > 1:
        p.error('choose one extra dataset per experiment')
    if args.state_preference and not args.game_role:
        p.error('--state-preference requires --game-role')
    if args.stories_only and (not args.game_role or args.state_preference or args.balanced):
        p.error('--stories-only requires --game-role and uses uniform story sampling')
    if not args.checkpoint.is_file(): p.error('checkpoint does not exist')
    # Only load checkpoints we created ourselves. PyTorch checkpoint files can run code.
    ck = torch.load(args.checkpoint, map_location='cpu', weights_only=False)
    parent = ck['provenance']; inputs = dict(parent['inputs']); folder = args.checkpoint.parent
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
    original_training = sets['train']
    extra_training = []
    conversation_validation = None
    conversation_paths = None
    if args.situations:
        expanded = args.situations.resolve()
        if not expanded.is_relative_to(WORK.resolve()): p.error('situations must be inside work/brain')
        manifest = json.loads((expanded/'tokenizer-provenance.json').read_text())
        if manifest['tokenizer_sha256'] != parent['tokenizer_sha256']:
            raise SystemExit('Expanded situations use a different tokenizer')
        sources = manifest['sources']
        extra = (WORK / sources['extra_path']).resolve()
        if not extra.is_relative_to(WORK.resolve()) or sha(extra) != sources['extra_lines_sha256']:
            raise SystemExit('Extra lines changed since the expanded data was prepared')
        if sha(WORK/'lines-situations.txt') != sources['lines-situations.txt']:
            raise SystemExit('Original lines changed since the expanded data was prepared')
        candidate_paths = {key: expanded/f'{key}.bin' for key in ('train', 'val')}
        if any(sha(path) != manifest.get('token_sha256', {}).get(key) for key, path in candidate_paths.items()):
            raise SystemExit('Expanded token files changed since preparation')
        if sha(candidate_paths['val']) != inputs['npc/situations/val.bin']:
            raise SystemExit('Expanded data changed the held-out token file')
        candidate = {key: examples(path, tokenizer, context) for key, path in candidate_paths.items()}
        original_rows = {tuple(row[0]) for row in sets['train']}
        expanded_rows = {tuple(row[0]) for row in candidate['train']}
        if len(expanded_rows) != len(candidate['train']) or not original_rows < expanded_rows:
            raise SystemExit('Expanded training data must be a duplicate-free strict superset of the original')
        extra_training = [row for row in candidate['train'] if tuple(row[0]) not in original_rows]
        print('Expanded set:', len(expanded_rows) - len(original_rows), 'new training examples; holdout unchanged')
        sets = candidate
        data_paths = candidate_paths
        inputs['npc/situations/train.bin'] = sha(candidate_paths['train'])
    if args.conversation:
        dialogue = args.conversation.resolve()
        if not dialogue.is_relative_to(WORK.resolve()): p.error('conversation data must be inside work/brain')
        record = json.loads((dialogue/'provenance.json').read_text())
        source = (WORK / record['source']).resolve()
        if not source.is_relative_to(WORK.resolve()) or sha(source) != record['source_sha256']:
            raise SystemExit('Conversation drafts changed since preparation')
        if record['tokenizer_sha256'] != parent['tokenizer_sha256']:
            raise SystemExit('Conversation data uses a different tokenizer')
        conversation_paths = {key: dialogue/f'{key}.bin' for key in ('train', 'val')}
        if any(sha(path) != record['token_sha256'][key] for key, path in conversation_paths.items()):
            raise SystemExit('Conversation token files changed since preparation')
        conversation_sets = {key: examples(path, tokenizer, context, conversation=True) for key, path in conversation_paths.items()}
        if {row[2].casefold() for row in conversation_sets['train']} & {row[2].casefold() for row in conversation_sets['val']}:
            raise SystemExit('Conversation replies overlap between training and validation')
        extra_training = conversation_sets['train']
        conversation_validation = conversation_sets['val']
        for key, path in conversation_paths.items(): inputs[f'npc/conversations/{key}.bin'] = sha(path)
        print('Conversation set:', len(extra_training), 'training,', len(conversation_validation), 'held out')
    preferences = []
    if args.game_role:
        source = args.game_role.resolve()
        if not source.is_relative_to(WORK.resolve()):
            p.error('game-role data must be inside work/brain')
        game_role_source = source.read_bytes()
        extra_training = game_role_examples(game_role_source, tokenizer, context)
        inputs['game-role-training.json'] = hashlib.sha256(game_role_source).hexdigest()
        print('Game-role set:', len(extra_training), 'training examples; scores any event or choice ID and the reply')
        if args.stories_only and any(row[3] != 'story' for row in extra_training):
            p.error('--stories-only requires a data file containing only stories')
        if args.state_preference:
            preferences = state_preferences(game_role_source, tokenizer, context)
            print(f'State preference: {len(preferences)} training pairs; fit is checked on both states')
    train_responses = {row[2] for row in sets['train']}
    val_responses = {row[2] for row in sets['val']}
    if train_responses & val_responses: raise SystemExit('A held-out response also appears in situation training')
    train_labels = {row[3] for row in sets['train']}
    unseen_labels = sum(row[3] not in train_labels for row in sets['val'])
    print('Source:', args.checkpoint)
    print('Examples:', len(sets['train']), 'training,', len(sets['val']), 'held out;', unseen_labels, 'held-out examples with unseen labels')
    print('Training scores replies only; full prompts are supplied. Books are not sampled during this experiment.')
    print('Sampling:', 'uniform mood/situation pairs' if args.balanced else 'uniform examples')
    if args.stories_only:
        print(f'Training samples only the {len(extra_training)} supplied stories.')
    elif extra_training:
        print(f'About {args.extra_fraction:.0%} of examples are new; the remaining original draws use the previous seed and order.')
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
        print(f'Full held-out situation reply loss: {score:.4f} (lower is better).')
        if conversation_validation:
            score = reply_loss(model, conversation_validation, context, args.batch, 'cpu')
            print(f'Full held-out conversation reply loss: {score:.4f} (lower is better).')
        print('No training started.')
        return
    rng = np.random.default_rng(args.seed)
    extra_rng = np.random.default_rng(args.seed + 1)
    groups = situation_groups(original_training) if args.balanced else None
    device = 'mps' if torch.backends.mps.is_available() else 'cpu'
    model.to(device)
    optimiser = torch.optim.AdamW(model.parameters(), lr=args.learning_rate, weight_decay=0.01)
    # A fresh optimizer is intentional: this is a new reply-focused experiment.
    noncommercial = parent['notice'] == 'Non-commercial corpus; do not use commercially'
    root = WORK / ('runs-noncommercial' if noncommercial else 'runs')
    root.mkdir(parents=True, exist_ok=True)
    run = root / (time.strftime('%Y%m%d-%H%M%S') + '-focus-' + str(os.getpid()))
    run.mkdir(exist_ok=False)
    provenance = {'args': vars(args) | {'checkpoint': str(args.checkpoint), 'situations': str(args.situations) if args.situations else None,
                                         'conversation': str(args.conversation) if args.conversation else None,
                                         'game_role': str(args.game_role) if args.game_role else None}, 'device': device,
                  'parameters': sum(x.numel() for x in model.parameters()), 'tokenizer_sha256': parent['tokenizer_sha256'],
                  'inputs': inputs, 'notice': parent['notice'], 'parent_checkpoint_sha256': sha(args.checkpoint),
                  'objective': 'reply tokens and EOS only; complete labelled prompts'}
    (run / 'manifest.json').write_text(json.dumps(provenance, indent=2) + '\n')
    shutil.copyfile(tokenizer_path, run / 'tokenizer.model')
    shutil.copyfile(folder / 'tokenizer.bin', run / 'tokenizer.bin')
    (run / 'situation-data').mkdir()
    for split, path in data_paths.items(): shutil.copyfile(path, run / 'situation-data' / (split + '.bin'))
    if conversation_paths:
        (run / 'conversation-data').mkdir()
        for split, path in conversation_paths.items(): shutil.copyfile(path, run / 'conversation-data' / (split + '.bin'))
    if args.game_role:
        (run / 'game-role-training.json').write_bytes(game_role_source)
    print('Device:', device, '\nRun directory:', run, flush=True)

    start = time.monotonic()
    history = []
    def check(step):
        score = reply_loss(model, sets['val'], context, args.batch, device)
        entry = {'step': step, 'reply_validation_loss': score}
        if args.stories_only:
            entry['story_training_loss'] = reply_loss(model, extra_training, context, args.batch, device)
            print(f'  Practice story loss: {entry["story_training_loss"]:.3f}', flush=True)
        if preferences:
            with torch.inference_mode():
                margins = torch.cat([preference_margins(model, [pair], context, device)
                                     for pair in preferences])
            entry['state_preference_correct'] = (margins > 0).sum().item()
            entry['state_preference_total'] = margins.numel()
            print(f'  Training state preferences: {entry["state_preference_correct"]}/{margins.numel()}', flush=True)
        if conversation_validation:
            entry['conversation_validation_loss'] = reply_loss(model, conversation_validation, context, args.batch, device)
        history.append(entry)
        (run / 'focus-validation.json').write_text(json.dumps(history, indent=2) + '\n')
        print(f'step {step}/{args.steps} held-out reply loss {score:.3f}, {time.monotonic()-start:.1f}s', flush=True)
        if conversation_validation:
            print(f'  held-out conversation reply loss {entry["conversation_validation_loss"]:.3f}', flush=True)
    check(0)
    for step in range(1, args.steps + 1):
        model.train()
        if args.stories_only:
            rows = [extra_training[i] for i in rng.integers(len(extra_training), size=args.batch)]
        else:
            rows = sample_training_rows(original_training, groups, extra_training, args.extra_fraction,
                                        args.batch, rng, extra_rng)
        x, y = batch(rows, context, device)
        optimiser.zero_grad(set_to_none=True); model(x, y); loss = model.last_loss
        if preferences:
            pair = preferences[(step - 1) % len(preferences)]
            loss = loss + torch.nn.functional.softplus(-preference_margins(model, [pair], context, device)).mean()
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
