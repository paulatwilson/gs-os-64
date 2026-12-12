/* saidtest: try the Said parser (userland/apps/common/said.h) on Linux or
 * a Mac, with a game's own Words, Endings and Grammar files.
 *
 *     saidtest FOLDER TESTS
 *
 * FOLDER has Words.txt, Endings.txt and Grammar.txt. TESTS is lines:
 *     noun pond, millpond                  nouns a room would add (its first word names the group)
 *     > put the logs in the grate          a line typed: its tree is printed
 *     = put/logs/grate<in                  this spec must match it
 *     ! give/logs                          this one mustn't
 *     ? word                               it must fail: word, sense or it (what it wasn't sure of)
 * Prints each tree and every failure; exits 1 if any test failed.
 * Built with GS/OS's own headers, as svgpng is (tools/foxcroft/try-said.sh). */
#include "gs.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../../userland/apps/common/said.h"
void strlcpy(char *dst, const char *src, usize size)
{
    if (!size)
        return;
    usize n = strlen(src);
    if (n >= size)
        n = size - 1;
    memcpy(dst, src, n);
    dst[n] = 0;
}
void strlcat(char *dst, const char *src, usize size)
{
    usize n = strlen(dst);
    if (n < size)
        strlcpy(dst + n, src, size - n);
}
static char *slurp(const char *folder, const char *name)
{
    char path[600];
    snprintf(path, sizeof path, "%s/%s", folder, name);
    FILE *f = fopen(path, "rb");
    if (!f) {
        printf("%s: isn't there\n", path);
        exit(2);
    }
    static char buf[1 << 20];
    usize n = fread(buf, 1, sizeof buf - 1, f);
    fclose(f);
    buf[n] = 0;
    char *t = malloc(n + 1);
    memcpy(t, buf, n + 1);
    return t;
}
static struct said_vocab v;
static void show(const struct said_tree *t, int node, int depth)
{
    if (node < 0)
        return;
    printf("%s%s", depth ? "<" : "", said_group_name(&v, t->node[node].group));
    for (int m = t->node[node].mod; m >= 0; m = t->node[m].next)
        show(t, m, depth + 1);
}
int main(int argc, char **argv)
{
    if (argc < 3) {
        printf("saidtest FOLDER TESTS\n");
        return 2;
    }
    char why[160];
    if (!said_load(&v, slurp(argv[1], "Words.txt"), slurp(argv[1], "Endings.txt"), slurp(argv[1], "Grammar.txt"), why, sizeof why)) {
        printf("%s\n", why);
        return 1;
    }
    printf("%d words, %d names, %d grammar rules\n", v.entries, v.names, v.alts);
    FILE *f = fopen(argv[2], "r");
    if (!f) {
        printf("%s: isn't there\n", argv[2]);
        return 2;
    }
    char line[400], typed[400] = "";
    struct said_tree t;
    int result = SAID_EMPTY, tests = 0, failed = 0, number = 0;
    while (fgets(line, sizeof line, f)) {
        number++;
        line[strcspn(line, "\r\n")] = 0;
        char *s = line + 1;
        while (*s == ' ')
            s++;
        if (!strncmp(line, "noun ", 5)) {
            char first[64];
            int n = (int)strcspn(line + 5, ",");
            snprintf(first, sizeof first, "%.*s", n, line + 5);
            for (char *w = line + 5; *w;) {
                int k = (int)strcspn(w, ",");
                char word[64];
                snprintf(word, sizeof word, "%.*s", k, w);
                said_noun(&v, word, first);
                w += k + (w[k] == ',');
                while (*w == ' ')
                    w++;
            }
        } else if (line[0] == '>') {
            strlcpy(typed, s, sizeof typed);
            result = said_parse(&v, typed, &t);
            printf("> %-44s ", typed);
            if (result == SAID_OK) {
                show(&t, t.verb, 0);
                if (t.direct >= 0 || t.indirect >= 0)
                    printf(" / "), show(&t, t.direct, 0);
                if (t.indirect >= 0)
                    printf(" / "), show(&t, t.indirect, 0);
                printf("\n");
            } else
                printf("[%s%s%s]\n", result == SAID_NO_WORD ? "no word: " : result == SAID_NO_REFERENT ? "no referent: " : "",
                       result == SAID_NO_SENSE ? "no sense" : result == SAID_EMPTY ? "empty" : t.bad, "");
        } else if (line[0] == '=' || line[0] == '!') {
            tests++;
            bool want = line[0] == '=', got = result == SAID_OK && said(&v, &t, s);
            if (got != want) {
                failed++;
                printf("  FAILED (line %d): \"%s\" should %smatch %s\n", number, typed, want ? "" : "not ", s);
            }
        } else if (line[0] == '?') {
            tests++;
            int want = !strcmp(s, "word") ? SAID_NO_WORD : !strcmp(s, "sense") ? SAID_NO_SENSE : SAID_NO_REFERENT;
            if (result != want) {
                failed++;
                printf("  FAILED (line %d): \"%s\" should fail with %s\n", number, typed, s);
            }
        }
    }
    printf("%d tests, %d failed\n", tests, failed);
    return failed ? 1 : 0;
}
