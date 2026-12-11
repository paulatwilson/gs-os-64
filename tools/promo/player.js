// player.js: the preview page's own part (tools/promo/preview.sh puts it
// in build/promo/preview.html): plays the film in time with its song,
// lets you scrub through it, and makes it into a video for YouTube.
// The film itself is film/film, translated from Tinker by tkjs.
"use strict";

(async () => {
    const page = window.promoPage;          // fonts, files and songs, put in by preview.sh
    const $ = (id) => document.getElementById(id);
    const canvas = $("film");
    // Shorts: YouTube's upright 1080 by 1920, the middle of the film
    // drawn 1920 high (Paul's: just cropped).
    const sizes = { "1080p": [1920, 1080], "4K": [3840, 2160], "Shorts": [1080, 1920] };
    let stage = canvas;                     // the film's canvas: the page's own, or wider for Shorts
    let film = null, buffer = null, short = false;
    let audio = null, source = null, startedAt = 0, offset = 0, playing = false;
    let making = false;

    // The fonts GS/OS draws with.
    for (const [name, data] of Object.entries(page.fonts)) {
        const face = new FontFace(name, `url(data:font/ttf;base64,${data})`);
        document.fonts.add(await face.load());
    }
    tk.files = page.files;
    tk.syllables = page.syllables;

    // Made twice: the first time starts the cast's pictures loading,
    // the second draws them once they have.
    const make = async () => {
        $("status").textContent = "Making the film...";
        const [w, h] = sizes[$("size").value];
        canvas.width = w;
        canvas.height = h;
        const screen = tk.use("screen/screen");
        const filmWide = Math.round(h * screen.width / screen.height);
        stage = filmWide > w ? document.createElement("canvas") : canvas;
        stage.width = filmWide > w ? filmWide : w;
        stage.height = h;
        tk.scale = stage.width / screen.width;
        for (let pass = 0; pass < 2; pass++) {
            tk.reset();
            tk.seed(1);
            const f = tk.use("film/film");
            film = tk.try(f.newFilm({}, short, ["source"]));
            await Promise.all(tk.pending);
        }
        if (!audio) audio = new AudioContext();
        const wav = Uint8Array.from(atob(short ? page.shortSong : page.fullSong), (c) => c.charCodeAt(0));
        buffer = await audio.decodeAudioData(wav.buffer);
        $("scrub").max = buffer.duration + 4;
        $("status").textContent = "";
        draw();
    };

    const seconds = () => (playing ? audio.currentTime - startedAt + offset : offset);

    const draw = () => {
        const t = seconds();
        tk.now = t;
        const c = tk.canvasOf(stage);
        tk.try(tk.use("film/film").drawFilm(c, film, t / film.secondsABeat));
        if (stage !== canvas) {
            const cut = (stage.width - canvas.width) / 2;
            const out = canvas.getContext("2d", { willReadFrequently: false });
            out.setTransform(1, 0, 0, 1, 0, 0);
            out.drawImage(stage, cut, 0, canvas.width, canvas.height, 0, 0, canvas.width, canvas.height);
        }
        $("scrub").value = t;
        $("time").textContent = `${Math.floor(t / 60)}:${String(Math.floor(t % 60)).padStart(2, "0")}`;
    };
    const frame = () => {
        if (!playing) return;
        draw();
        if (seconds() > buffer.duration + 4) {
            stop();
            return;
        }
        requestAnimationFrame(frame);
    };

    const play = () => {
        if (playing || making) return;
        source = audio.createBufferSource();
        source.buffer = buffer;
        source.connect(audio.destination);
        startedAt = audio.currentTime;
        if (offset < buffer.duration) source.start(0, offset);
        playing = true;
        $("play").textContent = "Pause";
        requestAnimationFrame(frame);
    };
    const stop = () => {
        if (!playing) return;
        offset = seconds();
        playing = false;
        try { source.stop(); } catch (e) {}
        $("play").textContent = "Play";
    };

    $("play").onclick = async () => {
        await audio.resume();
        playing ? stop() : play();
    };
    $("start").onclick = () => { stop(); offset = 0; draw(); };
    $("scrub").oninput = () => {
        if (making) return;
        const was = playing;
        stop();
        offset = Number($("scrub").value);
        draw();
        if (was) play();
    };
    $("which").onchange = async () => { stop(); offset = 0; short = $("which").value === "intro"; await make(); };
    $("size").onchange = async () => { stop(); await make(); };

    // Making the video: every frame drawn in turn, by the film's own
    // clock rather than as it plays, and encoded (WebCodecs) with the
    // song into an MP4 (mp4-muxer), the song's sound as preview.sh made it. So none is dropped however slow a
    // frame is to draw: 4K takes longer than the film lasts, but nothing
    // is lost. Chrome writes it straight to the file you choose; other
    // browsers keep it in memory and save it to Downloads.
    const fps = 60;
    // On the Mac's video chip only (Paul's): never on the processor.
    const videoConfigs = (w, h) => ["avc1.640034", "avc1.640033"].map((codec) => ({
        codec, width: w, height: h, bitrate: w > 1920 ? 50e6 : 12e6, framerate: fps, avc: { format: "avc" },
        hardwareAcceleration: "prefer-hardware" }));
    const pick = async (Kind, configs) => {
        for (const c of configs) {
            try {
                if ((await Kind.isConfigSupported(c)).supported) return c;
            } catch (e) {}
        }
        return null;
    };
    const until = (ok) => new Promise((done) => {
        const wait = () => (ok() ? done() : setTimeout(wait, 1));
        wait();
    });

    // An ADTS file's frames (preview.sh's AAC), with its sample rate,
    // channels and the AudioSpecificConfig an MP4 needs. null if none.
    const aacRates = [96000, 88200, 64000, 48000, 44100, 32000, 24000, 22050, 16000, 12000, 11025, 8000, 7350];
    const aacFrames = (base64) => {
        if (!base64) return null;
        const b = Uint8Array.from(atob(base64), (c) => c.charCodeAt(0));
        const frames = [];
        let rate = 0, channels = 0, config = null;
        for (let at = 0; at + 7 <= b.length;) {
            if (b[at] !== 0xff || (b[at + 1] & 0xf0) !== 0xf0) return null;
            const header = b[at + 1] & 1 ? 7 : 9;               // no CRC, or one
            const kind = (b[at + 2] >> 6) + 1;                  // 2: AAC LC
            const rateAt = (b[at + 2] >> 2) & 15;
            const ch = ((b[at + 2] & 1) << 2) | (b[at + 3] >> 6);
            const length = ((b[at + 3] & 3) << 11) | (b[at + 4] << 3) | (b[at + 5] >> 5);
            if (!config) {
                rate = aacRates[rateAt];
                channels = ch;
                config = new Uint8Array([(kind << 3) | (rateAt >> 1), ((rateAt & 1) << 7) | (ch << 3)]);
            }
            frames.push(b.subarray(at + header, at + length));
            at += length;
        }
        return frames.length ? { frames, rate, channels, config } : null;
    };

    $("record").onclick = async () => {
        if (making) return;
        if (!window.VideoEncoder) {
            $("status").textContent = "This browser can't make videos: use Chrome or a newer Safari.";
            return;
        }
        stop();
        const [w, h] = [canvas.width, canvas.height];
        const video = await pick(VideoEncoder, videoConfigs(w, h));
        const sound = aacFrames(short ? page.shortAac : page.fullAac);
        if (!video) {
            $("status").textContent = `This browser can't make ${$("size").value} video on the video chip: try Chrome.`;
            return;
        }
        if (!sound) {
            $("status").textContent = "The song's AAC is missing: run preview.sh again.";
            return;
        }
        const name = `Little Code Person ${short ? "intro" : "promo"} ${$("size").value}.mp4`;
        let file = null, target;
        if (window.showSaveFilePicker) {
            try {
                const handle = await showSaveFilePicker({ suggestedName: name,
                    types: [{ description: "MP4 video", accept: { "video/mp4": [".mp4"] } }] });
                file = await handle.createWritable();
            } catch (e) {
                return;                                     // not chosen
            }
            target = new Mp4Muxer.FileSystemWritableFileStreamTarget(file);
        } else {
            target = new Mp4Muxer.ArrayBufferTarget();
        }
        making = true;
        $("record").disabled = true;
        const muxer = new Mp4Muxer.Muxer({
            target,
            video: { codec: "avc", width: w, height: h, frameRate: fps },
            audio: { codec: "aac", numberOfChannels: sound.channels, sampleRate: sound.rate },
            fastStart: false,
        });
        let failed = null;
        const videoOut = new VideoEncoder({ output: (c, m) => muxer.addVideoChunk(c, m), error: (e) => { failed = e; } });
        videoOut.configure(video);
        const length = buffer.duration + 4;
        try {
            // The song, as preview.sh made it: each AAC frame, as it is.
            const frameUs = 1024 / sound.rate * 1e6;
            sound.frames.forEach((data, i) => {
                muxer.addAudioChunkRaw(data, "key", Math.round(i * frameUs), Math.round(frameUs),
                                       i === 0 ? { decoderConfig: { codec: "mp4a.40.2", sampleRate: sound.rate,
                                                                    numberOfChannels: sound.channels,
                                                                    description: sound.config } } : undefined);
            });
            // The pictures, a frame at a time.
            const frames = Math.ceil(length * fps);
            for (let i = 0; i < frames && !failed; i++) {
                offset = i / fps;
                draw();
                const frame = new VideoFrame(canvas, { timestamp: Math.round(i * 1e6 / fps), duration: Math.round(1e6 / fps) });
                videoOut.encode(frame, { keyFrame: i % (fps * 2) === 0 });
                frame.close();
                await until(() => videoOut.encodeQueueSize < 4 || failed);
                if (i % fps === 0) {
                    $("status").textContent = `Making the video: ${Math.floor(i / frames * 100)}%`;
                    await new Promise((r) => setTimeout(r, 0));      // let the page show it
                }
            }
            if (failed) throw failed;
            await videoOut.flush();
            muxer.finalize();
            if (file) {
                await file.close();
                $("status").textContent = `Saved: ${name}`;
            } else {
                const a = document.createElement("a");
                a.href = URL.createObjectURL(new Blob([target.buffer], { type: "video/mp4" }));
                a.download = name;
                a.click();
                $("status").textContent = "Saved to your Downloads.";
            }
        } catch (e) {
            $("status").textContent = `The video stopped: ${e.message || e}`;
            if (file) try { await file.abort(); } catch (x) {}
        }
        try { videoOut.close(); } catch (e) {}
        making = false;
        $("record").disabled = false;
        offset = 0;
        draw();
    };

    document.addEventListener("keydown", (e) => {
        if (e.key === " ") { e.preventDefault(); $("play").click(); }
    });

    if (location.hash === "#shorts") $("size").value = "Shorts";      // tools/promo/shorts.sh
    await make();
})().catch((e) => {
    document.getElementById("status").textContent = `Stopped: ${e.message || e}`;
    console.error(e);
});
