/* Databases: the file side. The records themselves are kept by
 * common/gsdb.c, which mkvol shares. See db.h. */

#include "db.h"

struct gs_db {
    struct gsdb data;
    int mode;
    bool changed;
    usize next;                 /* where gs_db_next carries on from */
    char path[512];
};

static int read_all(const char *path, char **text, usize *len)
{
    int fd = gs_open(path, GS_OPEN_READ, NULL);
    if (fd < 0)
        return fd;
    struct gs_file_info info;
    int err = gs_info(path, &info);
    if (!err && info.size > GS_DB_MAX_FILE)
        err = GS_ERR_BAD_FILE;
    char *buf = err ? NULL : malloc(info.size + 1);
    if (!err && !buf)
        err = GS_ERR_NO_MEMORY;
    usize got = 0;
    while (!err) {
        i64 n = gs_read(fd, buf + got, info.size + 1 - got);
        if (n < 0)
            err = (int)n;
        else if (n == 0)
            break;
        else if ((got += (usize)n) > info.size)
            err = GS_ERR_BAD_FILE;          /* it grew while we read it */
    }
    gs_close(fd);
    for (usize i = 0; !err && i < got; i++)
        if (buf[i] == '\0')
            err = GS_ERR_BAD_FILE;          /* not text */
    if (err) {
        free(buf);
        return err;
    }
    *text = buf;
    *len = got;
    return GS_OK;
}

gs_db *gs_db_open(const char *path, int mode, int *err)
{
    int e = GS_OK;
    gs_db *db = NULL;
    if ((mode != GS_DB_READ && mode != GS_DB_WRITE) || strlen(path) >= sizeof(db->path)) {
        e = GS_ERR_BAD_CALL;
        goto out;
    }
    db = calloc(1, sizeof(*db));
    if (!db) {
        e = GS_ERR_NO_MEMORY;
        goto out;
    }
    gsdb_init(&db->data);
    db->mode = mode;
    strlcpy(db->path, path, sizeof(db->path));

    char *text;
    usize len;
    e = read_all(path, &text, &len);
    if (e == GS_ERR_NOT_FOUND && mode == GS_DB_WRITE) {
        e = GS_OK;                          /* a new database */
        db->changed = true;
    } else if (e == GS_OK) {
        e = gsdb_parse(&db->data, text, len);
        free(text);
    }
out:
    if (e && db) {
        gsdb_free(&db->data);
        free(db);
        db = NULL;
    }
    if (err)
        *err = e;
    return db;
}

int gs_db_save(gs_db *db)
{
    if (!db || db->mode != GS_DB_WRITE)
        return GS_ERR_DENIED;
    usize len;
    char *text = gsdb_text(&db->data, &len);
    if (!text)
        return GS_ERR_NO_MEMORY;
    /* One write: GS_OPEN_WRITE replaces the contents when it's closed. */
    int fd = gs_open(db->path, GS_OPEN_WRITE, "TXT");
    int err = fd < 0 ? fd : GS_OK;
    if (!err && gs_write(fd, text, len) != (i64)len)
        err = GS_ERR_IO;
    if (fd >= 0) {
        int close_err = gs_close(fd);
        if (!err)
            err = close_err;
    }
    free(text);
    if (!err)
        db->changed = false;
    return err;
}

int gs_db_close(gs_db *db)
{
    if (!db)
        return GS_ERR_BAD_CALL;
    int err = db->mode == GS_DB_WRITE && db->changed ? gs_db_save(db) : GS_OK;
    gsdb_free(&db->data);
    free(db);
    return err;
}

usize gs_db_count(gs_db *db) { return db ? db->data.count : 0; }

struct gsdb *gs_db_data(gs_db *db) { return &db->data; }

void gs_db_changed(gs_db *db)
{
    if (db->mode == GS_DB_WRITE)
        db->changed = true;
    db->next = 0;                       /* the records may have moved */
}

/* Hand out the record at place `at`, and carry on after it next time. */
static int give(gs_db *db, i64 at, gs_db_record *out)
{
    if (at < 0 || (usize)at >= db->data.count)
        return GS_ERR_NOT_FOUND;
    gsdb_get(&db->data, (usize)at, out);
    db->next = (usize)at + 1;
    return GS_OK;
}

int gs_db_find(gs_db *db, const char *key, gs_db_record *out)
{
    return give(db, gsdb_find(&db->data, key), out);
}

int gs_db_find_nocase(gs_db *db, const char *key, gs_db_record *out)
{
    return give(db, gsdb_find_nocase(&db->data, key), out);
}

int gs_db_find_field(gs_db *db, int n, const char *value, gs_db_record *out)
{
    return give(db, gsdb_find_field(&db->data, n, value, 0), out);
}

int gs_db_find_next_field(gs_db *db, int n, const char *value, gs_db_record *out)
{
    return give(db, gsdb_find_field(&db->data, n, value, db->next), out);
}

int gs_db_first(gs_db *db, gs_db_record *out) { return give(db, 0, out); }

int gs_db_next(gs_db *db, gs_db_record *out) { return give(db, (i64)db->next, out); }

int gs_db_add(gs_db *db, const gs_db_record *r)
{
    if (db->mode != GS_DB_WRITE)
        return GS_ERR_DENIED;
    usize at;
    int err = gsdb_add(&db->data, r, &at);
    if (err)
        return err;
    if (at < db->next)
        db->next++;                         /* keep a walk in step */
    db->changed = true;
    return GS_OK;
}

int gs_db_update(gs_db *db, const gs_db_record *r)
{
    if (db->mode != GS_DB_WRITE)
        return GS_ERR_DENIED;
    int err = gsdb_replace(&db->data, r, NULL);
    if (!err)
        db->changed = true;
    return err;
}

int gs_db_delete(gs_db *db, const char *key)
{
    if (db->mode != GS_DB_WRITE)
        return GS_ERR_DENIED;
    i64 at = gsdb_find(&db->data, key);
    if (at < 0)
        return GS_ERR_NOT_FOUND;
    gsdb_remove(&db->data, (usize)at);
    if ((usize)at < db->next)
        db->next--;                         /* keep a walk in step */
    db->changed = true;
    return GS_OK;
}
