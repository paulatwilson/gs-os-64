// player.js: the preview page's own part (tools/promo/preview.sh puts it
// in build/promo/preview.html): plays the film in time with its song,
// lets you scrub through it, and records it as a video for YouTube.
// The film itself is film/film, translated from Tinker by tkjs.
"use strict";

(async () => {
    const page = window.promoPage;          // fonts, files and songs, put in by preview.sh
    const $ = (id) => document.getElementById(id);
    const canvas = $("film");
    const sizes = { "1080p": [1920, 1080], "4K": [3840, 2160] };
    let film = null, buffer = null, short = false;
    let audio = null, source = null, startedAt = 0, offset = 0, playing = false;
    let recorder = null;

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
            if (recorder) recorder.stop();
            return;
        }
        requestAnimationFrame(frame);
    };

    let destination = null;
    const play = () => {
        if (playing) return;
        source = audio.createBufferSource();
        source.buffer = buffer;
        source.connect(audio.destination);
        if (destination) source.connect(destination);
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
        const was = playing;
        stop();
        offset = Number($("scrub").value);
        draw();
        if (was) play();
    };
    $("which").onchange = async () => { stop(); offset = 0; short = $("which").value === "intro"; await make(); };
    $("size").onchange = async () => { stop(); await make(); };

    // Recording: from the start, as it plays, to a video file.
    $("record").onclick = async () => {
        if (recorder) return;
        await audio.resume();
        stop();
        offset = 0;
        destination = audio.createMediaStreamDestination();
        const stream = new MediaStream([...canvas.captureStream(60).getVideoTracks(),
                                        ...destination.stream.getAudioTracks()]);
        const kinds = ["video/mp4;codecs=avc1.640033,mp4a.40.2", "video/mp4", "video/webm;codecs=vp9,opus",
                       "video/webm"];
        const kind = kinds.find((k) => MediaRecorder.isTypeSupported(k));
        const big = canvas.width > 1920;
        recorder = new MediaRecorder(stream, { mimeType: kind, videoBitsPerSecond: big ? 45e6 : 16e6,
                                               audioBitsPerSecond: 256000 });
        const parts = [];
        recorder.ondataavailable = (e) => parts.push(e.data);
        recorder.onstop = () => {
            const blob = new Blob(parts, { type: kind });
            const a = document.createElement("a");
            a.href = URL.createObjectURL(blob);
            a.download = `Little Code Person ${short ? "intro" : "promo"} ${$("size").value}.${kind.startsWith("video/mp4") ? "mp4" : "webm"}`;
            a.click();
            recorder = null;
            destination = null;
            $("status").textContent = "Saved to your Downloads.";
            $("record").disabled = false;
        };
        recorder.start(1000);
        $("record").disabled = true;
        $("status").textContent = "Recording: let it play to the end.";
        play();
    };

    document.addEventListener("keydown", (e) => {
        if (e.key === " ") { e.preventDefault(); $("play").click(); }
    });

    await make();
})().catch((e) => {
    document.getElementById("status").textContent = `Stopped: ${e.message || e}`;
    console.error(e);
});
