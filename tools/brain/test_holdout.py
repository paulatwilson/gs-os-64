#!/usr/bin/env python3
"""Check that an existing situation holdout stays fixed when lines are added."""
from npc_data import split_situations


def main():
    groups = {f'reply {i}': {f'[Mood: Test] [Situation: Case] -> "reply {i}"'} for i in range(20)}
    before = split_situations(groups)
    frozen = {'validation_rows': before['val']}
    groups['new reply'] = {'[Mood: Test] [Situation: Case] -> "new reply"'}
    after = split_situations(groups, frozen)
    assert after['val'] == before['val']
    assert len(after['train']) == len(before['train']) + 1
    held = before['val'][0]
    reply = held.split(' -> "', 1)[1][:-1]
    groups[reply].add(f'[Mood: Other] [Situation: Case] -> "{reply}"')
    try:
        split_situations(groups, frozen)
    except ValueError:
        pass
    else:
        raise AssertionError('A held-out reply with a new training label was accepted')
    groups[reply] = set()
    try:
        split_situations(groups, frozen)
    except ValueError:
        pass
    else:
        raise AssertionError('A missing held-out example was accepted')
    print('Frozen holdout is unchanged by added replies; missing and relabelled held-out lines are rejected.')

if __name__ == '__main__': main()
