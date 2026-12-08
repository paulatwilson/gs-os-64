/* preview: play a MIDI file through Music Shop's own synthesiser
 * (gmsynth.h on the Ensoniq chip, ensoniq.h), on this machine, into a WAV.
 * So a song can be heard as GS/OS will play it, before it's on the disk.
 *
 *   cc -O2 -I SHIM -I userland/include tools/foxcroft/preview.c userland/lib/midi.c -lm
 *   ./a.out Theme.mid theme.wav [seconds] */
#include "gs.h"
#include "ensoniq.h"
#include "midi.h"
#include "gmsynth.h"

int main(int argc, char **argv)
{
    if (argc < 3) return 2;
    FILE *f = fopen(argv[1], "rb");
    static u8 file[1 << 20];
    size_t n = fread(file, 1, sizeof file, f);
    fclose(f);
    static struct gs_midi_event ev[GS_MIDI_MAX_EVENTS];
    struct gs_midi m = { .events = ev, .room = GS_MIDI_MAX_EVENTS };
    if (gs_midi_parse(file, n, &m) != GS_OK) { fprintf(stderr, "bad midi\n"); return 1; }
    static struct gm_song s;
    gm_start(&s, &m, argc > 3);
    double secs = argc > 3 ? atof(argv[3]) : 600;
    int rate = 48000, total = 0, cap = (int)(secs * rate);
    int *mix = calloc((size_t)cap + rate, sizeof(int));
    while (total < cap) {
        int chunk = 960;
        if (!gm_render(&s, mix + total, chunk, rate)) break;
        total += chunk;
    }
    int peak = 1;
    for (int i = 0; i < total; i++) if (abs(mix[i]) > peak) peak = abs(mix[i]);
    FILE *o = fopen(argv[2], "wb");
    u32 bytes = (u32)total * 2;
    fwrite("RIFF", 1, 4, o); u32 v = 36 + bytes; fwrite(&v, 4, 1, o); fwrite("WAVEfmt ", 1, 8, o);
    v = 16; fwrite(&v, 4, 1, o); u16 w = 1; fwrite(&w, 2, 1, o); fwrite(&w, 2, 1, o);
    v = rate; fwrite(&v, 4, 1, o); v = rate * 2; fwrite(&v, 4, 1, o); w = 2; fwrite(&w, 2, 1, o); w = 16; fwrite(&w, 2, 1, o);
    fwrite("data", 1, 4, o); fwrite(&bytes, 4, 1, o);
    for (int i = 0; i < total; i++) { i16 x = (i16)((long)mix[i] * 26000 / peak); fwrite(&x, 2, 1, o); }
    fclose(o);
    fprintf(stderr, "%s: %.1f s, peak %d\n", argv[2], total / 48000.0, peak);
    return 0;
}
