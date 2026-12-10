/* libgs: reading MIDI files (midi.h).
 *
 * A Standard MIDI File is chunks, each a four-letter name, a length and
 * that many bytes: "MThd" (the format, how many tracks, ticks a quarter
 * note), then "MTrk" tracks. A track is events, each after a wait (a
 * "variable-length" number, 7 bits a byte, the top bit set on all but the
 * last). An event is a channel message (note on, note off, controller,
 * program...), which may leave out its first byte if it's the same as the
 * last one's ("running status"); a system exclusive message (skipped); or
 * a meta event (tempo, markers, the end of the track).
 *
 * Format 1's tracks play together, so they're read side by side and
 * merged as they go, the earliest event first (on a tie, the earlier
 * track's), with no sorting and no memory but the list given. */

#include "midi.h"

struct track {
    const u8 *at, *end;
    u64 tick;                       /* of the event at `at` */
    u8 status;                      /* running status, 0 when none */
    bool done;
};

/* A variable-length number: at most 4 bytes (28 bits), inside the track. */
static bool read_number(struct track *t, u32 *out)
{
    u32 n = 0;
    for (int i = 0; i < 4; i++) {
        if (t->at >= t->end)
            return false;
        u8 b = *t->at++;
        n = n << 7 | (b & 0x7f);
        if (!(b & 0x80)) {
            *out = n;
            return true;
        }
    }
    return false;
}

/* The wait before the track's next event; the track is done at its end. */
static bool next_wait(struct track *t)
{
    if (t->at >= t->end) {
        t->done = true;                 /* cut short: what's there is kept */
        return true;
    }
    u32 wait;
    if (!read_number(t, &wait))
        return false;
    t->tick += wait;
    if (t->at >= t->end)
        t->done = true;                 /* a wait with no event after it */
    return t->tick <= 0x7fffffff;
}

static bool loop_word(const u8 *text, u32 len, const char *word)
{
    usize n = strlen(word);
    if (len != n)
        return false;
    for (usize i = 0; i < n; i++) {
        u8 c = text[i];
        if (c >= 'A' && c <= 'Z')
            c += 'a' - 'A';
        if (c != (u8)word[i])
            return false;
    }
    return true;
}

static u32 rd32(const u8 *p) { return (u32)p[0] << 24 | (u32)p[1] << 16 | (u32)p[2] << 8 | p[3]; }
static u32 rd16(const u8 *p) { return (u32)p[0] << 8 | p[1]; }

int gs_midi_parse(const u8 *file, u64 size, struct gs_midi *m)
{
    struct gs_midi_event *events = m->events;
    u32 room = events ? m->room : GS_MIDI_MAX_EVENTS;
    if (room > GS_MIDI_MAX_EVENTS)
        room = GS_MIDI_MAX_EVENTS;
    memset(m, 0, sizeof(*m));
    m->events = events;
    m->room = room;

    if (size < 14 || memcmp(file, "MThd", 4) || rd32(file + 4) < 6)
        return GS_ERR_BAD_FILE;
    u64 head = 8 + (u64)rd32(file + 4);
    if (head > size)
        return GS_ERR_BAD_FILE;
    u32 format = rd16(file + 8), tracks = rd16(file + 10), division = rd16(file + 12);
    if (format > 2 || !tracks || (format == 0 && tracks != 1))
        return GS_ERR_BAD_FILE;
    if (format == 2 || (division & 0x8000))
        return GS_ERR_BAD_FORMAT;       /* separate songs, or timed in SMPTE frames */
    if (!division)
        return GS_ERR_BAD_FILE;
    m->ticks_per_quarter = division;

    /* The tracks: every "MTrk" chunk inside the file, others skipped. */
    struct track t[GS_MIDI_MAX_TRACKS];
    int n = 0;
    for (u64 at = head; at + 8 <= size && n < GS_MIDI_MAX_TRACKS && (u32)n < tracks; ) {
        u64 len = rd32(file + at + 4), body = at + 8;
        if (len > size - body)
            len = size - body;          /* cut short: read what's there */
        if (!memcmp(file + at, "MTrk", 4)) {
            t[n] = (struct track){ file + body, file + body + len, 0, 0, false };
            if (!next_wait(&t[n]))
                return GS_ERR_BAD_FILE;
            n++;
        }
        at = body + len;
    }
    if (!n)
        return GS_ERR_BAD_FILE;

    bool start_marked = false, end_marked = false;
    for (;;) {
        int k = -1;                     /* the track whose event comes first */
        for (int i = 0; i < n; i++)
            if (!t[i].done && (k < 0 || t[i].tick < t[k].tick))
                k = i;
        if (k < 0)
            break;
        struct track *tr = &t[k];
        if (tr->tick > m->end)
            m->end = (u32)tr->tick;
        u8 status = *tr->at;
        if (status & 0x80)
            tr->at++;
        else if (tr->status)
            status = tr->status;        /* running status */
        else
            return GS_ERR_BAD_FILE;

        struct gs_midi_event e = { (u32)tr->tick, 0, (u8)(status & 15), 0, 0, 0 };
        if (status < 0xf0) {            /* a channel message */
            tr->status = status;
            int kind = status >> 4, bytes = kind == 0xc || kind == 0xd ? 1 : 2;
            if (tr->end - tr->at < bytes)
                return GS_ERR_BAD_FILE;
            u8 a = tr->at[0] & 0x7f, b = bytes == 2 ? tr->at[1] & 0x7f : 0;
            tr->at += bytes;
            e.a = a;
            e.b = b;
            switch (kind) {
            case 0x8: e.kind = GS_MIDI_NOTE_OFF; break;
            case 0x9: e.kind = b ? GS_MIDI_NOTE_ON : GS_MIDI_NOTE_OFF; break;
            case 0xb:
                e.kind = GS_MIDI_CONTROL;
                if (a == 111 && !start_marked) {    /* a loop's start, as some games mark it */
                    m->loop_start = e.tick;
                    start_marked = true;
                }
                break;
            case 0xc: e.kind = GS_MIDI_PROGRAM; break;
            case 0xe: e.kind = GS_MIDI_BEND; break;
            default: break;             /* pressure: not used */
            }
        } else if (status == 0xf0 || status == 0xf7) {      /* system exclusive: skipped */
            u32 len;
            tr->status = 0;
            if (!read_number(tr, &len) || len > (u64)(tr->end - tr->at))
                return GS_ERR_BAD_FILE;
            tr->at += len;
        } else if (status == 0xff) {    /* a meta event */
            u32 len;
            if (tr->at >= tr->end)
                return GS_ERR_BAD_FILE;
            u8 type = *tr->at++;
            if (!read_number(tr, &len) || len > (u64)(tr->end - tr->at))
                return GS_ERR_BAD_FILE;
            const u8 *data = tr->at;
            tr->at += len;
            if (type == 0x51 && len == 3) {
                e.kind = GS_MIDI_TEMPO;
                e.tempo = (u32)data[0] << 16 | (u32)data[1] << 8 | data[2];
                if (!e.tempo)
                    e.kind = 0;
            } else if (type == 0x2f) {
                tr->done = true;        /* the end of the track */
                continue;
            } else if (type == 0x01 || type == 0x06) {      /* text, or a marker */
                if (loop_word(data, len, "loopstart") && !start_marked) {
                    m->loop_start = e.tick;
                    start_marked = true;
                } else if (loop_word(data, len, "loopend") && !end_marked) {
                    m->loop_end = e.tick;
                    end_marked = true;
                }
            }
        } else {
            return GS_ERR_BAD_FILE;     /* no other system message belongs in a file */
        }
        if (e.kind) {
            if (m->count >= room)
                return GS_ERR_TOO_BIG;
            if (events)
                events[m->count] = e;
            m->count++;
        }
        if (!next_wait(tr))
            return GS_ERR_BAD_FILE;
    }
    if (!end_marked || m->loop_end > m->end)
        m->loop_end = m->end;
    if (m->loop_start >= m->loop_end)
        m->loop_start = 0;
    return GS_OK;
}

/* ---- Writing (gs_midi_write) ---- */

struct writer {
    u8 *out;
    u64 room, at;                   /* bytes put so far, whether they fit or not */
};

static void put(struct writer *w, u8 b)
{
    if (w->out && w->at < w->room)
        w->out[w->at] = b;
    w->at++;
}

static void put32(struct writer *w, u32 n)
{
    for (int shift = 24; shift >= 0; shift -= 8)
        put(w, (u8)(n >> shift));
}

/* A variable-length number: 7 bits a byte, the top bit set on all but
 * the last; at most 4 bytes, so below 2^28. */
static void put_number(struct writer *w, u32 n)
{
    int bytes = 1;
    while (bytes < 4 && n >> (7 * bytes))
        bytes++;
    for (int i = bytes - 1; i >= 0; i--)
        put(w, (u8)((n >> (7 * i)) & 0x7f) | (i ? 0x80 : 0));
}

static void put_marker(struct writer *w, u32 wait, const char *word)
{
    usize n = strlen(word);
    put_number(w, wait);
    put(w, 0xff);
    put(w, 0x06);
    put_number(w, (u32)n);
    for (usize i = 0; i < n; i++)
        put(w, (u8)word[i]);
}

/* Each event as gs_midi_parse gives it back: true if it's one. */
static bool writable(const struct gs_midi_event *e)
{
    if (e->kind == GS_MIDI_TEMPO)
        return e->tempo >= 1 && e->tempo <= 0xffffff;
    if (e->channel > 15 || e->a > 127 || e->b > 127)
        return false;
    switch (e->kind) {
    case GS_MIDI_NOTE_ON: return e->b > 0;          /* 0 would be read as a note off */
    case GS_MIDI_NOTE_OFF:
    case GS_MIDI_CONTROL:
    case GS_MIDI_PROGRAM:
    case GS_MIDI_BEND: return true;
    default: return false;
    }
}

int gs_midi_write(const struct gs_midi *m, u8 *out, u64 room, u64 *size)
{
    *size = 0;
    if (m->ticks_per_quarter < 1 || m->ticks_per_quarter > 0x7fff ||
        m->loop_start >= m->loop_end || m->loop_end > m->end || (m->count && !m->events))
        return GS_ERR_BAD_CALL;
    if (m->end > 0x0fffffff || m->count > GS_MIDI_MAX_EVENTS)
        return GS_ERR_TOO_BIG;
    for (u32 i = 0; i < m->count; i++) {
        const struct gs_midi_event *e = &m->events[i];
        if (!writable(e) || e->tick > m->end || (i && e->tick < m->events[i - 1].tick))
            return GS_ERR_BAD_CALL;
    }

    struct writer w = { out, out ? room : 0, 0 };
    put32(&w, 0x4d546864);                          /* "MThd" */
    put32(&w, 6);
    put(&w, 0); put(&w, 0);                         /* format 0 */
    put(&w, 0); put(&w, 1);                         /* one track */
    put(&w, (u8)(m->ticks_per_quarter >> 8));
    put(&w, (u8)m->ticks_per_quarter);
    put32(&w, 0x4d54726b);                          /* "MTrk" */
    u64 length_at = w.at;
    put32(&w, 0);                                   /* its length, filled in below */
    u64 body = w.at;

    /* A marker goes before the events at its own tick, so a loop's first
     * notes are inside it. */
    bool start = m->loop_start > 0, end = m->loop_end < m->end;
    u32 now = 0;
    for (u32 i = 0; i <= m->count; i++) {
        u32 tick = i < m->count ? m->events[i].tick : m->end;
        if (start && m->loop_start <= tick) {
            put_marker(&w, m->loop_start - now, "loopStart");
            now = m->loop_start;
            start = false;
        }
        if (end && m->loop_end <= tick) {
            put_marker(&w, m->loop_end - now, "loopEnd");
            now = m->loop_end;
            end = false;
        }
        if (i == m->count)
            break;
        const struct gs_midi_event *e = &m->events[i];
        put_number(&w, tick - now);
        now = tick;
        switch (e->kind) {
        case GS_MIDI_TEMPO:
            put(&w, 0xff); put(&w, 0x51); put(&w, 3);
            put(&w, (u8)(e->tempo >> 16)); put(&w, (u8)(e->tempo >> 8)); put(&w, (u8)e->tempo);
            break;
        case GS_MIDI_PROGRAM:
            put(&w, 0xc0 | e->channel);
            put(&w, e->a);
            break;
        default: {
            static const u8 status[] = { [GS_MIDI_NOTE_OFF] = 0x80, [GS_MIDI_NOTE_ON] = 0x90,
                                         [GS_MIDI_CONTROL] = 0xb0, [GS_MIDI_BEND] = 0xe0 };
            put(&w, status[e->kind] | e->channel);
            put(&w, e->a);
            put(&w, e->b);
        }
        }
    }
    put_number(&w, m->end - now);                   /* the end of the track */
    put(&w, 0xff); put(&w, 0x2f); put(&w, 0);

    u64 track = w.at - body;
    if (w.at > GS_MIDI_MAX_FILE)
        return GS_ERR_TOO_BIG;
    *size = w.at;
    if (out && w.at > room)
        return GS_ERR_TOO_BIG;
    if (out) {
        w.at = length_at;
        put32(&w, (u32)track);
    }
    return GS_OK;
}
