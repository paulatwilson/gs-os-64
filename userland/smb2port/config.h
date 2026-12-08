/* libsmb2's settings for GS/OS 64 (docs/network-spec.md, step 4).
 * libsmb2 itself is borrowed, unchanged, in userland/third_party/libsmb2.
 * This file stands in for the config.h its configure script would make,
 * like include/picow/config.h does for the Pico W on lwIP. GS/OS has the
 * usual headers (userland/include), with libgs behind them. */
#ifndef GS_LIBSMB2_CONFIG_H
#define GS_LIBSMB2_CONFIG_H

#define HAVE_ARPA_INET_H      1
#define HAVE_ERRNO_H          1
#define HAVE_FCNTL_H          1
#define HAVE_NETDB_H          1
#define HAVE_NETINET_IN_H     1
#define HAVE_NETINET_TCP_H    1
#define HAVE_POLL_H           1
#define HAVE_SOCKADDR_STORAGE 1
#define HAVE_STDINT_H         1
#define HAVE_STDIO_H          1
#define HAVE_STDLIB_H         1
#define HAVE_STRING_H         1
#define HAVE_STRINGS_H        1
#define HAVE_SYS_SOCKET_H     1
#define HAVE_SYS_STAT_H       1
#define HAVE_SYS_TIME_H       1
#define HAVE_SYS_TYPES_H      1
#define HAVE_SYS_UIO_H        1
#define HAVE_TIME_H           1
#define HAVE_UNISTD_H         1

#define HAVE_LINGER           1   /* struct linger is in sys/socket.h */

/* Close sockets the normal way (no SO_LINGER reset). */
#define CONFIGURE_OPTION_TCP_LINGER 1

/* libsmb2's build marks unused things with _U_. */
#define _U_ __attribute__((unused))

/* Not here: Kerberos (sign-in is NTLMv2) and sa_len in sockaddr. */

#define PACKAGE         "libsmb2"
#define PACKAGE_NAME    "libsmb2"
#define PACKAGE_VERSION "6.0.0"
#define VERSION         "6.0.0"
#define STDC_HEADERS    1

#endif
