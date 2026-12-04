/* Defrag: an app (in Apps/Defrag) that makes every fragmented file whole
 * and gives back wasted folder space, now. Like Linux's e4defrag; Tidy
 * does the same quietly in the background. */

#include "gs.h"
#include "housekeep.h"

int main(int argc, char **argv)
{
    char path[512];
    if (argc > 1) {
        strlcpy(path, argv[1], sizeof(path));
    } else {
        struct gs_volume_info v;
        gs_volume(&v);
        path[0] = '/';
        strlcpy(path + 1, v.name, sizeof(path) - 1);
    }

    struct hk_options opt = { 1, 0, 0, true };
    struct hk_report r;
    housekeep(path, &opt, &r);
    printf("  Checked %lu files: %lu made whole", r.files_checked, r.files_fixed);
    if (r.files_left)
        printf(", %lu left (no gap big enough yet)", r.files_left);
    printf(".\n  %lu folder%s compacted, %lu KB given back.\n", r.folders_compacted,
           r.folders_compacted == 1 ? "" : "s", r.bytes_given_back / 1024);
    return 0;
}
