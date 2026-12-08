/* QEMU's fw_cfg: small named values given on QEMU's command line,
 *     -fw_cfg name=opt/gsos/dots-per-point,string=2
 * read one byte at a time (the plain way, no DMA). Used once at start-up,
 * so speed doesn't matter. Numbers in it are big-endian. */

#include "hal.h"
#include "board.h"
#include "kernel.h"

#define FW_DATA      (*(volatile u8 *)(FW_CFG_BASE + 0))
#define FW_SELECT    (*(volatile u16 *)(FW_CFG_BASE + 8))
#define FW_FILE_DIR  0x0019
#define PREFIX       "opt/gsos/"

static void select(u16 key)
{
    FW_SELECT = (u16)(key << 8 | key >> 8);    /* big-endian */
}

static u32 read_be(int bytes)
{
    u32 v = 0;
    for (int i = 0; i < bytes; i++)
        v = v << 8 | FW_DATA;
    return v;
}

bool hal_config_text(const char *name, char *out, u32 size)
{
    if (!size)
        return false;
    out[0] = '\0';
    char want[56];
    usize pre = strlen(PREFIX), len = strlen(name);
    if (pre + len >= sizeof(want))
        return false;
    memcpy(want, PREFIX, pre);
    memcpy(want + pre, name, len + 1);

    select(FW_FILE_DIR);
    u32 count = read_be(4);
    if (count > 1024)                  /* nothing sensible there: no fw_cfg */
        return false;
    for (u32 i = 0; i < count; i++) {
        u32 bytes = read_be(4);
        u16 key = (u16)read_be(2);
        read_be(2);                    /* reserved */
        char file[56];
        for (int c = 0; c < 56; c++)
            file[c] = (char)FW_DATA;
        file[55] = '\0';
        if (memcmp(file, want, pre + len + 1) != 0)
            continue;
        select(key);
        u32 n = bytes < size - 1 ? bytes : size - 1;
        for (u32 c = 0; c < n; c++)
            out[c] = (char)FW_DATA;
        out[n] = '\0';
        return true;
    }
    return false;
}
