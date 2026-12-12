// song.js: a song of Little Code Person's (translated by tkjs) as the
// text tools/promo/song.c plays:
//
//     node song.js tk.js lcp.js LIBRARY FUNCTION    e.g. music/offbyone offByOneSong
//     node song.js tk.js lcp.js full|short          the theme (music/theme), as preview.sh asks
"use strict";
const fs = require("fs");
const vm = require("vm");
const [, , tkFile, libsFile, a, b] = process.argv;
vm.runInThisContext(fs.readFileSync(tkFile, "utf8").replace("const tk = ", "globalThis.tk = "));
vm.runInThisContext(fs.readFileSync(libsFile, "utf8"));
let library = a, fn = b;
if (b === undefined) {
    library = "music/theme";
    fn = a === "short" ? "shortTheme" : "fullTheme";
}
const lib = tk.use(library);
if (typeof lib[fn] !== "function") {
    console.error(`song.js: ${library} has no function ${fn}`);
    process.exit(1);
}
const song = lib[fn]();
// A duet says who sings each line, by a function named after the song's
// with "Singers" on: a "who" after each line (song.c passes over it).
const who = typeof lib[fn + "Singers"] === "function" ? lib[fn + "Singers"]() : null;
const out = [];
out.push(`tempo ${song.tempo}`, `beats ${song.beats}`);
const v = song.voice;
out.push(`voice ${v.voice} ${v.robot} ${v.speed} ${v.pitch} ${v.lively}`);
for (const p of song.parts) {
    out.push(`part ${p.instrument}`);
    for (const n of p.notes) out.push(`note ${n.at} ${n.pitch} ${n.length} ${n.loudness}`);
}
song.lines.forEach((l, i) => {
    out.push(`line ${l.words}`);
    if (who && who[i]) out.push(`who ${who[i]}`);
    for (const n of l.notes) out.push(`sung ${n.at} ${n.length} ${n.pitch}`);
});
process.stdout.write(out.join("\n") + "\n");
