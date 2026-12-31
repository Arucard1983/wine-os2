# Networking & TCP/IP Subsystems (SO32DLL / TCP32DLL)

Wine-OS/2 provides initial TCP/IP and UDP networking support for 32-bit LX applications (such as multiplayer DOS/OS/2 games, network utilities, and early internet clients) by mapping IBM OS/2 TCP/IP APIs directly onto **Winsock2 (`ws2_32.dll`)**.

---

## 1. BSD Sockets Layer (`so32dll.dll`)

OS/2 separates core socket operations from name resolution. `so32dll.dll` implements the primary 32-bit BSD-style socket exports using the `_System` calling convention and initializes Winsock 2.2 on demand (`WSAStartup(MAKEWORD(2, 2), &wsa)`).

### Implemented Ordinals

| Ordinal | Export | Winsock2 Mapping | Translation Notes |
| :--- | :--- | :--- | :--- |
| `2` | `bind` | `bind()` | Binds a socket descriptor to a local address/port. |
| `8` | `ioctl` | `ioctlsocket()` | Translates OS/2 `FIONBIO` (`0x667E`) to Winsock `FIONBIO` (`0x8004667E`). |
| `11` | `recvfrom` | `recvfrom()` | Receives datagrams on connectionless sockets (UDP). |
| `14` | `sendto` | `sendto()` | Transmits datagrams to a target `sockaddr`. |
| `16` | `socket` | `socket()` | Creates a socket endpoint and casts the `SOCKET` handle to a 32-bit `int`. |
| `17` | `soclose` | `closesocket()` | Closes an active OS/2 socket descriptor (unlike Unix, OS/2 uses `soclose` instead of `close`). |
| `20` | `sock_errno` | `WSAGetLastError()` | Returns the thread's last translated OS/2 socket error code. |
| `26` | `sock_init` | `WSAStartup()` | Explicitly initializes the TCP/IP stack; always returns `0`. |

### Error Code Translation (`sock_errno`)
Both OS/2 TCP/IP and Winsock share the same base error offset (`SOCBASEERR` / `WSABASEERR` = `10000`), which allows most error codes to pass through directly. Specific mismatches are normalized inside `update_os2_errno()`:
- `WSAEWOULDBLOCK` (`10035`) is explicitly mapped to `OS2_SOCEWOULDBLOCK` (`SOCBASEERR + 35`), ensuring non-blocking game loops poll sockets accurately without false disconnects.

---

## 2. TCP/IP Resolver & Byte-Order Utilities (`tcp32dll.dll`)

`tcp32dll.dll` provides ancillary network helpers, host resolution, and endianness conversion routines expected by OS/2 network binaries:

| Ordinal | Export | Implementation / Mapping | Notes |
| :--- | :--- | :--- | :--- |
| `3` | `lswap` | Native 32-bit byte swap | Equivalent to `htonl` / `ntohl`. |
| `4` | `bswap` | Native 16-bit byte swap | Equivalent to `htons` / `ntohs`. |
| `5` | `inet_addr` | `inet_addr()` | Converts dotted-quad IPv4 strings into network-order `uint32_t` addresses. |
| `11` | `gethostbyname` | `gethostbyname()` | Resolves DNS hostnames. Win32's 32-bit `struct hostent` layout is binary-compatible with 32-bit OS/2. |
| `44` | `gethostname` | `gethostname()` | Retrieves the local machine's standard host name. |

---

## 3. Current Scope & Limitations
- **Connectionless & LAN Gaming Ready:** The current implementation covers UDP (`socket`, `bind`, `sendto`, `recvfrom`, non-blocking `FIONBIO`), which is sufficient for IPX-over-UDP wrappers and native OS/2 multiplayer titles (such as *Doom* or *Quake* ports).
- **Stream Sockets (TCP):** Connection-oriented exports (`connect`, `listen`, `accept`, `send`, `recv`, and `select`) are planned as the next expansion phase for full HTTP/IRC/Telnet client support.
