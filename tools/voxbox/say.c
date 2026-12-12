/* say: VoxBox on this computer, into a WAV file, to hear it before it's
 * in GS/OS. Phonemes, or words (with voxtext.h).
 *
 *   (no stderr: GS/OS's own headers come first, as in tools/promo/song.c)
 *   cc -O2 -iquote userland/include -iquote common/include -include stdio.h -include stdlib.h \
 *      -include string.h -include math.h tools/voxbox/say.c -lm -o build/say
 *   build/say out.wav VOICE ROBOT "HH AX L OW1"         (phonemes)
 *   build/say out.wav VOICE ROBOT -w "Hello there."     (words) */
#include "gs.h"
#include "voxbox.h"
#ifdef VOX_WORDS
#include "voxtext.h"
#endif

int main(int argc, char **argv)
{
    if (argc < 5) { printf("say out.wav voice robot phonemes | -w words\n"); return 2; }
    static struct vox_line line;
    struct vox_voice v = { (float)strtod(argv[2], NULL), (float)strtod(argv[3], NULL), getenv("VOX_SPEED") ? (float)strtod(getenv("VOX_SPEED"), NULL) : 1, 0, getenv("VOX_LIVELY") ? (float)strtod(getenv("VOX_LIVELY"), NULL) : 1 };
    const char *text = argv[4];
#ifdef VOX_WORDS
    static char list[1 << 20];
    FILE *lf = getenv("VOX_NO_LIST") ? NULL : fopen("build/voxbox/Words", "rb");     /* tools/voxbox/words.py makes it */
    if (lf) {
        vox_use_words(list, fread(list, 1, sizeof list, lf));
        fclose(lf);
    }
#endif
    if (!strcmp(text, "-w")) {
#ifdef VOX_WORDS
        static char ph[8192];
        vox_words(argv[5], ph, sizeof ph, &line.question);
        printf("%s\n", ph);
        text = ph;
#else
        return 2;
#endif
    }
#ifdef VOX_WORDS
    if (!strcmp(text, "-s")) {           /* sung: words, then notes as "pitch:beats ..." at 118 a minute */
        static struct vox_note notes[256];
        int n = 0;
        float beat = 60000.0f / 118, at = 0;
        for (char *p = argv[6]; *p && n < 256; ) {
            float pitch = strtof(p, &p), beats = 1;
            if (*p == ':') beats = strtof(p + 1, &p);
            if (pitch > 0) notes[n++] = (struct vox_note){ at, beats * beat * 0.95f, pitch };
            at += beats * beat;
            while (*p == ' ') p++;
        }
        if (!vox_sing(&line, argv[5], notes, n, &v)) return 1;
        for (int i = 0; i < line.count; i++)
            printf("%s%s/%d/%.0f ", vox_phonemes[line.s[i].phoneme].code, line.s[i].stress ? "1" : "", line.s[i].ms, line.s[i].pitch);
        printf("\n");
    } else
#endif
    {
        if (!vox_read_phonemes(&line, text)) { printf("bad phonemes\n"); return 1; }
        vox_plan(&line, &v);
    }
    static struct vox_say s;
    vox_start(&s, &line, &v);
    if (getenv("VOX_SHOW"))             /* what sounds when, for finding artefacts */
        for (int i = 0; i < s.sources; i++)
            printf("src %.0f buzz %.2f breath %.2f hiss %.2f at %.0f\n", s.src[i].ms, s.src[i].buzz, s.src[i].breath,
                   s.src[i].hiss, s.src[i].hiss_f);
    int rate = 48000;
    static float buf[48000 * 60];
    int total = 0;
    while (total < 48000 * 59 && vox_render(&s, buf + total, 480, (float)rate))
        total += 480;
    float peak = 1e-6f;
    for (int i = 0; i < total; i++) if (fabsf(buf[i]) > peak) peak = fabsf(buf[i]);
    printf("%.2f s, peak %.2f\n", total / 48000.0, peak);
    FILE *o = fopen(argv[1], "wb");
    u32 bytes = (u32)total * 2, x;
    fwrite("RIFF", 1, 4, o); x = 36 + bytes; fwrite(&x, 4, 1, o); fwrite("WAVEfmt ", 1, 8, o);
    x = 16; fwrite(&x, 4, 1, o); u16 w = 1; fwrite(&w, 2, 1, o); fwrite(&w, 2, 1, o);
    x = (u32)rate; fwrite(&x, 4, 1, o); x = (u32)rate * 2; fwrite(&x, 4, 1, o);
    w = 2; fwrite(&w, 2, 1, o); w = 16; fwrite(&w, 2, 1, o);
    fwrite("data", 1, 4, o); fwrite(&bytes, 4, 1, o);
    for (int i = 0; i < total; i++) { short z = (short)(buf[i] / peak * 26000); fwrite(&z, 2, 1, o); }
    fclose(o);
    return 0;
}
