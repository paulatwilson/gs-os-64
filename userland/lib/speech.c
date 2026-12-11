/* libgs: VoxBox, Music Shop's voice (musicshop.h, docs/voxbox-spec.md).
 *
 * The reading is done here, in the program that speaks: words to
 * phonemes (voxtext.h: the word list in System/VoxBox/Words, then the
 * rules), then each sound's length and pitch (voxbox.h's vox_plan). The
 * lines go to Music Shop in a share, which makes the sound (and checks
 * every number first). So Music Shop never reads a file, and a program
 * knows how long its line will take. */

#include "gs.h"
#include "math.h"
#include "musicshop.h"
#include <string.h>
#include "midi.h"
#include "voxbox.h"
#include "voxtext.h"

const struct gs_voice gs_voice_plain = { 0.3f, 0.2f, 1, 0, 1 };

/* sound.c's: a letter posted to Music Shop, and a share handed over with one. */
int gs_sound_post(u32 kind, u32 arg, u32 count, const void *data, u32 bytes);
int gs_sound_hand_over(int number, u32 kind, u64 got, const void *data, u32 bytes);

/* The word list, read once, the first time anything is said. Without
 * it (an old disk), the rules read everything. */
static void words_ready(void)
{
    static bool tried;
    if (tried)
        return;
    tried = true;
    struct gs_volume_info vol;
    struct gs_file_info info;
    char path[300];
    if (gs_volume(&vol) != GS_OK)
        return;
    snprintf(path, sizeof(path), "/%s/System/VoxBox/Words", vol.name);
    if (gs_info(path, &info) != GS_OK || !info.size || info.size > 16 * 1024 * 1024)
        return;
    char *list = malloc(info.size);
    int fd = list ? gs_open(path, GS_OPEN_READ, NULL) : -1;
    if (fd < 0) {
        free(list);
        return;
    }
    u64 got = 0;
    while (got < info.size) {
        i64 n = gs_read(fd, list + got, info.size - got);
        if (n <= 0)
            break;
        got += (u64)n;
    }
    gs_close(fd);
    vox_use_words(list, got);           /* kept for as long as the program runs */
}

static bool voice_from(const struct gs_voice *v, struct vox_voice *out)
{
    *out = (struct vox_voice){ v->voice, v->robot, v->speed, v->pitch, v->lively };
    return vox_within(v->voice, 0, 1) && vox_within(v->robot, 0, 1) && vox_within(v->speed, 0.25f, 4) &&
           vox_within(v->pitch, 0, 127) && vox_within(v->lively, 0, 3);
}

/* Lines being gathered into a share. */
struct gather {
    int share;
    u8 *data;
    u64 room, used;
};

static int gather_start(struct gather *g, const struct vox_voice *v, u32 phrases)
{
    g->room = sizeof(struct vox_wire) + (u64)phrases * (sizeof(struct vox_wire_phrase) + VOX_MOST * sizeof(struct vox_sound));
    struct gs_share_info info;
    g->share = gs_share_make(g->room, &info);
    if (g->share < 0)
        return g->share;
    g->data = (u8 *)(usize)info.address;
    struct vox_wire w = { VOX_WIRE, 0, *v };
    memcpy(g->data, &w, sizeof(w));
    g->used = sizeof(w);
    return GS_OK;
}

static void gather_add(struct gather *g, const struct vox_line *line, u32 tick)
{
    struct vox_wire_phrase p = { tick, (u32)line->count, line->sung, line->question, { 0, 0 } };
    memcpy(g->data + g->used, &p, sizeof(p));
    memcpy(g->data + g->used + sizeof(p), line->s, (usize)line->count * sizeof(struct vox_sound));
    g->used += sizeof(p) + (u64)line->count * sizeof(struct vox_sound);
    ((struct vox_wire *)(void *)g->data)->phrases++;
}

int gs_say(const char *words, const struct gs_voice *voice, u64 *ms)
{
    static char phonemes[8192];
    static struct vox_line line;
    struct vox_voice v;
    if (ms)
        *ms = 0;
    if (!voice_from(voice, &v))
        return GS_ERR_BAD_CALL;
    words_ready();
    memset(&line, 0, sizeof(line));
    vox_words(words, phonemes, sizeof(phonemes), &line.question);
    if (!vox_read_phonemes(&line, phonemes))
        return strlen(phonemes) + 8 >= sizeof(phonemes) || line.count >= VOX_MOST ? GS_ERR_TOO_BIG : GS_ERR_BAD_CALL;
    vox_plan(&line, &v);
    u64 total = 60;
    for (int i = 0; i < line.count; i++)
        total += line.s[i].ms;
    struct gather g;
    int err = gather_start(&g, &v, 1);
    if (err)
        return err;
    gather_add(&g, &line, 0);
    err = gs_sound_hand_over(g.share, SOUND_SAY, g.used, NULL, 0);
    gs_share_drop(g.share);
    if (!err && ms)
        *ms = total;
    return err;
}

int gs_syllables(const char *words, int *counts, int room)
{
    words_ready();
    return vox_syllables(words, counts, room);
}

int gs_say_stop(void)
{
    return gs_sound_post(SOUND_SAY_STOP, 0, 0, NULL, 0);
}

int gs_play_song_sung(const u8 *file, u64 size, bool loop, double tempo, const struct gs_sung_line *lines,
                      int count, const struct gs_voice *voice)
{
    static struct vox_line line;
    static struct vox_note notes[VOX_MOST];
    struct vox_voice v;
    struct gs_midi m = { 0 };
    if (!voice_from(voice, &v) || !(tempo > 0) || count < 0 || count > 256)
        return GS_ERR_BAD_CALL;
    if (!count)
        return gs_play_song_data(file, size, loop);
    int err = gs_midi_parse(file, size, &m);
    if (err)
        return err;
    words_ready();
    double beat = 60000.0 / tempo;      /* ms */
    struct gather g;
    err = gather_start(&g, &v, (u32)count);
    if (err)
        return err;
    for (int k = 0; k < count && !err; k++) {
        int n = lines[k].count;
        if (n < 1 || n > VOX_MOST) {
            err = GS_ERR_BAD_CALL;
            break;
        }
        for (int i = 0; i < n; i++) {
            const struct gs_sung_note *nt = &lines[k].notes[i];
            if (!(nt->at >= 0) || !(nt->length > 0) || !vox_within(nt->pitch, 1, 127) || nt->at * beat > 3.6e6)
                err = GS_ERR_BAD_CALL;
            notes[i] = (struct vox_note){ (float)(nt->at * beat), (float)(nt->length * beat), nt->pitch };
        }
        memset(&line, 0, sizeof(line));
        if (!err && !vox_sing(&line, lines[k].words, notes, n, &v))
            err = GS_ERR_TOO_BIG;
        if (!err && line.count) {
            /* It starts its first consonants' length before its first note. */
            double start = (notes[0].at - line.lead) / beat * m.ticks_per_quarter;
            gather_add(&g, &line, start > 0 ? (u32)start : 0);
        }
    }
    if (!err) {
        struct gs_share_info info;
        int song = gs_share_make(size ? size : 1, &info);
        if (song < 0) {
            err = song;
        } else {
            memcpy((u8 *)(usize)info.address, file, size);
            int server = gs_box_owner(MUSICSHOP_BOX);
            err = server < 0 ? GS_ERR_NOT_FOUND : gs_share_give(g.share, server, GS_SHARE_READ_ONLY);
            u8 data[12] = { loop, 1 };
            u32 number = (u32)g.share, length = (u32)g.used;
            memcpy(data + 4, &number, 4);
            memcpy(data + 8, &length, 4);
            if (!err)
                err = gs_sound_hand_over(song, SOUND_SONG, size, data, sizeof(data));
            gs_share_drop(song);
        }
    }
    gs_share_drop(g.share);
    return err;
}
