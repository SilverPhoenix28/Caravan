/*
 * Linux: path translation for the C runtime calls of the client.
 *
 * Source/ opens files with std::fopen, _access, _mkdir, std::ofstream, ... and
 * Windows-style paths ("System\\iteminfo.lub"); so does the bundled Lua
 * (luaL_loadfile). Defining these libc functions in the executable makes every
 * call to them, including those from libstdc++ (std::fstream), resolve here
 * first. Each one translates the path (HostPath.cpp) and forwards to the real
 * libc function, found with dlsym(RTLD_NEXT).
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

const char* rodecomp_port_host_path(const char* path, char* buffer, size_t size);

#define PORT_PATH_BUFFER 4096
#define PORT_REAL(type, name, params)                                   \
  static type(*real)params = NULL;                                      \
  if (real == NULL) {                                                   \
    real = (type(*)params)dlsym(RTLD_NEXT, name);                       \
  }

FILE* rodecomp_port_real_fopen(const char* path, const char* mode) {
  PORT_REAL(FILE*, "fopen", (const char*, const char*));
  return real(path, mode);
}

FILE* fopen(const char* path, const char* mode) {
  char buffer[PORT_PATH_BUFFER];
  PORT_REAL(FILE*, "fopen", (const char*, const char*));
  return real(rodecomp_port_host_path(path, buffer, sizeof buffer), mode);
}

FILE* fopen64(const char* path, const char* mode) {
  char buffer[PORT_PATH_BUFFER];
  PORT_REAL(FILE*, "fopen64", (const char*, const char*));
  return real(rodecomp_port_host_path(path, buffer, sizeof buffer), mode);
}

FILE* freopen(const char* path, const char* mode, FILE* stream) {
  char buffer[PORT_PATH_BUFFER];
  PORT_REAL(FILE*, "freopen", (const char*, const char*, FILE*));
  return real(path != NULL ? rodecomp_port_host_path(path, buffer, sizeof buffer) : NULL, mode, stream);
}

int access(const char* path, int mode) {
  char buffer[PORT_PATH_BUFFER];
  PORT_REAL(int, "access", (const char*, int));
  return real(rodecomp_port_host_path(path, buffer, sizeof buffer), mode);
}

int mkdir(const char* path, mode_t mode) {
  char buffer[PORT_PATH_BUFFER];
  PORT_REAL(int, "mkdir", (const char*, mode_t));
  return real(rodecomp_port_host_path(path, buffer, sizeof buffer), mode);
}

int rmdir(const char* path) {
  char buffer[PORT_PATH_BUFFER];
  PORT_REAL(int, "rmdir", (const char*));
  return real(rodecomp_port_host_path(path, buffer, sizeof buffer));
}

int unlink(const char* path) {
  char buffer[PORT_PATH_BUFFER];
  PORT_REAL(int, "unlink", (const char*));
  return real(rodecomp_port_host_path(path, buffer, sizeof buffer));
}

int remove(const char* path) {
  char buffer[PORT_PATH_BUFFER];
  PORT_REAL(int, "remove", (const char*));
  return real(rodecomp_port_host_path(path, buffer, sizeof buffer));
}

int rename(const char* from, const char* to) {
  char fromBuffer[PORT_PATH_BUFFER];
  char toBuffer[PORT_PATH_BUFFER];
  PORT_REAL(int, "rename", (const char*, const char*));
  return real(rodecomp_port_host_path(from, fromBuffer, sizeof fromBuffer),
              rodecomp_port_host_path(to, toBuffer, sizeof toBuffer));
}

int chmod(const char* path, mode_t mode) {
  char buffer[PORT_PATH_BUFFER];
  PORT_REAL(int, "chmod", (const char*, mode_t));
  return real(rodecomp_port_host_path(path, buffer, sizeof buffer), mode);
}
