/*
 * Linux and macOS: path translation for the C runtime calls of the client.
 *
 * Source/ opens files with std::fopen, _access, _mkdir, std::ofstream, ... and
 * Windows-style paths ("System\\iteminfo.lub"); so does the bundled Lua
 * (luaL_loadfile). Each replacement below translates the path (HostPath.cpp)
 * and forwards to the real libc function.
 *
 * Linux: defining these libc functions in the executable makes every call to
 * them, including those from libstdc++ (std::fstream), resolve here first; the
 * real function is found with dlsym(RTLD_NEXT).
 *
 * macOS: Mach-O binds symbols per image (two-level namespace), so a definition
 * in the executable would not reach the calls made from libc++ (std::fstream
 * opens files inside libc++.dylib). dyld's interposing does: a dylib loaded at
 * launch with a __DATA,__interpose section redirects the listed functions for
 * every other image. dyld ignores that section in the main executable, so this
 * file is built into a dylib (libcaravan_launch.dylib, Port/compat
 * CMakeLists.txt). Calls made from inside the interposing image are not
 * redirected, so here the "real" function is simply the libc symbol.
 * rodecomp_port_host_path lives in the executable and is bound at run time
 * (-U linker flag).
 *
 * Absolute paths without backslashes pass through untouched, so libraries
 * that open system files (SDL, the Vulkan loader, drivers) are unaffected.
 *
 * Written in C so the definitions need not repeat glibc's C++ exception
 * specifications.
 */
#define _GNU_SOURCE
#include <dlfcn.h>
#include <limits.h>
#include <stdarg.h>
#include <stddef.h>
#include <stdio.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <unistd.h>

const char* rodecomp_port_host_path(const char* path, char* buffer, size_t size);

#define PORT_PATH_BUFFER 4096

#if defined(__APPLE__)

/* PORT_DEFINE(ret, name, params): the replacement is port_<name>; inside it
 * `real` is the libc function itself, and an interpose tuple maps the libc
 * symbol to the replacement for every other image. */
struct port_interpose {
  const void* replacement;
  const void* original;
};
#define PORT_INTERPOSE(name)                                                         \
  __attribute__((used, section("__DATA,__interpose"))) static const struct port_interpose \
      port_interpose_##name = {(const void*)&port_##name, (const void*)&name};
#define PORT_FUNCTION(type, name) type port_##name
#define PORT_REAL(type, name, params) type(*real) params = &name;
#define PORT_EXPORT __attribute__((visibility("default")))

#else

#define PORT_FUNCTION(type, name) type name
#define PORT_REAL(type, name, params)                                   \
  static type(*real)params = NULL;                                      \
  if (real == NULL) {                                                   \
    real = (type(*)params)dlsym(RTLD_NEXT, #name);                      \
  }
#define PORT_EXPORT

#endif

PORT_EXPORT FILE* rodecomp_port_real_fopen(const char* path, const char* mode) {
  PORT_REAL(FILE*, fopen, (const char*, const char*));
  return real(path, mode);
}

PORT_FUNCTION(FILE*, fopen)(const char* path, const char* mode) {
  char buffer[PORT_PATH_BUFFER];
  PORT_REAL(FILE*, fopen, (const char*, const char*));
  return real(rodecomp_port_host_path(path, buffer, sizeof buffer), mode);
}

#if !defined(__APPLE__)
/* glibc's large-file alias; Darwin's off_t is always 64-bit. */
FILE* fopen64(const char* path, const char* mode) {
  char buffer[PORT_PATH_BUFFER];
  PORT_REAL(FILE*, fopen64, (const char*, const char*));
  return real(rodecomp_port_host_path(path, buffer, sizeof buffer), mode);
}
#endif

PORT_FUNCTION(FILE*, freopen)(const char* path, const char* mode, FILE* stream) {
  char buffer[PORT_PATH_BUFFER];
  PORT_REAL(FILE*, freopen, (const char*, const char*, FILE*));
  return real(path != NULL ? rodecomp_port_host_path(path, buffer, sizeof buffer) : NULL, mode, stream);
}

PORT_FUNCTION(int, access)(const char* path, int mode) {
  char buffer[PORT_PATH_BUFFER];
  PORT_REAL(int, access, (const char*, int));
  return real(rodecomp_port_host_path(path, buffer, sizeof buffer), mode);
}

PORT_FUNCTION(int, mkdir)(const char* path, mode_t mode) {
  char buffer[PORT_PATH_BUFFER];
  PORT_REAL(int, mkdir, (const char*, mode_t));
  return real(rodecomp_port_host_path(path, buffer, sizeof buffer), mode);
}

PORT_FUNCTION(int, rmdir)(const char* path) {
  char buffer[PORT_PATH_BUFFER];
  PORT_REAL(int, rmdir, (const char*));
  return real(rodecomp_port_host_path(path, buffer, sizeof buffer));
}

PORT_FUNCTION(int, unlink)(const char* path) {
  char buffer[PORT_PATH_BUFFER];
  PORT_REAL(int, unlink, (const char*));
  return real(rodecomp_port_host_path(path, buffer, sizeof buffer));
}

PORT_FUNCTION(int, remove)(const char* path) {
  char buffer[PORT_PATH_BUFFER];
  PORT_REAL(int, remove, (const char*));
  return real(rodecomp_port_host_path(path, buffer, sizeof buffer));
}

PORT_FUNCTION(int, rename)(const char* from, const char* to) {
  char fromBuffer[PORT_PATH_BUFFER];
  char toBuffer[PORT_PATH_BUFFER];
  PORT_REAL(int, rename, (const char*, const char*));
  return real(rodecomp_port_host_path(from, fromBuffer, sizeof fromBuffer),
              rodecomp_port_host_path(to, toBuffer, sizeof toBuffer));
}

PORT_FUNCTION(int, chmod)(const char* path, mode_t mode) {
  char buffer[PORT_PATH_BUFFER];
  PORT_REAL(int, chmod, (const char*, mode_t));
  return real(rodecomp_port_host_path(path, buffer, sizeof buffer), mode);
}

#if defined(__APPLE__)
PORT_INTERPOSE(fopen)
PORT_INTERPOSE(freopen)
PORT_INTERPOSE(access)
PORT_INTERPOSE(mkdir)
PORT_INTERPOSE(rmdir)
PORT_INTERPOSE(unlink)
PORT_INTERPOSE(remove)
PORT_INTERPOSE(rename)
PORT_INTERPOSE(chmod)
#endif
