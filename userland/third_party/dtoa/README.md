# dtoa.c

David M. Gay's `dtoa.c`, borrowed unchanged from https://netlib.org/fp/dtoa.c
(fetched 8 Dec 2026, 6,245 lines, sha256
ef79323711f162150ec377774320049f10733bd9bbdddcd4f1583e8c6ec25249).

It turns decimals into text and back exactly: `strtod`, and `dtoa` for the
digits behind libgs's `%e`, `%f` and `%g` and Tinker's printing of decimals.
Built into libgs with `-DIEEE_8087 -DLong=int` (see the Makefile).

Its licence, which must go with every copy and its documentation:

    The author of this software is David M. Gay.

    Copyright (c) 1991, 2000, 2001 by Lucent Technologies.

    Permission to use, copy, modify, and distribute this software for any
    purpose without fee is hereby granted, provided that this entire notice
    is included in all copies of any software which is or includes a copy
    or modification of this software and in all copies of the supporting
    documentation for such software.

    THIS SOFTWARE IS BEING PROVIDED "AS IS", WITHOUT ANY EXPRESS OR IMPLIED
    WARRANTY.  IN PARTICULAR, NEITHER THE AUTHOR NOR LUCENT MAKES ANY
    REPRESENTATION OR WARRANTY OF ANY KIND CONCERNING THE MERCHANTABILITY
    OF THIS SOFTWARE OR ITS FITNESS FOR ANY PARTICULAR PURPOSE.
