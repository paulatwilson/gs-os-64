#!/usr/bin/env python3
"""Sample an existing brain checkpoint on draft game scenarios."""
import argparse
import json
from pathlib import Path

from focus import WORK, ModelArgs, Transformer, sha, spm, torch


def sample(model, tokenizer, ids, limit, seed, stop_at_quote):
    generated = []
    rng = torch.Generator().manual_seed(seed)
    for _ in range(limit):
        logits = model(torch.tensor([ids + generated]))[0, -1]
        scores, tokens = logits.topk(min(40, logits.numel()))
        index = torch.multinomial((scores / 0.8).softmax(dim=0), 1, generator=rng)
        token = tokens[index].item()
        if token in (1, 2):
            return tokenizer.decode(generated), 'end token'
        generated.append(token)
        reply = tokenizer.decode(generated)
        if stop_at_quote and '"' in reply:
            return reply.split('"', 1)[0], 'closing quote'
    return tokenizer.decode(generated), 'token limit'


def choose_id(model, tokenizer, prompt, allowed, context):
    """Compare the probability of each complete ID followed by the separator."""
    prefix = [1] + tokenizer.encode(prompt)
    scores = {}
    candidates = {}
    for identifier in allowed:
        ids = [1] + tokenizer.encode(f'{prompt} {identifier} |')
        if ids[:len(prefix)] != prefix or len(ids) <= len(prefix) or len(ids) > context:
            raise ValueError(f'Invalid token boundary or context for {identifier}')
        score = 0.0
        for position in range(len(prefix), len(ids)):
            logits = model(torch.tensor([ids[:position]]))[0, -1]
            score += logits.log_softmax(dim=-1)[ids[position]].item()
        scores[identifier] = score
        candidates[identifier] = ids
    selected = max(scores, key=scores.get)
    return selected, candidates[selected], scores


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('checkpoint', type=Path)
    parser.add_argument('--cases', type=Path, default=WORK / 'game-role-draft-v1.json')
    parser.add_argument('--output', type=Path)
    parser.add_argument('--choose-id', action='store_true',
                        help='score only allowed IDs, then generate speech for the chosen ID')
    args = parser.parse_args()
    if args.output and not args.output.resolve().is_relative_to(WORK.resolve()):
        parser.error('reports go inside work/brain')
    if args.output and args.output.exists():
        parser.error('report already exists')
    cases = json.loads(args.cases.read_text(encoding='utf-8'))
    tokenizer_path = args.checkpoint.parent / 'tokenizer.model'
    # Load only our own local checkpoints. PyTorch checkpoint files can run code.
    checkpoint = torch.load(args.checkpoint, map_location='cpu', weights_only=False)
    if sha(tokenizer_path) != checkpoint['provenance']['tokenizer_sha256']:
        raise SystemExit('Checkpoint tokenizer does not match')
    tokenizer = spm.SentencePieceProcessor(model_file=str(tokenizer_path))
    torch.set_num_threads(2)
    model = Transformer(ModelArgs(**checkpoint['model_args']))
    model.load_state_dict(checkpoint['model'])
    model.eval()
    context = checkpoint['model_args']['max_seq_len']

    rows = []
    with torch.inference_mode():
        for case in cases:
            allowed = case.get('allowed_ids')
            row = dict(case)
            if args.choose_id:
                if allowed is None:
                    continue
                selected, ids, scores = choose_id(model, tokenizer, case['prompt'], allowed, context)
                row.update(selected_id=selected, id_log_probabilities=scores)
                print(f"{case['name']}: selected {selected} ({scores})")
            else:
                ids = [1] + tokenizer.encode(case['prompt'])
            limit = min(64, context - len(ids) + 1)
            if limit < 1:
                raise ValueError(f"{case['name']}: prompt too long")
            reply, end = sample(model, tokenizer, ids, limit, 64, allowed is None)
            row.update(reply=reply, end=end)
            if allowed is not None and not args.choose_id:
                identifier, separator, speech = reply.partition('|')
                row['valid_id_and_speech'] = bool(
                    identifier.strip() in allowed and separator and speech.strip()
                    and '|' not in speech
                )
            rows.append(row)
            print(f"{case['name']}: {reply!r} ({end})")
            if 'valid_id_and_speech' in row:
                print(f"  Valid ID and speech: {row['valid_id_and_speech']}")
            print(f"  Review: {case['check']}")
    if args.output:
        report = {
            'checkpoint': str(args.checkpoint),
            'checkpoint_sha256': sha(args.checkpoint),
            'cases_sha256': sha(args.cases),
            'seed': 64,
            'choose_id': args.choose_id,
            'results': rows,
        }
        with args.output.open('x', encoding='utf-8') as output:
            json.dump(report, output, ensure_ascii=False, indent=2)
            output.write('\n')


if __name__ == '__main__':
    main()
