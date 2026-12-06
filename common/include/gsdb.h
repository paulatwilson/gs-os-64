/* A small database: records found by a key, kept sorted. Shared by libgs
 * (userland/include/db.h, which reads and saves the file) and mkvol.
 *
 * The file is plain text, so it can be read with `type`:
 *
 *     # GS/OS 64 database: one record per line, fields between tabs
 *     cat	alias	3f2a9c1e4b05d881	/Main Drive/System/Commands/catalog
 *     catalog	name	3f2a9c1e4b05d881	/Main Drive/System/Commands/catalog
 *
 * - The first field is the key. Keys are unique and never empty.
 * - Records are sorted by key, ignoring capitals first, so "Cat" sits
 *   next to "cat" (then by exact bytes, so "Cat" comes first).
 * - Tabs, newlines and backslashes inside a field are written as \t, \n
 *   and \\, so any text can be stored.
 * - Lines starting with # and blank lines are skipped when reading.
 *
 * It's a sorted list for now: about 100 records read whole is quick. It
 * could become a B-tree later without changing the calls. */
#ifndef GSDB_H
#define GSDB_H

#include "types.h"

#define GSDB_FIELDS_MAX 12        /* fields in one record */
#define GSDB_LINE_MAX   4096      /* longest record, as written */

/* A record: field[0] is the key. When read from a database, the text
 * belongs to it and stays valid until the next change. */
struct gsdb_record {
    int count;
    const char *field[GSDB_FIELDS_MAX];
};

struct gsdb_rec;                  /* one stored record (gsdb.c) */

struct gsdb {
    struct gsdb_rec **recs;       /* sorted by key */
    usize count, room;
};

void gsdb_init(struct gsdb *db);
void gsdb_free(struct gsdb *db);

/* Read a file's text into an empty database. GS_ERR_BAD_FILE if a line
 * is too long or has too many fields, has no key, or a key is repeated;
 * GS_ERR_NO_MEMORY. On an error the database is left empty. */
int  gsdb_parse(struct gsdb *db, const char *text, usize len);
/* The file's text, made with malloc (free it). NULL if memory ran out. */
char *gsdb_text(const struct gsdb *db, usize *len);

/* Finding: each returns the record's place (0 to count - 1), or -1. */
i64  gsdb_find(const struct gsdb *db, const char *key);         /* exact */
i64  gsdb_find_nocase(const struct gsdb *db, const char *key);  /* any capitals */
/* The first record from place `from` on whose field n is exactly value. */
i64  gsdb_find_field(const struct gsdb *db, int n, const char *value, usize from);
void gsdb_get(const struct gsdb *db, usize place, struct gsdb_record *out);

/* Changing. Add: GS_ERR_EXISTS if the key is taken. Replace: the record
 * with the same key, GS_ERR_NOT_FOUND if none. Both: GS_ERR_BAD_NAME for
 * no key, no fields or too many, or a record too long; GS_ERR_NO_MEMORY.
 * On success *place (if not NULL) says where it went. */
int  gsdb_add(struct gsdb *db, const struct gsdb_record *r, usize *place);
int  gsdb_replace(struct gsdb *db, const struct gsdb_record *r, usize *place);
void gsdb_remove(struct gsdb *db, usize place);

#endif
