/* Launch QEMU with a private channel to the host: Scout browses the
 * Mac's files over it, and GS/Bridge joins the Scrap to the Mac
 * clipboard (docs/bridge-spec.md). */
#import <Foundation/Foundation.h>
#import <AppKit/AppKit.h>

#include <dirent.h>
#include <fcntl.h>
#include <pwd.h>
#include <signal.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

#define LIMIT (64UL * 1024 * 1024)
#define PATH_LIMIT 1024
#define LIST_LIMIT (256 * 1024)

static BOOL valid_name(const char *name)
{
    size_t length = strlen(name);
    if (!length || length > 255 || strchr(name, '/') ||
        !strcmp(name, ".") || !strcmp(name, ".."))
        return NO;
    for (const unsigned char *p = (const unsigned char *)name; *p; p++)
        if (*p < 32 || *p == 127)
            return NO;
    return YES;
}

static NSData *listing(int directory, BOOL include_folders)
{
    int fd = openat(directory, ".", O_RDONLY | O_DIRECTORY);
    if (fd < 0)
        return nil;
    DIR *dir = fdopendir(fd);
    if (!dir) {
        close(fd);
        return nil;
    }
    NSMutableData *data = [NSMutableData data];
    struct dirent *entry;
    while ((entry = readdir(dir))) {
        const char *name = entry->d_name;
        struct stat info;
        if (name[0] == '.' || !valid_name(name) ||
            fstatat(directory, name, &info, AT_SYMLINK_NOFOLLOW))
            continue;
        BOOL folder = S_ISDIR(info.st_mode);
        if (!S_ISREG(info.st_mode) && !(include_folders && folder))
            continue;
        if (include_folders) {
            char metadata[160];
            int length = snprintf(metadata, sizeof(metadata), "%c %llu %llu %llu %u %u %u ",
                                  folder ? 'D' : 'F',
                                  (unsigned long long)info.st_size,
                                  (unsigned long long)info.st_birthtimespec.tv_sec,
                                  (unsigned long long)info.st_mtimespec.tv_sec,
                                  (unsigned)info.st_uid, (unsigned)info.st_gid,
                                  (unsigned)(info.st_mode & 0777));
            [data appendBytes:metadata length:(NSUInteger)length];
        }
        [data appendBytes:name length:strlen(name)];
        [data appendBytes:"\n" length:1];
        if (data.length > LIST_LIMIT) {
            closedir(dir);
            return nil;
        }
    }
    closedir(dir);
    return data;
}

/* Resolve each component relative to an open directory without following links. */
static int open_folder(int root, const char *path)
{
    int dir = dup(root);
    if (dir < 0)
        return -1;
    while (*path) {
        const char *slash = strchr(path, '/');
        size_t length = slash ? (size_t)(slash - path) : strlen(path);
        char name[256];
        if (length >= sizeof(name)) {
            close(dir);
            return -1;
        }
        memcpy(name, path, length);
        name[length] = 0;
        if (!valid_name(name) || name[0] == '.') {
            close(dir);
            return -1;
        }
        int child = openat(dir, name, O_RDONLY | O_DIRECTORY | O_NOFOLLOW);
        close(dir);
        if (child < 0)
            return -1;
        dir = child;
        path += length + (slash != NULL);
    }
    return dir;
}

static void send_listing(FILE *out, NSData *data)
{
    if (!data) {
        fputs("ERR Cannot list that folder\n", out);
        return;
    }
    fprintf(out, "OK %zu\n", (size_t)data.length);
    if (data.length)
        fwrite(data.bytes, 1, data.length, out);
}

static void download(FILE *out, int dir, const char *name)
{
    int fd = openat(dir, name, O_RDONLY | O_NOFOLLOW | O_NONBLOCK);
    struct stat info;
    if (fd < 0 || fstat(fd, &info) || !S_ISREG(info.st_mode) ||
        info.st_size < 0 || (uint64_t)info.st_size > LIMIT) {
        if (fd >= 0)
            close(fd);
        fputs("ERR Cannot read that file\n", out);
        return;
    }
    NSFileHandle *file = [[NSFileHandle alloc] initWithFileDescriptor:fd closeOnDealloc:YES];
    NSError *error = nil;
    NSData *bytes = [file readDataUpToLength:LIMIT + 1 error:&error];
    if (error || bytes.length > LIMIT) {
        fputs("ERR Cannot read that file\n", out);
        return;
    }
    fprintf(out, "OK %zu\n", (size_t)bytes.length);
    if (bytes.length)
        fwrite(bytes.bytes, 1, bytes.length, out);
}

static void upload(FILE *in, FILE *out, int dir, const char *args)
{
    char *name;
    unsigned long length = strtoul(args, &name, 10);
    if (name == args || *name != ' ' || length > LIMIT || !valid_name(++name) || *name == '.') {
        fputs("ERR Invalid upload request\n", out);
        return;
    }
    struct stat existing;
    if (!fstatat(dir, name, &existing, AT_SYMLINK_NOFOLLOW) || errno != ENOENT) {
        fputs("ERR Destination already exists or is unavailable\n", out);
        return;
    }
    char temp[64];
    snprintf(temp, sizeof(temp), ".gsos-%s", NSUUID.UUID.UUIDString.UTF8String);
    int fd = openat(dir, temp, O_WRONLY | O_CREAT | O_EXCL, 0600);
    FILE *file = fd < 0 ? NULL : fdopen(fd, "wb");
    if (!file) {
        if (fd >= 0) {
            close(fd);
            unlinkat(dir, temp, 0);
        }
        fputs("ERR Cannot create a file in that folder\n", out);
        return;
    }
    fputs("OK\n", out);
    fflush(out);
    unsigned char bytes[8192];
    BOOL clean = YES;
    while (length) {
        size_t size = length > sizeof(bytes) ? sizeof(bytes) : length;
        size_t got = fread(bytes, 1, size, in);
        if (!got) {
            clean = NO;
            break;
        }
        if (clean && fwrite(bytes, 1, got, file) != got)
            clean = NO;
        length -= got;
    }
    if (fclose(file))
        clean = NO;
    if (clean && linkat(dir, temp, dir, name, 0))
        clean = NO;
    unlinkat(dir, temp, 0);
    fputs(clean ? "OK\n" : "ERR Could not save the file\n", out);
}

/* The Mac clipboard (GS/Bridge, docs/bridge-spec.md). Text only for now.
 *   CLIPGET <since>   OK <n>, then "<count>\n" and the text if the count
 *                     isn't <since> (only "<count>\n" when it is)
 *   CLIPPUT <n>       OK; then n bytes of UTF-8 text; then OK <n> and
 *                     "<count>", the clipboard's count after our change
 * The count is NSPasteboard's changeCount: GS/Bridge keeps the last one it
 * saw, so it only fetches text the Mac copied since. */
static void send_text(FILE *out, NSString *text)
{
    fprintf(out, "OK %zu\n", strlen(text.UTF8String));
    fputs(text.UTF8String, out);
}

static void clip_get(FILE *out, const char *args)
{
    char *end;
    long since = strtol(args, &end, 10);
    if (end == args || *end) {
        fputs("ERR Invalid clipboard request\n", out);
        return;
    }
    NSPasteboard *board = NSPasteboard.generalPasteboard;
    long count = (long)board.changeCount;
    if (count == since) {
        send_text(out, [NSString stringWithFormat:@"%ld\n", count]);
        return;
    }
    NSString *text = [board stringForType:NSPasteboardTypeString] ?: @"";
    /* GS/OS lines end with LF alone. */
    text = [text stringByReplacingOccurrencesOfString:@"\r\n" withString:@"\n"];
    text = [text stringByReplacingOccurrencesOfString:@"\r" withString:@"\n"];
    NSData *bytes = [text dataUsingEncoding:NSUTF8StringEncoding];
    if (bytes.length > LIMIT) {
        fputs("ERR The Mac clipboard is too big\n", out);
        return;
    }
    char head[32];
    int n = snprintf(head, sizeof(head), "%ld\n", count);
    fprintf(out, "OK %zu\n%s", (size_t)n + bytes.length, head);
    fwrite(bytes.bytes, 1, bytes.length, out);
}

static void clip_put(FILE *in, FILE *out, const char *args)
{
    char *end;
    unsigned long length = strtoul(args, &end, 10);
    if (end == args || *end || length > LIMIT) {
        fputs("ERR Invalid clipboard request\n", out);
        return;
    }
    NSMutableData *bytes = [NSMutableData dataWithLength:length];
    if (!bytes) {
        fputs("ERR Not enough memory\n", out);
        return;
    }
    fputs("OK\n", out);
    fflush(out);
    if (length && fread(bytes.mutableBytes, 1, length, in) != length)
        return;                        /* the guest went away */
    NSString *text = [[NSString alloc] initWithData:bytes encoding:NSUTF8StringEncoding];
    if (!text) {
        fputs("ERR That text isn't UTF-8\n", out);
        return;
    }
    NSPasteboard *board = NSPasteboard.generalPasteboard;
    [board clearContents];
    [board setString:text forType:NSPasteboardTypeString];
    send_text(out, [NSString stringWithFormat:@"%ld", (long)board.changeCount]);
}

static void serve(FILE *in, FILE *out, int root)
{
    int directory = -1;
    char line[PATH_LIMIT + 32];
    while (fgets(line, sizeof(line), in)) {
        char *end = strchr(line, '\n');
        if (!end)
            break;
        *end = 0;
        @autoreleasepool {
            if (!strcmp(line, "HOSTTYPE")) {
                fputs("OK 3\nmac", out);
            } else if (!strncmp(line, "CLIPGET ", 8)) {
                clip_get(out, line + 8);
            } else if (!strncmp(line, "CLIPPUT ", 8)) {
                clip_put(in, out, line + 8);
            } else if (!strncmp(line, "BROWSE ", 7)) {
                int requested = open_folder(root, line + 7);
                NSData *data = requested < 0 ? nil : listing(requested, YES);
                if (data) {
                    if (directory >= 0)
                        close(directory);
                    directory = requested;
                } else if (requested >= 0) {
                    close(requested);
                }
                send_listing(out, data);
            } else if (!strncmp(line, "FETCH ", 6) && line[6] != '/') {
                char *path = line + 6;
                char *name = strrchr(path, '/');
                int parent = dup(root);
                if (name) {
                    *name++ = 0;
                    if (parent >= 0)
                        close(parent);
                    parent = open_folder(root, path);
                } else {
                    name = path;
                }
                if (parent >= 0 && valid_name(name) && name[0] != '.')
                    download(out, parent, name);
                else
                    fputs("ERR Cannot read that file\n", out);
                if (parent >= 0)
                    close(parent);
            } else if (directory < 0) {
                fputs("ERR Open Host Computer in Scout first\n", out);
            } else if (!strcmp(line, "LIST")) {
                send_listing(out, listing(directory, NO));
            } else if (!strncmp(line, "GET ", 4) && valid_name(line + 4) && line[4] != '.') {
                download(out, directory, line + 4);
            } else if (!strncmp(line, "PUT ", 4)) {
                upload(in, out, directory, line + 4);
            } else {
                fputs("ERR Invalid request\n", out);
            }
        }
        if (fflush(out))
            break;
    }
    if (directory >= 0)
        close(directory);
}

int main(int argc, char **argv)
{
    if (argc < 2)
        return 1;
    int channel[2];
    if (socketpair(AF_UNIX, SOCK_STREAM, 0, channel)) {
        perror("socketpair");
        return 1;
    }
    char option[80];
    snprintf(option, sizeof(option), "socket,id=exchange,fd=%d", channel[1]);
    char **args = calloc((size_t)argc + 4, sizeof(*args));
    if (!args)
        return 1;
    for (int i = 1; i < argc; i++)
        args[i - 1] = argv[i];
    args[argc - 1] = "-chardev";
    args[argc] = option;
    args[argc + 1] = "-serial";
    args[argc + 2] = "chardev:exchange";

    pid_t child = fork();
    if (!child) {
        close(channel[0]);
        execvp(args[0], args);
        perror(args[0]);
        _exit(127);
    }
    free(args);
    close(channel[1]);
    if (child < 0) {
        perror("fork");
        close(channel[0]);
        return 1;
    }
    signal(SIGPIPE, SIG_IGN);
    FILE *in = fdopen(channel[0], "r");
    FILE *out = fdopen(dup(channel[0]), "w");
    const char *base = getenv("GS_HOST_ROOT");
    if (!base || !*base) {
        struct passwd *user = getpwuid(getuid());
        base = user ? user->pw_dir : NULL;
    }
    int root = base ? open(base, O_RDONLY | O_DIRECTORY | O_NOFOLLOW) : -1;
    if (in && out)
        serve(in, out, root);
    if (root >= 0)
        close(root);
    if (out)
        fclose(out);
    if (in)
        fclose(in);
    int status;
    pid_t waited;
    do {
        waited = waitpid(child, &status, 0);
    } while (waited < 0 && errno == EINTR);
    if (waited < 0)
        return 1;
    return WIFEXITED(status) ? WEXITSTATUS(status) : 1;
}
