/* Standard types, for outside code we borrow. */
#ifndef GS_SYS_TYPES_H
#define GS_SYS_TYPES_H

#ifndef GS_SIZE_T
#define GS_SIZE_T
typedef __SIZE_TYPE__ size_t;
#endif
typedef long          ssize_t;
typedef long          off_t;
typedef long long     time_t;
typedef long          suseconds_t;
typedef int           pid_t;
typedef unsigned int  uid_t;
typedef unsigned int  gid_t;
typedef unsigned int  mode_t;

#endif
