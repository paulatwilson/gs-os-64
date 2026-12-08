/* Network shares (SMB): GS/OS's glue over libsmb2, shared by the smb
 * command and Scout's Network view (docs/network-spec.md, step 4).
 * libsmb2 does the work; this signs in, lists shares and copies whole
 * files in and out, with GS/OS's own file calls on this side.
 *
 * Every call that can fail fills `why` with a sentence to show. */
#ifndef GS_SMB_H
#define GS_SMB_H

#include "gs.h"

struct smb2_context;

/* Where on the network: //[domain;][user@]server[/share[/path]]. An
 * "smb:" in front is fine. The server may be a name, 10.0.2.2, or [fec0::2]. */
struct gs_smb_where {
    char domain[64];
    char user[64];
    char server[256];
    char share[256];
    char path[1024];          /* inside the share, '/' between names, no '/' at either end */
};

#define GS_SMB_WHY 200        /* room for a reason */

int gs_smb_parse(const char *text, struct gs_smb_where *where, char *why);

/* Signs in to the server, and to the share if `where` names one (to list
 * the shares, it needs none). No user: the signed-in person's name. An
 * empty password asks the server for its guest access. NULL on failure. */
struct smb2_context *gs_smb_connect(const struct gs_smb_where *where, const char *password,
                                    char *why);
void gs_smb_disconnect(struct smb2_context *smb2);

/* The server's shares: folders only, not hidden ones (ending in $). */
typedef void (*gs_smb_share_fn)(const char *name, const char *remark, void *arg);
int gs_smb_shares(struct smb2_context *smb2, gs_smb_share_fn each, void *arg, char *why);

/* A folder in the share ("" for its top). Each item once; not . or .. */
struct gs_smb_item {
    const char *name;
    bool folder;
    u64  size;
    u64  modified, created;   /* seconds since 1970 */
};
typedef void (*gs_smb_item_fn)(const struct gs_smb_item *item, void *arg);
int gs_smb_list(struct smb2_context *smb2, const char *path, gs_smb_item_fn each, void *arg,
                char *why);

/* Copying whole files: from the share to a GS/OS path, and back. `done`
 * hears how far it's got (may be NULL); returning false stops the copy. */
typedef bool (*gs_smb_progress_fn)(u64 done, u64 total, void *arg);
int gs_smb_get(struct smb2_context *smb2, const char *remote, const char *local,
               gs_smb_progress_fn done, void *arg, char *why);
int gs_smb_put(struct smb2_context *smb2, const char *local, const char *remote,
               gs_smb_progress_fn done, void *arg, char *why);

/* Deleting one file (not a folder) from the share. */
int gs_smb_delete(struct smb2_context *smb2, const char *remote, char *why);

#endif
