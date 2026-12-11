import re, random, sys
random.seed(11)
S = {
 "place": ["zero page","stack","frame buffer","Core Room","boot sector","cache","heap","keyboard buffer","disk directory"],
 "chip": ["6502","Z80","6510","65C816","68000","SID chip","VIC-II"],
 "machine": ["Apple II","Apple IIe","Apple IIGS","BBC Micro","ZX Spectrum","Commodore 64","VIC-20","Amstrad CPC","Acorn Electron","ZX81","Atari 800","Dragon 32"],
 "opcode": ["LDA","STA","JMP","JSR","RTS","NOP","INX","BNE"],
 "part": ["capacitor","resistor","transistor","diode","EPROM","crystal","ribbon cable","heat sink","fuse"],
}
def fix(s):
    return re.sub(r"\b([Aa]) (?=[AEIOaeio]|EPROM)", lambda m: m.group(1)+"n ", s)
out=["# Little Code Person: voice lines by mood and situation.","# Format: [Mood: X] [Situation: Y] -> \"line\"",""]
seen=set(); n=0; written=0
import glob, os
src = sorted(glob.glob(os.path.join(os.path.dirname(__file__), "situations", "sit*.txt")), key=lambda p: int(re.sub(r"\D", "", os.path.basename(p))))
for f in src:
    mood=sit=None
    for raw in open(f):
        l=raw.strip()
        if not l: continue
        if l.startswith("## "):
            mood,sit=[x.strip() for x in l[3:].split("|")]
            out.append(""); continue
        if "Isle of" in l: continue
        written+=1
        reps = 3 if "{" in l else 1
        for _ in range(reps*3):
            t = fix(re.sub(r"\{(\w+)\}", lambda m: random.choice(S[m.group(1)]), l))
            if t in seen: continue
            seen.add(t); out.append(f'[Mood: {mood}] [Situation: {sit}] -> "{t}"'); n+=1
            if sum(1 for _ in [0])and reps==1: break
            reps-=1
            if reps==0: break
open(sys.argv[1] if len(sys.argv) > 1 else "work/brain/lines-situations.txt","w").write("\n".join(out).replace("\n\n\n","\n\n")+"\n")
print("written",written,"total",n)
