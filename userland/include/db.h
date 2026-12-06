/* Databases: files of records, each found by a key, like Btrieve.
 * The name lists are the first user. The file is plain text (see
 * common/include/gsdb.h for its layout); mkvol uses the same code.
 *
 *     int err;
 *     gs_db *db = gs_db_open("/Main Drive/System/Names", GS_DB_READ, &err);
 *     gs_db_record r;
 *     if (gs_db_find(db, "cat", &r) == GS_OK)
 *         ... r.field[0] is "cat", r.field[1] the next field ...
 *     for (int e = gs_db_first(db, &r); e == GS_OK; e = gs_db_next(db, &r))
 *         ... every record, in key order ...
 *     gs_db_close(db);
 *
 * A record's text belongs to the database: it stays valid until the
 * next change, or until the database is closed.
 *
 * Opening for writing: a missing file is fine (the database starts
 * empty). A file that couldn't be read properly is never saved over:
 * gs_db_open says GS_ERR_BAD_FILE, and the caller can delete it and
 * build it again.
 */
#ifndef DB_H
#define DB_H

#include "gs.h"
#include "gsdb.h"

typedef struct gs_db gs_db;
typedef struct gsdb_record gs_db_record;

#define GS_DB_READ   1
#define GS_DB_WRITE  2               /* changes are saved by gs_db_close */
#define GS_DB_MAX_FILE (4UL * 1024 * 1024)

/* NULL on failure, with the reason in *err (if err isn't NULL):
 * GS_ERR_NOT_FOUND (reading a missing file), GS_ERR_BAD_FILE (not a
 * database, or too big), GS_ERR_NO_MEMORY, or the file system's error. */
gs_db *gs_db_open(const char *path, int mode, int *err);
/* Saves first if opened for writing and changed. Returns the save's
 * result; the database is closed either way. */
int    gs_db_close(gs_db *db);
/* Save now, without closing. File type TXT. */
int    gs_db_save(gs_db *db);

usize  gs_db_count(gs_db *db);

/* Finding: GS_OK and the record, or GS_ERR_NOT_FOUND. Each one also sets
 * the place gs_db_next carries on from. */
int gs_db_find(gs_db *db, const char *key, gs_db_record *out);
int gs_db_find_nocase(gs_db *db, const char *key, gs_db_record *out);   /* any capitals */
/* The first record whose field n is exactly value; gs_db_find_next_field
 * gives the next one after the last record found. Slow (it reads every
 * record), which is fine for small lists. */
int gs_db_find_field(gs_db *db, int n, const char *value, gs_db_record *out);
int gs_db_find_next_field(gs_db *db, int n, const char *value, gs_db_record *out);

/* Walking in key order: GS_ERR_NOT_FOUND at the end. Adding or deleting
 * during a walk is fine: the walk carries on from where it was. */
int gs_db_first(gs_db *db, gs_db_record *out);
int gs_db_next(gs_db *db, gs_db_record *out);

/* Changing (GS_DB_WRITE only, else GS_ERR_DENIED).
 * add: GS_ERR_EXISTS if the key is taken (exactly; check other capitals
 *      with gs_db_find_nocase first if they matter).
 * update: replaces the record with the same key; GS_ERR_NOT_FOUND if none.
 * Both: GS_ERR_BAD_NAME for an empty key, more than GSDB_FIELDS_MAX
 * fields, or a record over GSDB_LINE_MAX characters. */
int gs_db_add(gs_db *db, const gs_db_record *r);
int gs_db_update(gs_db *db, const gs_db_record *r);
int gs_db_delete(gs_db *db, const char *key);

/* For library code that works on the records directly (names.c): the
 * records themselves. After changing them, call gs_db_changed so that
 * gs_db_close saves them; that also saves an unchanged database, to
 * bring its date up to date. */
struct gsdb *gs_db_data(gs_db *db);
void gs_db_changed(gs_db *db);

#endif
