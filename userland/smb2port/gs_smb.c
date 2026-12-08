/* Network shares (SMB): GS/OS's glue over libsmb2 (gs_smb.h). */

#include "gs_smb.h"
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <string.h>
#include <stdlib.h>
#include <stdint.h>
#include <time.h>
#include <smb2/smb2.h>
#include <smb2/libsmb2.h>
#include <smb2/libsmb2-raw.h>
#include <smb2/libsmb2-dcerpc-srvsvc.h>

#define SMB_TIMEOUT 30          /* seconds for any one answer */
#define COPY_PIECE  (1024 * 1024)

static int failed(char *why, const char *what, struct smb2_context *smb2, int err)
{
    const char *detail = smb2 ? smb2_get_error(smb2) : "";
    if (detail && *detail)
        snprintf(why, GS_SMB_WHY, "%s: %s", what, detail);
    else if (err < 0)
        snprintf(why, GS_SMB_WHY, "%s: %s", what, strerror(-err));
    else
        snprintf(why, GS_SMB_WHY, "%s", what);
    /* libsmb2's reasons may end with a new line. */
    usize n = strlen(why);
    while (n && (why[n - 1] == '\n' || why[n - 1] == ' '))
        why[--n] = 0;
    return GS_ERR_IO;
}

/* The server wouldn't take a file: why, in plain words where it's a
 * common reason (Paul: say so, not a status code). A refusal isn't a
 * broken connection, so it isn't GS_ERR_IO (Scout makes a new connection
 * after that). */
static int put_failed(char *why, const char *what, struct smb2_context *smb2, int err)
{
    switch ((uint32_t)smb2_get_nterror(smb2)) {
    case SMB2_STATUS_ACCESS_DENIED:
        snprintf(why, GS_SMB_WHY, "%s: the server won't let you write here", what);
        return GS_ERR_DENIED;
    case SMB2_STATUS_MEDIA_WRITE_PROTECTED:
        snprintf(why, GS_SMB_WHY, "%s: the share can only be read", what);
        return GS_ERR_DENIED;
    case SMB2_STATUS_DISK_FULL:
        snprintf(why, GS_SMB_WHY, "%s: the server's disk is full", what);
        return GS_ERR_NO_SPACE;
    case SMB2_STATUS_SHARING_VIOLATION:
        snprintf(why, GS_SMB_WHY, "%s: it's open in another program on the server", what);
        return GS_ERR_BUSY;
    default:
        return failed(why, what, smb2, err);
    }
}

static bool copy_part(char *to, usize room, const char *from, usize len)
{
    if (len >= room)
        return false;
    memcpy(to, from, len);
    to[len] = 0;
    return true;
}

int gs_smb_parse(const char *text, struct gs_smb_where *w, char *why)
{
    memset(w, 0, sizeof(*w));
    if (strncmp(text, "smb:", 4) == 0)
        text += 4;
    if (strncmp(text, "//", 2) != 0) {
        snprintf(why, GS_SMB_WHY, "a share starts with //, as in //10.0.2.2/Share");
        return GS_ERR_BAD_NAME;
    }
    text += 2;
    const char *slash = strchr(text, '/');
    const char *host_end = slash ? slash : text + strlen(text);
    /* domain;user@ before the server (an @ after a / is part of a path) */
    const char *at = NULL;
    for (const char *c = text; c < host_end; c++)
        if (*c == '@')
            at = c;
    const char *server = text;
    if (at) {
        const char *user = text;
        const char *semi = memchr(text, ';', (usize)(at - text));
        if (semi) {
            if (!copy_part(w->domain, sizeof(w->domain), text, (usize)(semi - text)))
                goto too_long;
            user = semi + 1;
        }
        if (!copy_part(w->user, sizeof(w->user), user, (usize)(at - user)))
            goto too_long;
        server = at + 1;
    }
    if (!copy_part(w->server, sizeof(w->server), server, (usize)(host_end - server)))
        goto too_long;
    if (!w->server[0]) {
        snprintf(why, GS_SMB_WHY, "no server named");
        return GS_ERR_BAD_NAME;
    }
    if (slash) {
        const char *share = slash + 1;
        const char *end = strchr(share, '/');
        if (!copy_part(w->share, sizeof(w->share), share, end ? (usize)(end - share) : strlen(share)))
            goto too_long;
        if (end) {
            while (*end == '/')
                end++;
            if (!copy_part(w->path, sizeof(w->path), end, strlen(end)))
                goto too_long;
            usize n = strlen(w->path);
            while (n && w->path[n - 1] == '/')
                w->path[--n] = 0;
        }
    }
    return GS_OK;
too_long:
    snprintf(why, GS_SMB_WHY, "the name is too long");
    return GS_ERR_BAD_NAME;
}

/* The usual reasons a sign-in fails, in plain words; libsmb2's own for
 * the rest. */
static void connect_failed(char *why, const struct gs_smb_where *w, struct smb2_context *smb2,
                           int err)
{
    switch ((u32)smb2_get_nterror(smb2)) {
    case SMB2_STATUS_LOGON_FAILURE:
    case SMB2_STATUS_WRONG_PASSWORD:
        snprintf(why, GS_SMB_WHY, "the name or password is wrong");
        return;
    case SMB2_STATUS_ACCOUNT_DISABLED:
    case SMB2_STATUS_PASSWORD_EXPIRED:
    case SMB2_STATUS_ACCESS_DENIED:
    case SMB2_STATUS_NETWORK_ACCESS_DENIED:
        snprintf(why, GS_SMB_WHY, "the server won't let you in");
        return;
    case SMB2_STATUS_BAD_NETWORK_NAME:
        snprintf(why, GS_SMB_WHY, "%s has no share called %s", w->server, w->share);
        return;
    }
    /* libsmb2 gives a connection's error number only in its words
     * ("Socket connect failed with 111"): it's the number at the end. */
    const char *text = smb2_get_error(smb2);
    if (text && strstr(text, "Can not resolve")) {
        snprintf(why, GS_SMB_WHY, "name not found: %s", w->server);
        return;
    }
    if (text && strstr(text, "onnect failed with")) {
        const char *end = text + strlen(text);
        while (end > text && (end[-1] < '0' || end[-1] > '9'))
            end--;
        const char *start = end;
        while (start > text && start[-1] >= '0' && start[-1] <= '9')
            start--;
        if (start < end)
            err = -atoi(start);
    }
    switch (-err) {
    case ECONNREFUSED:
        snprintf(why, GS_SMB_WHY, "%s isn't sharing files (is File Sharing on?)", w->server);
        return;
    case ETIMEDOUT:
    case EHOSTUNREACH:
    case ENETUNREACH:
        snprintf(why, GS_SMB_WHY, "no answer from %s", w->server);
        return;
    }
    failed(why, "can't sign in", smb2, err);
}

struct smb2_context *gs_smb_connect(const struct gs_smb_where *w, const char *password, char *why)
{
    struct smb2_context *smb2 = smb2_init_context();
    if (!smb2) {
        snprintf(why, GS_SMB_WHY, "not enough memory");
        return NULL;
    }
    smb2_set_timeout(smb2, SMB_TIMEOUT);
    /* Sign messages when the server can: Mac and Windows file sharing ask
     * for it, and it keeps the files from being changed on the way. */
    smb2_set_security_mode(smb2, SMB2_NEGOTIATE_SIGNING_ENABLED);
    if (w->domain[0])
        smb2_set_domain(smb2, w->domain);
    if (w->user[0])
        smb2_set_user(smb2, w->user);
    smb2_set_password(smb2, password ? password : "");
    smb2_set_workstation(smb2, "GSOS64");
    /* A server in [ ] is an IPv6 address: libsmb2 wants it bare. */
    char server[sizeof(w->server)];
    strlcpy(server, w->server, sizeof(server));
    usize n = strlen(server);
    if (server[0] == '[' && n > 1 && server[n - 1] == ']') {
        memmove(server, server + 1, n - 2);
        server[n - 2] = 0;
    }
    int err = smb2_connect_share(smb2, server, w->share[0] ? w->share : "IPC$", NULL);
    if (err < 0) {
        connect_failed(why, w, smb2, err);
        smb2_destroy_context(smb2);
        return NULL;
    }
    return smb2;
}

void gs_smb_disconnect(struct smb2_context *smb2)
{
    if (!smb2)
        return;
    smb2_disconnect_share(smb2);
    smb2_destroy_context(smb2);
}

/* ---- Listing the shares: libsmb2 has only the waiting-free way, so
 * this waits for it the way its own sync.c does. ---- */

struct share_wait {
    bool finished;
    int status;
    gs_smb_share_fn each;
    void *arg;
};

static void shares_came(struct smb2_context *smb2, int status, void *data, void *private_data)
{
    struct share_wait *wait = private_data;
    struct srvsvc_NetrShareEnum_rep *rep = data;
    wait->finished = true;
    wait->status = status;
    if (status || !rep)
        return;
    struct srvsvc_SHARE_INFO_1_CONTAINER *c = &rep->ses.ShareInfo.Level1;
    for (u32 i = 0; c->Buffer && i < c->EntriesRead; i++) {
        struct srvsvc_SHARE_INFO_1 *s = &c->Buffer->share_info_1[i];
        const char *name = s->netname.utf8;
        /* The "special" bit alone doesn't hide a share: a Mac sets it on whole
           disks (Macintosh HD), which Finder shows. A name ending in $ is
           what really marks a hidden share (C$, ADMIN$). */
        if (!name || (s->type & 3) != SHARE_TYPE_DISKTREE)
            continue;
        usize n = strlen(name);
        if (n && name[n - 1] == '$')
            continue;
        wait->each(name, s->remark.utf8 ? s->remark.utf8 : "", wait->arg);
    }
    smb2_free_data(smb2, rep);
}

int gs_smb_shares(struct smb2_context *smb2, gs_smb_share_fn each, void *arg, char *why)
{
    struct share_wait wait = { false, 0, each, arg };
    int err = smb2_share_enum_async(smb2, SHARE_INFO_1, shares_came, &wait);
    if (err < 0)
        return failed(why, "can't list the shares", smb2, err);
    u64 start = gs_uptime();
    while (!wait.finished) {
        struct pollfd pfd = { smb2_get_fd(smb2), (short)smb2_which_events(smb2), 0 };
        if (poll(&pfd, 1, 1000) < 0)
            return failed(why, "can't list the shares", NULL, -errno);
        if (pfd.revents && smb2_service(smb2, pfd.revents) < 0)
            return failed(why, "can't list the shares", smb2, -EIO);
        if (!wait.finished && gs_uptime() - start > SMB_TIMEOUT * 1000) {
            snprintf(why, GS_SMB_WHY, "can't list the shares: no answer");
            return GS_ERR_IO;
        }
    }
    if (wait.status < 0)
        return failed(why, "can't list the shares", smb2, wait.status);
    return GS_OK;
}

int gs_smb_list(struct smb2_context *smb2, const char *path, gs_smb_item_fn each, void *arg,
                char *why)
{
    struct smb2dir *dir = smb2_opendir(smb2, path);
    if (!dir)
        return failed(why, "can't open the folder", smb2, 0);
    struct smb2dirent *ent;
    while ((ent = smb2_readdir(smb2, dir))) {
        if (strcmp(ent->name, ".") == 0 || strcmp(ent->name, "..") == 0)
            continue;
        struct gs_smb_item item = {
            ent->name,
            ent->st.smb2_type == SMB2_TYPE_DIRECTORY,
            ent->st.smb2_size,
            ent->st.smb2_mtime,
            ent->st.smb2_btime ? ent->st.smb2_btime : ent->st.smb2_ctime,
        };
        each(&item, arg);
    }
    smb2_closedir(smb2, dir);
    return GS_OK;
}

/* ---- Copying ---- */

static u32 piece_size(u32 most)
{
    return most && most < COPY_PIECE ? most : COPY_PIECE;
}

int gs_smb_get(struct smb2_context *smb2, const char *remote, const char *local,
               gs_smb_progress_fn done, void *arg, char *why)
{
    struct smb2_stat_64 st;
    if (smb2_stat(smb2, remote, &st) < 0)
        return failed(why, "can't find it", smb2, 0);
    if (st.smb2_type == SMB2_TYPE_DIRECTORY) {
        snprintf(why, GS_SMB_WHY, "it's a folder: copy the files in it one at a time");
        return GS_ERR_IS_FOLDER;
    }
    struct smb2fh *fh = smb2_open(smb2, remote, O_RDONLY);
    if (!fh)
        return failed(why, "can't open it", smb2, 0);
    u32 piece = piece_size(smb2_get_max_read_size(smb2));
    u8 *buf = malloc(piece);
    if (!buf) {
        smb2_close(smb2, fh);
        snprintf(why, GS_SMB_WHY, "not enough memory");
        return GS_ERR_NO_MEMORY;
    }
    /* Into a new file beside it first, so a copy that fails half way
     * leaves any file already there as it was. */
    struct gs_file_info info;
    char part[GS_PATH_MAX];
    bool replacing = gs_info(local, &info) == GS_OK;
    int fd = replacing && (info.flags & GS_FLAG_FOLDER) ? GS_ERR_IS_FOLDER : GS_OK;
    if (fd == GS_OK && snprintf(part, sizeof(part), "%s.part", local) >= (int)sizeof(part))
        fd = GS_ERR_BAD_NAME;
    if (fd == GS_OK) {
        gs_delete(part);                  /* one left by an earlier copy */
        fd = gs_create(part, NULL);
        if (fd == GS_OK)
            fd = gs_open(part, GS_OPEN_WRITE, NULL);
    }
    int result = GS_OK;
    if (fd < 0) {
        snprintf(why, GS_SMB_WHY, "can't save %s: %s", local, gs_error_text(fd));
        result = fd;
    }
    u64 total = st.smb2_size, got = 0;
    while (result == GS_OK) {
        int n = smb2_read(smb2, fh, buf, piece);
        if (n < 0) {
            result = failed(why, "can't read it", smb2, n);
            break;
        }
        if (n == 0)
            break;
        i64 w = gs_write(fd, buf, (u64)n);
        if (w != n) {
            snprintf(why, GS_SMB_WHY, "can't save %s: %s", local,
                     gs_error_text(w < 0 ? (int)w : GS_ERR_NO_SPACE));
            result = w < 0 ? (int)w : GS_ERR_NO_SPACE;
            break;
        }
        got += (u64)n;
        if (done && !done(got, total, arg)) {
            snprintf(why, GS_SMB_WHY, "stopped");
            result = GS_ERR_QUIT;
        }
    }
    if (fd >= 0) {
        int c = gs_close(fd);
        if (result == GS_OK && c < 0) {
            snprintf(why, GS_SMB_WHY, "can't save %s: %s", local, gs_error_text(c));
            result = c;
        }
        if (result == GS_OK && replacing && (c = gs_delete(local)) < 0) {
            snprintf(why, GS_SMB_WHY, "can't replace %s: %s", local, gs_error_text(c));
            result = c;
        }
        if (result == GS_OK && (c = gs_rename(part, local)) < 0) {
            snprintf(why, GS_SMB_WHY, "can't save %s: %s", local, gs_error_text(c));
            result = c;
        }
        if (result != GS_OK)
            gs_delete(part);
    }
    free(buf);
    smb2_close(smb2, fh);
    return result;
}

int gs_smb_put(struct smb2_context *smb2, const char *local, const char *remote,
               gs_smb_progress_fn done, void *arg, char *why)
{
    struct gs_file_info info;
    int err = gs_info(local, &info);
    if (err == GS_OK && (info.flags & GS_FLAG_FOLDER))
        err = GS_ERR_IS_FOLDER;
    int fd = err == GS_OK ? gs_open(local, GS_OPEN_READ, NULL) : err;
    if (fd < 0) {
        snprintf(why, GS_SMB_WHY, "can't open %s: %s", local, gs_error_text(fd));
        return fd;
    }
    struct smb2fh *fh = smb2_open(smb2, remote, O_WRONLY | O_CREAT | O_TRUNC);
    if (!fh) {
        gs_close(fd);
        return put_failed(why, "can't make it there", smb2, 0);
    }
    u32 piece = piece_size(smb2_get_max_write_size(smb2));
    u8 *buf = malloc(piece);
    int result = GS_OK;
    if (!buf) {
        snprintf(why, GS_SMB_WHY, "not enough memory");
        result = GS_ERR_NO_MEMORY;
    }
    u64 sent = 0;
    while (result == GS_OK) {
        i64 n = gs_read(fd, buf, piece);
        if (n < 0) {
            snprintf(why, GS_SMB_WHY, "can't read %s: %s", local, gs_error_text((int)n));
            result = (int)n;
            break;
        }
        if (n == 0)
            break;
        for (i64 at = 0; at < n && result == GS_OK;) {
            int w = smb2_write(smb2, fh, buf + at, (u32)(n - at));
            if (w <= 0)
                result = put_failed(why, "can't write it", smb2, w);
            else
                at += w;
        }
        sent += (u64)n;
        if (result == GS_OK && done && !done(sent, info.size, arg)) {
            snprintf(why, GS_SMB_WHY, "stopped");
            result = GS_ERR_QUIT;
        }
    }
    free(buf);
    gs_close(fd);
    if (smb2_close(smb2, fh) < 0 && result == GS_OK)
        result = failed(why, "can't finish it", smb2, 0);
    return result;
}

int gs_smb_delete(struct smb2_context *smb2, const char *remote, char *why)
{
    int err = smb2_unlink(smb2, remote);
    return err < 0 ? failed(why, "can't delete it", smb2, err) : GS_OK;
}
