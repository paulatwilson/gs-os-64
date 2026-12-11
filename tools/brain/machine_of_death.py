"""Extract only the BY-NC-SA stories from the official Machine of Death PDF.

The title-page numbers and story credits are checked against its contents and
copyright pages. The source PDF and generated texts stay under work/brain/.
"""
import re
from pathlib import Path

# Printed start page and exact title. Four excluded stories are still listed to
# establish the surrounding page boundaries, but are never read into output.
STORIES = [
 (1,'Flaming Marshmallow',False),(13,'Fudge',True),(21,'Torn Apart and Devoured by Lions',True),
 (35,'Despair',True),(47,'Suicide',True),(55,'Almond',False),(77,'Starvation',True),
 (99,'Cancer',True),(105,'Firing Squad',True),(121,'Vegetables',False),(131,'Piano',True),
 (137,'HIV Infection From Machine of Death Needle',True),(139,'Exploded',True),
 (159,'Not Waving But Drowning',True),(169,'Improperly Prepared Blowfish',True),
 (185,'Love Ad Nauseum',True),(187,'Murder and Suicide, Respectively',True),(193,'Cancer',True),
 (213,'Aneurysm',True),(227,'Exhaustion From Having Sex With a Minor',True),
 (239,'After Many Years, Stops Breathing, While Asleep, With Smile On Face',True),
 (251,'Killed by Daniel',True),(263,'Friendly Fire',True),(279,'Nothing',True),
 (287,'Cocaine and Painkillers',True),(317,'Loss of Blood',True),(329,'Prison Knife Fight',True),
 (341,'While Trying to Save Another',True),(365,'Miscarriage',True),(375,'Shot by Sniper',False),
 (383,'Heat Death of the Universe',True),(407,'Drowning',True),(421,'?',True),
 (427,'Cassandra',True),(441,'Contributors',False),
]


def extract(pdf_path: Path):
    try:
        from pypdf import PdfReader
    except ImportError:
        raise SystemExit('pypdf is needed for the anthology: pip install --target work/brain/python pypdf')
    pdf = PdfReader(pdf_path)
    repairs = {row for row in Path(__file__).with_name('machine_dehyphenation.txt').read_text(encoding='utf-8').splitlines()
               if row and not row.startswith('#')}
    if len(pdf.pages) != 469:
        raise ValueError('Unexpected anthology edition: refusing to guess page boundaries')
    licence = pdf.pages[465].extract_text() or ''
    for phrase in ('Flaming Marshmallow', 'Almond', 'Vegetables', 'Shot by Sniper', 'All other stories'):
        if phrase not in licence: raise ValueError('Anthology rights page does not match expected edition')
    result = []
    for (start, title, allowed), (end, _, _) in zip(STORIES, STORIES[1:]):
        if not allowed: continue
        full = '\n'.join((pdf.pages[i].extract_text() or '') for i in range(start+13,end+13))
        credit = re.search(r'(?m)^Story by\s+([^\n]+)', full)
        if not credit: raise ValueError(f'Missing author credit: {title}')
        author = credit.group(1).strip()
        paragraphs, current = [], ''
        first_text = True
        stop = False
        for i in range(start+13,end+13):
            page = pdf.pages[i].extract_text(extraction_mode='layout') or ''
            rows = page.splitlines()
            # Layout preserves paragraph indentation, but can omit spaces within
            # a line. The standard extractor preserves those spaces. Require an
            # exact non-whitespace match before combining the two views.
            normal = [row.strip() for row in (pdf.pages[i].extract_text() or '').splitlines() if row.strip()]
            layout = [row for row in rows if row.strip()]
            compact = lambda row: re.sub(r'\s+', '', row)
            if list(map(compact, layout)) != list(map(compact, normal)):
                raise ValueError(f'PDF extraction views disagree on page {i + 1}')
            normal_iter = iter(normal)
            rows = [(' ' * (len(row) - len(row.lstrip())) + next(normal_iter)) if row.strip() else row
                    for row in rows]
            # The first non-empty line is a running page header.
            header = next((j for j, row in enumerate(rows) if row.strip()), None)
            if header is None: continue
            rows = rows[header+1:]
            for raw in rows:
                text = raw.strip()
                if not text: continue
                if text.startswith('Story by '): stop = True; break
                if first_text and (text.isupper() or text == '?' or text.isdigit()):
                    continue
                first_text = False
                if len(raw)-len(raw.lstrip()) >= 3 and current:
                    paragraphs.append(current); current = ''
                left = re.search(r'([A-Za-z]+)-$', current)
                right = re.match(r'([a-z]+)', text)
                if left and right:
                    fragment = left.group(1) + '-' + right.group(1)
                    if fragment in repairs:
                        current = current[:-1]
                    current += text
                else:
                    current += (' ' if current else '') + text
            if stop: break
        if current: paragraphs.append(current)
        if not paragraphs or not stop: raise ValueError(f'Incomplete story extraction: {title}')
        result.append({'title':title,'author':author,'rows':paragraphs})
    return result
