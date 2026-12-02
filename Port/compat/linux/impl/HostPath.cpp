// Linux: translation of the client's Windows paths to host paths.
//
// The client builds paths like "data\\Texture\\Effect.bmp" or "System\\x.lub"
// in its ANSI code page and relies on Windows matching names without regard
// to case. HostPath() converts the text to UTF-8, turns backslashes into '/',
// and then looks each component up case-insensitively, keeping the spelling
// found on disk. Components that do not exist yet (a file about to be
// created) are kept as written.
#include <dirent.h>
#include <strings.h>
#include <sys/stat.h>
#include <unistd.h>

#include <cstring>
#include <string>

#include "Win32Internal.h"

namespace port::win32 {

namespace {

bool Exists(const std::string& path) {
  struct stat info;
  return lstat(path.c_str(), &info) == 0;
}

// Finds `name` in `directory` ignoring ASCII case; empty when absent.
std::string FindEntry(const std::string& directory, const std::string& name) {
  DIR* dir = opendir(directory.empty() ? "." : directory.c_str());
  if (dir == nullptr) {
    return {};
  }
  std::string found;
  while (const dirent* entry = readdir(dir)) {
    if (strcasecmp(entry->d_name, name.c_str()) == 0) {
      found = entry->d_name;
      break;
    }
  }
  closedir(dir);
  return found;
}

}  // namespace

std::string HostPath(const char* path, PathEncoding encoding) {
  if (path == nullptr) {
    return {};
  }
  const bool hasBackslash = std::strchr(path, '\\') != nullptr;
  if (path[0] == '/' && !hasBackslash) {
    return path;
  }
  std::string text = encoding == PathEncoding::Ansi ? AnsiToUtf8(path) : std::string(path);
  for (char& c : text) {
    if (c == '\\') {
      c = '/';
    }
  }
  // "C:/..." has no meaning on Linux; such paths are kept relative to the
  // data folder (the client only builds them from its own directory).
  if (text.size() >= 2 && text[1] == ':' && ((text[0] | 0x20) >= 'a' && (text[0] | 0x20) <= 'z')) {
    text.erase(0, text.size() >= 3 && text[2] == '/' ? 3 : 2);
  }
  // Collapse repeated separators ("data//x") the way Windows tolerates them,
  // and drop trailing spaces and dots of each name, which Windows ignores
  // (Launcher.cpp opens "data.grf " from its configuration).
  std::string clean;
  clean.reserve(text.size());
  const auto trimComponent = [&clean] {
    std::size_t start = clean.rfind('/');
    start = start == std::string::npos ? 0 : start + 1;
    const std::string_view name(clean.data() + start, clean.size() - start);
    if (name == "." || name == "..") {
      return;
    }
    while (clean.size() > start && (clean.back() == ' ' || clean.back() == '.')) {
      clean.pop_back();
    }
  };
  for (char c : text) {
    if (c == '/') {
      trimComponent();
      if (!clean.empty() && clean.back() == '/') {
        continue;
      }
    }
    clean += c;
  }
  trimComponent();
  if (clean.empty() || Exists(clean)) {
    return clean;
  }

  // Resolve component by component.
  std::string resolved = clean[0] == '/' ? "/" : "";
  std::size_t position = clean[0] == '/' ? 1 : 0;
  bool missing = false;
  while (position <= clean.size()) {
    std::size_t next = clean.find('/', position);
    if (next == std::string::npos) {
      next = clean.size();
    }
    std::string component = clean.substr(position, next - position);
    if (!component.empty()) {
      if (!missing && component != "." && component != "..") {
        const std::string candidate = resolved + component;
        if (!Exists(candidate)) {
          const std::string match = FindEntry(resolved, component);
          if (!match.empty()) {
            component = match;
          } else {
            missing = true;
          }
        }
      }
      resolved += component;
      if (next < clean.size()) {
        resolved += '/';
      }
    }
    position = next + 1;
  }
  return resolved;
}

}  // namespace port::win32

// Called by the libc interposers in HostPathInterpose.c (C, so it can
// redefine libc functions without C++ exception specifications getting in the
// way). Returns `path` itself when nothing changes.
extern "C" const char* rodecomp_port_host_path(const char* path, char* buffer, std::size_t size) {
  if (path == nullptr) {
    return path;
  }
  if (std::strchr(path, '\\') == nullptr) {
    // Absolute paths, and names that already exist as written (including
    // paths the shims translated before), are used as they are.
    struct stat info;
    if (path[0] == '/' || lstat(path, &info) == 0) {
      return path;
    }
  }
  const std::string host = port::win32::HostPath(path);
  if (host == path) {
    return path;
  }
  if (host.size() + 1 > size) {
    return path;
  }
  std::memcpy(buffer, host.c_str(), host.size() + 1);
  return buffer;
}
