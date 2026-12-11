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


def guard_hurt(message, result):
    if result != 'HURT':
        return result
    words = message.casefold().replace('’', "'").strip()
    person = re.match(r"^(?:you are\b|you're\b|you\s+)", words)
    game = re.match(
        r"^(?:the|this|that|your)\s+(?:game|menu|controls|level|quest|"
        r"save(?: system)?|sound|screen)\b", words
    )
    if game and not re.search(r"\byou(?:'re|\s+are)\b", words):
        return 'GAME_COMPLAINT'
    ambiguous = re.search(
        r"[,;:.!?]|\b(?:but|if|said|called|told|not|anything but|actually)\b",
        words.rstrip('.!?')
    )
    return 'HURT' if person and not ambiguous else 'UNSURE'


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('drafts', type=Path)
    parser.add_argument('test', type=Path)
    parser.add_argument('--semantic', action='store_true',
                        help='compare Model2Vec embeddings instead of word overlap')
    parser.add_argument('--guard-hurt', action='store_true',
                        help='screen HURT predictions for a clearly addressed target')
    args = parser.parse_args()
    examples = [
        (row['user'], row['target'].split('|', 1)[0].strip())
        for row in json.loads(args.drafts.read_text())['examples']
        if row['task'] == 'reaction'
    ]
    labels = sorted({label for _, label in examples})
    if not {'HURT', 'NONE'} <= set(labels):
        parser.error('drafts must contain HURT and NONE examples')
    cases = json.loads(args.test.read_text())
    draft_messages = {user.casefold() for user, _ in examples}
    if any(case['player'].casefold() in draft_messages for case in cases):
        parser.error('a test message is also a draft example')
    if args.semantic:
        try:
            from model2vec import StaticModel
        except ImportError:
            parser.error('install model2vec in your Python environment to use --semantic')
        model = StaticModel.from_pretrained('minishlab/potion-base-2M')
        vectors = model.encode([user for user, _ in examples] + [case['player'] for case in cases])
        draft_vectors = vectors[:len(examples)]
        queries = vectors[len(examples):]

        def compare(left, right):
            norm = sqrt(float((left @ left) * (right @ right)))
            return float(left @ right) / norm if norm else 0.0
    else:
        draft_vectors = [features(user) for user, _ in examples]
        queries = [features(case['player']) for case in cases]
        compare = similarity
    for case, query in zip(cases, queries):
        scores = {
            label: max(compare(query, vector)
                       for vector, (_, tag) in zip(draft_vectors, examples) if tag == label)
            for label in labels
        }
        best, runner_up = sorted(scores, key=scores.get, reverse=True)[:2]
        margin = scores[best] - scores[runner_up]
        result = best if scores[best] >= 0.4 and margin >= 0.15 else 'UNSURE'
        original = result
        if args.guard_hurt:
            result = guard_hurt(case['player'], result)
        print(f"{result:6} expected {case['expected']:6}  {case['player']}")
        if original != result:
            print(f'  Target check changed {original} to {result}')
        if args.semantic:
            print(f"  Closest: {best} ({scores[best]:.3f}), {runner_up} ({scores[runner_up]:.3f})")


if __name__ == '__main__':
    main()
