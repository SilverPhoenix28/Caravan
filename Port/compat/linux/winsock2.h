// Linux replacement for <winsock2.h>: BSD sockets under the Winsock names the
// client uses. Implementations (WSAStartup, WSAGetLastError's errno -> WSA*
// mapping, closesocket, ioctlsocket) are in Port/net (phase 3).
#pragma once

#include <arpa/inet.h>
#include <netdb.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <sys/ioctl.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <unistd.h>

#include "windows.h"

#define WSAAPI

// SOCKET is pointer-sized on Windows x64; file descriptors fit in it.
typedef UINT_PTR SOCKET;
#define INVALID_SOCKET (static_cast<SOCKET>(~0))
#define SOCKET_ERROR (-1)

struct WSADATA {
  WORD wVersion;
  WORD wHighVersion;
  char szDescription[257];
  char szSystemStatus[129];
  unsigned short iMaxSockets;
  unsigned short iMaxUdpDg;
  char* lpVendorInfo;
};
typedef WSADATA* LPWSADATA;

typedef struct sockaddr SOCKADDR;
typedef struct sockaddr_in SOCKADDR_IN;
typedef struct hostent HOSTENT;
typedef struct in_addr IN_ADDR;

// Winsock signatures of send/recv as C++ overloads of the POSIX functions.
// Connection.cpp assigns `send` / `recv` to Winsock-typed function pointers,
// which selects these. MSG_NOSIGNAL: Winsock never raises SIGPIPE.
inline int send(SOCKET socket, const char* data, int bytes, int flags) {
  return static_cast<int>(::send(static_cast<int>(socket), static_cast<const void*>(data), static_cast<std::size_t>(bytes), flags | MSG_NOSIGNAL));
}
inline int recv(SOCKET socket, char* data, int bytes, int flags) {
  return static_cast<int>(::recv(static_cast<int>(socket), static_cast<void*>(data), static_cast<std::size_t>(bytes), flags));
}

extern "C" {
int WSAStartup(WORD version, LPWSADATA data);
int WSACleanup();
int WSAGetLastError();
void WSASetLastError(int error);
int closesocket(SOCKET socket);
int ioctlsocket(SOCKET socket, long command, u_long* argument);
}

// Winsock's select() ignores its first argument (Network/Connection/
// Connection.cpp passes 0); POSIX needs the highest descriptor + 1. The port's
// version computes it (Port/compat/linux/impl/Misc.cpp). Function-like, so
// only five-argument calls named `select` are redirected.
extern "C" int rodecomp_port_select(int ignored, fd_set* readable, fd_set* writable, fd_set* failed, timeval* timeout);
#define select(ignored, readable, writable, failed, timeout) rodecomp_port_select(ignored, readable, writable, failed, timeout)

// Names of the official servers resolve to the configured private server
// (Port/net/ServerRedirect.h, implemented in compat/linux/impl/Misc.cpp).
extern "C" struct hostent* rodecomp_port_gethostbyname(const char* name);
#define gethostbyname(name) rodecomp_port_gethostbyname(name)
