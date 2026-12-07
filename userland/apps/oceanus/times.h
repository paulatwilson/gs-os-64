/* TEMPORARY (GPU step 4, bit 2): how long each part of Oceanus' frame
 * takes. Only with -DOCEANUS_TIMES, in its own BUILD; otherwise empty.
 * Every 100 frames it writes the averages, in microseconds, to the
 * system log as a line starting "OCT", which a temporary kernel print
 * puts on the serial line. Reads the ARM counter straight, which a
 * temporary kernel change lets programs do. Take out when step 4 is done. */
#ifndef OCEANUS_TIMES_H
#define OCEANUS_TIMES_H

#ifdef OCEANUS_TIMES
enum { OT_GROUND, OT_BUILD, OT_LIVE, OT_NIGHT, OT_PANELS, OT_AHEAD, OT_PARTS };
static const char *const ot_name[OT_PARTS] = {"ground", "build", "live", "night", "panels", "ahead"};
static u64 ot_cur[OT_PARTS], ot_sum[OT_PARTS], ot_max[OT_PARTS], ot_frame_sum, ot_frame_max, ot_frames;
static u64 ot_mark_at, ot_since;
/* Scrolled frames (the ground layer drew parts), on their own. */
static bool ot_scrolled;
static u64 ot_scr_n, ot_scr_paint, ot_scr_paint_max, ot_scr_ground, ot_scr_ground_max;

static inline u64 ot_now(void)
{
    u64 c, f;
    __asm__ volatile("isb; mrs %0, cntvct_el0" : "=r"(c));
    __asm__ volatile("mrs %0, cntfrq_el0" : "=r"(f));
    return f ? c / f * 1000000 + c % f * 1000000 / f : 0;
}
/* Start timing; then OT_ADD(part) adds the time since the last mark. */
#define OT_MARK() (ot_mark_at = ot_now())
#define OT_ADD(part) do { u64 _n = ot_now(); ot_cur[part] += _n - ot_mark_at; ot_mark_at = _n; } while (0)
#define OT_SCROLLED() (ot_scrolled = true)

static void ot_frame_done(u64 started)
{
    u64 now = ot_now(), took = now - started;
    ot_frame_sum += took;
    if (took > ot_frame_max)
        ot_frame_max = took;
    for (int i = 0; i < OT_PARTS; i++) {
        ot_sum[i] += ot_cur[i];
        if (ot_cur[i] > ot_max[i])
            ot_max[i] = ot_cur[i];
    }
    if (ot_scrolled) {
        ot_scr_n++;
        ot_scr_paint += took;
        ot_scr_ground += ot_cur[OT_GROUND];
        if (took > ot_scr_paint_max)
            ot_scr_paint_max = took;
        if (ot_cur[OT_GROUND] > ot_scr_ground_max)
            ot_scr_ground_max = ot_cur[OT_GROUND];
    }
    ot_scrolled = false;
    for (int i = 0; i < OT_PARTS; i++)
        ot_cur[i] = 0;
    if (!ot_since)
        ot_since = started;
    if (++ot_frames < 100)
        return;
    char s[400];
    int n = snprintf(s, sizeof s, "OCT fps10 %u paint %u", (unsigned)(ot_frames * 10000000 / (now - ot_since)),
                     (unsigned)(ot_frame_sum / ot_frames));
    for (int i = 0; i < OT_PARTS; i++)
        n += snprintf(s + n, sizeof s - (usize)n, " %s %u", ot_name[i], (unsigned)(ot_sum[i] / ot_frames));
    n += snprintf(s + n, sizeof s - (usize)n, " | max paint %u ground %u ahead %u", (unsigned)ot_frame_max,
                  (unsigned)ot_max[OT_GROUND], (unsigned)ot_max[OT_AHEAD]);
    if (ot_scr_n)
        snprintf(s + n, sizeof s - (usize)n, " | scrolled %u paint %u max %u ground %u max %u", (unsigned)ot_scr_n,
                 (unsigned)(ot_scr_paint / ot_scr_n), (unsigned)ot_scr_paint_max,
                 (unsigned)(ot_scr_ground / ot_scr_n), (unsigned)ot_scr_ground_max);
    gs_log("%s", s);
    for (int i = 0; i < OT_PARTS; i++)
        ot_sum[i] = ot_max[i] = 0;
    ot_frame_sum = ot_frame_max = ot_frames = 0;
    ot_scr_n = ot_scr_paint = ot_scr_paint_max = ot_scr_ground = ot_scr_ground_max = 0;
    ot_since = now;
}
#else
#define OT_MARK() ((void)0)
#define OT_ADD(part) ((void)0)
#define OT_SCROLLED() ((void)0)
#endif

#endif
