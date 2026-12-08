# Networking

Designed and built 8 Dec 2026. Status: steps 1 to 3 built and tested in QEMU (the card, TCP/IP, programs using it). Step 4, network shares (SMB), is built; its test against a real file server is still to do.

## Paul's choices

1. **TCP/IP runs outside the kernel**, in a system program called `netserver`. This is the Minix and QNX way, not the Linux, macOS and Windows way.
   - The kernel only moves raw Ethernet frames.
   - A bug in TCP/IP can't take the computer down. netserver just stops, and init starts it again.
   - The kernel stays small.
   - The cost is a little speed, which you don't notice for files (about 21 MB a second in QEMU).
2. **Don't reinvent the wheel.** We borrow proven code and write only the glue.
   - **lwIP** for TCP/IP (BSD licence).
   - **libsmb2** for network shares (step 4).
   - Apps use the **standard sockets calls** that macOS and Linux use, so other borrowed code (curl, ssh) ports easily.
3. **Shares are SMB**, so GS/OS can open normal Mac File Sharing, Windows and NAS shares with nothing extra to install.

## How it fits together

```
 app (fetch, ping, Scout...)
   |  socket, connect, send, recv, getaddrinfo, poll      libgs: userland/lib/net.c
   |  letterbox "netserver" + one share per app
 netserver (system program, System/Startup)               userland/system/netserver*
   |  lwIP: Ethernet, ARP, IPv4, DHCP, IPv6, SLAAC, DHCPv6, ICMP, UDP, TCP, DNS
   |  GS_CALL_NET: raw frames                             kernel/core/net.c
 kernel
   |  hal_net_*                                           kernel/hal/qemu-virt/net.c
 network card (virtio-net in QEMU; the Pi 400's Ethernet later)
```

## Step 1: the card and the kernel's gate

- **Driver:** `kernel/hal/qemu-virt/net.c`, virtio-net.
  - 64 receive buffers and 32 send buffers, kept in the driver itself (the boot loader links it too).
  - No offloads: lwIP does the checksums.
  - The interrupt rings netserver's bell.
- **Hardware layer:** `hal_net_*` in `kernel/include/hal.h`. The Pi 400 gets its own driver behind the same calls.
- **The gate** is `GS_CALL_NET` (53), in `kernel/core/net.c`, and works like the keyboard's.
  - One system program at a time opens the card (`GS_NET_OPEN`).
  - It sends frames, collects them (`GS_NET_RECEIVE` never waits) and gives the card a bell to ring.
  - Frames that come while nobody has the card open are dropped and counted.
  - Anyone may ask `GS_NET_INFO`: the card's address and its counts, for the Activity tab later.
- **QEMU:** the Makefile's `NET` picks how the card reaches the world.

| `NET=`    | What you get |
| --------- | ------------ |
| `user` (the default) | QEMU's own small network, with no set-up. GS/OS is 10.0.2.15 and fec0::5054:ff:fe12:3456. The Mac is 10.0.2.2 and fec0::2; QEMU's name server is 10.0.2.3 and fec0::3. GS/OS can reach the Mac and the internet, but nothing can reach GS/OS. |
| `shared`  | The Mac's vmnet. GS/OS gets an address from the Mac and the Mac can reach it. Needs `sudo`. |
| `bridged` | vmnet on the Mac's Wi-Fi or Ethernet (`NET_IF`, en0 by default). GS/OS is a computer on the home network like any other. Needs `sudo`. |
| `none`    | No card. |

QEMU gotcha: `-netdev user,ipv6=on` on its own turns IPv4 **off**. The Makefile says `ipv4=on,ipv6=on`.

## Step 2: netserver

- `userland/system/netserver.c` is the loop. `netserver/port.c` links lwIP to the card, clock and random numbers. `netserver/clients.c` serves the programs (step 3).
- **lwIP** 2.2.1 is in `userland/third_party/lwip`, unchanged.
  - Only its core, IPv4, IPv6 and Ethernet parts are used.
  - Built as `liblwip.a`, for netserver only.
  - Our settings: `netserver/lwipopts.h` and `netserver/arch/cc.h`.
- **Single thread** (lwIP's `NO_SYS`). One loop waits on four bells: frames came, a request came, a program ended, or lwIP's next timer is due.
- **Addresses at start-up:**
  - IPv4 by DHCP.
  - IPv6 link-local, then SLAAC from the router's adverts.
  - Name servers from DHCP and stateless DHCPv6. Both of those write into lwIP's first slot (lwIP's own "@todo"), so netserver keeps DHCP's first and DHCPv6's second.
- **Logging:** addresses go to the system log as they change. A failed lwIP check is logged, then netserver stops and init restarts it.
- **No card:** netserver ends with 0. Since 8 Dec 2026 init treats a `System/Startup` program ending with 0 as "nothing to do here", and doesn't start it again.
- Runs as the system from `System/Startup/netserver`.

Settings that matter (`lwipopts.h`):

- `IPV6_FRAG_COPYHEADER 1`: needed with 64-bit pointers.
- `TCP_WND` 60 KB. A program's receive ring is 64 KB, and the window only opens again as the program *reads*, so a sender can never send more than fits.
- `TCP_SND_BUF` 32 KB, the send ring's size. It must stay under 64 KB without window scaling.

## Step 3: programs use the network

Programs use the standard calls: `socket`, `bind`, `connect`, `listen`, `accept`, `send`, `recv`, `sendto`, `recvfrom`, `shutdown`, `close`, `getsockopt`, `setsockopt`, `getsockname`, `getpeername`, `fcntl` (`O_NONBLOCK`), `poll`, `select`, `read`, `write`, `readv`, `writev`, `getaddrinfo`, `getnameinfo`, `inet_pton`, `inet_ntop`.

- They're declared in the usual headers (`sys/socket.h`, `netinet/in.h`, `arpa/inet.h`, `netdb.h`, `poll.h`, `unistd.h`, `fcntl.h`, `errno.h`), with Linux's numbers.
- Errors are in `errno`.
- A socket's descriptor is 64 and up, so it never clashes with a file's. `read`, `write` and `close` send each descriptor to the right place.
- GS/OS's own extras are in `gs_net.h`:
  - `gs_net_status`: addresses, router, name servers.
  - `gs_ping`.
  - `gs_net_addr_text`.

### How libgs talks to netserver (`userland/include/gs_netproto.h`)

- **Setting up:** the first time, libgs makes one share of about 1.5 MB.
  - It holds a little state, then a 64 KB receive ring and a 32 KB send ring for each of up to 16 sockets.
  - libgs gives the share to netserver and says HELLO.
- **Requests** (socket, connect, listen, close, look up a name, ping, status) are letters to netserver's letterbox, one at a time. netserver puts the answer in the share and rings the program's bell 30 (`GS_NET_CLIENT_BELL`).
- **Data** goes straight into and out of the rings, with no copying through letterboxes. After changing a ring, libgs sets `kick` and, if it wasn't already set, posts a KICK letter.
- **Trust:** netserver never trusts the share. It keeps the rings' places itself and only reads the program's own head (send) and tail (receive), which it checks.
- **Ending:** when a program ends, netserver hears (`gs_bell_on_end`), drops its connections and lets go of its share.
- **Accepting:** a listening socket's new connections arrive in its accept queue, 8 deep.
- **Toolbox apps:** they can add bell 30 to their own wait, to hear about network events in their event loop (for later).

### Commands

| Command | What it does |
| ------- | ------------ |
| `netinfo` (`ifconfig`, `ipconfig`) | The card, addresses, router, name servers and counts |
| `ping [-c n] host` | IPv4 or IPv6, by address or name |
| `fetch http://host[:port]/path [file]` | Gets a file by plain HTTP, and says its SHA-256 |

## Tested (8 Dec 2026, QEMU, NET=user)

- DHCP gave 10.0.2.15. SLAAC gave fe80:: and fec0:: addresses. The name servers were 10.0.2.3 and fec0::3.
- `ping` worked to 10.0.2.2, fec0::2 and example.com (by name, over the internet). An address with nothing there said "no answer".
- `fetch` of a 5 MB file from the Mac took 225 ms, and its SHA-256 matched.
- `fetch` over IPv6 to `[fec0::2]` worked, and so did `fetch http://example.com/`.
- A wrong port gave "can't connect" (error 111). An unknown name gave "name not found".
- A test program listening on port 7 (through QEMU's `hostfwd`) echoed 300 KB of TCP exactly, and 3 UDP datagrams.
- 70 `ping`s in a row worked. netserver tidies up after each program, so it doesn't run out of room for shares (it can hold 64).

## Step 4: network shares (SMB)

### libsmb2

- **libsmb2 6.0.0**, borrowed and unchanged, is in `userland/third_party/libsmb2`: its `lib` and `include` folders, `README`, `COPYING` and `LICENCE-LGPL-2.1.txt`.
  - It's an SMB2 and SMB3 client in C. It signs in with NTLMv2, signs messages, and can encrypt (SMB3).
  - Licence: LGPL 2.1. It stays a library of its own, `liblibsmb2.a`, with its source and licence beside it.
  - Only the programs that use shares link it (`smb`, Scout).
- **Our settings** are in `userland/smb2port/config.h`, in place of the one its configure script makes. The Pico W port (`include/picow/config.h`) was the guide.
  - GS/OS has the usual headers, so nearly every `HAVE_..._H` is on.
  - No Kerberos.
  - `_U_` (its "unused" mark) is set there, as its own build sets it.
- **What libgs gained** for it, under the usual names:
  - Headers: `time.h`, `sys/stat.h` (file kinds only), `strings.h`, `ctype.h`.
  - `time`, `getenv` (always NULL: GS/OS has no environment), `getlogin_r` (the signed-in name), `asprintf`, `vasprintf`, `isdigit` and friends, `toupper`, `tolower`.
  - Small `FILE` streams: `fopen`, `fgets`, `fgetc`, `feof`, `fread`, `fwrite`, `fputs`, `fclose`. A file is read whole at `fopen`, or written whole at `fclose`.
  - More error numbers, `O_CREAT` and friends, `SEEK_SET` and friends, `SOL_TCP`. `sys/time.h` includes `sys/select.h`, as on Linux.
  - `strerror` now has words for the common errors ("connection refused").
  - **`random()` uses the kernel's strong random numbers**, every time. libsmb2 makes its sign-in challenge and SMB3 nonces with it, so it mustn't be guessable. `srandom` changes nothing. (`rand()` is unchanged.)

### The glue: `userland/smb2port/gs_smb.c`

Shared by the `smb` command and Scout, built as `libgssmb.a`. It's GS/OS's side of libsmb2:

- `gs_smb_parse`: `//[domain;][user@]server[/share[/path]]`. An `smb:` in front is fine, and so is an IPv6 address in `[ ]`.
- `gs_smb_connect`: signs in (signing on when the server can). No share: it connects to `IPC$`, to list the shares.
  - The usual failures are in plain words: "the name or password is wrong", "has no share called ...", "isn't sharing files (is File Sharing on?)", "no answer from ...", "name not found".
- `gs_smb_shares`: the server's shares. Folders only; not hidden ones (ending in `$`).
- `gs_smb_list`: a folder's items, with size and dates.
- `gs_smb_get`, `gs_smb_put`: copy a whole file in or out, 1 MB at a time.
  - A file being fetched goes into `name.part` beside it first, and replaces the real one only when it's all there. So a copy that fails half way leaves the old file as it was.

### The `smb` command

| Command | What it does |
| ------- | ------------ |
| `smb //[user@]server` | The server's shares |
| `smb //[user@]server/Share [ls] [folder]` | What's in a folder |
| `smb //[user@]server/Share get name [file]` | Copies a file here |
| `smb //[user@]server/Share put file [name]` | Copies a file there |
| `smb //[user@]server/Share rm name` | Deletes a file there (added after the first real-server test, 8 Dec 2026) |

- It asks for the password, hidden. An empty password asks for guest access. No user: your own name.
- A folder after the share (`//server/Share/Notes`) is where the names start.
- `get` and `put` say the size and the time taken.

### Scout's Network view

Built like the Host view:

- **Jump > Network...** asks for the server, a name and the password. The server is a name or address, or a whole `//user@server`.
  - The server and name used last are offered again (`Scout.ini`). The password is never saved.
- The first window shows the server's shares. Double-click goes in; Up a Folder (or Left) goes back.
- **File > Copy to Home** copies a network file into Home. It asks before replacing one.
- **File > Copy a File Here...** picks a GS/OS file (the standard Open dialog) and copies it into the network folder.
- **File > Refresh** (was "Refresh Host Folder") reads a Host or Network window again.
- Network windows can't be renamed into, dragged from or dropped on, the same as Host windows.
- One server at a time. Scout keeps one connection per share it has opened, and the password in memory until it signs in elsewhere or quits. A connection that has dropped is made again once, by itself.
- Copies wait in the foreground: Scout doesn't answer until the copy has finished.

### Tested (8 Dec 2026, QEMU, NET=user)

- libsmb2 builds with no changes and no warnings beyond its own style.
- `smb` with nothing listening said "10.0.2.2 isn't sharing files (is File Sharing on?)"; with an unknown name, "name not found".
- Scout's Network dialog opens from the Jump menu, and shows the same reasons.
- The 27 Toolbox text runs are unchanged.
- **Tested against a Mac server (8 Dec 2026):** the `smb` command signs in, lists the shares and folders, and does `get`, `put` and `rm` (files checked byte for byte). The Mac needs "Windows File Sharing" ticked for the account (Sharing > File Sharing > Options), or it has no NT hash and the sign-in fails.
- Fixed in that test: a Mac marks whole disks (Macintosh HD) "special", the bit Windows uses for hidden shares, so only a name ending in `$` hides a share now; `%llu` and `%zu` in printf.
- Scout's Network window: Paul is testing it by hand.

### Later

- Mounting a share as `/Name/...` for every app needs a filesystem switch in the kernel. That's a separate design.
- Copying whole folders, and dragging between windows and network windows.
- Copies in the background, with a progress bar.
- Finding servers by themselves (Bonjour / mDNS).

## Later

- A Network panel in System Settings: a fixed address or DHCP, and the name servers (`System/Settings/Network.ini`).
- Network in and out on the Activity tab (the numbers are already in `GS_NET_INFO`).
- An SSH server, for logging in over the network (design-notes).
- The Pi 400's Ethernet driver.
- TLS (https), by borrowing a library such as BearSSL or mbedTLS.
