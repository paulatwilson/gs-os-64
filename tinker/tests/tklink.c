/* tklink: Tinker's linker from the command line, on the Mac or Linux.
 *
 *   tklink [-all] [-map] -o PROGRAM FILE...
 *
 * Each FILE is an object file (.o) or a library (.a). -all keeps every
 * section (as ld.lld does), instead of only what's reachable from
 * _start; -map prints where every name ended up. Used by the tests in
 * tinker/tests; the tinker command will do the same inside GS/OS. */

#include "../link.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static u8 *slurp(const char *path, usize *len)
{
    FILE *f = fopen(path, "rb");
    if (!f)
        return NULL;
    fseek(f, 0, SEEK_END);
    long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    u8 *b = malloc(n > 0 ? (usize)n : 1);
    if (b && fread(b, 1, (usize)n, f) != (usize)n) {
        free(b);
        b = NULL;
    }
    fclose(f);
    *len = (usize)n;
    return b;
}

static void show(void *ctx, const char *name, u64 addr)
{
    (void)ctx;
    printf("%016llx %s\n", (unsigned long long)addr, name);
}

static struct linker *lk;
static u8 *keep[512];
static int nkeep;

static int finish(int code)
{
    lk_free(lk);
    for (int i = 0; i < nkeep; i++)
        free(keep[i]);
    return code;
}

int main(int argc, char **argv)
{
    const char *out = NULL;
    bool all = false, map = false;
    lk = lk_new();
    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "-o") == 0 && i + 1 < argc) {
            out = argv[++i];
            continue;
        }
        if (strcmp(argv[i], "-all") == 0) {
            all = true;
            continue;
        }
        if (strcmp(argv[i], "-map") == 0) {
            map = true;
            continue;
        }
        usize len;
        u8 *b = slurp(argv[i], &len);
        if (!b || nkeep == 512) {
            free(b);
            fprintf(stderr, "tklink: can't read %s\n", argv[i]);
            return finish(1);
        }
        keep[nkeep++] = b;
        bool ok = len >= 8 && memcmp(b, "!<arch>\n", 8) == 0 ? lk_add_archive(lk, argv[i], b, len)
                                                            : lk_add_object(lk, argv[i], b, len);
        if (!ok) {
            fprintf(stderr, "tklink: %s\n", lk_error(lk));
            return finish(1);
        }
    }
    if (!out) {
        fprintf(stderr, "usage: tklink [-all] [-map] -o PROGRAM FILE...\n");
        return finish(2);
    }
    if (all)
        lk_keep_all(lk);
    usize len;
    u8 *file = lk_link(lk, "_start", &len);
    if (!file) {
        fprintf(stderr, "tklink: %s\n", lk_error(lk));
        return finish(1);
    }
    FILE *f = fopen(out, "wb");
    if (!f || fwrite(file, 1, len, f) != len || fclose(f)) {
        free(file);
        fprintf(stderr, "tklink: can't write %s\n", out);
        return finish(1);
    }
    if (map)
        lk_each_symbol(lk, show, NULL);
    usize code, data, zero;
    lk_sizes(lk, &code, &data, &zero);
    fprintf(stderr, "%s: code %lu, data %lu, zeroed %lu bytes\n", out,
            (unsigned long)code, (unsigned long)data, (unsigned long)zero);
    free(file);
    return finish(0);
}
