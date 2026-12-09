/* What this system is, for code we borrow (NetSurf's about pages). */
#ifndef GS_SYS_UTSNAME_H
#define GS_SYS_UTSNAME_H

struct utsname {
    char sysname[65], nodename[65], release[65], version[65], machine[65];
};
int uname(struct utsname *out);

#endif
