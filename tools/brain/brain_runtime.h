/* Experimental C inference interface. The Tinker library uses it in a
 * separate GS/OS worker, not in the game's drawing thread. */
#ifndef GS_BRAIN_RUNTIME_H
#define GS_BRAIN_RUNTIME_H

typedef struct Brain Brain;

enum BrainStep { BRAIN_ERROR = -1, BRAIN_PENDING = 0, BRAIN_PIECE = 1, BRAIN_DONE = 2 };

/* Checks basic file structure. Use model and tokenizer from the same run:
 * their legacy format cannot prove that they match. The upstream loader can
 * still terminate its process on allocation or later file errors. */
Brain *brain_open(const char *model_path, const char *tokenizer_path,
                  float temperature, float top_p, unsigned long long seed);
/* Begin a fresh response. The prompt must fit the model's context window. */
int brain_begin(Brain *brain, const char *prompt);
/* Advance one token. BRAIN_PIECE sets *piece to borrowed UTF-8 bytes valid
 * until the next step. A byte-fallback piece can be a partial UTF-8 sequence. */
enum BrainStep brain_step(Brain *brain, const char **piece);
void brain_close(Brain *brain);
#endif
