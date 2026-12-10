/* read: VoxBox's reading on this computer: each line of words in, its
 * phonemes out. For checking voxtext.h's list and rules.
 *
 *   cc -O2 -iquote userland/include -iquote common/include -include stdio.h -include stdlib.h \
 *      -include string.h -include math.h tools/voxbox/read.c -lm -o build/read
 *   echo "hello world" | build/read */
#include "gs.h"
#include "voxbox.h"
#include "voxtext.h"

int main(void)
{
    static char line[4096], ph[8192], list[1 << 20];
    FILE *f = getenv("VOX_NO_LIST") ? NULL : fopen("build/voxbox/Words", "rb");     /* tools/voxbox/words.py makes it */
    if (f) {
        vox_use_words(list, fread(list, 1, sizeof list, f));
        fclose(f);
    }
    while (fgets(line, sizeof line, stdin)) {
        bool q;
        line[strcspn(line, "\n")] = 0;
        vox_words(line, ph, sizeof ph, &q);
        printf("%s\n", ph);
    }
    return 0;
}
