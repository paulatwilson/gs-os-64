/* Standalone GS/OS runtime test, installed as System/init on a test disk. */
#include <stdint.h>
#include <math.h>
#define expf(x) ((float)exp((double)(x)))
#define powf(x, y) ((float)pow((double)(x), (double)(y)))
#include "brain_runtime.c"
#include "gs.h"

int main(void)
{
    const char *prompt = "[Mood: Happy] [Situation: Greeting the user] -> \"";
    print("BRAIN-TEST: start\n");
    Brain *b = brain_open("/BrainCheck/Model", "/BrainCheck/Tokenizer", 0, 0.9f, 64);
    if (!b || brain_begin(b, prompt)) { print("BRAIN-TEST: load failed\n"); return 1; }
    print("BRAIN-TEST: reply=");
    for (;;) {
        const char *piece;
        enum BrainStep state = brain_step(b, &piece);
        if (state == BRAIN_ERROR) { print("BRAIN-TEST: step failed\n"); return 1; }
        if (state == BRAIN_DONE) break;
        if (state == BRAIN_PIECE) printf("%s", piece);
    }
    print("\nBRAIN-TEST: done\n");
    brain_close(b);
    return 0;
}
