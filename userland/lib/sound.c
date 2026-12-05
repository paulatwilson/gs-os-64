/* libgs: playing WAV files.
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

int gs_play_sound(const char *path, u64 *ms)
{
    if (ms)
        *ms = 0;
    struct gs_file_info info;
    int err = gs_info(path, &info);
    if (err)
        return err;
    if (info.size > WAV_MAX)
        return GS_ERR_TOO_BIG;
    u8 *file = malloc(info.size ? info.size : 1);
    if (!file)
        return GS_ERR_NO_MEMORY;
    int fd = gs_open(path, GS_OPEN_READ, NULL);
    if (fd < 0) {
        free(file);
        return fd;
    }
    u64 got = 0;
    while (got < info.size) {
        i64 n = gs_read(fd, file + got, info.size - got);
        if (n <= 0)
            break;
        got += (u64)n;
    }
    gs_close(fd);

    const u8 *samples;
    u32 bytes, rate, channels;
    err = gs_wav_parse(file, got, &samples, &bytes, &rate, &channels);
    if (!err) {
        /* The kernel copies the samples, so ours can go straight away. */
        err = gs_sound_play(samples, bytes, rate, channels);
        if (!err && ms)
            *ms = (u64)bytes * 1000 / ((u64)rate * channels * 2);
    }
    free(file);
    return err;
}
