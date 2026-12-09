/* curl's settings for GS/OS 64 (Beagle, step 3).
 * curl itself is borrowed, unchanged, in userland/third_party/curl.
 * This file stands in for the curl_config.h its configure script would
 * make. GS/OS has the usual headers (userland/include), with libgs behind
 * them, and Mbed TLS 3.6 (userland/web/tls_config.h) for HTTPS.
 *
 * Kept: HTTP and HTTPS, basic and digest sign-in, MIME forms (NetSurf
 * posts files with them), the headers API. Names are looked up with the
 * plain synchronous getaddrinfo: no threads, no c-ares.
 * gzip and deflate come from zlib (userland/third_party/zlib). */
#ifndef GS_CURL_CONFIG_H
#define GS_CURL_CONFIG_H

#define CURL_OS "aarch64-gsos"

/* Only HTTP and HTTPS. */
#define CURL_DISABLE_DICT       1
#define CURL_DISABLE_FILE       1
#define CURL_DISABLE_FTP        1
#define CURL_DISABLE_GOPHER     1
#define CURL_DISABLE_IMAP       1
#define CURL_DISABLE_IPFS       1
#define CURL_DISABLE_LDAP       1
#define CURL_DISABLE_LDAPS      1
#define CURL_DISABLE_MQTT       1
#define CURL_DISABLE_POP3       1
#define CURL_DISABLE_RTSP       1
#define CURL_DISABLE_SMTP       1
#define CURL_DISABLE_TELNET     1
#define CURL_DISABLE_TFTP       1
#define CURL_DISABLE_WEBSOCKETS 1

/* NetSurf keeps its own cookies, its own history and no proxy yet. */
#define CURL_DISABLE_ALTSVC     1
#define CURL_DISABLE_AWS        1
#define CURL_DISABLE_COOKIES    1
#define CURL_DISABLE_DOH        1
#define CURL_DISABLE_HSTS       1
#define CURL_DISABLE_HTTPSIG    1
#define CURL_DISABLE_KERBEROS_AUTH 1
#define CURL_DISABLE_NEGOTIATE_AUTH 1
#define CURL_DISABLE_NETRC      1
#define CURL_DISABLE_PROGRESS_METER 1
#define CURL_DISABLE_PROXY      1
#define CURL_DISABLE_SOCKETPAIR 1
#define CURL_DISABLE_CA_SEARCH  1
#define CURL_DISABLE_LIBCURL_OPTION 1

/* HTTPS on Mbed TLS. The trusted roots come from the program
 * (CURLOPT_CAINFO_BLOB), so there is no bundle file. */
#define USE_MBEDTLS 1

#define HAVE_ARPA_INET_H        1
#define HAVE_FCNTL_H            1
#define HAVE_INTTYPES_H         1
#define HAVE_NETDB_H            1
#define HAVE_NETINET_IN_H       1
#define HAVE_NETINET_TCP_H      1
#define HAVE_POLL_H             1
#define HAVE_STDBOOL_H          1
#define HAVE_STDINT_H           1
#define HAVE_STDIO_H            1
#define HAVE_STDLIB_H           1
#define HAVE_STRING_H           1
#define HAVE_STRINGS_H          1
#define HAVE_SYS_SELECT_H       1
#define HAVE_SYS_SOCKET_H       1
#define HAVE_SYS_STAT_H         1
#define HAVE_SYS_TYPES_H        1
#define HAVE_UNISTD_H           1
#define STDC_HEADERS            1

#define HAVE_BOOL_T             1
#define HAVE_FCNTL              1
#define HAVE_FCNTL_O_NONBLOCK   1
#define HAVE_FREEADDRINFO       1
#define HAVE_GETADDRINFO        1
#define HAVE_GETADDRINFO_THREADSAFE 1  /* no threads, so always safe */
#define HAVE_GETHOSTNAME        1
#define HAVE_GETPEERNAME        1
#define HAVE_GETSOCKNAME        1
#define HAVE_GETTIMEOFDAY       1
#define HAVE_CLOCK_GETTIME_MONOTONIC 1
#define HAVE_LIBZ               1
#define HAVE_ZLIB_H             1
#define HAVE_POLL               1
#define HAVE_RECV               1
#define HAVE_SA_FAMILY_T        1
#define HAVE_SEND               1
#define HAVE_SOCKET             1
#define HAVE_STRCASECMP         1
#define HAVE_STRUCT_SOCKADDR_STORAGE 1
#define HAVE_STRUCT_TIMEVAL     1
#define HAVE_SUSECONDS_T        1

#define GETHOSTNAME_TYPE_ARG2 size_t

#define SIZEOF_INT        4
#define SIZEOF_LONG       8
#define SIZEOF_OFF_T      8
#define SIZEOF_SIZE_T     8
#define SIZEOF_TIME_T     8
#define SIZEOF_CURL_OFF_T 8
#define SIZEOF_CURL_SOCKET_T 4

#define PACKAGE         "curl"
#define PACKAGE_NAME    "curl"
#define PACKAGE_VERSION "8.23.0"
#define VERSION         "8.23.0"

#endif
