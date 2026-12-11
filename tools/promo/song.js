// song.js: the theme's song (music/theme, translated by tkjs) as the
// text tools/promo/song.c plays: node song.js tk.js theme.js full|short
"use strict";
const fs = require("fs");
const vm = require("vm");
const [, , tkFile, themeFile, which] = process.argv;
vm.runInThisContext(fs.readFileSync(tkFile, "utf8").replace("const tk = ", "globalThis.tk = "));
vm.runInThisContext(fs.readFileSync(themeFile, "utf8"));
const theme = tk.use("music/theme");
const song = which === "short" ? theme.shortTheme() : theme.fullTheme();
const out = [];
out.push(`tempo ${song.tempo}`, `beats ${song.beats}`);
const v = song.voice;
out.push(`voice ${v.voice} ${v.robot} ${v.speed} ${v.pitch} ${v.lively}`);
for (const p of song.parts) {
    out.push(`part ${p.instrument}`);
    for (const n of p.notes) out.push(`note ${n.at} ${n.pitch} ${n.length} ${n.loudness}`);
}
for (const l of song.lines) {
    out.push(`line ${l.words}`);
    for (const n of l.notes) out.push(`sung ${n.at} ${n.length} ${n.pitch}`);
}
process.stdout.write(out.join("\n") + "\n");
