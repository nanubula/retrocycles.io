// Forced first include for the mingw-w64 cross build of the client:
// windows.h's macros rename members (GetUserName -> GetUserNameA), so include it first and drop the macros the
// game's names collide with.
#ifndef WIN_FIX_H
#define WIN_FIX_H
#ifndef _WIN32_WINNT
#define _WIN32_WINNT 0x0601 // Windows 7+: getaddrinfo from ws2_32, not the wspiapi.h shims
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifdef __cplusplus
#include <winsock2.h>
#include <windows.h>
#include <shlobj.h> // before the server defines DATADIR (objidl.h has a type of that name)
#undef GetUserName
#undef GetObject
#undef SendMessage
#undef PostMessage
#undef GetMessage
#undef DrawText
#undef CreateWindow
#undef GetCurrentTime
#undef Yield
#undef ERROR
#undef DELETE
#undef IN
#undef OUT
#undef far
// winsock inaddr.h: in_addr field macros that collide with server names (s_host in gPerfStats)
#undef s_host
#undef s_net
#undef s_imp
#undef s_impno
#undef s_lh
#undef near
#endif
#endif
