/* What musl's text code (userland/third_party/musl-text) wants from musl's
 * own features.h: hidden for names that stay inside libgs, and weak_alias. */
#ifndef GS_MUSLPORT_FEATURES_H
#define GS_MUSLPORT_FEATURES_H

#define hidden __attribute__((__visibility__("hidden")))
#define weak __attribute__((__weak__))
#define weak_alias(old, new) extern __typeof(old) new __attribute__((__weak__, __alias__(#old)))

#endif
