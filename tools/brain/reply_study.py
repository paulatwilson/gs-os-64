#!/usr/bin/env python3
"""Compare generated replies on a fixed sample of held-out situation labels."""
import argparse
import hashlib
import json
from pathlib import Path

from focus import WORK, PATTERN, examples, sha, spm, torch, Transformer, ModelArgs
from evaluate import situation_replies


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('first', type=Path)
    p.add_argument('second', type=Path)
    p.add_argument('--count', type=int, help='number of labels (default: 40, or all labels from --labels-from)')
    p.add_argument('--labels-from', type=Path, help='compare the labelled situations in this text file')
    p.add_argument('--allow-different-training', action='store_true', help='compare models with different situation training sets')
    p.add_argument('--output', type=Path, required=True, help='new JSON file inside work/brain')
    args = p.parse_args()
    if args.count is not None and args.count < 1: p.error('count must be positive')
    output = args.output.resolve()
    if not output.is_relative_to(WORK.resolve()): p.error('output must be inside work/brain')
    if output.exists(): raise SystemExit(f'{output} already exists; left unchanged')
    # PyTorch checkpoints can run code: use only checkpoints created locally.
    checkpoints = [torch.load(path, map_location='cpu', weights_only=False) for path in (args.first, args.second)]
    runs = [args.first.parent, args.second.parent]
    p0, p1 = (c['provenance'] for c in checkpoints)
    key = 'npc/situations/val.bin'
    train_key = 'npc/situations/train.bin'
    if (not p0['inputs'].get(key) or p0['inputs'][key] != p1['inputs'].get(key) or
        not p0['inputs'].get(train_key) or not p1['inputs'].get(train_key) or
        p0['tokenizer_sha256'] != p1['tokenizer_sha256']):
        raise SystemExit('Checkpoints do not have matching held-out situations and tokenizer')
    if p0['inputs'][train_key] != p1['inputs'][train_key] and not args.allow_different_training:
        raise SystemExit('Situation training sets differ; use --allow-different-training for an intentional comparison')
    if sha(runs[0]/'tokenizer.model') != p0['tokenizer_sha256'] or sha(runs[1]/'tokenizer.model') != p1['tokenizer_sha256']:
        raise SystemExit('A run tokenizer does not match its checkpoint')
    val = WORK / key
    if not val.is_file() or sha(val) != p0['inputs'][key]: val = runs[0] / 'situation-data/val.bin'
    if not val.is_file() or sha(val) != p0['inputs'][key]: raise SystemExit('Matching validation data is unavailable')
    tokenizer = spm.SentencePieceProcessor(model_file=str(runs[0]/'tokenizer.model'))
    if checkpoints[0]['model_args']['max_seq_len'] != checkpoints[1]['model_args']['max_seq_len']:
        raise SystemExit('Models have different context lengths')
    context = checkpoints[0]['model_args']['max_seq_len']
    labels = {row[3] for row in examples(val, tokenizer, context)}
    def digest(label): return hashlib.sha256((label[0] + '\0' + label[1]).encode()).digest()
    if args.labels_from:
        wanted = set()
        for number, line in enumerate(args.labels_from.read_text(encoding='utf-8').splitlines(), 1):
            if not line.strip() or line.lstrip().startswith('#'): continue
            match = PATTERN.fullmatch(line.strip())
            if not match: raise SystemExit(f'Invalid label source line {number}')
            wanted.add((match[1], match[2]))
        if not wanted or not wanted <= labels: raise SystemExit('Some requested labels have no held-out examples')
        labels = wanted
    count = args.count if args.count is not None else len(labels) if args.labels_from else 40
    labels = sorted(labels, key=digest)[:count]
    if len(labels) < count: raise SystemExit(f'Only {len(labels)} distinct held-out label pairs available')
    report = {'checkpoints': [str(args.first), str(args.second)],
              'checkpoint_sha256': [sha(args.first), sha(args.second)],
              'tokenizer_sha256': p0['tokenizer_sha256'], 'validation_sha256': p0['inputs'][key],
              'training_sha256': [p0['inputs'][train_key], p1['inputs'][train_key]],
              'labels_source_sha256': sha(args.labels_from) if args.labels_from else None,
              'temperature': 0.8, 'top_k': 40, 'max_tokens': 40, 'examples': []}
    for mood, situation in labels:
        report['examples'].append({'mood': mood, 'situation': situation,
                                   'seed': int.from_bytes(digest((mood, situation))[:4], 'big'), 'replies': []})
    torch.set_num_threads(2)
    for checkpoint, run in zip(checkpoints, runs):
        known = situation_replies(checkpoint, run, tokenizer)
        if known is None: raise SystemExit(f'Matching situation training data unavailable for {run}')
        model = Transformer(ModelArgs(**checkpoint['model_args'])); model.load_state_dict(checkpoint['model']); model.eval()
        with torch.inference_mode():
            for item in report['examples']:
                prefix = f'[Mood: {item["mood"]}] [Situation: {item["situation"]}] -> "'
                ids = [1] + tokenizer.encode(prefix); generated = []
                torch.manual_seed(item['seed'])
                for _ in range(40):
                    logits = model(torch.tensor([ids[-context:]]))[0, -1] / 0.8
                    top = torch.topk(logits, min(40, len(logits)))
                    token = top.indices[torch.multinomial(torch.softmax(top.values, dim=-1), 1)].item()
                    if token == 2: break
                    ids.append(token); generated.append(token)
                text = tokenizer.decode(generated)
                complete = text.endswith('"'); answer = text[:-1] if complete else text
                matching = known.get(answer, set()) if complete else set()
                item['replies'].append({'text': answer, 'complete': complete,
                                        'exact_copy': bool(matching),
                                        'exact_copy_same_labels': (item['mood'], item['situation']) in matching})
    with output.open('x', encoding='utf-8') as f: json.dump(report, f, ensure_ascii=False, indent=2); f.write('\n')
    print('Compared', len(labels), 'held-out label pairs. No semantic judgements were made.')
    for i, path in enumerate((args.first, args.second)):
        replies = [x['replies'][i] for x in report['examples']]
        print(path, 'complete:', sum(x['complete'] for x in replies),
              'exact training copies:', sum(x['exact_copy'] for x in replies),
              'same labels:', sum(x['exact_copy_same_labels'] for x in replies))
    print('Report:', output)

if __name__ == '__main__': main()
