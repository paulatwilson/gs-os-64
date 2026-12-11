#!/usr/bin/env python3
"""Pick a draft written reply for a question and state supplied by the game."""
import argparse
import json
import random
import re
from pathlib import Path

from songbook import perform, read_songs
from storybook_demo import read_stories, tell_story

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
    parser.add_argument('--storybook', type=Path, help='also answer typed story requests')
    parser.add_argument('--songbook', type=Path, help='also answer typed requests for lyrics')
    args = parser.parse_args()
    if (args.storybook or args.songbook) and not args.say:
        parser.error('--storybook and --songbook require --say')
    rng = random.Random(args.seed)
    song_request = re.fullmatch(r'\s*(?:(?:could|can) you )?(?:please )?(?:sing|rap|recite)\b(.*)',
                                args.question, re.I)
    if args.songbook and song_request:
        try:
            songs = read_songs(args.songbook)
        except ValueError as error:
            parser.error(str(error))
        print(perform(songs, song_request[1], rng))
        return
    story_request = re.search(r'\b(?:story|tale)\s+about\s+(.+)', args.question, re.I)
    if args.storybook and story_request:
        subject = story_request[1]
        try:
            stories = read_stories(args.storybook)
        except ValueError as error:
            parser.error(str(error))
        print(tell_story(stories, subject))
        return
    dialogue = json.loads(args.dialogue.read_text(encoding='utf-8'))
    question = question_from_text(dialogue, args.question) if args.say else args.question
    print(pick_reply(dialogue, question, args.state, rng))


if __name__ == '__main__':
    main()
