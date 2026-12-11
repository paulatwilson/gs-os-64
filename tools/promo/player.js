// player.js: the preview page's own part (tools/promo/preview.sh puts it
// in build/promo/preview.html): plays the film in time with its song,
// lets you scrub through it, and makes it into a video for YouTube.
// The film itself is film/film, translated from Tinker by tkjs.
"use strict";

(async () => {
    const page = window.promoPage;          // fonts, files and songs, put in by preview.sh
    const $ = (id) => document.getElementById(id);
    const canvas = $("film");
    const sizes = { "1080p": [1920, 1080], "4K": [3840, 2160] };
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
        tk.scale = w / tk.use("screen/screen").width;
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
        const c = tk.canvasOf(canvas);
        tk.try(tk.use("film/film").drawFilm(c, film, t / film.secondsABeat));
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
    // song into an MP4 (mp4-muxer). So none is dropped however slow a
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

    $("record").onclick = async () => {
        if (making) return;
        if (!window.VideoEncoder || !window.AudioEncoder) {
            $("status").textContent = "This browser can't make videos: use Chrome or a newer Safari.";
            return;
        }
        stop();
        const [w, h] = [canvas.width, canvas.height];
        const video = await pick(VideoEncoder, videoConfigs(w, h));
        const rate = buffer.sampleRate;
        const sound = await pick(AudioEncoder, [
            { codec: "mp4a.40.2", sampleRate: rate, numberOfChannels: 2, bitrate: 256000 },
            { codec: "opus", sampleRate: rate, numberOfChannels: 2, bitrate: 256000 },
        ]);
        if (!video) {
            $("status").textContent = `This browser can't make ${$("size").value} video on the video chip: try Chrome.`;
            return;
        }
        if (!sound) {
            $("status").textContent = "This browser can't make the video's sound: try Chrome.";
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
            audio: { codec: sound.codec === "opus" ? "opus" : "aac", numberOfChannels: 2, sampleRate: rate },
            fastStart: false,
        });
        let failed = null;
        const videoOut = new VideoEncoder({ output: (c, m) => muxer.addVideoChunk(c, m), error: (e) => { failed = e; } });
        videoOut.configure(video);
        const soundOut = new AudioEncoder({ output: (c, m) => muxer.addAudioChunk(c, m), error: (e) => { failed = e; } });
        soundOut.configure(sound);
        const length = buffer.duration + 4;
        try {
            // The song, both sides the same, then silence to the end.
            const total = Math.round(length * rate);
            const left = buffer.getChannelData(0);
            const right = buffer.numberOfChannels > 1 ? buffer.getChannelData(1) : left;
            const piece = 4800;
            for (let at = 0; at < total && !failed; at += piece) {
                const n = Math.min(piece, total - at);
                const data = new Float32Array(n * 2);
                for (let i = 0; i < n; i++) {
                    data[i] = at + i < left.length ? left[at + i] : 0;
                    data[n + i] = at + i < right.length ? right[at + i] : 0;
                }
                const d = new AudioData({ format: "f32-planar", sampleRate: rate, numberOfFrames: n, numberOfChannels: 2,
                                         timestamp: Math.round(at / rate * 1e6), data });
                soundOut.encode(d);
                d.close();
            }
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
            await soundOut.flush();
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
        try { videoOut.close(); soundOut.close(); } catch (e) {}
        making = false;
        $("record").disabled = false;
        offset = 0;
        draw();
    };

    document.addEventListener("keydown", (e) => {
        if (e.key === " ") { e.preventDefault(); $("play").click(); }
    });

    await make();
})().catch((e) => {
    document.getElementById("status").textContent = `Stopped: ${e.message || e}`;
    console.error(e);
});
