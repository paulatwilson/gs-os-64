# GS/OS 64: notices

GS/OS 64 is written by Nibble.

    Required Notice: Copyright (c) 2026 Nibble (https://github.com/paulatwilson/gs-os-64)

It is free to use, study, change and share for non-commercial purposes,
under the PolyForm Noncommercial License 1.0.0 (LICENSE.md,
https://polyformproject.org/licenses/noncommercial/1.0.0). For commercial
use, please get in touch.

GS/OS 64 includes code written by other people, under their own
licences. Their notices follow. The full texts of the Apache License 2.0,
the GNU Lesser General Public License 2.1, the GNU General Public License
2 (NetSurf's) and utf8proc's licence come after this file on the disk
(System/Licences.txt), and are in the source beside each library.
Each library's source, with any changes made for GS/OS 64, is in
userland/third_party or at the location given in its notice.

The fonts, pictures, sounds and music are GS/OS 64's own.

----------------------------------------------------------------------

## lwIP 2.2.1 (networking)

https://savannah.nongnu.org/projects/lwip/

    Copyright (c) 2001, 2002 Swedish Institute of Computer Science.
    All rights reserved.

    Redistribution and use in source and binary forms, with or without
    modification, are permitted provided that the following conditions
    are met:

    1. Redistributions of source code must retain the above copyright
       notice, this list of conditions and the following disclaimer.
    2. Redistributions in binary form must reproduce the above copyright
       notice, this list of conditions and the following disclaimer in
       the documentation and/or other materials provided with the
       distribution.
    3. The name of the author may not be used to endorse or promote
       products derived from this software without specific prior
       written permission.

    THIS SOFTWARE IS PROVIDED BY THE AUTHOR ``AS IS'' AND ANY EXPRESS OR
    IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE IMPLIED
    WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE
    ARE DISCLAIMED. IN NO EVENT SHALL THE AUTHOR BE LIABLE FOR ANY
    DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL
    DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE
    GOODS OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS
    INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER
    IN CONTRACT, STRICT LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR
    OTHERWISE) ARISING IN ANY WAY OUT OF THE USE OF THIS SOFTWARE, EVEN
    IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.

## Mbed TLS 3.6.8 (secure connections, HTTPS)

https://github.com/Mbed-TLS/mbedtls

    Copyright The Mbed TLS Contributors

    Licensed under the Apache License, Version 2.0 (the "License"); you
    may not use this file except in compliance with the License. You may
    obtain a copy of the License at
    http://www.apache.org/licenses/LICENSE-2.0

    Unless required by applicable law or agreed to in writing, software
    distributed under the License is distributed on an "AS IS" BASIS,
    WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or
    implied. See the License for the specific language governing
    permissions and limitations under the License.

Mbed TLS is offered under Apache 2.0 or GPL 2.0 or later; GS/OS 64 takes
it under Apache 2.0.

## libsmb2 (network drives)

https://github.com/sahlberg/libsmb2

    Copyright (C) 2016-2020 Ronnie Sahlberg, and its other authors.

    This library is free software; you can redistribute it and/or modify
    it under the terms of the GNU Lesser General Public License as
    published by the Free Software Foundation; either version 2.1 of the
    License, or (at your option) any later version.

    This library is distributed in the hope that it will be useful, but
    WITHOUT ANY WARRANTY; without even the implied warranty of
    MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the GNU
    Lesser General Public License for more details.

Its source, and GS/OS 64's glue for it (userland/smb2port), are in the
GS/OS 64 source, so it can be changed and the programs that use it built
again.

## libhubbub 0.3.8 and libparserutils 0.2.5 (reading web pages)

https://www.netsurf-browser.org/projects/hubbub/

    Copyright (C) 2007 J-M Bell (libhubbub)
    Copyright (C) 2007-8 J-M Bell (libparserutils)

    Permission is hereby granted, free of charge, to any person obtaining
    a copy of this software and associated documentation files (the
    "Software"), to deal in the Software without restriction, including
    without limitation the rights to use, copy, modify, merge, publish,
    distribute, sublicense, and/or sell copies of the Software, and to
    permit persons to whom the Software is furnished to do so, subject to
    the following conditions:

      * The above copyright notice and this permission notice shall be
        included in all copies or substantial portions of the Software.

    THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND,
    EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF
    MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND
    NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS
    BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN
    ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN
    CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
    SOFTWARE.

## Beagle, the web browser, and NetSurf 3.11 (showing web pages)

https://www.netsurf-browser.org/

Beagle (Apps/Beagle) is built on the NetSurf web browser, which is under
the GNU General Public License version 2:

    NetSurf is free software; you can redistribute it and/or modify
    it under the terms of the GNU General Public License as published by
    the Free Software Foundation; version 2 of the License.

So Beagle is released under the GNU General Public License version 2 as
well. That covers Beagle's own code (userland/apps/browser.c,
userland/web and Beagle's NetSurf frontend) and NetSurf's; the rest of
GS/OS 64 keeps its own licence. NetSurf's licence, with its full GPL 2
text, comes after this file on the disk. Its source, with any changes
made for GS/OS 64, is in userland/third_party/netsurf (the release is at
https://download.netsurf-browser.org/netsurf/releases/source/), and
Beagle's source is in the GS/OS 64 source, so anyone with Beagle can
get, change and rebuild it.

## NetSurf's libraries: libwapcaplet 0.4.3, libcss 0.9.2, libdom 0.4.2, libnsutils 0.1.1, libnsgif 1.0.0, libnsbmp 0.1.7 (web pages and their pictures)

https://www.netsurf-browser.org/projects/

    Copyright 2009 The NetSurf Browser Project (libwapcaplet)
    Copyright (C) 2007 J-M Bell (libcss, libdom)
    Copyright 2014 Vincent Sanders (libnsutils)
    Copyright (C) 2004 Richard Wilson, (C) 2008 Sean Fox,
      (C) 2013-2021 Michael Drake (libnsgif)
    Copyright (C) 2006 Richard Wilson, (C) 2008 Sean Fox (libnsbmp)

    Permission is hereby granted, free of charge, to any person obtaining a copy
    of this software and associated documentation files (the "Software"), to deal
    in the Software without restriction, including without limitation the rights
    to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
    copies of the Software, and to permit persons to whom the Software is
    furnished to do so, subject to the following conditions:

      * The above copyright notice and this permission notice shall be included in
        all copies or substantial portions of the Software.

    THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
    IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
    FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT.  IN NO EVENT SHALL THE
    AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
    LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
    OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN
    THE SOFTWARE.

## curl 8.23.0 (Beagle's fetching of web pages)

https://curl.se/

    Copyright (c) 1996 - 2026, Daniel Stenberg, <daniel@haxx.se>, and many
    contributors, see the THANKS file.

    All rights reserved.

    Permission to use, copy, modify, and distribute this software for any purpose
    with or without fee is hereby granted, provided that the above copyright
    notice and this permission notice appear in all copies.

    THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
    IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
    FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT OF THIRD PARTY RIGHTS. IN
    NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM,
    DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR
    OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE
    OR OTHER DEALINGS IN THE SOFTWARE.

    Except as contained in this notice, the name of a copyright holder shall not
    be used in advertising or otherwise to promote the sale, use or other dealings
    in this Software without prior written authorization of the copyright holder.

## utf8proc 2.4.0 (Unicode for web pages)

https://github.com/JuliaStrings/utf8proc

    Copyright (c) 2014-2019 by Steven G. Johnson, Jiahao Chen, Tony
    Kelman, Jonas Fonseca, and other contributors.
    Copyright (c) 2009, 2013 Public Software Group e. V., Berlin, Germany.
    Copyright (c) 1991-2007 Unicode, Inc.

Under the MIT licence and the Unicode data licence; the full text comes
after this file on the disk.

## dtoa.c (exact decimals)

https://netlib.org/fp/dtoa.c

    The author of this software is David M. Gay.

    Copyright (c) 1991, 2000, 2001 by Lucent Technologies.

    Permission to use, copy, modify, and distribute this software for any
    purpose without fee is hereby granted, provided that this entire
    notice is included in all copies of any software which is or
    includes a copy or modification of this software and in all copies
    of the supporting documentation for such software.

    THIS SOFTWARE IS BEING PROVIDED "AS IS", WITHOUT ANY EXPRESS OR
    IMPLIED WARRANTY. IN PARTICULAR, NEITHER THE AUTHOR NOR LUCENT MAKES
    ANY REPRESENTATION OR WARRANTY OF ANY KIND CONCERNING THE
    MERCHANTABILITY OF THIS SOFTWARE OR ITS FITNESS FOR ANY PARTICULAR
    PURPOSE.

## musl's maths (sin, cos, log, exp, pow and the rest)

https://musl.libc.org, in userland/third_party/musl-math

    Copyright (c) 2005-2020 Rich Felker, et al.

    Permission is hereby granted, free of charge, to any person obtaining
    a copy of this software and associated documentation files (the
    "Software"), to deal in the Software without restriction, including
    without limitation the rights to use, copy, modify, merge, publish,
    distribute, sublicense, and/or sell copies of the Software, and to
    permit persons to whom the Software is furnished to do so, subject to
    the following conditions:

    The above copyright notice and this permission notice shall be
    included in all copies or substantial portions of the Software.

    THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND,
    EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF
    MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT.
    IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY
    CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT,
    TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE
    SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE.

Parts of it carry these notices too:

    Copyright (C) 1993 by Sun Microsystems, Inc. All rights reserved.
    Copyright 2004 Sun Microsystems, Inc. All Rights Reserved.

    Developed at SunSoft, a Sun Microsystems, Inc. business.
    Permission to use, copy, modify, and distribute this
    software is freely granted, provided that this notice
    is preserved.

    Copyright (c) 2018, Arm Limited.
    SPDX-License-Identifier: MIT (the same terms as above)

## jsbasic (GS BASIC)

GS BASIC is ported to C from jsbasic, Joshua Bell's Applesoft BASIC in
JavaScript, and changed for GS/OS 64 (2026).

https://github.com/inexorabletash/jsbasic

    Copyright (C) 2009-2013 Joshua Bell

    Licensed under the Apache License, Version 2.0 (the "License"); you
    may not use this file except in compliance with the License. You may
    obtain a copy of the License at
    http://www.apache.org/licenses/LICENSE-2.0

    Unless required by applicable law or agreed to in writing, software
    distributed under the License is distributed on an "AS IS" BASIS,
    WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or
    implied. See the License for the specific language governing
    permissions and limitations under the License.

## Britfone 3.0.1 (VoxBox's word list: how British English says 15,000 words)

By Jose Llarena: https://github.com/JoseLlarena/Britfone. In
`userland/third_party/britfone`; `tools/voxbox/words.py` makes
`System/VoxBox/Words` from it.

    The MIT License (MIT)

    Copyright (c) by 2017 Jose Llarena

    Permission is hereby granted, free of charge, to any person obtaining a copy of
    this software and associated documentation files (the "Software"), to deal in
    the Software without restriction, including without limitation the rights to
    use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of
    the Software, and to permit persons to whom the Software is furnished to do so,
    subject to the following conditions:

    The above copyright notice and this permission notice shall be included in all
    copies or substantial portions of the Software.

    THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
    IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS
    FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR
    COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER
    IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN
    CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE.

## llama2.c (brain inference)

https://github.com/karpathy/llama2.c, commit
`350e04fe35433e6d2941dce5a1f53308f87058eb`. The inference code is in
`tools/brain/llama2c/`.

    MIT License

    Copyright (c) 2023 Andrej

    Permission is hereby granted, free of charge, to any person obtaining a copy
    of this software and associated documentation files (the "Software"), to deal
    in the Software without restriction, including without limitation the rights
    to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
    copies of the Software, and to permit persons to whom the Software is
    furnished to do so, subject to the following conditions:

    The above copyright notice and this permission notice shall be included in all
    copies or substantial portions of the Software.

    THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
    IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
    FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
    AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
    LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
    OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
    SOFTWARE.

----------------------------------------------------------------------

## Public domain, with thanks

No notice is needed for these, but they deserve the credit:

- stb_truetype 1.28, by Sean Barrett (reading fonts):
  https://github.com/nothings/stb
- mdns, by Mattias Jansson (finding computers on the network):
  https://github.com/mjansson/mdns
