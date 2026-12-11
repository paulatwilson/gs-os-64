/* libgs: sound, through Music Shop (musicshop.h), and reading
 * WAV files.
 *
 * A WAV file (the standard, from Microsoft and IBM, 1991) is a "RIFF"
 * file: a short header, then chunks, each a four-letter name, a length,
 * and that many bytes. Two chunks matter here:
 *
 *   "fmt "  what the samples are: their kind (1 = plain PCM, or 0xFFFE
 *           "extensible", which says PCM further in), how many channels,
 *           how many a second, and how many bits each.
 *   "data"  the samples themselves.
 *
 * Other chunks (names, notes, cue points) are skipped. Nothing in the
 * file is trusted: every length is checked against what's left of the
 * file before it's used, so a damaged or hand-made file can't make us
 * read past the end. We play 16-bit PCM, mono or stereo; anything else
 * says GS_ERR_BAD_FORMAT. */

#include "gs.h"
#include "musicshop.h"
#include "midi.h"

#define WAV_MAX (GS_SOUND_MAX + 64 * 1024)   /* the samples, plus room for other chunks */

static u32 rd16(const u8 *p) { return (u32)p[0] | (u32)p[1] << 8; }
static u32 rd32(const u8 *p) { return rd16(p) | rd16(p + 2) << 16; }

/* Find the samples in a WAV file held in memory. Returns GS_OK and fills
 * in where they are, or an error. Kept apart from the reading so it can
 * be tested on its own. */
int gs_wav_parse(const u8 *file, u64 size, const u8 **samples, u32 *bytes, u32 *rate, u32 *channels)
{
    if (size < 12 || memcmp(file, "RIFF", 4) || memcmp(file + 8, "WAVE", 4))
        return GS_ERR_BAD_FILE;
    u64 end = (u64)rd32(file + 4) + 8;          /* RIFF says how long it is... */
    if (end > size)
        end = size;                             /* ...but a file cut short is still read */
    bool have_fmt = false;
    u32 format = 0, ch = 0, r = 0, bits = 0, align = 0;
    for (u64 at = 12; at + 8 <= end; ) {
        const u8 *chunk = file + at;
        u64 len = rd32(chunk + 4);
        u64 body = at + 8;
        u64 have = end - body;                  /* bytes left after the chunk's name and length */
        if (!memcmp(chunk, "fmt ", 4)) {
            if (len < 16 || len > have)
                return GS_ERR_BAD_FILE;
            const u8 *f = file + body;
            format = rd16(f);
            ch = rd16(f + 2);
            r = rd32(f + 4);
            align = rd16(f + 12);
            bits = rd16(f + 14);
            if (format == 0xFFFE) {             /* "extensible": the real kind is in its GUID */
                if (len < 40)
                    return GS_ERR_BAD_FILE;
                format = rd16(f + 24);          /* the GUID's first two bytes: 1 for PCM */
            }
            have_fmt = true;
        } else if (!memcmp(chunk, "data", 4)) {
            if (!have_fmt)
                return GS_ERR_BAD_FILE;         /* the kind must come first */
            if (format != 1 || bits != 16 || ch < 1 || ch > 2 || align != ch * 2 || !r)
                return GS_ERR_BAD_FORMAT;
            if (len > have)
                len = have;                     /* cut short: play what's there */
            len -= len % align;
            *samples = file + body;
            *bytes = (u32)len;
            *rate = r;
            *channels = ch;
            return GS_OK;
        }
        if (len > have)
            break;
        at = body + len + (len & 1);            /* chunks are padded to an even length */
    }
    return GS_ERR_BAD_FILE;                     /* no samples */
}

/* ---- Asking Music Shop ---- */

/* Posts a letter to the server. At start-up it may not have opened its
 * letterbox yet (init starts it first, but not waited for), so a missing
 * box is tried again for up to a second. */
static int post(u32 kind, u32 arg, u32 count, const void *data, u32 bytes)
{
    struct sound_letter l;
    l.kind = kind;
    l.arg = arg;
    l.count = count;
    if (bytes)
        memcpy(l.data, data, bytes);
    u32 length = (u32)(sizeof(l) - sizeof(l.data)) + bytes;
    int err = gs_box_post(MUSICSHOP_BOX, &l, length);
    for (int tries = 0; err == GS_ERR_NOT_FOUND && gs_uptime() < 60000 && tries < 50; tries++) {
        gs_sleep(20);
        err = gs_box_post(MUSICSHOP_BOX, &l, length);
    }
    for (int tries = 0; err == GS_ERR_BOX_FULL && tries < 100; tries++) {   /* the server's behind */
        gs_sleep(5);
        err = gs_box_post(MUSICSHOP_BOX, &l, length);
    }
    return err;
}

int gs_sound_chip(const u8 (*pairs)[2], int count, bool set_only)
{
    for (int at = 0; at < count; at += SOUND_CHIP_PAIRS) {
        int n = count - at < SOUND_CHIP_PAIRS ? count - at : SOUND_CHIP_PAIRS;
        int err = post(SOUND_CHIP, set_only, (u32)n, pairs + at, (u32)n * 2);
        if (err)
            return err;
    }
    return GS_OK;
}

int gs_sound_chip_memory(u32 at, const u8 *bytes, int n)
{
    for (int done = 0; done < n; done += SOUND_LETTER_DATA) {
        int k = n - done < SOUND_LETTER_DATA ? n - done : SOUND_LETTER_DATA;
        int err = post(SOUND_CHIP_MEMORY, at + (u32)done, (u32)k, bytes + done, (u32)k);
        if (err)
            return err;
    }
    return GS_OK;
}

int gs_sound_chip_volume(int volume)
{
    return post(SOUND_CHIP_VOLUME, (u32)(volume & 15), 0, NULL, 0);
}

int gs_sound_clicks(const u32 (*runs)[2], int n, bool more)
{
    if (n == 0)
        return post(SOUND_CLICKS, more, 0, NULL, 0);
    for (int at = 0; at < n; at += SOUND_CLICK_RUNS) {
        int k = n - at < SOUND_CLICK_RUNS ? n - at : SOUND_CLICK_RUNS;
        bool last = at + k >= n;
        int err = post(SOUND_CLICKS, last ? more : true, (u32)k, runs + at, (u32)k * 8);
        if (err)
            return err;
    }
    return GS_OK;
}

int gs_sound_quiet(void)
{
    return post(SOUND_QUIET, 0, 0, NULL, 0);
}

/* A file read into a new share: its number (or an error) and how much
 * was read. */
static int read_into_share(const char *path, u64 most, u8 **file, u64 *got)
{
    struct gs_file_info info;
    int err = gs_info(path, &info);
    if (err)
        return err;
    if (info.size > most)
        return GS_ERR_TOO_BIG;
    struct gs_share_info share;
    int number = gs_share_make(info.size ? info.size : 1, &share);
    if (number < 0)
        return number;
    *file = (u8 *)(usize)share.address;
    int fd = gs_open(path, GS_OPEN_READ, NULL);
    if (fd < 0) {
        gs_share_drop(number);
        return fd;
    }
    *got = 0;
    while (*got < info.size) {
        i64 n = gs_read(fd, *file + *got, info.size - *got);
        if (n <= 0)
            break;
        *got += (u64)n;
    }
    gs_close(fd);
    return number;
}

/* The share given to the server read-only, and the letter posted. */
static int hand_over(int number, u32 kind, u64 got, const void *data, u32 bytes)
{
    int server = gs_box_owner(MUSICSHOP_BOX);
    for (int tries = 0; server < 0 && gs_uptime() < 60000 && tries < 50; tries++) {
        gs_sleep(20);                           /* start-up: it's on its way */
        server = gs_box_owner(MUSICSHOP_BOX);
    }
    int err = server < 0 ? GS_ERR_NOT_FOUND : gs_share_give(number, server, GS_SHARE_READ_ONLY);
    if (!err)
        err = post(kind, (u32)number, (u32)got, data, bytes);
    return err;
}

/* A WAV file: read into a share, checked here (so a bad file is reported
 * to its program), and the share given to the server, which plays it and
 * lets go of it. */
int gs_play_sound(const char *path, u64 *ms)
{
    if (ms)
        *ms = 0;
    u8 *file;
    u64 got;
    int number = read_into_share(path, WAV_MAX, &file, &got);
    if (number < 0)
        return number;
    const u8 *samples;
    u32 bytes, rate, channels;
    int err = gs_wav_parse(file, got, &samples, &bytes, &rate, &channels);
    if (!err) {
        err = hand_over(number, SOUND_WAV, got, NULL, 0);
        if (!err && ms)
            *ms = (u64)bytes * 1000 / ((u64)rate * channels * 2);
    }
    gs_share_drop(number);                      /* the server keeps its own hold */
    return err;
}

/* A song in a share: checked here (so a bad one is this program's
 * error), then read again by the server, which never trusts it. */
static int play_shared_song(int number, const u8 *file, u64 got, bool loop)
{
    struct gs_midi m = { 0 };                   /* no events: checked and counted only */
    int err = gs_midi_parse(file, got, &m);
    if (!err) {
        u8 looping = loop;
        err = hand_over(number, SOUND_SONG, got, &looping, 1);
    }
    gs_share_drop(number);                      /* the server keeps its own hold */
    return err;
}

/* A song from a MIDI file. */
int gs_play_song(const char *path, bool loop)
{
    u8 *file;
    u64 got;
    int number = read_into_share(path, GS_MIDI_MAX_FILE, &file, &got);
    if (number < 0)
        return number;
    return play_shared_song(number, file, got, loop);
}

/* A song from a MIDI file in memory (one gs_midi_write made, say). */
int gs_play_song_data(const u8 *file, u64 size, bool loop)
{
    if (size > GS_MIDI_MAX_FILE)
        return GS_ERR_TOO_BIG;
    struct gs_share_info share;
    int number = gs_share_make(size ? size : 1, &share);
    if (number < 0)
        return number;
    memcpy((u8 *)(usize)share.address, file, size);
    return play_shared_song(number, (u8 *)(usize)share.address, size, loop);
}

/* For speech.c: the same letters and shares, for VoxBox's lines. */
int gs_sound_post(u32 kind, u32 arg, u32 count, const void *data, u32 bytes)
{
    return post(kind, arg, count, data, bytes);
}

int gs_sound_hand_over(int number, u32 kind, u64 got, const void *data, u32 bytes)
{
    return hand_over(number, kind, got, data, bytes);
}

int gs_song_pause(bool paused)
{
    return post(SOUND_SONG_PAUSE, paused, 0, NULL, 0);
}

int gs_song_stop(void)
{
    return post(SOUND_SONG_STOP, 0, 0, NULL, 0);
}

/* The song's clock: a share of our own the server writes in, made and
 * handed over the first time we're asked. */
static struct gs_song_clock *song_clock;

int gs_song_beat(double *beat)
{
    if (!song_clock) {
        struct gs_share_info info;
        int number = gs_share_make(sizeof(struct gs_song_clock), &info);
        if (number < 0)
            return number;
        struct gs_song_clock *k = (struct gs_song_clock *)(usize)info.address;
        memset(k, 0, sizeof(*k));
        int server = gs_box_owner(MUSICSHOP_BOX);
        int err = server < 0 ? GS_ERR_NOT_FOUND : gs_share_give(number, server, 0);
        if (!err)
            err = post(SOUND_SONG_CLOCK, (u32)number, 0, NULL, 0);
        if (err) {
            gs_share_drop(number);
            return err;
        }
        song_clock = k;
        return GS_ERR_NOT_FOUND;
    }
    struct gs_song_clock k;
    u32 before;
    do {                                        /* again if it was written meanwhile */
        before = song_clock->writes;
        __atomic_thread_fence(__ATOMIC_SEQ_CST);
        k = *song_clock;
        __atomic_thread_fence(__ATOMIC_SEQ_CST);
    } while ((before & 1) || song_clock->writes != before);
    if (!k.playing)
        return GS_ERR_NOT_FOUND;
    *beat = k.beat + ((double)gs_uptime() - (double)k.heard_ms) * k.beats_a_ms;
    return GS_OK;
}
