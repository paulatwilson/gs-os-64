/* More of the usual C library, for code we borrow (curl, NetSurf):
 * string scanning, qsort, gmtime, stat and a do-nothing signal. */

#include "gs.h"
#include <string.h>
#include <stdlib.h>
#include <errno.h>
#include <time.h>
#include <signal.h>
#include <sys/stat.h>

/* ---- String scanning ---- */

size_t strspn(const char *s, const char *accept)
{
    size_t n = 0;
    while (s[n] && strchr(accept, s[n]))
        n++;
    return n;
}

size_t strcspn(const char *s, const char *reject)
{
    size_t n = 0;
    while (s[n] && !strchr(reject, s[n]))
        n++;
    return n;
}

char *strpbrk(const char *s, const char *accept)
{
    s += strcspn(s, accept);
    return *s ? (char *)s : NULL;
}

/* ---- qsort: a heap sort, so never slow and never deep ---- */

static void swap_items(unsigned char *a, unsigned char *b, size_t size)
{
    while (size--) {
        unsigned char t = *a;
        *a++ = *b;
        *b++ = t;
    }
}

static void sift_down(unsigned char *base, size_t root, size_t count, size_t size,
                      int (*compare)(const void *, const void *))
{
    for (;;) {
        size_t child = 2 * root + 1;
        if (child >= count)
            return;
        if (child + 1 < count && compare(base + child * size, base + (child + 1) * size) < 0)
            child++;
        if (compare(base + root * size, base + child * size) >= 0)
            return;
        swap_items(base + root * size, base + child * size, size);
        root = child;
    }
}

void qsort(void *items, size_t count, size_t size, int (*compare)(const void *, const void *))
{
    unsigned char *base = items;
    if (count < 2 || !size)
        return;
    for (size_t i = count / 2; i-- > 0;)
        sift_down(base, i, count, size, compare);
    for (size_t end = count - 1; end > 0; end--) {
        swap_items(base, base + end * size, size);
        sift_down(base, 0, end, size, compare);
    }
}

/* ---- Time: GS/OS keeps UTC ---- */

static int leap_year(long y)
{
    return (y % 4 == 0 && y % 100 != 0) || y % 400 == 0;
}

struct tm *gmtime_r(const time_t *t, struct tm *out)
{
    static const int month_days[12] = {31,28,31,30,31,30,31,31,30,31,30,31};
    long long secs = *t, days = secs / 86400, rest = secs % 86400;
    if (rest < 0) {
        rest += 86400;
        days--;
    }
    out->tm_hour = (int)(rest / 3600);
    out->tm_min = (int)(rest % 3600 / 60);
    out->tm_sec = (int)(rest % 60);
    out->tm_wday = (int)(((days % 7) + 11) % 7);   /* 1 Jan 1970 was a Thursday */
    long y = 1970;
    while (days < 0) {
        y--;
        days += leap_year(y) ? 366 : 365;
    }
    while (days >= (leap_year(y) ? 366 : 365)) {
        days -= leap_year(y) ? 366 : 365;
        y++;
    }
    out->tm_yday = (int)days;
    int m = 0;
    while (days >= month_days[m] + (m == 1 && leap_year(y))) {
        days -= month_days[m] + (m == 1 && leap_year(y));
        m++;
    }
    out->tm_year = (int)(y - 1900);
    out->tm_mon = m;
    out->tm_mday = (int)days + 1;
    out->tm_isdst = 0;
    return out;
}

struct tm *gmtime(const time_t *t)
{
    static struct tm shared;
    return gmtime_r(t, &shared);
}

struct tm *localtime_r(const time_t *t, struct tm *out)
{
    return gmtime_r(t, out);
}

struct tm *localtime(const time_t *t)
{
    return gmtime(t);
}

/* ---- stat ---- */

static void fill_stat(const struct gs_file_info *info, struct stat *st)
{
    memset(st, 0, sizeof *st);
    st->st_mode = (info->flags & GS_FLAG_FOLDER ? S_IFDIR : S_IFREG) | (info->permissions & 0777);
    st->st_size = (off_t)info->size;
    st->st_mtime = (time_t)info->modified;
    st->st_ctime = (time_t)info->created;
    st->st_atime = (time_t)info->modified;
}

int stat(const char *path, struct stat *st)
{
    struct gs_file_info info;
    if (gs_info(path, &info) < 0) {
        errno = ENOENT;
        return -1;
    }
    fill_stat(&info, st);
    return 0;
}

int fstat(int fd, struct stat *st)
{
    struct gs_file_info info;
    if (gs_info_open(fd, &info, NULL) < 0) {
        errno = EBADF;
        return -1;
    }
    fill_stat(&info, st);
    return 0;
}

/* ---- Signals: GS/OS has none, so nothing is ever caught ---- */

sighandler_t signal(int sig, sighandler_t handler)
{
    (void)sig;
    (void)handler;
    return SIG_DFL;
}

/* ---- Folders ---- */

#include <dirent.h>

struct gs_dir {
    int fd;
    struct dirent entry;
};

DIR *opendir(const char *path)
{
    struct gs_file_info info;
    if (gs_info(path, &info) < 0 || !(info.flags & GS_FLAG_FOLDER)) {
        errno = ENOENT;
        return NULL;
    }
    DIR *dir = malloc(sizeof *dir);
    if (!dir) {
        errno = ENOMEM;
        return NULL;
    }
    dir->fd = gs_open(path, GS_OPEN_READ, NULL);
    if (dir->fd < 0) {
        free(dir);
        errno = EACCES;
        return NULL;
    }
    return dir;
}

struct dirent *readdir(DIR *dir)
{
    struct gs_file_info info;
    if (gs_read_folder(dir->fd, &info) != 1)
        return NULL;
    dir->entry.d_type = info.flags & GS_FLAG_FOLDER ? DT_DIR : DT_REG;
    strncpy(dir->entry.d_name, info.name, sizeof dir->entry.d_name - 1);
    dir->entry.d_name[sizeof dir->entry.d_name - 1] = 0;
    return &dir->entry;
}

int closedir(DIR *dir)
{
    gs_close(dir->fd);
    free(dir);
    return 0;
}
