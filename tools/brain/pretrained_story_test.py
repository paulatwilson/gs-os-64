#!/usr/bin/env python3
"""Try a small pretrained model on the same openings as the overnight run."""
import hashlib
import json
import shutil
import subprocess
import tempfile
from pathlib import Path
from urllib.request import urlopen


WORK = Path(__file__).resolve().parents[2] / 'work/brain'
NAME = 'SmolLM2-135M-Instruct.Q4_0.gguf'
HASH = 'f68203bfb98b1b1e8c64fac75fab10c4e36acac081609573b4df0fcc19c90dd9'
URL = f'https://huggingface.co/QuantFactory/SmolLM2-135M-Instruct-GGUF/resolve/main/{NAME}'


def verify(path):
    with path.open('rb') as model:
        if hashlib.file_digest(model, 'sha256').hexdigest() != HASH:
            raise SystemExit(f'Model checksum differs: {path}')


def main():
    runner = shutil.which('llama-completion')
    if runner is None:
        raise SystemExit('Install llama.cpp first: brew install llama.cpp')
    output = WORK / 'smollm2-story-test-v1.json'
    if output.exists():
        raise SystemExit(f'Report already exists: {output}')
    model = WORK / NAME
    if not model.exists():
        print(f'Downloading {NAME} to work/brain', flush=True)
        with tempfile.NamedTemporaryFile(dir=WORK, prefix=NAME + '.', suffix='.partial', delete=False) as file:
            partial = Path(file.name)
            with urlopen(URL, timeout=60) as remote:
                shutil.copyfileobj(remote, file)
        verify(partial)
        partial.rename(model)
    verify(model)
    baseline = json.loads((WORK / 'overnight-v2-prose-continuation-v1.json').read_text())
    rows = []
    for index, case in enumerate(baseline['200k']):
        opening = case['opening']
        prompt = f'Continue this story in two short sentences. Do not repeat the opening.\n\n{opening}'
        result = subprocess.run(
            [runner, '-m', str(model), '--device', 'none', '-ngl', '0', '-t', '2',
             '--conversation', '--single-turn', '--no-display-prompt', '--simple-io',
             '--color', 'off', '-c', '512', '-n', '64', '--temp', '0.6',
             '--seed', str(64 + index), '-p', prompt],
            stdin=subprocess.DEVNULL, capture_output=True, text=True, timeout=120,
        )
        if result.returncode != 0:
            raise SystemExit(f'llama-completion failed on opening {index + 1}:\n{result.stderr.strip()}')
        rows.append(dict(opening=opening, overnight_reply=case['continuation'],
                         pretrained_output=result.stdout.strip()))
        print(f'{opening}\n{result.stdout.strip()}\n', flush=True)
    with output.open('x', encoding='utf-8') as file:
        json.dump(dict(model=NAME, sha256=HASH, results=rows), file, indent=2, ensure_ascii=False)
        file.write('\n')
    print(f'Report: {output}')


if __name__ == '__main__':
    main()
