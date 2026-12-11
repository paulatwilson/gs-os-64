/* Brain worker for Tinker. It speaks one reply and exits; the caller must
 * discard output if the exit code is non-zero. The model stays outside git.
 *   brain MODEL TOKENIZER MOOD SITUATION          [Mood: ..] [Situation: ..] -> "
 *   brain MODEL TOKENIZER MOOD SITUATION USER     [Mood: ..] [Situation: ..] [User: ..] -> "
 * The second is the conversation format (docs/brain-training.md): the
 * player's own words, up to 200 bytes.
 *   description = Generate a short brain reply
 */
#include <stdint.h>
#include <math.h>
/* libgs exposes the double-precision forms of these functions. */
#define expf(x) ((float)exp((double)(x)))
#define powf(x, y) ((float)pow((double)(x), (double)(y)))
#include "../../tools/brain/brain_runtime.c"
#include "gs.h"

#define BRAIN_REPLY_MAX 2048

/* Reject invalid UTF-8, NUL and control characters before handing text to
 * Tinker. Byte fallback tokens may contain only part of a character, so check
 * the whole reply after assembling it. */
static int good_text(const unsigned char *s, size_t n)
{
    for (size_t i = 0; i < n;) {
        unsigned c = s[i++];
        if (c < 0x20 || c == 0x7f) return 0;
        if (c < 0x80) continue;
        unsigned need, min, value;
        if (c >= 0xc2 && c <= 0xdf) { need = 1; min = 0x80; value = c & 0x1f; }
        else if (c >= 0xe0 && c <= 0xef) { need = 2; min = 0x800; value = c & 0x0f; }
        else if (c >= 0xf0 && c <= 0xf4) { need = 3; min = 0x10000; value = c & 0x07; }
        else return 0;
        if (i + need > n) return 0;
        while (need--) { unsigned b = s[i++]; if ((b & 0xc0) != 0x80) return 0; value = (value << 6) | (b & 0x3f); }
        if (value < min || value > 0x10ffff || (value >= 0xd800 && value <= 0xdfff) ||
            (value >= 0x80 && value <= 0x9f)) return 0;
    }
    return 1;
}

/* A label or the player's words, inside the prompt's brackets: no
 * brackets or quotes of its own, so it can't end its part early. */
static int safe_part(const char *s, size_t most)
{
    size_t n = strlen(s);
    if (!n || n > most || !good_text((const unsigned char *)s, n)) return 0;
    for (size_t i = 0; i < n; i++) if (s[i] == '[' || s[i] == ']' || s[i] == '"') return 0;
    return 1;
}

static int safe_label(const char *s)
{
    return safe_part(s, 120);
}

int main(int argc, char **argv)
{
    if ((argc != 5 && argc != 6) || !safe_label(argv[3]) || !safe_label(argv[4])) return 2;
    if (argc == 6 && !safe_part(argv[5], 200)) return 2;
    char prompt[600];
    int length = argc == 6
        ? snprintf(prompt, sizeof(prompt), "[Mood: %s] [Situation: %s] [User: %s] -> \"", argv[3], argv[4], argv[5])
        : snprintf(prompt, sizeof(prompt), "[Mood: %s] [Situation: %s] -> \"", argv[3], argv[4]);
    if (length < 0 || (size_t)length >= sizeof(prompt)) return 2;
    unsigned long long seed = 0;
    if (gs_random(&seed, sizeof(seed)) || !seed) seed = 64;
    Brain *brain = brain_open(argv[1], argv[2], 0.8f, 0.9f, seed);
    if (!brain) return 1;
    if (brain_begin(brain, prompt)) { brain_close(brain); return 2; }
    char reply[BRAIN_REPLY_MAX + 1];
    size_t used = 0;
    int quoted = 0;
    for (;;) {
        const char *piece;
        enum BrainStep state = brain_step(brain, &piece);
        if (state == BRAIN_ERROR) { brain_close(brain); return 1; }
        if (state == BRAIN_DONE) break;
        if (state != BRAIN_PIECE) continue;
        while (*piece) {
            if (*piece == '"') { quoted = 1; break; }
            if (*piece == '[' || *piece == ']') { brain_close(brain); return 1; }
            if (used == BRAIN_REPLY_MAX) { brain_close(brain); return 1; }
            reply[used++] = *piece++;
        }
        if (quoted) break;
    }
    brain_close(brain);
    if (!quoted || !used || !good_text((const unsigned char *)reply, used)) return 1;
    reply[used] = 0;
    fputs(reply, stdout);
    return 0;
}
