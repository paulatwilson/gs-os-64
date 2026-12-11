#!/usr/bin/env python3
"""Check focused-training targets without loading a model or updating weights."""
from focus import batch, situation_groups, balanced_indices, sample_training_rows
import numpy as np


def main():
    # BOS, two prompt tokens, two reply tokens, EOS; and a shorter example.
    rows = [([1, 11, 12, 21, 22, 2], 3, 'first', ('Happy', 'Greeting')),
            ([1, 13, 31, 2], 2, 'second', ('Sad', 'Leaving'))]
    x, y = batch(rows, 8, 'cpu')
    assert x.tolist() == [[1, 11, 12, 21, 22, 0, 0, 0], [1, 13, 31, 0, 0, 0, 0, 0]]
    assert y.tolist() == [[-1, -1, 21, 22, 2, -1, -1, -1], [-1, 31, 2, -1, -1, -1, -1, -1]]
    print('Reply and EOS targets are correct; prompt and padding are masked. No training.')
    more = rows + [([1, 14, 32, 2], 2, 'third', ('Happy', 'Greeting'))]
    groups = situation_groups(more)
    assert groups == [[0, 2], [1]]
    class FixedRandom:
        def integers(self, low, high, size=None):
            return [1, 0, 1, 0] if size is not None else high - 1
    assert balanced_indices(groups, 4, FixedRandom()) == [1, 2, 1, 2]
    print('Balanced sampling chooses a label first and an example within it.')
    extra = [([1, 15, 33, 2], 2, 'new', ('Happy', 'Greeting'))]
    old_rng = np.random.default_rng(64)
    new_rng = np.random.default_rng(64)
    extra_rng = np.random.default_rng(65)
    old_extra_rng = np.random.default_rng(65)
    changed = 0
    for _ in range(20):
        old = sample_training_rows(more, None, [], 0.1, 8, old_rng, old_extra_rng)
        new = sample_training_rows(more, None, extra, 0.1, 8, new_rng, extra_rng)
        for before, after in zip(old, new):
            assert after == before or after == extra[0]
            changed += after != before
    assert changed > 0
    print('Added examples replace selected draws; all other seeded draws stay unchanged.')

if __name__ == '__main__': main()
