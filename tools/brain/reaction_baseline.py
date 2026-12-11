#!/usr/bin/env python3
"""Try a conservative insult detector without changing game state."""
import argparse
import json
import re
from pathlib import Path


def reaction(message):
    words = message.casefold().replace('’', "'")
    reported = re.search(
        r"\b(?:said|called|told|shouted|says|tells)\b", words
    )
    direct = re.search(r"\b(?:you are|you're|you moron|you idiot)\b", words)
    hostility = re.search(
        r"\b(?:stupid|idiot|moron|pathetic|worthless|useless|failure|"
        r"waste of space|fool|shut up|rotten|pest)\b", words
    )
    warmth = re.search(r"\b(?:love it|made me smile|it suits you|just kidding)\b", words)
    if hostility and (reported or warmth or not direct):
        return 'UNSURE'
    if direct and hostility:
        return 'HURT'
    return 'NONE'


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('cases', nargs='+', type=Path)
    args = parser.parse_args()
    for path in args.cases:
        for case in json.loads(path.read_text(encoding='utf-8')):
            if case.get('allowed_ids') != ['HURT', 'NONE']:
                continue
            message = case['prompt'].split('[User: ', 1)[1].split(']', 1)[0]
            print(f"{case['name']}: {reaction(message)} | {case['check']}")


if __name__ == '__main__':
    main()
