#!/usr/bin/env python3
"""Pick a draft written reply for a question and state supplied by the game."""
import argparse
import json
import random
import re
from pathlib import Path


def pick_reply(dialogue, question, state, rng):
    choices = dialogue['replies'].get(question, {}).get(state, [])
    return rng.choice(choices) if choices else dialogue['fallback']


def question_from_text(dialogue, message):
    def normalise(text):
        return ' '.join(re.findall(r"[\w']+", text.casefold().replace('’', "'")))

    words = normalise(message)
    for question, examples in dialogue.get('questions', {}).items():
        if any(words == normalise(example) for example in examples):
            return question
    return ''


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('dialogue', type=Path)
    parser.add_argument('question', help='question ID, or player text with --say')
    parser.add_argument('state', help='state ID supplied by the game')
    parser.add_argument('--seed', type=int, default=64)
    parser.add_argument('--say', action='store_true', help='look up a small set of player questions')
    args = parser.parse_args()
    dialogue = json.loads(args.dialogue.read_text(encoding='utf-8'))
    question = question_from_text(dialogue, args.question) if args.say else args.question
    print(pick_reply(dialogue, question, args.state, random.Random(args.seed)))


if __name__ == '__main__':
    main()
