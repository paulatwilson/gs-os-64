/* TEMPORARY (GPU step 4, bit 4): how long each part of Rex Rocket's frame
 * takes. Only with -DREX_TIMES (and -DOCEANUS_TIMES, for the kernel's
 * temporary bits), in its own BUILD; otherwise empty. Every 100 frames it
 * writes the averages, in microseconds, to the system log as a line
 * starting "OCT rr", which the kernel's temporary print puts on the
 * serial line. Take out when step 4 is done. */
#ifndef REX_TIMES_H
#define REX_TIMES_H

#ifdef REX_TIMES
enum { RT_BACK, RT_TILES, RT_THINGS, RT_EFFECTS, RT_HUD, RT_EDGES, RT_STEPS, RT_PARTS };
static const char *const rt_name[RT_PARTS] = {"back", "tiles", "things", "effects", "hud", "edges", "steps"};
static u64 rt_cur[RT_PARTS], rt_sum[RT_PARTS], rt_frame_sum, rt_frame_max, rt_frames, rt_steps;
static u64 rt_mark_at, rt_since;

static inline u64 rt_now(void)
{
    u64 c, f;
    __asm__ volatile("isb; mrs %0, cntvct_el0" : "=r"(c));
    __asm__ volatile("mrs %0, cntfrq_el0" : "=r"(f));
    return f ? c / f * 1000000 + c % f * 1000000 / f : 0;
}
/* Start timing; then RT_ADD(part) adds the time since the last mark. */
#define RT_MARK() (rt_mark_at = rt_now())
#define RT_ADD(part) do { u64 _n = rt_now(); rt_cur[part] += _n - rt_mark_at; rt_mark_at = _n; } while (0)
#define RT_STEP() (rt_steps++)
/* Which part is being drawn (1 backdrop, 2 tiles, 3 the rest); the GPU
 * draws only parts up to g.stage, which '9' changes. */
#define RT_PART(n) (g.part = (n))

static void rt_frame_done(u64 started)
{
    u64 now = rt_now(), took = now - started;
    rt_frame_sum += took;
    if (took > rt_frame_max)
        rt_frame_max = took;
    for (int i = 0; i < RT_PARTS; i++) {
        rt_sum[i] += rt_cur[i];
        rt_cur[i] = 0;
    }
    if (!rt_since)
        rt_since = started;
    if (++rt_frames < 100)
        return;
    char s[400];
    if (!rt_steps)                       /* paused: quiet, so the serial line can be typed on */
        goto again;
    int n = snprintf(s, sizeof s, "OCT rr fps10 %u steps10 %u paint %u", (unsigned)(rt_frames * 10000000 / (now - rt_since)),
                     (unsigned)(rt_steps * 10000000 / (now - rt_since)), (unsigned)(rt_frame_sum / rt_frames));
    for (int i = 0; i < RT_PARTS; i++)
        n += snprintf(s + n, sizeof s - (usize)n, " %s %u", rt_name[i], (unsigned)(rt_sum[i] / rt_frames));
    snprintf(s + n, sizeof s - (usize)n, " | max paint %u", (unsigned)rt_frame_max);
    gs_log("%s", s);
again:
    for (int i = 0; i < RT_PARTS; i++)
        rt_sum[i] = 0;
    rt_frame_sum = rt_frame_max = rt_frames = rt_steps = 0;
    rt_since = now;
}
#else
#define RT_MARK() ((void)0)
#define RT_ADD(part) ((void)0)
#define RT_STEP() ((void)0)
#define RT_PART(n) ((void)0)
#endif

#endif
