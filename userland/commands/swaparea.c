/* Reserve swap on the main drive. System Settings runs this through addo.
 *
 *   description = Show or reserve disk space for swap
 */

#include "gs.h"

int main(int argc, char **argv)
{
    u64 mib = 0;
    if (argc == 2) {
        const char *text = argv[1];
        while (*text >= '0' && *text <= '9' && mib <= (~0ULL - 9) / 10)
            mib = mib * 10 + (u64)(*text++ - '0');
        if (*text || !mib)
            argc = 0;
    }
    if (argc != 1 && argc != 2) {
        printf("Usage: swaparea [MiB]\n");
        return 1;
    }
    i64 result = gs_swap_area(mib);
    if (result < 0) {
        printf("Couldn't %s swap: %s.\n", mib ? "reserve" : "query", gs_error_text((int)result));
        return (int)-result;
    }
    if (mib && (u64)result != mib) {
        printf("Swap is already set to %ld MiB.\n", result);
        return -GS_ERR_EXISTS;
    }
    if (!result)
        printf("Swap is disabled.\n");
    else if (mib)
        printf("%ld MiB reserved for swap. Restart to enable it.\n", result);
    else
        printf("%ld MiB reserved for swap.\n", result);
    return 0;
}
