/* Signals, under the usual names, for code we borrow. GS/OS has no
 * signals: signal() records nothing and nothing is ever delivered. */
#ifndef GS_SIGNAL_H
#define GS_SIGNAL_H

typedef void (*sighandler_t)(int);
typedef int sig_atomic_t;

#define SIG_DFL ((sighandler_t)0)
#define SIG_IGN ((sighandler_t)1)
#define SIG_ERR ((sighandler_t)-1)

#define SIGINT   2
#define SIGABRT  6
#define SIGALRM 14
#define SIGPIPE 13
#define SIGTERM 15

sighandler_t signal(int sig, sighandler_t handler);

#endif
