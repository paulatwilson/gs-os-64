# Networking

Designed and built 8 Dec 2026. Status: steps 1 to 3 built and tested in QEMU (the card, TCP/IP, programs using it). Step 4, network shares (SMB), is next.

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

## Step 4: network shares (next)

- **libsmb2**, borrowed, into `userland/third_party/libsmb2`. It's a small, portable SMB2/3 client in C.
  - It signs in (NTLMv2) and signs messages, and handles SMB3.
  - It runs on the sockets calls above; a Pico W port already runs it on lwIP.
  - Its licence is LGPL 2.1: keep it as its own library, with its licence file and its source.
- **Scout** gets a "Network" view, built like its Host view: pick a server and share, sign in, browse, then copy in or out.
- An **`smb` command** does the same from the shell.
- **Later:** mounting a share as `/Name/...` for every app needs a filesystem switch in the kernel. That's a separate design.

## Later

- A Network panel in System Settings: a fixed address or DHCP, and the name servers (`System/Settings/Network.ini`).
- Network in and out on the Activity tab (the numbers are already in `GS_NET_INFO`).
- An SSH server, for logging in over the network (design-notes).
- The Pi 400's Ethernet driver.
- TLS (https), by borrowing a library such as BearSSL or mbedTLS.
