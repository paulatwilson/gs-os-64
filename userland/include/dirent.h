/* Reading folders, under the usual names, for code we borrow (Mbed TLS,
 * NetSurf). Built on gs_open and gs_read_folder (userland/lib/posix.c). */
#ifndef GS_DIRENT_H
#define GS_DIRENT_H

struct dirent {
    unsigned char d_type;
    char d_name[256];
};
#define DT_UNKNOWN 0
#define DT_DIR     4
#define DT_REG     8

typedef struct gs_dir DIR;

DIR           *opendir(const char *path);
struct dirent *readdir(DIR *dir);
int            closedir(DIR *dir);

#endif
