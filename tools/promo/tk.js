// tk.js: what Tinker's translated files (tools/promo/tkjs.c) need in a web
// browser: Tinker's own ways (several results, try, int and the rest),
// and the parts of GS/OS's libraries the promo film draws with (Ink,
// Foundry, the Toolbox's layers and cursor, Maths, MusicShop's types),
// on a <canvas>. Points are GS/OS's; tk.scale dots a point.
"use strict";

const tk = (() => {
    const modules = {};
    const made = {};
    const tk = {
        scale: 1,           // dots a point, for the canvas and every sprite
        now: 0,             // seconds: what the cursor blinks by
        typedAt: -10,       // when text was last typed (cursorTyped)
        files: {},          // readFile's files: name -> text
        args: [],
        pending: [],        // pictures still loading
    };

    // ---- Modules: each translated file, made the first time it's used ----

    tk.module = (name, make) => { modules[name] = make; };
    tk.use = (name) => {
        if (name in made) return made[name];
        if (name in libraries) return libraries[name];
        if (!(name in modules)) throw new Error(`no module ${name}`);
        // Kept before it's made: a file it imports may import it back, and
        // finds its functions, which each file hands out first.
        const out = {};
        made[name] = out;
        Object.assign(out, modules[name](tk, out));
        return out;
    };
    tk.reset = () => { for (const k of Object.keys(made)) delete made[k]; };

    // ---- Tinker's own ways ----

    class Many extends Array {}
    class TkError extends Error {
        constructor(err) { super(String(err)); this.err = err; }
    }
    tk.many = (...values) => { const m = new Many(); m.push(...values); return m; };
    tk.try = (r) => {
        if (r instanceof Many) {
            const err = r[r.length - 1];
            if (err !== null && err !== undefined) throw new TkError(err);
            return r.length === 2 ? r[0] : tk.many(...r.slice(0, -1));
        }
        if (r !== null && r !== undefined) throw new TkError(r);
        return undefined;
    };
    tk.caught = (e, count) => {
        if (!(e instanceof TkError)) throw e;
        if (count === 1) return e.err;
        const out = new Array(count - 1).fill(null);
        return tk.many(...out, e.err);
    };
    tk.as_int = (v) => {
        if (typeof v === "string") {
            const n = Number(v.trim());
            return Number.isInteger(n) ? tk.many(n, null) : tk.many(0, `not a whole number: ${v}`);
        }
        return Math.trunc(v);
    };
    tk.as_float = (v) => {
        if (typeof v === "string") {
            const n = Number(v.trim());
            return v.trim() !== "" && !Number.isNaN(n) ? tk.many(n, null) : tk.many(0, `not a number: ${v}`);
        }
        return Number(v);
    };
    tk.as_string = (v) => (v === null || v === undefined ? "none" : String(v));
    tk.as_error = (v) => String(v);
    tk.text = (v) => (v === null || v === undefined ? "none" : String(v));

    // ---- Colours: 0xAARRGGBB ----

    const css = (c) => {
        const a = Math.floor(c / 16777216) % 256;
        const r = Math.floor(c / 65536) % 256;
        const g = Math.floor(c / 256) % 256;
        const b = c % 256;
        return `rgba(${r},${g},${b},${a / 255})`;
    };

    // ---- Canvases: a 2D context, drawn in points ----

    // Never read back by the page, so the browser keeps every canvas on
    // the GPU (a canvas it expects to be read is kept in memory instead).
    const gpu = { willReadFrequently: false };

    // A canvas `w` by `h` points, scale dots a point.
    const surface = (w, h) => {
        const el = document.createElement("canvas");
        el.width = Math.max(1, Math.ceil(w * tk.scale));
        el.height = Math.max(1, Math.ceil(h * tk.scale));
        const ctx = el.getContext("2d", gpu);
        ctx.setTransform(tk.scale, 0, 0, tk.scale, 0, 0);
        return { el, ctx };
    };
    tk.canvasOf = (el) => {
        const ctx = el.getContext("2d", gpu);
        ctx.setTransform(tk.scale, 0, 0, tk.scale, 0, 0);
        return { el, ctx };
    };
    // A canvas the same size as c, drawing in the same place.
    const twin = (c) => {
        const el = document.createElement("canvas");
        el.width = c.el.width;
        el.height = c.el.height;
        const ctx = el.getContext("2d", gpu);
        ctx.setTransform(c.ctx.getTransform());
        return { el, ctx };
    };
    // Laid over c as it is, with no transform, its opacity and filter.
    const lay = (c, from, alpha, filter) => {
        const x = c.ctx;
        x.save();
        x.setTransform(1, 0, 0, 1, 0, 0);
        x.globalAlpha = alpha;
        if (filter) x.filter = filter;
        x.drawImage(from.el, 0, 0);
        x.restore();
    };

    // ---- Ink ----

    const fonts = (font, size) => `${size}px "${font}"`;
    const Ink = {
        capButt: 0, capRound: 1, capSquare: 2, joinMiter: 0, joinRound: 1, joinBevel: 2,
        spreadPad: 0, spreadReflect: 1, spreadRepeat: 2,
        fill(c, colour) { c.ctx.save(); c.ctx.setTransform(1, 0, 0, 1, 0, 0); c.ctx.fillStyle = css(colour); c.ctx.fillRect(0, 0, c.el.width, c.el.height); c.ctx.restore(); },
        rect(c, x, y, w, h, colour) { c.ctx.fillStyle = css(colour); c.ctx.fillRect(x, y, w, h); },
        circle(c, x, y, r, colour) { c.ctx.fillStyle = css(colour); c.ctx.beginPath(); c.ctx.arc(x, y, r, 0, Math.PI * 2); c.ctx.fill(); },
        text(c, x, y, words, font, size, colour) {
            const x2 = c.ctx;
            x2.font = fonts(font, size);
            x2.fillStyle = css(colour);
            x2.textBaseline = "alphabetic";
            x2.fillText(words, x, y);
            return x2.measureText(words).width;
        },
        textWidth(words, font, size) {
            measure.font = fonts(font, size);
            return measure.measureText(words).width;
        },
        blurred(c, sx, sy, draw) {
            const t = twin(c);
            let err = null;
            try {
                err = draw(t);
            } catch (e) {
                err = tk.caught(e, 1);
            }
            const s = Math.max(sx, sy) * tk.scale;
            lay(c, t, 1, s > 0 ? `blur(${s}px)` : null);
            return err ?? null;
        },
        newPath() { return { p: new Path2D(), strokes: [], texts: [], filled: false }; },
        clearPath(path) { path.p = new Path2D(); path.strokes = []; path.texts = []; path.filled = false; },
        moveTo(path, x, y) { path.p.moveTo(x, y); path.filled = true; },
        lineTo(path, x, y) { path.p.lineTo(x, y); path.filled = true; },
        quadTo(path, cx, cy, x, y) { path.p.quadraticCurveTo(cx, cy, x, y); path.filled = true; },
        cubicTo(path, a, b, c2, d, x, y) { path.p.bezierCurveTo(a, b, c2, d, x, y); path.filled = true; },
        arc(path, cx, cy, r, from, to) {
            path.p.arc(cx, cy, r, from * Math.PI / 180, to * Math.PI / 180, to < from);
            path.filled = true;
        },
        close(path) { path.p.closePath(); },
        pathEvenOdd(path, on) { path.evenOdd = on; },
        addRect(path, x, y, w, h) { path.p.rect(x, y, w, h); path.filled = true; },
        addRoundRect(path, x, y, w, h, r) {
            const rr = Math.max(0, Math.min(r, w / 2, h / 2));
            path.p.roundRect(x, y, w, h, rr);
            path.filled = true;
        },
        addCircle(path, cx, cy, r) { path.p.moveTo(cx + r, cy); path.p.arc(cx, cy, r, 0, Math.PI * 2); path.filled = true; },
        addEllipse(path, cx, cy, rx, ry) { path.p.moveTo(cx + rx, cy); path.p.ellipse(cx, cy, rx, ry, 0, 0, Math.PI * 2); path.filled = true; },
        addText(path, x, y, words, font, size, spacing) {
            path.texts.push({ x, y, words, font, size, spacing });
            measure.font = fonts(font, size);
            return measure.measureText(words).width + spacing * words.length;
        },
        stroke(out, line, width, cap, join, miter) {
            out.strokes.push({ p: new Path2D(line.p), width, cap, join });
        },
        fillPath(c, path, colour) { paint(c.ctx, path, css(colour)); },
        fillCut(c, shape, cut, colour) {
            const t = twin(c);
            paint(t.ctx, shape, css(colour));
            t.ctx.globalCompositeOperation = "destination-out";
            paint(t.ctx, cut, "black");
            lay(c, t, 1, null);
        },
        fillWithinAll(c, shape, within, colour) {
            const t = twin(c);
            paint(t.ctx, shape, css(colour));
            for (const w of within) {
                t.ctx.globalCompositeOperation = "destination-in";
                paint(t.ctx, w, "black");
            }
            lay(c, t, 1, null);
        },
        fillGradient(c, shape, within, g, opacity) {
            const x = c.ctx;
            const grad = g.radial
                ? x.createRadialGradient(g.fx * g.a + g.e, g.fy * g.d + g.f, 0, g.e, g.f, Math.hypot(g.a, g.b))
                : x.createLinearGradient(g.e, g.f, g.a + g.e, g.b + g.f);
            for (let i = 0; i < g.offsets.length; i++) grad.addColorStop(Math.min(1, Math.max(0, g.offsets[i])), css(g.colours[i]));
            if (within.length) {
                const t = twin(c);
                t.ctx.globalAlpha = opacity;
                paint(t.ctx, shape, grad);
                for (const w of within) {
                    t.ctx.globalCompositeOperation = "destination-in";
                    paint(t.ctx, w, "black");
                }
                lay(c, t, 1, null);
                return;
            }
            x.save();
            x.globalAlpha *= opacity;
            paint(x, shape, grad);
            x.restore();
        },
        // Pictures: an SVG's own text, loading as an image; drawn once loaded.
        pictureOf(svg) {
            if (!pictures.has(svg)) {
                const img = new Image();
                const box = (svg.match(/viewBox="([^"]+)"/) || [])[1];
                const [, , w, h] = box ? box.split(/[ ,]+/).map(Number) : [0, 0, 100, 100];
                const pic = { img, w, h, ready: false };
                tk.pending.push(new Promise((done) => {
                    img.onload = () => { pic.ready = true; done(); };
                    img.onerror = () => done();
                }));
                img.src = "data:image/svg+xml;charset=utf-8," + encodeURIComponent(svg);
                pictures.set(svg, pic);
            }
            return tk.many(pictures.get(svg), null);
        },
        openPicture(file) { return tk.many(null, `${file}: pictures from files aren't in the preview`); },
        pictureSize(pic) { return tk.many(pic.w, pic.h); },
        drawPicture(c, pic, x, y, w, h, opacity) {
            if (!pic.ready) return;
            const k = Math.min(w / pic.w, h / pic.h);
            const dw = pic.w * k, dh = pic.h * k;
            c.ctx.save();
            c.ctx.globalAlpha *= opacity;
            c.ctx.drawImage(pic.img, x + (w - dw) / 2, y + (h - dh) / 2, dw, dh);
            c.ctx.restore();
        },
    };
    const pictures = new Map();
    const measure = typeof document !== "undefined" ? document.createElement("canvas").getContext("2d") : null;
    const caps = ["butt", "round", "square"];
    const joins = ["miter", "round", "bevel"];
    // A path's shapes, lines and words, filled with `style`.
    const paint = (x, path, style) => {
        x.fillStyle = style;
        x.strokeStyle = style;
        if (path.filled) x.fill(path.p, path.evenOdd ? "evenodd" : "nonzero");
        for (const s of path.strokes) {
            x.lineWidth = s.width;
            x.lineCap = caps[s.cap] || "round";
            x.lineJoin = joins[s.join] || "round";
            x.stroke(s.p);
        }
        for (const t of path.texts) {
            x.font = fonts(t.font, t.size);
            if ("letterSpacing" in x) x.letterSpacing = `${t.spacing}px`;
            x.fillText(t.words, t.x, t.y);
            if ("letterSpacing" in x) x.letterSpacing = "0px";
        }
    };

    // ---- Foundry: sprites, drawn once and then moved ----

    const Foundry = {
        newSprite(win, w, h, draw) {
            const s = surface(w, h);
            let err = null;
            try {
                err = draw(s) ?? null;
            } catch (e) {
                err = tk.caught(e, 1);
            }
            return tk.many(s, err);
        },
        drawSprite(c, s, x, y, w, h, opacity, turn, smooth) {
            if (opacity <= 0 || w === 0 || h === 0) return;
            const ctx = c.ctx;
            ctx.save();
            ctx.globalAlpha *= Math.min(1, opacity);
            ctx.imageSmoothingEnabled = smooth;
            ctx.translate(x + w / 2, y + h / 2);
            if (turn) ctx.rotate(turn * Math.PI / 180);
            ctx.drawImage(s.el, -w / 2, -h / 2, w, h);
            ctx.restore();
        },
    };

    // ---- Toolbox: layers (drawn whole each time here) and the cursor ----

    const Toolbox = {
        layerRedrawn: 0, layerKept: 1,
        newLayer(win, kind, solid) { return { kind, solid }; },
        redrawLayer() {},
        drawLayer(c, layer, x, y, w, h, left, top, opacity, draw) {
            if (opacity <= 0 || w <= 0 || h <= 0) return null;
            const into = opacity < 1 ? twin(c) : c;
            const ctx = into.ctx;
            ctx.save();
            ctx.beginPath();
            ctx.rect(x, y, w, h);
            ctx.clip();
            ctx.translate(x, y);
            if (layer.solid) {
                ctx.fillStyle = "black";
                ctx.fillRect(0, 0, w, h);
            }
            let err = null;
            try {
                err = draw(into, left, top, w, h) ?? null;
            } catch (e) {
                err = tk.caught(e, 1);
            }
            ctx.restore();
            if (into !== c) lay(c, into, opacity, null);
            return err;
        },
        // GS/OS's checkerboard cursor, U+F814: lit while typing, then
        // blinking every half a second.
        drawCursor(c, x, y, font, size, colour) {
            const lit = tk.now - tk.typedAt < 0.5 || Math.floor(tk.now * 2) % 2 === 0;
            const x2 = c.ctx;
            x2.font = fonts(font, size);
            if (lit) {
                x2.fillStyle = css(colour);
                x2.fillText("", x, y);
            }
            return x2.measureText("").width;
        },
        cursorWidth(font, size) { measure.font = fonts(font, size); return measure.measureText("").width; },
        cursorTyped() { tk.typedAt = tk.now; },
        isCursorLit() { return Math.floor(tk.now * 2) % 2 === 0; },
    };

    // ---- Maths: random numbers the same every time, for a film ----

    let seed = 1;
    const Maths = {
        pi: Math.PI,
        sqrt: Math.sqrt, abs: Math.abs, floor: Math.floor, ceil: Math.ceil,
        round: (x) => (x < 0 ? -Math.round(-x) : Math.round(x)),
        pow: Math.pow, sin: Math.sin, cos: Math.cos, tan: Math.tan, atan2: Math.atan2,
        log: Math.log, exp: Math.exp,
        // A JavaScript number keeps an int past 2^53 only roughly, as the
        // tests that use tk.js say.
        floatBits(x) { const v = new DataView(new ArrayBuffer(8)); v.setFloat64(0, x); return Number(v.getBigInt64(0)); },
        bitsFloat(n) { const v = new DataView(new ArrayBuffer(8)); v.setBigInt64(0, BigInt(n)); return v.getFloat64(0); },
        random() {
            seed = (seed + 0x6D2B79F5) | 0;
            let t = Math.imul(seed ^ (seed >>> 15), 1 | seed);
            t = (t + Math.imul(t ^ (t >>> 7), 61 | t)) ^ t;
            return ((t ^ (t >>> 14)) >>> 0) / 4294967296;
        },
    };
    tk.seed = (s) => { seed = s; };

    const MusicShop = {
        drums: 128,
        plainVoice() { return { voice: 0.3, robot: 0.2, speed: 1, pitch: 0, lively: 1 }; },
        // Counted by VoxBox itself, by tools/promo/song, into the page.
        syllables(words) {
            if (!tk.syllables || !(words in tk.syllables)) throw new Error(`syllables: "${words}" wasn't counted`);
            return tk.syllables[words];
        },
    };

    const libraries = { Ink, Foundry, Toolbox, Maths, MusicShop };

    // ---- Tinker's built-ins ----

    globalThis.print = (v) => console.log(tk.text(v));
    globalThis.readFile = (name) =>
        name in tk.files ? tk.many(tk.files[name], null) : tk.many("", `${name}: not found`);
    globalThis.args = () => tk.args;
    globalThis.appFolder = () => tk.many("/preview/build/Little Code Person", null);
    globalThis.exit = () => {};
    return tk;
})();
if (typeof module !== "undefined") module.exports = tk;
