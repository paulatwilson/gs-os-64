/* setjmp and longjmp for AArch64 (userland/lib/setjmp.S): the saved
 * registers x19-x30, sp and d8-d15. */
#ifndef GS_SETJMP_H
#define GS_SETJMP_H

typedef unsigned long jmp_buf[22];
typedef jmp_buf sigjmp_buf;

int  setjmp(jmp_buf env) __attribute__((returns_twice));
void longjmp(jmp_buf env, int value) __attribute__((noreturn));
#define sigsetjmp(env, save) setjmp(env)
#define siglongjmp(env, value) longjmp(env, value)

#endif
