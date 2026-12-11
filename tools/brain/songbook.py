"""Read titled pieces from the supplied lyric file and return them verbatim."""
import re


HEADING = re.compile(r'^# --- \d+\. (.+) \((.+)\) ---$')


def title_key(title):
    return ' '.join(re.findall(r"\w+", title.casefold()))


def read_songs(path):
    songs = {}
    title = None
    lines = []

    def save():
        key = title_key(title)
        words = '\n'.join(lines).strip('\n')
        if key in songs or not words.strip():
            raise ValueError(f'Duplicate or empty song: {title}')
        songs[key] = words

    for line in path.read_text(encoding='utf-8').splitlines():
        match = HEADING.fullmatch(line)
        if match:
            if title is not None:
                save()
            title = match[1]
            lines = []
        elif title is not None and not line.startswith('#'):
            lines.append(line)
    if title is not None:
        save()
    if not songs:
        raise ValueError('No numbered song headings found')
    return songs


def perform(songs, title, rng):
    key = title_key(title)
    if key in ('', 'a song', 'me a song', 'something'):
        return rng.choice(list(songs.values()))
    return songs.get(key, 'I don’t know that title yet. Could you try another?')
