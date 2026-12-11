#!/usr/bin/env python3
"""Compare player messages with drafted reactions without fitting a model."""
import argparse
import json
import re
from collections import Counter
from math import sqrt
from pathlib import Path


def features(message):
    words = re.findall(r"[a-z]+", message.lower())
    counts = Counter(words)
    counts.update(zip(words, words[1:]))
    return counts


def similarity(left, right):
    norm = sqrt(sum(n*n for n in left.values()) * sum(n*n for n in right.values()))
    return sum(n * right[key] for key, n in left.items()) / norm if norm else 0.0


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('drafts', type=Path)
    parser.add_argument('test', type=Path)
    args = parser.parse_args()
    examples = [
        (row['user'], row['target'].split('|', 1)[0].strip())
        for row in json.loads(args.drafts.read_text())['examples']
        if row['task'] == 'reaction'
    ]
    labels = sorted({label for _, label in examples})
    if not {'HURT', 'NONE'} <= set(labels):
        parser.error('drafts must contain HURT and NONE examples')
    for case in json.loads(args.test.read_text()):
        if any(case['player'].casefold() == user.casefold() for user, _ in examples):
            parser.error('a test message is also a draft example')
        query = features(case['player'])
        scores = {
            label: max(similarity(query, features(user))
                       for user, tag in examples if tag == label)
            for label in labels
        }
        best, runner_up = sorted(scores, key=scores.get, reverse=True)[:2]
        if scores[best] < 0.4 or scores[best] - scores[runner_up] < 0.15:
            best = 'UNSURE'
        print(f"{best:6} expected {case['expected']:6}  {case['player']}")


if __name__ == '__main__':
    main()
