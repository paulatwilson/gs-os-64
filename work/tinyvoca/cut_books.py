#!/usr/bin/env python3
"""Cut LibriVox book recordings into sentences that match their text.

    venv-train/bin/python cut_books.py                    all books in data/books
    venv-train/bin/python cut_books.py --model small.en   slower, a little more exact

data/books/<voice>/<book>/ holds the chapter MP3s and text.txt (the book
from Project Gutenberg). For each chapter:

1. Whisper writes down what the reader said, with a time for each word
   (cached in data/transcripts, so a second run is quick).
2. Its words are lined up with the book's words.
3. Each book sentence whose words were all heard, in order, becomes a clip:
   data/clips/<voice>/<book>/<n>.wav (24 kHz mono) with the book's text.

Sentences the reader changed, skipped or that Whisper misheard are left out,
so every clip's text is what was said. Whisper is only used to find the
sentences; tiny-voca's own aligner finds the sounds inside them later.

Out: data/clips/train.jsonl, validation.jsonl and test.jsonl, in the form
tiny_voca.prepare reads (id, split, text, speaker, audio).
Needs faster-whisper (venv-train/bin/pip install faster-whisper).
"""
import argparse, difflib, json, random, re
from pathlib import Path
import numpy as np
import soundfile as sf

HERE = Path(__file__).resolve().parent
import os
DATA = Path(os.environ.get("CUT_DATA", HERE / "data"))
RATE = 24000
MIN_SECONDS, MAX_SECONDS = 1.5, 20.0
PAD = 0.25           # most silence kept before and after a sentence
VALIDATION = 0.02    # share of clips kept back to check training
ABBREVIATIONS = {"mr", "mrs", "ms", "dr", "st", "jr", "sr", "prof", "rev", "capt", "col", "gen", "lt", "no", "vs", "etc"}


def book_text(path):
    """The book's own words: Gutenberg's header, footer and notes removed."""
    text = path.read_text(encoding="utf-8").replace("\r", "")
    start = re.search(r"\*\*\* ?START OF (THE|THIS) PROJECT GUTENBERG.*?\*\*\*", text)
    end = re.search(r"\*\*\* ?END OF (THE|THIS) PROJECT GUTENBERG", text)
    text = text[start.end() if start else 0: end.start() if end else len(text)]
    text = re.sub(r"\[[^\]]*\]", " ", text)          # [Picture: ...], [Footnote ...]
    text = re.sub(r"—|--|-\s*\n", " ", text)            # dashes join words in Gutenberg
    text = text.replace("_", "").replace("’", "'").replace("‘", "'")
    return text


def sentences(text):
    """Split into sentences, one paragraph at a time."""
    out = []
    for paragraph in re.split(r"\n\s*\n", text):
        paragraph = " ".join(paragraph.split())
        if not paragraph:
            continue
        start = 0
        for match in re.finditer(r"[.!?]+[\"'”)]*\s+", paragraph):
            before = re.search(r"(\w+)[.!?]+[\"'”)]*\s+$", paragraph[start:match.end()])
            if before and before.group(1).lower() in ABBREVIATIONS:
                continue
            out.append(paragraph[start:match.end()].strip())
            start = match.end()
        if paragraph[start:].strip():
            out.append(paragraph[start:].strip())
    return out


def norm(word):
    return re.sub(r"[^a-z0-9']", "", word.lower().replace("’", "'")).strip("'")


def transcribe(model, mp3, cache):
    if cache.exists():
        return json.loads(cache.read_text())
    segments, _ = model.transcribe(str(mp3), language="en", word_timestamps=True, beam_size=1,
                                   condition_on_previous_text=False)
    words = [{"w": w.word.strip(), "s": round(w.start, 3), "e": round(w.end, 3)}
             for segment in segments for w in segment.words]
    cache.parent.mkdir(parents=True, exist_ok=True)
    cache.write_text(json.dumps(words))
    return words


STEP = 0.01   # level measured every 10 ms, over 30 ms


def levels(wave):
    """Level in dB every 10 ms, and the level that counts as quiet in this
    recording: a little above its background hiss (readers' rooms differ)."""
    win, hop = int(0.03 * RATE), int(STEP * RATE)
    n = max(1, (len(wave) - win) // hop)
    frames = np.lib.stride_tricks.sliding_window_view(wave[: n * hop + win], win)[::hop][:n]
    db = 10 * np.log10(np.mean(frames.astype(np.float64) ** 2, axis=1) + 1e-12)
    return db, float(np.percentile(db, 10)) + 6.0


def quiet_runs(db, quiet, t0, t1, shortest):
    """(start, end) times of quiet stretches at least `shortest` long in t0..t1."""
    i0, i1 = max(0, int(t0 / STEP)), min(len(db), int(t1 / STEP))
    runs, start = [], None
    for i in range(i0, i1):
        if db[i] < quiet and start is None:
            start = i
        elif db[i] >= quiet and start is not None:
            if (i - start) * STEP >= shortest:
                runs.append((start * STEP, i * STEP))
            start = None
    if start is not None and (i1 - start) * STEP >= shortest:
        runs.append((start * STEP, i1 * STEP))
    return runs


def speech_edges(db, quiet, first_start, last_end, before, after):
    """Where the sentence's sound really starts and ends. Whisper's word times
    can be half a second out at a pause, so look for the quiet just before
    the first word and just after the last, and cut close to the speech."""
    runs = quiet_runs(db, quiet, max(before, first_start - 0.6), first_start + 0.3, 0.05)
    start = runs[-1][1] if runs else first_start - 0.05
    runs = quiet_runs(db, quiet, last_end - 0.15, min(after, last_end + 1.0), 0.15)
    end = runs[0][0] if runs else last_end + 0.1
    return start - 0.08, end + 0.12


def clips_for_chapter(said, sents, spans, book_words, cursor):
    """Line up one chapter's heard words with the book. Returns
    [(sentence index, start, end)] and the new place in the book."""
    heard = [norm(w["w"]) for w in said]
    keep = [i for i, h in enumerate(heard) if h]
    heard_words = [heard[i] for i in keep]
    start = max(0, cursor - 300)
    window = book_words[start: start + int(len(heard_words) * 1.5) + 2000]
    matcher = difflib.SequenceMatcher(None, window, heard_words, autojunk=False)
    book_to_heard = {}
    for block in matcher.get_matching_blocks():
        for k in range(block.size):
            book_to_heard[start + block.a + k] = keep[block.b + k]
    if not book_to_heard:
        return [], cursor
    found = []
    last_book = max(book_to_heard)
    for n, (a, b) in enumerate(spans):
        if b <= start or a > last_book:
            continue
        # The first and last words that were heard, within a word of the
        # sentence's ends (Whisper often mishears names), then stepped out
        # one word for one word.
        a_hit = next((i for i in (a, a + 1) if i < b and i in book_to_heard), None)
        b_hit = next((i for i in (b - 1, b - 2) if i >= a and i in book_to_heard), None)
        if a_hit is None or b_hit is None:
            continue
        first, last = book_to_heard[a_hit] - (a_hit - a), book_to_heard[b_hit] + (b - 1 - b_hit)
        if first < 0 or last >= len(said):
            continue
        matched = sum(i in book_to_heard for i in range(a, b))
        heard_count = sum(1 for i in range(first, last + 1) if heard[i])
        # Mostly heard, and about as many words said as written: a misheard
        # word is fine, a skipped or added phrase is not.
        if matched < 0.8 * (b - a) or abs(heard_count - (b - a)) > 1:
            continue
        # A word Whisper stretched over more than 1.5 s usually hides words
        # it missed: the audio would hold more than the text.
        if any(said[i]["e"] - said[i]["s"] > 1.5 for i in range(first, last + 1)):
            continue
        before = said[first - 1]["e"] if first > 0 else 0.0
        after = said[last + 1]["s"] if last + 1 < len(said) else said[last]["e"] + PAD
        start = max(said[first]["s"] - PAD, (before + said[first]["s"]) / 2)
        end = min(said[last]["e"] + PAD, (said[last]["e"] + after) / 2)
        if MIN_SECONDS <= end - start <= MAX_SECONDS:
            found.append((n, said[first]["s"], said[last]["e"], before, after))
    # Carry on from the last sentence found, not the last word matched: a
    # stray match far ahead (a common word) would skip whole chapters.
    return found, (spans[found[-1][0]][1] if found else cursor)


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--model", default="base.en")
    parser.add_argument("--only", help="just the books whose folder name has this in it")
    parser.add_argument("--out", default="clips", help="folder in data/ for the clips")
    args = parser.parse_args()
    from faster_whisper import WhisperModel
    from faster_whisper.audio import decode_audio
    model = WhisperModel(args.model, device="cpu", compute_type="int8")
    rows, report = [], []
    for book in sorted(p for p in (DATA / "books").glob("*/*") if (p / "text.txt").exists()):
        if args.only and args.only not in book.name:
            continue
        voice = book.parent.name
        sents = sentences(book_text(book / "text.txt"))
        book_words, spans = [], []
        for s in sents:
            words = [norm(w) for w in s.split() if norm(w)]
            spans.append((len(book_words), len(book_words) + len(words)))
            book_words.extend(words)
        cursor, seconds, total = 0, 0.0, 0.0
        out_dir = DATA / args.out / voice / book.name
        out_dir.mkdir(parents=True, exist_ok=True)
        for mp3 in sorted(p for p in book.iterdir() if p.suffix in (".mp3", ".flac", ".wav")):
            said = transcribe(model, mp3, DATA / "transcripts" / voice / book.name / (mp3.stem + ".json"))
            if not said:
                continue
            found, cursor = clips_for_chapter(said, sents, [(a, b) for a, b in spans], book_words, cursor)
            wave = decode_audio(str(mp3), sampling_rate=RATE)
            total += len(wave) / RATE
            db, quiet = levels(wave)
            for n, word_start, word_end, before, after in found:
                # Cut close to the speech, so a clip's ends are short and quiet.
                start, end = speech_edges(db, quiet, word_start, word_end, before, after)
                start = max(start, 0.0)
                if not MIN_SECONDS <= end - start <= MAX_SECONDS:
                    continue
                piece = wave[int(start * RATE): int(end * RATE)]
                name = f"{mp3.stem}-{n:05d}"
                sf.write(out_dir / f"{name}.wav", piece, RATE, subtype="PCM_16")
                seconds += len(piece) / RATE
                rows.append({"id": f"{voice}/{book.name}/{name}", "text": sents[n], "speaker": voice,
                             "audio": f"{voice}/{book.name}/{name}.wav",
                             "source_id": f"{mp3.name} {start:.2f}-{end:.2f}"})
            print(f"{voice}/{book.name}/{mp3.name}: {len(found)} sentences", flush=True)
        report.append(f"{voice}/{book.name}: kept {seconds/3600:.2f} h of {total/3600:.2f} h")
    # Split by text, so a sentence said twice ("Yes," said Peter.) is never
    # in two sets: tiny-voca's annotate refuses that as leakage.
    texts = sorted({row["text"].strip() for row in rows})
    random.Random(1).shuffle(texts)
    cut = max(1, int(len(texts) * VALIDATION)) if texts else 0
    where = {t: "validation" if i < cut else "test" if i < 2 * cut else "train" for i, t in enumerate(texts)}
    for split in ("validation", "test", "train"):
        part = [row for row in rows if where[row["text"].strip()] == split]
        with open(DATA / args.out / f"{split}.jsonl", "w", encoding="utf-8") as stream:
            for row in sorted(part, key=lambda r: r["id"]):
                stream.write(json.dumps({**row, "split": split}, ensure_ascii=False) + "\n")
    print("\n".join(report))
    print(f"{len(rows)} clips, {len(texts)} different sentences")


if __name__ == "__main__":
    main()
