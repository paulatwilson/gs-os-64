#!/usr/bin/env python3
"""Check the prepared conversation format without training or changing data."""
import json
import subprocess
import sys
from focus import WORK, CONVERSATION_PATTERN, batch, examples, sha, spm


def main():
    folder = WORK/'npc/conversations-context-v1'
    record = json.loads((folder/'provenance.json').read_text())
    tokenizer = spm.SentencePieceProcessor(model_file=str(WORK/'tokenizer.model'))
    assert sha(WORK/'tokenizer.model') == record['tokenizer_sha256']
    for split in ('train','val'): assert sha(folder/f'{split}.bin') == record['token_sha256'][split]
    rows = {split:examples(folder/f'{split}.bin', tokenizer, 128, conversation=True) for split in ('train','val')}
    assert len(rows['train']) == 48 and len(rows['val']) == 16
    for split in rows:
        for ids, prefix, reply, labels in rows[split]:
            text = tokenizer.decode(ids[1:-1]); match = CONVERSATION_PATTERN.fullmatch(text)
            assert match and (match[1],match[2]) == labels and match[4] == reply
            assert '[User: ' in tokenizer.decode(ids[1:prefix])
            x,y = batch([(ids,prefix,reply,labels)],128,'cpu')
            assert all(y[0,:prefix-1] == -1) and y[0,prefix-1] == ids[prefix]
            assert y[0,len(ids)-2] == 2 and all(y[0,len(ids)-1:] == -1)
    result = subprocess.run([sys.executable,str(WORK.parent.parent/'tools/brain/conversation_data.py'),
                             '--source',str(WORK/'conversations-context-draft.jsonl'),'--output',str(folder)],
                            capture_output=True,text=True)
    assert result.returncode and 'already exists' in result.stderr
    print('Conversation prefixes, reply masks, splits and overwrite protection pass. No training.')

if __name__ == '__main__': main()
