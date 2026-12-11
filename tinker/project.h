/* Tinker projects (docs/workshop-spec.md, "The project folder").
 *
 * A project is a folder:
 *   project.info          the app's name, id, version, description...
 *   source/main.tnkr      the program, and Tinkle files in any subfolders
 *   assets/icon.svg       the app's icon
 *   assets/licences/      licence texts
 *   build/                made by the compiler
 *   .project-settings/    kept by Tinker Workshop
 *
 * This only works on text, never files, so the same code runs in GS/OS's
 * tinker and the Mac's tkbuild (one compiler, Paul's rule). The callers
 * read and write the files. */
#ifndef TINKER_PROJECT_H
#define TINKER_PROJECT_H

#include "tree.h"

#define TK_PROJECT_INFO      "project.info"
#define TK_PROJECT_SOURCE    "source"
#define TK_PROJECT_MAIN      "main"         /* source/main, a TNKR (main.tnkr on the Mac) */
#define TK_PROJECT_ICON      "assets/icon.svg"
#define TK_PROJECT_BUILD     "build"
#define TK_PROJECT_SETTINGS  ".project-settings"
#define TK_PROJECT_LICENCES  16             /* as GS_APP_LICENCES_MAX */

struct tk_licence {
    char name[96];
    char file[256];                         /* from the project's top: assets/licences/gsos64.txt */
};

struct tk_project {
    char name[64];                          /* the app's name, any case: Space Rocks */
    char id[17];                            /* 16 hex digits, made once by tinker init */
    unsigned major, minor, build;           /* version = 1.2.7 */
    char description[200];
    char copyright[200];
    struct tk_licence licence[TK_PROJECT_LICENCES];
    unsigned licence_count;                 /* up to the first gap, as package.info */
};

/* Reads project.info's text. NULL, or what's wrong with it (a fixed
 * message, or one in `why`). A missing version reads as 0.0.0. */
const char *tk_project_read(const char *text, usize len, struct tk_project *p, char *why, usize why_size);

enum tk_bump { TK_BUMP_NONE, TK_BUMP_BUILD, TK_BUMP_MINOR, TK_BUMP_MAJOR };

/* Major: x+1.0.0; minor: x.y+1.0; build: x.y.z+1. */
void tk_project_bump(struct tk_project *p, enum tk_bump how);

/* project.info's text again with its version line set to p's (added
 * after the id line if it had none), every other line kept as it was.
 * The length written, or 0 if it doesn't fit. */
usize tk_project_with_version(const char *text, usize len, const struct tk_project *p, char *out, usize size);

/* The built app's package.info (names-spec "package.info"). Licence N's
 * file becomes Licences/Licence N.txt, as mkvol licence names it. The
 * length written, or 0 if it doesn't fit. */
usize tk_project_package_info(const struct tk_project *p, const char *binary, char *out, usize size);

/* A new project's project.info. id: 16 hex digits made by the caller. */
usize tk_project_new_info(const char *name, const char *id, char *out, usize size);

/* Whether an import's name is one Tinker takes: names of files and
 * folders split by "/" (ship/ship), with no empty part, no "." or "..",
 * and not starting with "/". So an import can only look down, never up
 * or out of where it's looked for. */
bool tk_import_name_ok(const char *name);

#endif
