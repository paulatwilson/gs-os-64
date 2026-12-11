#!/usr/bin/env python3
"""Train a tiny llama2.c model from scratch. No network and no pretrained weights."""
import argparse
import hashlib
import json
import os
import shutil
import sys
import time
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
WORK = ROOT / 'work/brain'
sys.path[:0] = [str(WORK / 'python'), str(ROOT / 'tools/brain/llama2c')]


def file_hash(path):
    h = hashlib.sha256()
    with path.open('rb') as f:
        for block in iter(lambda: f.read(1024 * 1024), b''):
            h.update(block)
    return h.hexdigest()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--start', action='store_true', help='actually begin training')
    parser.add_argument('--noncommercial', action='store_true', help='mix in the separate non-commercial books')
    parser.add_argument('--extra-corpus', type=Path,
                        help='mix in a prepared extra corpus inside work/brain')
    parser.add_argument('--npc', action='store_true', help='mix in labelled character lines and, with --noncommercial, empathetic dialogue')
    parser.add_argument('--size', choices=('small', 'medium'), default='small', help='model size (default: small)')
    parser.add_argument('--steps', type=int, default=1000)
    parser.add_argument('--batch', type=int, default=4)
    parser.add_argument('--context', type=int, default=128)
    parser.add_argument('--learning-rate', type=float, default=0.0003)
    parser.add_argument('--seed', type=int, default=64)
    parser.add_argument('--checkpoint-every', type=int, default=250)
    args = parser.parse_args()
    if args.steps < 1 or args.batch < 1 or args.checkpoint_every < 1 or not 8 <= args.context <= 512 or args.learning_rate <= 0:
        parser.error('steps and batch must be positive; context must be 8 to 512')
    try:
        import numpy as np
        import torch
        from model import ModelArgs, Transformer
        from export import model_export
    except ImportError as exc:
        raise SystemExit(f'Missing training dependency: {exc}. See docs/brain-training.md.')
    dim, layers, heads = (192, 4, 6) if args.size == 'small' else (384, 6, 6)
    config = ModelArgs(dim=dim, n_layers=layers, n_heads=heads, n_kv_heads=heads, vocab_size=4000,
                       multiple_of=64, max_seq_len=args.context, dropout=0.0)
    torch.manual_seed(args.seed)
    model = Transformer(config)
    params = sum(p.numel() for p in model.parameters())
    approx_bytes = params * 4 + 100000
    sources = [WORK]
    if args.noncommercial:
        sources.append(WORK/'noncommercial')
    if args.npc:
        sources.append(WORK/'npc/situations')
        if args.noncommercial:
            sources.append(WORK/'noncommercial/npc-dialogue')
    record = WORK/'tokenizer-provenance.json'
    if not record.exists() or json.loads(record.read_text()).get('tokenizer_sha256') != file_hash(WORK/'tokenizer.model'):
        raise SystemExit('Base tokens do not match the tokenizer. Run tools/brain/build.py again.')
    if args.noncommercial:
        record = WORK/'noncommercial/tokenizer-provenance.json'
        if not record.exists() or json.loads(record.read_text()).get('tokenizer_sha256') != file_hash(WORK/'tokenizer.model'):
            raise SystemExit('Non-commercial tokens do not match the tokenizer. Run tools/brain/noncommercial.py again.')
    if args.npc:
        for folder in sources[2 if args.noncommercial else 1:]:
            record = folder/'tokenizer-provenance.json'
            if not record.exists() or json.loads(record.read_text()).get('tokenizer_sha256') != file_hash(WORK/'tokenizer.model'):
                raise SystemExit('NPC tokens missing or do not match the tokenizer. Run tools/brain/npc_data.py again.')
        npc_record = json.loads((WORK/'npc/situations/tokenizer-provenance.json').read_text())
        if npc_record['sources']['lines-situations.txt'] != file_hash(WORK/'lines-situations.txt'):
            raise SystemExit('Situation lines changed. Run tools/brain/npc_data.py again.')
        if args.noncommercial:
            dialogue_record = json.loads((WORK/'noncommercial/npc-dialogue/tokenizer-provenance.json').read_text())
            if dialogue_record['sources']['empatheticdialogues.tar.gz'] != file_hash(WORK/'noncommercial/datasets/empatheticdialogues.tar.gz'):
                raise SystemExit('Dialogue source changed. Run tools/brain/npc_data.py again.')
    extra = args.extra_corpus.resolve() if args.extra_corpus else None
    if extra:
        if not extra.is_relative_to(WORK.resolve()) or extra in sources:
            parser.error('--extra-corpus must name a separate prepared folder inside work/brain')
        manifest = json.loads((extra/'manifest.json').read_text())
        if manifest['tokenizer_sha256'] != file_hash(WORK/'tokenizer.model'):
            raise SystemExit('Extra corpus does not match the tokenizer.')
        if any(file_hash(extra/f'{split}.bin') != manifest['token_sha256'][split]
               for split in ('train', 'val')):
            raise SystemExit('Extra corpus tokens do not match the manifest.')
        sources.append(extra)
    inputs = [folder / f'{split}.bin' for folder in sources for split in ('train', 'val')]
    for path in inputs:
        if not path.is_file() or path.stat().st_size <= (args.context+1)*2 or path.stat().st_size % 2:
            raise SystemExit(f'Missing, short or invalid token file: {path}')
    device = 'mps' if torch.backends.mps.is_available() else 'cpu'
    print(f'Parameters: {params:,}; estimated FP32 model plus tokenizer: {(approx_bytes+ (WORK/"tokenizer.bin").stat().st_size)/1e6:.2f} MB')
    print(f'Device: {device}; steps: {args.steps}; tokens per step: {args.batch*args.context}')
    print('Data:', 'base plus non-commercial' if args.noncommercial else 'base only')
    if args.npc:
        print('NPC mix: 15% labelled character lines' + (', 5% non-commercial dialogue' if args.noncommercial else ''))
    if extra:
        print(f'Extra corpus: {extra}; half of batches remaining after NPC sampling. Non-commercial run.')
    if not args.start:
        print('Plan only. No training started. Add --start to run.')
        return
    corpora = {str(folder): {split: np.memmap(folder/f'{split}.bin', dtype='<u2', mode='r') for split in ('train','val')} for folder in sources}
    rng = np.random.default_rng(args.seed)
    def batch(split):
        # When modern books are selected, draw 80% of batches from the
        # base corpus, which includes Paul's strongly repeated voice lines.
        pick = rng.random()
        if args.npc and pick < 0.15:
            folder = WORK/'npc/situations'
        elif args.npc and args.noncommercial and pick < 0.20:
            folder = WORK/'noncommercial/npc-dialogue'
        elif extra and rng.random() < 0.5:
            folder = extra
        elif args.noncommercial and rng.random() < 0.2:
            folder = WORK/'noncommercial'
        else:
            folder = WORK
        source_index = sources.index(folder)
        key = str(sources[source_index])
        data = corpora[key][split]
        offsets = rng.integers(0, len(data)-args.context-1, size=args.batch)
        x = np.stack([np.asarray(data[i:i+args.context], dtype=np.int64) for i in offsets])
        y = np.stack([np.asarray(data[i+1:i+args.context+1], dtype=np.int64) for i in offsets])
        return torch.from_numpy(x).to(device), torch.from_numpy(y).to(device)
    noncommercial = bool(args.noncommercial or extra)
    run_root = WORK / ('runs-noncommercial' if noncommercial else 'runs')
    run_root.mkdir(parents=True, exist_ok=True)
    run = run_root / (time.strftime('%Y%m%d-%H%M%S') + '-' + str(os.getpid()))
    run.mkdir(exist_ok=False)
    provenance = {'args':vars(args) | {'extra_corpus': str(extra) if extra else None},
                  'device':device, 'parameters':params,
                  'tokenizer_sha256':file_hash(WORK/'tokenizer.model'),
                  'inputs':{str(p.relative_to(WORK)):file_hash(p) for p in inputs},
                  'notice':'Non-commercial corpus; do not use commercially' if noncommercial else 'Base corpus'}
    (run/'manifest.json').write_text(json.dumps(provenance,indent=2)+'\n')
    if extra:
        shutil.copyfile(extra/'manifest.json', run/'extra-corpus-manifest.json')
    shutil.copyfile(WORK/'tokenizer.bin', run/'tokenizer.bin')
    shutil.copyfile(WORK/'tokenizer.model', run/'tokenizer.model')
    model.to(device)
    optim = torch.optim.AdamW(model.parameters(), lr=args.learning_rate, weight_decay=0.1)
    t0 = time.monotonic()
    print('Run directory:', run, flush=True)
    for step in range(1,args.steps+1):
        model.train(); x,y = batch('train'); optim.zero_grad(set_to_none=True)
        model(x,y); loss=model.last_loss; loss.backward()
        torch.nn.utils.clip_grad_norm_(model.parameters(), 1.0); optim.step()
        if step % args.checkpoint_every == 0 and step < args.steps:
            torch.save({'model':model.state_dict(), 'optimizer':optim.state_dict(), 'model_args':vars(config),
                        'step':step, 'provenance':provenance}, run/f'checkpoint-{step:06d}.pt')
        if step == 1 or step % 50 == 0 or step == args.steps:
            print(f'step {step}/{args.steps} train loss {loss.item():.3f}, {time.monotonic()-t0:.1f}s', flush=True)
    model.eval()
    with torch.no_grad():
        scores=[]
        for _ in range(10):
            x,y=batch('val'); model(x,y); scores.append(model.last_loss.item())
    print(f'validation loss: {sum(scores)/len(scores):.3f}',flush=True)
    torch.save({'model':model.state_dict(),'model_args':vars(config),'provenance':provenance},run/'checkpoint.pt')
    model_export(model, str(run/'model.bin'), version=0)
    print(f'Model: {run/"model.bin"} ({(run/"model.bin").stat().st_size:,} bytes)')

if __name__ == '__main__':
    main()
