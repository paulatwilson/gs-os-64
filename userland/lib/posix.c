/* More of the usual C library, for code we borrow (curl, NetSurf):
 * string scanning, qsort, gmtime, stat and a do-nothing signal. */

#include "gs.h"
#include "timezone.h"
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

/* The computer's time zone (timezone.h). */
struct tm *localtime_r(const time_t *t, struct tm *out)
{
    if (*t < 0)
        return gmtime_r(t, out);
    struct gs_local_time l;
    gs_local_time((u64)*t, &l);
    time_t shifted = *t + (time_t)l.offset * 60;
    gmtime_r(&shifted, out);
    out->tm_isdst = l.summer;
    return out;
}

struct tm *localtime(const time_t *t)
{
    static struct tm shared;
    return localtime_r(t, &shared);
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

int dirfd(DIR *dir)
{
    return dir->fd;
}

/* ---- More letter tests (ASCII) ---- */

#include <ctype.h>

int iscntrl(int c) { return (unsigned)c < 32 || c == 127; }
int isgraph(int c) { return (unsigned)c - 33 < 94; }
int ispunct(int c) { return isgraph(c) && !isalnum(c); }
int isblank(int c) { return c == ' ' || c == '\t'; }

/* ---- Files and folders by path ---- */

#include <unistd.h>
#include <fcntl.h>
#include <limits.h>
#include <stdio.h>

int access(const char *path, int mode)
{
    struct gs_file_info info;
    (void)mode;
    if (gs_info(path, &info) < 0) {
        errno = ENOENT;
        return -1;
    }
    return 0;
}

static int deleted(int r)
{
    if (r < 0) {
        errno = r == GS_ERR_NOT_FOUND ? ENOENT : EACCES;
        return -1;
    }
    return 0;
}

int unlink(const char *path) { return deleted(gs_delete(path)); }
int rmdir(const char *path)  { return deleted(gs_delete(path)); }

int mkdir(const char *path, mode_t mode)
{
    (void)mode;
    struct gs_file_info info;
    if (gs_info(path, &info) == 0) {
        errno = EEXIST;
        return -1;
    }
    if (gs_create_folder(path) < 0) {
        errno = EACCES;
        return -1;
    }
    return 0;
}

/* "name" inside the folder open as dirfd (or the path itself, if whole). */
static int path_at(int fd, const char *name, char *out)
{
    if (name[0] == '/' || fd == AT_FDCWD) {
        if (strlen(name) >= PATH_MAX)
            return -1;
        strcpy(out, name);
        return 0;
    }
    char folder[GS_PATH_MAX];
    struct gs_file_info info;
    if (gs_info_open(fd, &info, folder) < 0)
        return -1;
    return snprintf(out, PATH_MAX, "%s/%s", folder, name) < PATH_MAX ? 0 : -1;
}

int fstatat(int fd, const char *name, struct stat *st, int flags)
{
    char path[PATH_MAX];
    (void)flags;
    if (path_at(fd, name, path) < 0) {
        errno = EBADF;
        return -1;
    }
    return stat(path, st);
}

int unlinkat(int fd, const char *name, int flags)
{
    char path[PATH_MAX];
    (void)flags;
    if (path_at(fd, name, path) < 0) {
        errno = EBADF;
        return -1;
    }
    return unlink(path);
}

char *realpath(const char *path, char *resolved)
{
    char *out = resolved ? resolved : malloc(PATH_MAX);
    if (!out) {
        errno = ENOMEM;
        return NULL;
    }
    if (gs_real_path(path, out, PATH_MAX) < 0) {
        if (!resolved)
            free(out);
        errno = ENOENT;
        return NULL;
    }
    return out;
}

float strtof(const char *s, char **end)
{
    return (float)strtod(s, end);
}

/* ---- Dates as text ---- */

char *asctime(const struct tm *tm)
{
    static const char days[] = "SunMonTueWedThuFriSat";
    static const char months[] = "JanFebMarAprMayJunJulAugSepOctNovDec";
    static char text[32];
    snprintf(text, sizeof text, "%.3s %.3s%3d %02d:%02d:%02d %d\n",
             days + 3 * (tm->tm_wday % 7), months + 3 * (tm->tm_mon % 12), tm->tm_mday,
             tm->tm_hour, tm->tm_min, tm->tm_sec, tm->tm_year + 1900);
    return text;
}

char *ctime(const time_t *t)
{
    return asctime(gmtime(t));
}

/* ---- This system ---- */

#include <sys/utsname.h>

int uname(struct utsname *out)
{
    memset(out, 0, sizeof *out);
    strcpy(out->sysname, "GS/OS 64");
    gethostname(out->nodename, sizeof out->nodename);
    strcpy(out->release, "64");
    strcpy(out->version, "GS/OS 64");
    strcpy(out->machine, "aarch64");
    return 0;
}

/* ---- Wide strings (musl's wide-character code wants these two) ---- */

#include <wchar.h>

size_t wcslen(const wchar_t *s)
{
    size_t n = 0;
    while (s[n])
        n++;
    return n;
}

wchar_t *wcschr(const wchar_t *s, wchar_t c)
{
    for (;; s++) {
        if (*s == c)
            return (wchar_t *)s;
        if (!*s)
            return NULL;
    }
}

/* ---- Words in a string ---- */

char *strtok_r(char *s, const char *sep, char **save)
{
    if (!s)
        s = *save;
    s += strspn(s, sep);
    if (!*s) {
        *save = s;
        return NULL;
    }
    char *end = s + strcspn(s, sep);
    if (*end)
        *end++ = 0;
    *save = end;
    return s;
}

char *strtok(char *s, const char *sep)
{
    static char *save;
    return strtok_r(s, sep, &save);
}

/* ---- remove and rename ---- */

int remove(const char *path)
{
    return unlink(path);
}

int rename(const char *from, const char *to)
{
    struct gs_file_info info;
    if (gs_info(from, &info) < 0) {
        errno = ENOENT;
        return -1;
    }
    if (gs_info(to, &info) == 0 && gs_delete(to) < 0) {
        errno = EACCES;
        return -1;
    }
    if (gs_rename(from, to) < 0) {
        errno = EACCES;
        return -1;
    }
    return 0;
}

/* ---- A date back into seconds ---- */

time_t timegm(struct tm *tm)
{
    /* Normalise the month into the year, then count days from 1970
     * (days_from_civil, by Howard Hinnant). */
    long long y = tm->tm_year + 1900LL + tm->tm_mon / 12;
    int m = tm->tm_mon % 12;
    if (m < 0) {
        m += 12;
        y--;
    }
    m += 1;
    y -= m <= 2;
    long long era = (y >= 0 ? y : y - 399) / 400;
    long long yoe = y - era * 400;
    long long doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + tm->tm_mday - 1;
    long long doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    long long days = era * 146097 + doe - 719468;
    time_t t = (time_t)(days * 86400 + tm->tm_hour * 3600LL + tm->tm_min * 60LL + tm->tm_sec);
    gmtime_r(&t, tm);
    return t;
}

time_t mktime(struct tm *tm)
{
    return timegm(tm);
}

/* ---- Clocks ---- */

#include <sys/time.h>

int clock_gettime(clockid_t clock, struct timespec *tp)
{
    if (clock == CLOCK_MONOTONIC) {
        u64 ms = gs_uptime();
        tp->tv_sec = (time_t)(ms / 1000);
        tp->tv_nsec = (long)(ms % 1000) * 1000000;
        return 0;
    }
    if (clock == CLOCK_REALTIME) {
        struct timeval tv;
        gettimeofday(&tv, NULL);
        tp->tv_sec = tv.tv_sec;
        tp->tv_nsec = tv.tv_usec * 1000;
        return 0;
    }
    errno = EINVAL;
    return -1;
}

/* ---- "Mapped" files: read into memory (sys/mman.h) ---- */

#include <sys/mman.h>

void *mmap(void *addr, size_t length, int prot, int flags, int fd, off_t offset)
{
    (void)addr;
    (void)flags;
    if ((prot & PROT_WRITE) || offset < 0 || !length) {
        errno = EINVAL;
        return MAP_FAILED;
    }
    char *bytes = calloc(1, length);
    if (!bytes) {
        errno = ENOMEM;
        return MAP_FAILED;
    }
    char skip[512];
    while (offset > 0) {                      /* GS/OS files read from the start */
        i64 n = gs_read(fd, skip, offset < (off_t)sizeof skip ? (usize)offset : sizeof skip);
        if (n <= 0)
            break;
        offset -= n;
    }
    size_t got = 0;
    while (got < length) {
        i64 n = gs_read(fd, bytes + got, length - got);
        if (n <= 0)
            break;
        got += (size_t)n;
    }
    return bytes;                             /* past the end reads as 0, as a mapping does */
}

int munmap(void *addr, size_t length)
{
    (void)length;
    free(addr);
    return 0;
}

/* ---- open ---- */

int open(const char *path, int flags, ...)
{
    if ((flags & 3) == O_RDONLY) {
        int fd = gs_open(path, GS_OPEN_READ, NULL);
        if (fd < 0)
            errno = ENOENT;
        return fd < 0 ? -1 : fd;
    }
    /* Writing: GS/OS replaces the contents when the file is closed. */
    struct gs_file_info info;
    bool there = gs_info(path, &info) == 0;
    if (there && (flags & O_CREAT) && (flags & O_EXCL)) {
        errno = EEXIST;
        return -1;
    }
    if (!there) {
        if (!(flags & O_CREAT) || gs_create(path, NULL) < 0) {
            errno = there ? EACCES : ENOENT;
            return -1;
        }
    }
    int fd = gs_open(path, GS_OPEN_WRITE, NULL);
    if (fd < 0)
        errno = EACCES;
    return fd < 0 ? -1 : fd;
}

/* ---- scandir ---- */

int alphasort(const struct dirent **a, const struct dirent **b)
{
    return strcmp((*a)->d_name, (*b)->d_name);
}

int scandir(const char *path, struct dirent ***list, int (*keep)(const struct dirent *),
            int (*order)(const struct dirent **, const struct dirent **))
{
    DIR *dir = opendir(path);
    if (!dir)
        return -1;
    struct dirent **items = NULL, *e;
    size_t count = 0, room = 0;
    while ((e = readdir(dir))) {
        if (keep && !keep(e))
            continue;
        if (count == room) {
            room = room ? room * 2 : 16;
            struct dirent **more = realloc(items, room * sizeof *items);
            if (!more)
                goto fail;
            items = more;
        }
        if (!(items[count] = malloc(sizeof *e)))
            goto fail;
        *items[count++] = *e;
    }
    closedir(dir);
    if (order && count > 1)
        qsort(items, count, sizeof *items, (int (*)(const void *, const void *))order);
    *list = items;
    return (int)count;
fail:
    while (count)
        free(items[--count]);
    free(items);
    closedir(dir);
    errno = ENOMEM;
    return -1;
}

/* ---- strftime ---- */

size_t strftime(char *out, size_t size, const char *fmt, const struct tm *tm)
{
    static const char *days[] = { "Sunday", "Monday", "Tuesday", "Wednesday", "Thursday", "Friday", "Saturday" };
    static const char *months[] = { "January", "February", "March", "April", "May", "June", "July",
                                    "August", "September", "October", "November", "December" };
    size_t n = 0;
    char piece[64];
    for (; *fmt; fmt++) {
        const char *add = piece;
        if (*fmt != '%') {
            piece[0] = *fmt;
            piece[1] = 0;
        } else {
            fmt++;
            int wday = ((tm->tm_wday % 7) + 7) % 7, mon = ((tm->tm_mon % 12) + 12) % 12;
            int hour12 = tm->tm_hour % 12 ? tm->tm_hour % 12 : 12;
            switch (*fmt) {
            case 'a': snprintf(piece, sizeof piece, "%.3s", days[wday]); break;
            case 'A': add = days[wday]; break;
            case 'b': case 'h': snprintf(piece, sizeof piece, "%.3s", months[mon]); break;
            case 'B': add = months[mon]; break;
            case 'c': snprintf(piece, sizeof piece, "%.3s %.3s %2d %02d:%02d:%02d %d", days[wday], months[mon],
                               tm->tm_mday, tm->tm_hour, tm->tm_min, tm->tm_sec, tm->tm_year + 1900); break;
            case 'd': snprintf(piece, sizeof piece, "%02d", tm->tm_mday); break;
            case 'e': snprintf(piece, sizeof piece, "%2d", tm->tm_mday); break;
            case 'D': snprintf(piece, sizeof piece, "%02d/%02d/%02d", mon + 1, tm->tm_mday, tm->tm_year % 100); break;
            case 'F': snprintf(piece, sizeof piece, "%d-%02d-%02d", tm->tm_year + 1900, mon + 1, tm->tm_mday); break;
            case 'H': snprintf(piece, sizeof piece, "%02d", tm->tm_hour); break;
            case 'I': snprintf(piece, sizeof piece, "%02d", hour12); break;
            case 'j': snprintf(piece, sizeof piece, "%03d", tm->tm_yday + 1); break;
            case 'm': snprintf(piece, sizeof piece, "%02d", mon + 1); break;
            case 'M': snprintf(piece, sizeof piece, "%02d", tm->tm_min); break;
            case 'n': add = "\n"; break;
            case 't': add = "\t"; break;
            case 'p': add = tm->tm_hour < 12 ? "AM" : "PM"; break;
            case 'R': snprintf(piece, sizeof piece, "%02d:%02d", tm->tm_hour, tm->tm_min); break;
            case 'S': snprintf(piece, sizeof piece, "%02d", tm->tm_sec); break;
            case 'T': case 'X': snprintf(piece, sizeof piece, "%02d:%02d:%02d", tm->tm_hour, tm->tm_min, tm->tm_sec); break;
            case 'x': snprintf(piece, sizeof piece, "%02d/%02d/%02d", mon + 1, tm->tm_mday, tm->tm_year % 100); break;
            case 'u': snprintf(piece, sizeof piece, "%d", wday ? wday : 7); break;
            case 'w': snprintf(piece, sizeof piece, "%d", wday); break;
            case 'y': snprintf(piece, sizeof piece, "%02d", tm->tm_year % 100); break;
            case 'Y': snprintf(piece, sizeof piece, "%d", tm->tm_year + 1900); break;
            case 'z': add = "+0000"; break;          /* GS/OS keeps UTC */
            case 'Z': add = "UTC"; break;
            case '%': add = "%"; break;
            case 0: fmt--; add = ""; break;
            default: piece[0] = '%'; piece[1] = *fmt; piece[2] = 0; break;
            }
        }
        size_t len = strlen(add);
        if (n + len >= size)
            return 0;                       /* doesn't fit: as C says, 0 */
        memcpy(out + n, add, len);
        n += len;
    }
    if (n < size)
        out[n] = 0;
    return n;
}

/* GS/OS files are read and written from the start, in order: no seeking. */
off_t lseek(int fd, off_t offset, int whence)
{
    (void)fd;
    (void)offset;
    (void)whence;
    errno = ESPIPE;
    return -1;
}
