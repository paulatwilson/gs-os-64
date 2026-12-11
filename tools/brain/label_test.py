#!/usr/bin/env python3
"""Test held-out replies against their own and another familiar situation."""
import argparse
import hashlib
import json
from pathlib import Path

from focus import WORK, PATTERN, batch, examples, sha, spm, torch, Transformer, ModelArgs
import torch.nn.functional as F


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('checkpoint', type=Path)
    p.add_argument('--batch', type=int, default=8)
    p.add_argument('--labels-from', type=Path, help='only test the labelled situations in this text file')
    p.add_argument('--output', type=Path, help='write a new detailed report inside work/brain')
    args = p.parse_args()
    if args.batch < 1: p.error('batch must be positive')
    ck = torch.load(args.checkpoint, map_location='cpu', weights_only=False)
    prov = ck['provenance']; run = args.checkpoint.parent
    tokenizer_path = run / 'tokenizer.model'
    if sha(tokenizer_path) != prov['tokenizer_sha256']: raise SystemExit('Tokenizer mismatch')
    tokenizer = spm.SentencePieceProcessor(model_file=str(tokenizer_path))
    paths = {}
    for split in ('train', 'val'):
        key = f'npc/situations/{split}.bin'; expected = prov['inputs'].get(key)
        if not expected: raise SystemExit('Checkpoint has no labelled situation provenance')
        path = WORK / key
        if not path.is_file() or sha(path) != expected: path = run / 'situation-data' / f'{split}.bin'
        if not path.is_file() or sha(path) != expected: raise SystemExit(f'Matching {split} situation data unavailable')
        paths[split] = path
    context = ck['model_args']['max_seq_len']
    train, val = (examples(paths[x], tokenizer, context) for x in ('train', 'val'))
    if args.labels_from:
        wanted = set()
        for number, line in enumerate(args.labels_from.read_text(encoding='utf-8').splitlines(), 1):
            if not line.strip() or line.lstrip().startswith('#'): continue
            match = PATTERN.fullmatch(line.strip())
            if not match: raise SystemExit(f'Invalid label source line {number}')
            wanted.add((match[1], match[2]))
        present = {row[3] for row in val}
        if not wanted or not wanted <= present: raise SystemExit('Some requested labels have no held-out examples')
        val = [row for row in val if row[3] in wanted]
    if {x[2] for x in train} & {x[2] for x in val}: raise SystemExit('Held-out replies overlap training replies')
    labels = {}
    for _, _, _, (mood, situation) in train: labels.setdefault(mood, set()).add(situation)
    pairs = []
    skipped = 0
    for _, _, reply, (mood, actual) in val:
        others = sorted(labels.get(mood, set()) - {actual})
        if actual not in labels.get(mood, set()) or not others:
            skipped += 1; continue
        # Stable, independent of the order in which data was saved.
        choice = int.from_bytes(hashlib.sha256((mood + '\0' + actual + '\0' + reply).encode()).digest()[:8], 'big') % len(others)
        other = others[choice]
        candidates = []
        for situation in (actual, other):
            prefix = f'[Mood: {mood}] [Situation: {situation}] -> "'
            full = prefix + reply + '"'
            ids = [1] + tokenizer.encode(full) + [2]
            prefix_ids = [1] + tokenizer.encode(prefix)
            if len(ids) > context + 1 or ids[:len(prefix_ids)] != prefix_ids:
                candidates = []; break
            candidates.append((ids, len(prefix_ids), reply, (mood, situation)))
        if len(candidates) != 2: skipped += 1; continue
        pairs.append((mood, actual, other, reply, candidates))
    if not pairs: raise SystemExit('No eligible held-out examples')
    torch.set_num_threads(2)
    model = Transformer(ModelArgs(**ck['model_args'])); model.load_state_dict(ck['model']); model.eval()
    rows = [candidate for pair in pairs for candidate in pair[4]]
    losses = []
    with torch.inference_mode():
        for start in range(0, len(rows), args.batch):
            x, y = batch(rows[start:start + args.batch], context, 'cpu')
            logits = model(x, y)
            token_loss = F.cross_entropy(logits.reshape(-1, logits.shape[-1]), y.reshape(-1),
                                         ignore_index=-1, reduction='none').reshape(y.shape)
            counts = (y != -1).sum(dim=1)
            losses.extend((token_loss.sum(dim=1) / counts).tolist())
    results = []
    for i, (mood, actual, other, reply, _) in enumerate(pairs):
        margin = losses[2*i+1] - losses[2*i]  # positive: original label scores better
        results.append({'mood': mood, 'situation': actual, 'other_situation': other,
                        'reply': reply, 'correct_loss': losses[2*i], 'other_loss': losses[2*i+1], 'margin': margin})
    wins = sum(x['margin'] > 1e-6 for x in results)
    ties = sum(abs(x['margin']) <= 1e-6 for x in results)
    report = {'checkpoint': str(args.checkpoint), 'checkpoint_sha256': sha(args.checkpoint),
              'tokenizer_sha256': prov['tokenizer_sha256'], 'validation_sha256': prov['inputs']['npc/situations/val.bin'],
              'labels_source_sha256': sha(args.labels_from) if args.labels_from else None,
              'pairs': len(results), 'skipped': skipped, 'correct_label_preferred': wins, 'ties': ties,
              'other_label_preferred': len(results)-wins-ties,
              'mean_correct_loss': sum(x['correct_loss'] for x in results) / len(results),
              'mean_margin': sum(x['margin'] for x in results) / len(results), 'examples': results}
    print(f"Held-out replies: {len(results)}; skipped: {skipped}")
    print(f"Original situation preferred: {wins}/{len(results)}; other situation: {report['other_label_preferred']}; ties: {ties}")
    print(f"Mean reply-loss difference (other minus original): {report['mean_margin']:.4f}")
    print(f"Mean reply loss for original situations (per example): {report['mean_correct_loss']:.4f}")
    print('This is a controlled diagnostic, not a judgement of meaning: some replies fit both situations.')
    if args.output:
        path = args.output.resolve()
        if not path.is_relative_to(WORK.resolve()): p.error('output must be inside work/brain')
        with path.open('x', encoding='utf-8') as f: json.dump(report, f, ensure_ascii=False, indent=2); f.write('\n')
        print('Report:', path)

if __name__ == '__main__': main()
