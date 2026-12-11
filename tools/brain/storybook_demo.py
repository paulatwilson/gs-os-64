#!/usr/bin/env python3
"""Find a written story by subject in Paul's Player and Story text file."""
import argparse
import re
from pathlib import Path


STOP_WORDS = {
    'a', 'an', 'about', 'could', 'have', 'i', 'little', 'me', 'please',
    'short', 'story', 'tale', 'tell', 'the', 'tiny', 'you',
}


def subject_words(text):
    return [word for word in re.findall(r"[a-z0-9]+", text.casefold())
            if word not in STOP_WORDS]


def find_story(stories, request):
    words = subject_words(request)
    if not words:
        return None, False
    for subject, story in stories:
        if subject_words(subject) == words:
            return (subject, story), True
    query = set(words)
    ranked = []
    for subject, story in stories:
        terms = set(subject_words(subject))
        if query & terms:
            ranked.append((len(query & terms) / len(query | terms), subject, story))
    if not ranked:
        return None, False
    _, subject, story = max(ranked, key=lambda row: row[0])
    return (subject, story), False


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('storybook', type=Path)
    parser.add_argument('request')
    args = parser.parse_args()
    text = args.storybook.read_text(encoding='utf-8')
    stories = re.findall(r'^Player: Tell me a story about (.+)\.\nStory: (.+)$', text, re.M)
    if not stories:
        parser.error('no Player and Story entries found')
    found, exact = find_story(stories, args.request)
    if found is None:
        print('I haven’t got a story about that yet. Could you try another subject?')
    else:
        subject, story = found
        if not exact:
            print(f'I have a story about {subject}.')
        print(story)


if __name__ == '__main__':
    main()
