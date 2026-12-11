#!/usr/bin/env python3
"""Read-only test of a checkpoint on the held-out draft conversations."""
import argparse
import json
from pathlib import Path
from focus import WORK, CONVERSATION_PATTERN, batch, examples, reply_loss, sha, spm, torch, Transformer, ModelArgs
from evaluate import situation_replies
import torch.nn.functional as F


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('checkpoint', type=Path)
    p.add_argument('--data', type=Path, default=WORK/'npc/conversations-draft-v1')
    p.add_argument('--output', type=Path, help='new report inside work/brain')
    args = p.parse_args()
    folder = args.data.resolve()
    if not folder.is_relative_to(WORK.resolve()): p.error('data must be inside work/brain')
    record = json.loads((folder/'provenance.json').read_text()); tokenizer_path = args.checkpoint.parent/'tokenizer.model'
    checkpoint = torch.load(args.checkpoint, map_location='cpu', weights_only=False)
    provenance = checkpoint['provenance']
    if sha(tokenizer_path) != record['tokenizer_sha256'] or sha(tokenizer_path) != provenance['tokenizer_sha256']:
        raise SystemExit('Tokenizer does not match')
    for split in ('train', 'val'):
        if sha(folder/f'{split}.bin') != record['token_sha256'][split]: raise SystemExit('Conversation tokens changed')
    expected = provenance['inputs'].get('npc/conversations/val.bin')
    if expected and expected != record['token_sha256']['val']: raise SystemExit('Held-out conversations differ from checkpoint')
    tokenizer = spm.SentencePieceProcessor(model_file=str(tokenizer_path)); context = checkpoint['model_args']['max_seq_len']
    train = examples(folder/'train.bin', tokenizer, context, conversation=True)
    val = examples(folder/'val.bin', tokenizer, context, conversation=True)
    if {x[2].casefold() for x in train} & {x[2].casefold() for x in val}: raise SystemExit('Held-out replies overlap training')
    torch.set_num_threads(2)
    model = Transformer(ModelArgs(**checkpoint['model_args'])); model.load_state_dict(checkpoint['model']); model.eval()
    score = reply_loss(model, val, context, 8, 'cpu')
    known_conversations = {x[2] for x in train}
    known_situations = situation_replies(checkpoint, args.checkpoint.parent, tokenizer)
    if known_situations is None: raise SystemExit('Matching situation training examples unavailable')
    result = {'checkpoint':str(args.checkpoint),'checkpoint_sha256':sha(args.checkpoint),
              'tokenizer_sha256':record['tokenizer_sha256'], 'data_sha256':record['token_sha256'],
              'conversation_training_in_checkpoint': provenance['inputs'].get('npc/conversations/train.bin') == record['token_sha256']['train'],
              'heldout_reply_loss':score, 'examples':[]}
    with torch.inference_mode():
        for index, (ids, prefix_len, expected_reply, (mood, situation)) in enumerate(val):
            raw = tokenizer.decode(ids[1:-1]); match = CONVERSATION_PATTERN.fullmatch(raw)
            if not match: raise ValueError('Invalid held-out conversation')
            prompt = ids[:prefix_len]; generated = []; torch.manual_seed(64 + index)
            for _ in range(40):
                logits = model(torch.tensor([prompt[-context:]]))[0,-1] / 0.8
                top = torch.topk(logits,min(40,len(logits)))
                next_id = top.indices[torch.multinomial(torch.softmax(top.values,dim=-1),1)].item()
                if next_id in (1,2): break
                prompt.append(next_id); generated.append(next_id)
                if '"' in tokenizer.decode(generated): break
            raw_reply = tokenizer.decode(generated); complete = '"' in raw_reply
            reply = raw_reply.split('"',1)[0] if complete else raw_reply
            result['examples'].append({'mood':mood,'situation':situation,'user':match[3],
                                       'expected_example':expected_reply,'generated':reply,'complete':complete,
                                       'matches_prepared_conversation_training_reply':reply in known_conversations,
                                       'exact_situation_training_reply':reply in known_situations})
    # Compare the same held-out reply with another held-out user message under
    # the very same mood and situation. Some messages mean the same thing, so
    # this diagnoses sensitivity; it does not determine conversational quality.
    grouped = {}
    for row in val:
        raw = tokenizer.decode(row[0][1:-1]); match = CONVERSATION_PATTERN.fullmatch(raw)
        grouped.setdefault(row[3], []).append((match[3], row[2]))
    choices = []
    for (mood, situation), group in sorted(grouped.items()):
        if len(group) < 2: continue
        for index, (user, reply) in enumerate(group):
            other = group[(index + 1) % len(group)][0]
            candidates = []
            for words in (user, other):
                prefix = f'[Mood: {mood}] [Situation: {situation}] [User: {words}] -> "'
                ids = [1] + tokenizer.encode(prefix + reply + '"') + [2]
                prefix_ids = [1] + tokenizer.encode(prefix)
                if len(ids) > context + 1 or ids[:len(prefix_ids)] != prefix_ids:
                    raise ValueError('Counterfactual prompt does not fit or changed the token boundary')
                candidates.append((ids, len(prefix_ids), reply, (mood, situation)))
            choices.append({'mood':mood,'situation':situation,'user':user,'other_user':other,'reply':reply,'candidates':candidates})
    if choices:
        rows = [row for choice in choices for row in choice['candidates']]; losses = []
        with torch.inference_mode():
            for offset in range(0,len(rows),8):
                x,y = batch(rows[offset:offset+8],context,'cpu'); logits = model(x,y)
                loss = F.cross_entropy(logits.reshape(-1,logits.shape[-1]),y.reshape(-1),ignore_index=-1,reduction='none').reshape(y.shape)
                losses.extend((loss.sum(dim=1)/(y != -1).sum(dim=1)).tolist())
        comparisons = []
        for index, choice in enumerate(choices):
            comparisons.append({key:choice[key] for key in ('mood','situation','user','other_user','reply')} |
                               {'actual_loss':losses[2*index], 'other_loss':losses[2*index+1],
                                'margin':losses[2*index+1]-losses[2*index]})
        result['user_message_comparisons'] = comparisons
        wins = sum(row['margin'] > 1e-6 for row in comparisons)
        print(f'Same-situation message check: original message preferred {wins}/{len(comparisons)}.')
        print('This is teacher-forced likelihood, not a meaning test; both messages may fit.')
    print(f'Held-out conversation reply loss: {score:.4f}; {len(val)} examples')
    print('These are assistant-drafted examples, and familiar situation labels. Review replies by hand.')
    for row in result['examples']:
        print(f"[{row['mood']}] User: {row['user']}\n  Him: {row['generated']}")
    if args.output:
        target = args.output.resolve()
        if not target.is_relative_to(WORK.resolve()): p.error('output must be inside work/brain')
        with target.open('x',encoding='utf-8') as f: json.dump(result,f,ensure_ascii=False,indent=2); f.write('\n')
        print('Report:',target)

if __name__ == '__main__': main()
