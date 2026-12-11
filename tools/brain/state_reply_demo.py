#!/usr/bin/env python3
"""Pick a draft written reply for a question and state supplied by the game."""
import argparse
import json
import random
from pathlib import Path


def pick_reply(dialogue, question, state, rng):
    choices = dialogue['replies'].get(question, {}).get(state, [])
    return rng.choice(choices) if choices else dialogue['fallback']


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('dialogue', type=Path)
    parser.add_argument('question', help='question ID supplied by the game')
    parser.add_argument('state', help='state ID supplied by the game')
    parser.add_argument('--seed', type=int, default=64)
    args = parser.parse_args()
    dialogue = json.loads(args.dialogue.read_text(encoding='utf-8'))
    print(pick_reply(dialogue, args.question, args.state, random.Random(args.seed)))


if __name__ == '__main__':
    main()
