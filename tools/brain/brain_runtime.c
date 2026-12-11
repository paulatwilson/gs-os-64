/* Host-side experiment with the pinned llama2.c runner. */
#include "brain_runtime.h"
#define TESTING
#include "llama2c/run.c"

struct Brain {
    Transformer model;
    Tokenizer tokenizer;
    Sampler sampler;
    int *prompt_tokens;
    int prompt_count, pos, token, active;
};

/* The legacy format has no magic number or tokenizer hash. Reject malformed
 * headers, truncated weights and malformed tokenizer files before handing
 * them to the upstream loader. This cannot prove that a same-sized tokenizer
 * belongs to this model: callers must keep the pair from the same run. */
static int files_are_usable(const char *model_path, const char *tokenizer_path) {
    FILE *f = fopen(model_path, "rb");
    if (!f) return 0;
    Config c;
    if (fread(&c, sizeof(c), 1, f) != 1 || fseek(f, 0, SEEK_END)) { fclose(f); return 0; }
    long file_size = ftell(f);
    fclose(f);
    if (c.dim < 1 || c.dim > 4096 || c.hidden_dim < 1 || c.hidden_dim > 16384 ||
        c.n_layers < 1 || c.n_layers > 64 || c.n_heads < 1 || c.n_heads > 128 ||
        c.n_kv_heads < 1 || c.n_kv_heads > c.n_heads || c.n_heads % c.n_kv_heads ||
        c.dim % c.n_heads || (c.dim / c.n_heads) % 2 || c.seq_len < 1 || c.seq_len > 2048 ||
        c.vocab_size == 0 || c.vocab_size < -65536 || c.vocab_size > 65536) return 0;
    int shared = c.vocab_size > 0;
    unsigned long long v = c.vocab_size < 0 ? -(long long)c.vocab_size : c.vocab_size;
    if (v < 259) return 0;
    unsigned long long d = c.dim, h = c.hidden_dim, l = c.n_layers;
    unsigned long long kv = d * c.n_kv_heads / c.n_heads;
    unsigned long long floats = v*d + 2*l*d + 2*l*d*d + 2*l*d*kv + 3*l*d*h + d +
                                (unsigned long long)c.seq_len * (d/c.n_heads) + (shared ? 0 : v*d);
    if (file_size < 0 || (unsigned long long)file_size != sizeof(Config) + floats * sizeof(float)) return 0;
    f = fopen(tokenizer_path, "rb");
    if (!f) return 0;
    int max_length;
    if (fread(&max_length, sizeof(max_length), 1, f) != 1 || max_length < 1 || max_length > 4096) {
        fclose(f); return 0;
    }
    for (unsigned long long i = 0; i < v; i++) {
        float score;
        int length;
        if (fread(&score, sizeof(score), 1, f) != 1 || fread(&length, sizeof(length), 1, f) != 1 ||
            length < 1 || length > max_length) { fclose(f); return 0; }
        /* Read rather than seek: some implementations allow seeking past EOF. */
        char bytes[256];
        while (length > 0) {
            int n = length < (int)sizeof(bytes) ? length : (int)sizeof(bytes);
            if (fread(bytes, 1, n, f) != (size_t)n) { fclose(f); return 0; }
            length -= n;
        }
    }
    int end = fgetc(f);
    fclose(f);
    return end == EOF;
}

Brain *brain_open(const char *model_path, const char *tokenizer_path,
                  float temperature, float top_p, unsigned long long seed) {
    if (!model_path || !tokenizer_path || temperature != temperature || top_p != top_p ||
        temperature < 0 || top_p < 0 || top_p > 1 || !seed || !files_are_usable(model_path, tokenizer_path))
        return NULL;
    Brain *b = calloc(1, sizeof(*b));
    if (!b) return NULL;
    build_transformer(&b->model, (char *)model_path);
    build_tokenizer(&b->tokenizer, (char *)tokenizer_path, b->model.config.vocab_size);
    build_sampler(&b->sampler, b->model.config.vocab_size, temperature, top_p, seed);
    return b;
}

int brain_begin(Brain *b, const char *prompt) {
    if (!b || !prompt || strlen(prompt) > 65536) return -1;
    int *tokens = malloc((strlen(prompt) + 3) * sizeof(*tokens));
    if (!tokens) return -1;
    int count = 0;
    encode(&b->tokenizer, (char *)prompt, 1, 0, tokens, &count);
    if (count < 1 || count >= b->model.config.seq_len) { free(tokens); return -1; }
    free(b->prompt_tokens);
    b->prompt_tokens = tokens;
    b->prompt_count = count;
    b->token = tokens[0];
    b->pos = 0;
    b->active = 1;
    return 0;
}

enum BrainStep brain_step(Brain *b, const char **piece) {
    if (!b || !piece) return BRAIN_ERROR;
    *piece = NULL;
    if (!b->active) return BRAIN_DONE;
    if (b->pos >= b->model.config.seq_len) { b->active = 0; return BRAIN_DONE; }
    float *logits = forward(&b->model, b->token, b->pos);
    int consuming_prompt = b->pos < b->prompt_count - 1;
    int next = consuming_prompt ? b->prompt_tokens[b->pos + 1] : sample(&b->sampler, logits);
    b->pos++;
    if (next == 1 || next == 2) { b->active = 0; return BRAIN_DONE; }
    int previous = b->token;
    b->token = next;
    if (consuming_prompt) return BRAIN_PENDING;
    *piece = decode(&b->tokenizer, previous, next);
    return BRAIN_PIECE;
}

void brain_close(Brain *b) {
    if (!b) return;
    free(b->prompt_tokens);
    free_sampler(&b->sampler);
    free_tokenizer(&b->tokenizer);
    free_transformer(&b->model);
    free(b);
}
