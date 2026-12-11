#!/usr/bin/env python3
"""Compare completed checkpoints using the repeatable brain evaluator."""
import argparse
import re
import subprocess
import sys
from pathlib import Path

EVALUATOR = Path(__file__).with_name('evaluate.py')
SCORES = {
    'val.bin': 'base',
    'noncommercial/val.bin': 'books',
    'npc/situations/val.bin': 'situations',
    'noncommercial/npc-dialogue/val.bin': 'dialogue',
    'npc/conversations/val.bin': 'conversation',
}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('run', type=Path, help='completed run directory')
    parser.add_argument('--samples', type=int, default=3, help='replies per prompt')
    parser.add_argument('--batches', type=int, default=10, help='fixed validation batches per source')
    parser.add_argument('--prompts', choices=('legacy', 'known', 'both'), default='legacy')
    parser.add_argument('--replies', action='store_true', help='also show all generated replies')
    args = parser.parse_args()
    if args.samples < 1 or args.batches < 1: parser.error('samples and batches must be positive')
    if not args.run.is_dir(): parser.error('run directory does not exist')
    numbered = []
    for path in args.run.glob('checkpoint-*.pt'):
        match = re.fullmatch(r'checkpoint-(\d+)\.pt', path.name)
        if match: numbered.append((int(match.group(1)), path))
    checkpoints = [(str(n), p) for n, p in sorted(numbered)]
    final = args.run / 'checkpoint.pt'
    if final.is_file(): checkpoints.append(('final', final))
    if not checkpoints: raise SystemExit('No checkpoints found')
    print('Lower validation loss is better; — means matching data was unavailable.', flush=True)
    print('Exact copies count only complete matches to labelled situation training lines.', flush=True)
    print('Same/different labels describe those exact copies only, not whether a reply makes sense.', flush=True)
    print(f'{"step":>8} {"base":>8} {"books":>8} {"situations":>11} {"dialogue":>9} {"conversation":>12} {"copies":>9} {"same":>6} {"other":>6}', flush=True)
    outputs = []
    for name, path in checkpoints:
        proc = subprocess.run([sys.executable, str(EVALUATOR), str(path), '--samples', str(args.samples),
                               '--batches', str(args.batches), '--prompts', args.prompts], text=True, capture_output=True)
        if proc.returncode:
            raise SystemExit(f'Evaluation failed for {path}:\n{proc.stderr or proc.stdout}')
        values = {}
        for line in proc.stdout.splitlines():
            match = re.match(r'^  (.+): (\d+\.\d+)$', line)
            if match and match.group(1) in SCORES:
                values[SCORES[match.group(1)]] = match.group(2)
        samples = sum(' (seed ' in line for line in proc.stdout.splitlines())
        copies = proc.stdout.count('[exact situation training line]')
        checked = 'Exact-match check unavailable' not in proc.stdout
        result = f'{copies}/{samples}' if checked else '—'
        same = str(proc.stdout.count('[same labels]')) if checked else '—'
        other = str(proc.stdout.count('[different labels:')) if checked else '—'
        print(f'{name:>8} {values.get("base", "—"):>8} {values.get("books", "—"):>8} '
              f'{values.get("situations", "—"):>11} {values.get("dialogue", "—"):>9} '
              f'{values.get("conversation", "—"):>12} {result:>9} {same:>6} {other:>6}', flush=True)
        if args.replies: outputs.append((name, proc.stdout))
    for name, output in outputs:
        print(f'\n--- {name} ---\n{output}', end='')

if __name__ == '__main__': main()
