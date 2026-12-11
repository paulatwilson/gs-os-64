/* Small host-side test of the incremental prototype. */
#include "brain_runtime.h"
#include <stdio.h>

int main(int argc, char **argv) {
    if (argc != 3) {
        fprintf(stderr, "Usage: brain-smoke MODEL TOKENIZER\n");
        return 2;
    }
    Brain *brain = brain_open(argv[1], argv[2], 0, 0.9f, 64);
    if (!brain) { fprintf(stderr, "Could not create brain\n"); return 1; }
    const char *prompts[] = {
        "[Mood: Happy] [Situation: Greeting the user] -> \"",
        "[Mood: Sad] [Situation: User is leaving] -> \""
    };
    for (int i = 0; i < 2; i++) {
        if (brain_begin(brain, prompts[i])) { brain_close(brain); return 1; }
        printf("%s", prompts[i]);
        for (;;) {
            const char *piece;
            enum BrainStep state = brain_step(brain, &piece);
            if (state == BRAIN_ERROR) { brain_close(brain); return 1; }
            if (state == BRAIN_DONE) break;
            if (state == BRAIN_PIECE) fputs(piece, stdout);
        }
        puts("");
    }
    brain_close(brain);
    return 0;
}
