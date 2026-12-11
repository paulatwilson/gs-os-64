#!/usr/bin/env python3
"""Pick a draft written reply for a question and state supplied by the game."""
import argparse
from difflib import get_close_matches
import json
import random
import re
from pathlib import Path

from songbook import perform, read_songs
from storybook_demo import read_stories, tell_story
from verse_demo import make_verse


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


def answer(dialogue, message, state, rng, stories, songs):
    original_song = re.search(
        r'\b(?:write|make up|invent)\b.*\b(?:song|rap|poem|lyrics|verse)\b', message, re.I
    )
    if original_song:
        subject = re.search(r'\babout\s+(.+)', message[original_song.end():], re.I)
        verse = make_verse(subject[1], rng) if subject else None
        if verse is not None:
            return verse
        return 'I can make a little verse about kittens, robots or computers. Which would you like?'
    song = re.fullmatch(r'\s*(?:(?:could|can) you )?(?:please )?(?:sing|rap|recite)\b(.*)',
                        message, re.I)
    if songs is not None and song:
        title = re.sub(r'^\s*(?:me\s+)?a\s+(?:song|rap|poem)\s+about\s+', '', song[1], flags=re.I)
        return perform(songs, title, rng)
    story = re.search(r'\b(?:story|tale)\s+about\s+(.+)', message, re.I)
    if stories is not None and story:
        return tell_story(stories, story[1])
    return pick_reply(dialogue, question_from_text(dialogue, message), state, rng)


def chat(dialogue, rng, stories, songs):
    state = 'rested'
    states = {key for replies in dialogue['replies'].values() for key in replies}
    print('State: rested. Use :state NAME to change it, :states to list, or :quit to leave.')
    while True:
        try:
            message = input('You: ').strip()
        except EOFError:
            return
        if message == ':quit':
            return
        if message == ':states':
            print(', '.join(sorted(states)))
        elif message.startswith(':state '):
            next_state = message.split(maxsplit=1)[1]
            if next_state in states:
                state = next_state
                print(f'State: {state}')
            else:
                suggestion = get_close_matches(next_state, sorted(states), n=1, cutoff=0.6)
                if suggestion:
                    print(f'Did you mean :state {suggestion[0]}?')
                else:
                    print('Use :state NAME on its own line. Type :states for the available states.')
        elif message:
            print('Him:', answer(dialogue, message, state, rng, stories, songs))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('dialogue', type=Path)
    parser.add_argument('question', nargs='?', help='question ID, or player text with --say')
    parser.add_argument('state', nargs='?', help='state ID supplied by the game')
    parser.add_argument('--seed', type=int, default=64)
    parser.add_argument('--say', action='store_true', help='look up a small set of player questions')
    parser.add_argument('--storybook', type=Path, action='append',
                        help='add a storybook for typed story requests; may be repeated')
    parser.add_argument('--songbook', type=Path, help='also answer typed requests for lyrics')
    parser.add_argument('--interactive', action='store_true', help='accept several player messages')
    args = parser.parse_args()
    if args.interactive:
        if args.question is not None or args.state is not None:
            parser.error('--interactive does not take a question or state on the command line')
    elif args.question is None or args.state is None:
        parser.error('provide a question and state, or use --interactive')
    if (args.storybook or args.songbook) and not (args.say or args.interactive):
        parser.error('--storybook and --songbook require --say or --interactive')
    rng = random.Random(args.seed)
    try:
        dialogue = json.loads(args.dialogue.read_text(encoding='utf-8'))
        stories = ([story for path in args.storybook for story in read_stories(path)]
                   if args.storybook else None)
        songs = read_songs(args.songbook) if args.songbook else None
    except (OSError, ValueError) as error:
        parser.error(str(error))
    if args.interactive:
        chat(dialogue, rng, stories, songs)
    elif args.say:
        print(answer(dialogue, args.question, args.state, rng, stories, songs))
    else:
        print(pick_reply(dialogue, args.question, args.state, rng))


if __name__ == '__main__':
    main()
