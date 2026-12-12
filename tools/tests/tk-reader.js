// tk on the Mac, run by the Mac's own JavaScript (jsc), for
// tools/tests/tk-reader.sh and the tests after it. tkjs -values -exact
// turns tk's Tinker files into JavaScript, each int a BigInt;
// tools/promo/tk.js gives them Tinker's ways; this gives them exact whole
// numbers, files, bytes and an exit that ends, then runs tk's main.
//
// Loaded first, before tk.js, to keep jsc's own print, read and quit
// (tk.js puts its own print in its place). tkReaderStart() runs main once
// everything is loaded.
"use strict";

const jscPrint = print;
const jscRead = read;
const jscQuit = quit;
const jscArgs = typeof arguments !== "undefined" ? Array.from(arguments) : [];

// UTF-8, as Tinker keeps strings, and back, a bad byte giving U+FFFD.
const utf8 = (text) => {
    const out = [];
    for (const ch of text) {
        const v = ch.codePointAt(0);
        if (v < 0x80) out.push(v);
        else if (v < 0x800) out.push(0xC0 | (v >> 6), 0x80 | (v & 0x3F));
        else if (v < 0x10000) out.push(0xE0 | (v >> 12), 0x80 | ((v >> 6) & 0x3F), 0x80 | (v & 0x3F));
        else out.push(0xF0 | (v >> 18), 0x80 | ((v >> 12) & 0x3F), 0x80 | ((v >> 6) & 0x3F), 0x80 | (v & 0x3F));
    }
    return out;
};
const fromUtf8 = (b) => {
    let s = "";
    for (let i = 0; i < b.length;) {
        const c = b[i];
        const need = c < 0x80 ? 0 : (c & 0xE0) === 0xC0 ? 1 : (c & 0xF0) === 0xE0 ? 2 : (c & 0xF8) === 0xF0 ? 3 : -1;
        let v = need === 0 ? c : need === 1 ? c & 0x1F : need === 2 ? c & 0x0F : c & 0x07;
        let ok = need >= 0;
        for (let k = 1; ok && k <= need; k++) {
            ok = i + k < b.length && (b[i + k] & 0xC0) === 0x80;
            if (ok) v = (v << 6) | (b[i + k] & 0x3F);
        }
        if (!ok) {
            s += "\uFFFD";
            i += 1;
            continue;
        }
        s += String.fromCodePoint(v);
        i += need + 1;
    }
    return s;
};

class Exit {
    constructor(code) { this.code = code; }
}

function tkReaderStart() {
    // A file's bytes, and bytes made from text, are kept as a Uint8Array and
    // never changed, so they're shared rather than copied.
    const copy = (v) => {
        if (Array.isArray(v)) return v.map(copy);
        if (v instanceof Uint8Array) return v;
        if (v && typeof v === "object") {
            const o = {};
            for (const k of Object.keys(v)) o[k] = copy(v[k]);
            return o;
        }
        return v;
    };
    tk.copy = copy;

    // Whole numbers, exact as Tinker's (tkjs -exact): each int a BigInt.
    const MIN = -(2n ** 63n), MAX = 2n ** 63n - 1n;
    tk.ck = (v) => {
        if (v < MIN || v > MAX) throw new Error("a whole number went past an int's limits");
        return v;
    };
    tk.num = (v) => (typeof v === "bigint" ? Number(v) : v);
    tk.big = (v) => (typeof v === "number" ? BigInt(v) : v);
    const places = (b) => {
        if (b < 0n || b > 63n) throw new Error("a shift is 0 to 63 places");
        return b;
    };
    tk.shl = (a, b) => BigInt.asIntN(64, a << places(b));
    tk.shr = (a, b) => a >> places(b);
    tk.ushr = (a, b) => BigInt.asIntN(64, BigInt.asUintN(64, a) >> places(b));
    tk.ints = (b) => Array.from(b, (x) => BigInt(x));
    // A test handed an item's index (place `at` of its inputs), and a
    // comparison's answer, as JavaScript's own list functions have them.
    tk.cbi = (f, at) => (...xs) => {
        if (typeof xs[at] === "number") xs[at] = BigInt(xs[at]);
        return f(...xs);
    };
    tk.cbc = (f) => (a, b) => Number(f(a, b));
    // int(...) as libtinker's tk_rt_int_text, and a decimal cut off.
    const space = /^[ \t\n\r]+|[ \t\n\r]+$/g;
    tk.as_int = (v) => {
        if (typeof v === "string") {
            const t = v.replace(space, "");
            if (!/^[+-]?[0-9]+$/.test(t)) return tk.many(0n, `"${v}" isn't a whole number`);
            const n = BigInt(t);
            return n < MIN || n > MAX ? tk.many(0n, `"${v}" is too big for an int`) : tk.many(n, null);
        }
        if (typeof v === "bigint") return v;
        if (!(v >= -9223372036854775808 && v < 9223372036854775808))
            throw new Error("a whole number went past an int's limits");
        return BigInt(Math.trunc(v));
    };
    const Maths = tk.use("Maths");
    Maths.floatBits = (x) => {
        const v = new DataView(new ArrayBuffer(8));
        v.setFloat64(0, x);
        return v.getBigInt64(0);
    };
    Maths.bitsFloat = (n) => {
        const v = new DataView(new ArrayBuffer(8));
        v.setBigInt64(0, BigInt(n));
        return v.getFloat64(0);
    };

    tk.as_bytes = (s) => Uint8Array.from(utf8(s));
    // float("1e999") is too big, as libtinker says, not Infinity.
    const asFloat = tk.as_float;
    tk.as_float = (v) => {
        const r = asFloat(v);
        if (typeof v === "string" && Array.isArray(r) && r[1] === null && !Number.isFinite(r[0]))
            return tk.many(0, `${v} is too big for a float`);
        return r;
    };
    const asString = tk.as_string;
    tk.as_string = (v) => (Array.isArray(v) ? fromUtf8(v.map(Number)) : v instanceof Uint8Array ? fromUtf8(v) : asString(v));
    globalThis.print = (v) => jscPrint(tk.text(v));
    const readAll = (name) => jscRead(name, "binary");
    globalThis.readBytes = (name) => {
        try {
            return tk.many(readAll(name), null);
        } catch (e) {
            return tk.many(new Uint8Array(0), `${name}: Not found`);
        }
    };
    globalThis.readFile = (name) => {
        try {
            return tk.many(fromUtf8(readAll(name)), null);
        } catch (e) {
            return tk.many("", `${name}: Not found`);
        }
    };
    globalThis.args = () => jscArgs;
    globalThis.exit = (code) => { throw new Exit(Number(code)); };
    try {
        tk.use("main");
    } catch (e) {
        if (e instanceof Exit) jscQuit(e.code);
        throw e;
    }
    jscQuit(0);
}
