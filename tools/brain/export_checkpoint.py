#!/usr/bin/env python3
"""Export a trusted saved checkpoint to a new llama2.c model file."""
import argparse
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
WORK = ROOT / 'work/brain'
sys.path[:0] = [str(WORK / 'python'), str(ROOT / 'tools/brain/llama2c')]
import torch
from model import ModelArgs, Transformer
from export import model_export


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('checkpoint', type=Path)
    parser.add_argument('output', type=Path)
    args = parser.parse_args()
    if not args.checkpoint.is_file(): parser.error('checkpoint does not exist')
    target = args.output.resolve()
    if not target.is_relative_to(WORK.resolve()): parser.error('output must be inside work/brain')
    if not target.parent.is_dir(): parser.error('output directory does not exist')
    # Only use our own trusted checkpoints. PyTorch checkpoint files can run code.
    checkpoint = torch.load(args.checkpoint, map_location='cpu', weights_only=False)
    model = Transformer(ModelArgs(**checkpoint['model_args']))
    model.load_state_dict(checkpoint['model']); model.eval()
    try:
        with target.open('xb'): pass
    except FileExistsError:
        raise SystemExit(f'{target} already exists; left unchanged')
    model_export(model, str(target), version=0)
    print('Use the tokenizer from the same run:', args.checkpoint.parent / 'tokenizer.bin')

if __name__ == '__main__': main()
