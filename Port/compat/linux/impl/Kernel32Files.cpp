// Linux: kernel32 files, directories, file mappings and the MSVC CRT path
// helpers. Every path goes through HostPath() (see HostPath.cpp).
//
// The shims use open() and the *at() calls, which the executable does not
// interpose (HostPathInterpose.c), so translated paths are not translated twice.
#include <dirent.h>
#include <fcntl.h>
#include <fnmatch.h>
#include <limits.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>
#if defined(__APPLE__)
#include <mach-o/dyld.h>
#endif

#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <mutex>
#include <string>
#include <unordered_map>
#include <vector>

#include "Win32Internal.h"
#include "platform/Log.h"
#include "platform/NoDestroy.h"

namespace port::win32 {

namespace {

struct FileObject : KernelObject {
  int fd = -1;
  ~FileObject() override {
    if (fd >= 0) {
      close(fd);
    }
  }
};

struct MappingObject : KernelObject {
  int fd = -1;  // -1: anonymous (page-file backed) mapping
  std::uint64_t size = 0;
  bool writable = false;
  ~MappingObject() override {
    if (fd >= 0) {
      close(fd);
    }
  }
};

struct FindObject : KernelObject {
  std::vector<WIN32_FIND_DATAA> entries;
  std::size_t next = 0;
};

// Mapped views by address, for UnmapViewOfFile (munmap needs the length).
PORT_NO_DESTROY std::mutex g_viewMutex;
// Process-lifetime state of the shims is allocated once and never destroyed:
// the client's own static destructors (PakRegistry unmapping its GRF view,
// ...) call into the shims after main() returns, in an order C++ leaves
// unspecified across files.
std::unordered_map<const void*, std::size_t>& Views() {
  static auto& value = *new std::unordered_map<const void*, std::size_t>;
  return value;
}

FILETIME ToFileTime(const timespec& time) {
  // 100 ns intervals since 1601-01-01.
  const std::uint64_t ticks = (static_cast<std::uint64_t>(time.tv_sec) + 11644473600ull) * 10000000ull +
                              static_cast<std::uint64_t>(time.tv_nsec) / 100u;
  return FILETIME{static_cast<DWORD>(ticks), static_cast<DWORD>(ticks >> 32)};
}

DWORD Attributes(const struct stat& info, const std::string& name) {
  DWORD attributes = S_ISDIR(info.st_mode) ? FILE_ATTRIBUTE_DIRECTORY : 0x20;  // FILE_ATTRIBUTE_ARCHIVE
  if ((info.st_mode & S_IWUSR) == 0) {
    attributes |= FILE_ATTRIBUTE_READONLY;
  }
  if (!name.empty() && name[0] == '.' && name != "." && name != "..") {
    attributes |= 0x2;  // FILE_ATTRIBUTE_HIDDEN
  }
  return attributes;
}

HANDLE OpenFile(const std::string& path, DWORD access, DWORD disposition) {
  int flags = (access & GENERIC_WRITE) != 0 ? ((access & GENERIC_READ) != 0 ? O_RDWR : O_WRONLY) : O_RDONLY;
  struct stat info;
  const bool existed = stat(path.c_str(), &info) == 0;
  switch (disposition) {
    case 1: flags |= O_CREAT | O_EXCL; break;   // CREATE_NEW
    case 2: flags |= O_CREAT | O_TRUNC; break;  // CREATE_ALWAYS
    case 3: break;                               // OPEN_EXISTING
    case 4: flags |= O_CREAT; break;             // OPEN_ALWAYS
    case 5: flags |= O_TRUNC; break;             // TRUNCATE_EXISTING
    default:
      SetLastError(kErrorInvalidParameter);
      return INVALID_HANDLE_VALUE;
  }
  if (existed && S_ISDIR(info.st_mode)) {
    SetLastError(kErrorAccessDenied);
    return INVALID_HANDLE_VALUE;
  }
  const int fd = open(path.c_str(), flags | O_CLOEXEC, 0644);
  if (fd < 0) {
    SetLastError(errno == EEXIST ? kErrorFileExists : ErrorFromErrno(errno));
    return INVALID_HANDLE_VALUE;
  }
  auto file = std::make_shared<FileObject>();
  file->fd = fd;
  // CREATE_ALWAYS / OPEN_ALWAYS report an existing file this way.
  SetLastError(existed && (disposition == 2 || disposition == 4) ? kErrorAlreadyExists : 0);
  return MakeHandle(file);
}

LPVOID MapView(const std::shared_ptr<MappingObject>& mapping, std::uint64_t offset, SIZE_T size) {
  if (size == 0) {
    size = static_cast<SIZE_T>(mapping->size - offset);
  }
  if (size == 0) {
    SetLastError(kErrorInvalidParameter);
    return nullptr;
  }
  const int protection = PROT_READ | (mapping->writable ? PROT_WRITE : 0);
  void* view = mapping->fd >= 0 ? mmap(nullptr, size, protection, MAP_SHARED, mapping->fd, static_cast<off_t>(offset))
                                : mmap(nullptr, size, protection, MAP_SHARED | MAP_ANONYMOUS, -1, 0);
  if (view == MAP_FAILED) {
    SetLastErrorFromErrno();
    return nullptr;
  }
  std::lock_guard lock(g_viewMutex);
  Views()[view] = size;
  return view;
}

// Paths handed to the client use backslashes, as on Windows (the client splits
// them on backslashes); HostPath() turns them back into '/'.
std::string ClientPath(const char* path) {
  std::string ansi = Utf8ToAnsi(path);
  for (char& c : ansi) {
    if (c == '/') {
      c = '\\';
    }
  }
  return ansi;
}

}  // namespace

}  // namespace port::win32

using namespace port::win32;

extern "C" {

// --- files ------------------------------------------------------------------------------

HANDLE CreateFileA(LPCSTR name, DWORD access, DWORD, LPSECURITY_ATTRIBUTES, DWORD disposition, DWORD, HANDLE) {
  if (name == nullptr) {
    SetLastError(kErrorInvalidParameter);
    return INVALID_HANDLE_VALUE;
  }
  return OpenFile(HostPath(name), access, disposition);
}

HANDLE CreateFileW(LPCWSTR name, DWORD access, DWORD, LPSECURITY_ATTRIBUTES, DWORD disposition, DWORD, HANDLE) {
  if (name == nullptr) {
    SetLastError(kErrorInvalidParameter);
    return INVALID_HANDLE_VALUE;
  }
  return OpenFile(HostPath(WideToUtf8(name).c_str(), PathEncoding::Utf8), access, disposition);
}

BOOL ReadFile(HANDLE handle, LPVOID buffer, DWORD size, LPDWORD read, LPOVERLAPPED overlapped) {
  auto file = ObjectAs<FileObject>(handle);
  if (!file) {
    SetLastError(kErrorInvalidHandle);
    return FALSE;
  }
  if (overlapped != nullptr) {
    PORT_TODO("ReadFile with OVERLAPPED");
  }
  DWORD total = 0;
  while (total < size) {
    const ssize_t count = ::read(file->fd, static_cast<char*>(buffer) + total, size - total);
    if (count < 0 && errno == EINTR) {
      continue;
    }
    if (count < 0) {
      SetLastErrorFromErrno();
      if (read != nullptr) *read = total;
      return FALSE;
    }
    if (count == 0) {
      break;
    }
    total += static_cast<DWORD>(count);
  }
  if (read != nullptr) {
    *read = total;
  }
  return TRUE;
}

BOOL WriteFile(HANDLE handle, LPCVOID buffer, DWORD size, LPDWORD written, LPOVERLAPPED overlapped) {
  auto file = ObjectAs<FileObject>(handle);
  if (!file) {
    SetLastError(kErrorInvalidHandle);
    return FALSE;
  }
  if (overlapped != nullptr) {
    PORT_TODO("WriteFile with OVERLAPPED");
  }
  DWORD total = 0;
  while (total < size) {
    const ssize_t count = ::write(file->fd, static_cast<const char*>(buffer) + total, size - total);
    if (count < 0 && errno == EINTR) {
      continue;
    }
    if (count <= 0) {
      SetLastErrorFromErrno();
      if (written != nullptr) *written = total;
      return FALSE;
    }
    total += static_cast<DWORD>(count);
  }
  if (written != nullptr) {
    *written = total;
  }
  return TRUE;
}

DWORD GetFileSize(HANDLE handle, LPDWORD high) {
  auto file = ObjectAs<FileObject>(handle);
  struct stat info;
  if (!file || fstat(file->fd, &info) != 0) {
    SetLastError(kErrorInvalidHandle);
    return INVALID_FILE_SIZE;
  }
  if (high != nullptr) {
    *high = static_cast<DWORD>(static_cast<std::uint64_t>(info.st_size) >> 32);
  }
  SetLastError(0);
  return static_cast<DWORD>(info.st_size);
}

BOOL GetFileSizeEx(HANDLE handle, LARGE_INTEGER* size) {
  auto file = ObjectAs<FileObject>(handle);
  struct stat info;
  if (!file || size == nullptr || fstat(file->fd, &info) != 0) {
    SetLastError(kErrorInvalidHandle);
    return FALSE;
  }
  size->QuadPart = info.st_size;
  return TRUE;
}

DWORD SetFilePointer(HANDLE handle, LONG distance, PLONG distanceHigh, DWORD method) {
  auto file = ObjectAs<FileObject>(handle);
  if (!file) {
    SetLastError(kErrorInvalidHandle);
    return INVALID_SET_FILE_POINTER;
  }
  const std::int64_t offset = distanceHigh != nullptr
                                  ? static_cast<std::int64_t>((static_cast<std::uint64_t>(static_cast<std::uint32_t>(*distanceHigh)) << 32) |
                                                              static_cast<std::uint32_t>(distance))
                                  : distance;
  const int whence = method == FILE_BEGIN ? SEEK_SET : method == FILE_CURRENT ? SEEK_CUR : SEEK_END;
  const off_t position = lseek(file->fd, static_cast<off_t>(offset), whence);
  if (position < 0) {
    SetLastErrorFromErrno();
    return INVALID_SET_FILE_POINTER;
  }
  if (distanceHigh != nullptr) {
    *distanceHigh = static_cast<LONG>(static_cast<std::uint64_t>(position) >> 32);
  }
  SetLastError(0);
  return static_cast<DWORD>(position);
}

BOOL SetFilePointerEx(HANDLE handle, LARGE_INTEGER distance, LARGE_INTEGER* position, DWORD method) {
  auto file = ObjectAs<FileObject>(handle);
  if (!file) {
    SetLastError(kErrorInvalidHandle);
    return FALSE;
  }
  const int whence = method == FILE_BEGIN ? SEEK_SET : method == FILE_CURRENT ? SEEK_CUR : SEEK_END;
  const off_t result = lseek(file->fd, static_cast<off_t>(distance.QuadPart), whence);
  if (result < 0) {
    SetLastErrorFromErrno();
    return FALSE;
  }
  if (position != nullptr) {
    position->QuadPart = result;
  }
  return TRUE;
}

BOOL CopyFileA(LPCSTR from, LPCSTR to, BOOL failIfExists) {
  const std::string source = HostPath(from);
  const std::string target = HostPath(to);
  const int input = open(source.c_str(), O_RDONLY | O_CLOEXEC);
  if (input < 0) {
    SetLastErrorFromErrno();
    return FALSE;
  }
  const int output = open(target.c_str(), O_WRONLY | O_CREAT | O_CLOEXEC | (failIfExists ? O_EXCL : O_TRUNC), 0644);
  if (output < 0) {
    SetLastError(errno == EEXIST ? kErrorFileExists : ErrorFromErrno(errno));
    close(input);
    return FALSE;
  }
  char buffer[65536];
  bool ok = true;
  for (;;) {
    const ssize_t count = ::read(input, buffer, sizeof(buffer));
    if (count == 0) break;
    if (count < 0 || ::write(output, buffer, static_cast<size_t>(count)) != count) {
      SetLastErrorFromErrno();
      ok = false;
      break;
    }
  }
  close(input);
  close(output);
  return ok ? TRUE : FALSE;
}

BOOL DeleteFileA(LPCSTR name) {
  if (unlinkat(AT_FDCWD, HostPath(name).c_str(), 0) != 0) {
    SetLastErrorFromErrno();
    return FALSE;
  }
  return TRUE;
}

BOOL CreateDirectoryA(LPCSTR name, LPSECURITY_ATTRIBUTES) {
  if (mkdirat(AT_FDCWD, HostPath(name).c_str(), 0755) != 0) {
    SetLastErrorFromErrno();
    return FALSE;
  }
  return TRUE;
}

BOOL RemoveDirectoryA(LPCSTR name) {
  if (unlinkat(AT_FDCWD, HostPath(name).c_str(), AT_REMOVEDIR) != 0) {
    SetLastErrorFromErrno();
    return FALSE;
  }
  return TRUE;
}

BOOL SetFileAttributesA(LPCSTR name, DWORD attributes) {
  const std::string path = HostPath(name);
  struct stat info;
  if (stat(path.c_str(), &info) != 0) {
    SetLastErrorFromErrno();
    return FALSE;
  }
  // Only the read-only bit has a POSIX counterpart.
  const mode_t mode = (attributes & FILE_ATTRIBUTE_READONLY) != 0 ? (info.st_mode & ~static_cast<mode_t>(0222))
                                                                  : (info.st_mode | S_IWUSR);
  if (fchmodat(AT_FDCWD, path.c_str(), mode & 07777, 0) != 0) {
    SetLastErrorFromErrno();
    return FALSE;
  }
  return TRUE;
}

// --- directory listing ----------------------------------------------------------------

HANDLE FindFirstFileA(LPCSTR pattern, LPWIN32_FIND_DATAA data) {
  if (pattern == nullptr || data == nullptr) {
    SetLastError(kErrorInvalidParameter);
    return INVALID_HANDLE_VALUE;
  }
  // Split "dir\\mask" before translating: the mask may hold wildcards.
  std::string text = pattern;
  const std::size_t slash = text.find_last_of("\\/");
  const std::string directory = slash == std::string::npos ? "." : HostPath(text.substr(0, slash).c_str());
  const std::string mask = AnsiToUtf8(slash == std::string::npos ? text : text.substr(slash + 1));
  DIR* dir = opendir(directory.empty() ? "/" : directory.c_str());
  if (dir == nullptr) {
    SetLastError(errno == ENOENT ? kErrorPathNotFound : ErrorFromErrno(errno));
    return INVALID_HANDLE_VALUE;
  }
  auto find = std::make_shared<FindObject>();
  // "*.*" matches every name on Windows, also names without a dot.
  const bool everything = mask == "*" || mask == "*.*";
  while (const dirent* entry = readdir(dir)) {
    const std::string name = entry->d_name;
    if (!everything && fnmatch(mask.c_str(), name.c_str(), FNM_CASEFOLD) != 0) {
      continue;
    }
    struct stat info;
    if (stat((directory + "/" + name).c_str(), &info) != 0) {
      continue;
    }
    WIN32_FIND_DATAA item{};
    item.dwFileAttributes = Attributes(info, name);
#if defined(__APPLE__)
    item.ftCreationTime = ToFileTime(info.st_birthtimespec);
    item.ftLastAccessTime = ToFileTime(info.st_atimespec);
    item.ftLastWriteTime = ToFileTime(info.st_mtimespec);
#else
    item.ftCreationTime = ToFileTime(info.st_ctim);
    item.ftLastAccessTime = ToFileTime(info.st_atim);
    item.ftLastWriteTime = ToFileTime(info.st_mtim);
#endif
    item.nFileSizeHigh = static_cast<DWORD>(static_cast<std::uint64_t>(info.st_size) >> 32);
    item.nFileSizeLow = static_cast<DWORD>(info.st_size);
    const std::string ansi = Utf8ToAnsi(name);
    std::strncpy(item.cFileName, ansi.c_str(), sizeof(item.cFileName) - 1);
    find->entries.push_back(item);
  }
  closedir(dir);
  if (find->entries.empty()) {
    SetLastError(kErrorFileNotFound);
    return INVALID_HANDLE_VALUE;
  }
  *data = find->entries[0];
  find->next = 1;
  return MakeHandle(find);
}

BOOL FindNextFileA(HANDLE handle, LPWIN32_FIND_DATAA data) {
  auto find = ObjectAs<FindObject>(handle);
  if (!find) {
    SetLastError(kErrorInvalidHandle);
    return FALSE;
  }
  if (find->next >= find->entries.size()) {
    SetLastError(kErrorNoMoreFiles);
    return FALSE;
  }
  *data = find->entries[find->next++];
  return TRUE;
}

BOOL FindClose(HANDLE handle) {
  return CloseHandle(handle);
}

DWORD GetCurrentDirectoryA(DWORD size, LPSTR buffer) {
  char path[PATH_MAX];
  if (getcwd(path, sizeof(path)) == nullptr) {
    SetLastErrorFromErrno();
    return 0;
  }
  const std::string ansi = ClientPath(path);
  if (buffer == nullptr || size <= ansi.size()) {
    return static_cast<DWORD>(ansi.size() + 1);
  }
  std::memcpy(buffer, ansi.c_str(), ansi.size() + 1);
  return static_cast<DWORD>(ansi.size());
}

DWORD GetModuleFileNameA(HMODULE module, LPSTR buffer, DWORD size) {
  if (buffer == nullptr || size == 0) {
    SetLastError(kErrorInsufficientBuffer);
    return 0;
  }
  if (module != nullptr && module != GetModuleHandleA(nullptr)) {
    PORT_TODO("GetModuleFileNameA for a module other than the executable");
  }
  char path[PATH_MAX];
#if defined(__APPLE__)
  // No /proc on macOS; dyld knows the executable's path (possibly through
  // symlinks, which realpath resolves like /proc/self/exe does).
  char unresolved[PATH_MAX];
  std::uint32_t unresolvedSize = sizeof(unresolved);
  if (_NSGetExecutablePath(unresolved, &unresolvedSize) != 0 || realpath(unresolved, path) == nullptr) {
    SetLastError(kErrorInsufficientBuffer);
    return 0;
  }
#else
  const ssize_t length = readlink("/proc/self/exe", path, sizeof(path) - 1);
  if (length < 0) {
    SetLastErrorFromErrno();
    return 0;
  }
  path[length] = '\0';
#endif
  const std::string ansi = ClientPath(path);
  const std::size_t copied = std::min<std::size_t>(ansi.size(), size - 1);
  std::memcpy(buffer, ansi.c_str(), copied);
  buffer[copied] = '\0';
  if (copied < ansi.size()) {
    SetLastError(kErrorInsufficientBuffer);
    return size;
  }
  return static_cast<DWORD>(copied);
}

// --- file mappings --------------------------------------------------------------------

HANDLE CreateFileMappingA(HANDLE handle, LPSECURITY_ATTRIBUTES, DWORD protect, DWORD sizeHigh, DWORD sizeLow, LPCSTR name) {
  if (name != nullptr) {
    PORT_TODO("CreateFileMapping with a name (shared memory between processes)");
  }
  auto mapping = std::make_shared<MappingObject>();
  mapping->writable = protect == PAGE_READWRITE;
  mapping->size = (static_cast<std::uint64_t>(sizeHigh) << 32) | sizeLow;
  if (handle != INVALID_HANDLE_VALUE) {
    auto file = ObjectAs<FileObject>(handle);
    struct stat info;
    if (!file || fstat(file->fd, &info) != 0) {
      SetLastError(kErrorInvalidHandle);
      return nullptr;
    }
    if (mapping->size == 0) {
      mapping->size = static_cast<std::uint64_t>(info.st_size);
    }
    if (mapping->size == 0) {
      SetLastError(1006);  // ERROR_FILE_INVALID: an empty file cannot be mapped
      return nullptr;
    }
    mapping->fd = dup(file->fd);
  } else if (mapping->size == 0) {
    SetLastError(kErrorInvalidParameter);
    return nullptr;
  }
  SetLastError(0);
  return MakeHandle(mapping);
}

HANDLE CreateFileMappingW(HANDLE handle, LPSECURITY_ATTRIBUTES security, DWORD protect, DWORD sizeHigh, DWORD sizeLow, LPCWSTR name) {
  const std::string narrow = name != nullptr ? WideToUtf8(name) : std::string();
  return CreateFileMappingA(handle, security, protect, sizeHigh, sizeLow, name != nullptr ? narrow.c_str() : nullptr);
}

LPVOID MapViewOfFile(HANDLE handle, DWORD, DWORD offsetHigh, DWORD offsetLow, SIZE_T size) {
  auto mapping = ObjectAs<MappingObject>(handle);
  if (!mapping) {
    SetLastError(kErrorInvalidHandle);
    return nullptr;
  }
  return MapView(mapping, (static_cast<std::uint64_t>(offsetHigh) << 32) | offsetLow, size);
}

BOOL UnmapViewOfFile(LPCVOID address) {
  std::size_t size = 0;
  {
    std::lock_guard lock(g_viewMutex);
    const auto found = Views().find(address);
    if (found == Views().end()) {
      SetLastError(487);  // ERROR_INVALID_ADDRESS
      return FALSE;
    }
    size = found->second;
    Views().erase(found);
  }
  munmap(const_cast<void*>(address), size);
  return TRUE;
}

}  // extern "C"

// --- MSVC CRT ----------------------------------------------------------------------------

std::FILE* _wfopen(const wchar_t* path, const wchar_t* mode) {
  if (path == nullptr || mode == nullptr) {
    errno = EINVAL;
    return nullptr;
  }
  const std::string host = HostPath(WideToUtf8(path).c_str(), PathEncoding::Utf8);
  return rodecomp_port_real_fopen(host.c_str(), WideToUtf8(mode).c_str());
}

namespace {
// Copies [begin, end) into `out` (size `size`, 0 = unchecked), like _splitpath.
bool CopyPart(char* out, std::size_t size, const char* begin, const char* end) {
  if (out == nullptr) {
    return true;
  }
  const std::size_t length = static_cast<std::size_t>(end - begin);
  if (size != 0 && length >= size) {
    out[0] = '\0';
    return false;
  }
  std::memcpy(out, begin, length);
  out[length] = '\0';
  return true;
}
}  // namespace

errno_t _splitpath_s(const char* path, char* drive, std::size_t driveSize, char* dir, std::size_t dirSize, char* fname,
                     std::size_t fnameSize, char* ext, std::size_t extSize) {
  if (path == nullptr) {
    return EINVAL;
  }
  const char* walk = path;
  const char* driveEnd = walk;
  if (walk[0] != '\0' && walk[1] == ':') {
    driveEnd = walk + 2;
  }
  // The directory ends after the last separator, the extension starts at the
  // last dot after it.
  const char* lastSeparator = nullptr;
  const char* lastDot = nullptr;
  for (const char* c = driveEnd; *c != '\0'; ++c) {
    if (*c == '\\' || *c == '/') {
      lastSeparator = c;
      lastDot = nullptr;
    } else if (*c == '.') {
      lastDot = c;
    } else if (port::win32::IsLeadByte(CP_ACP, static_cast<BYTE>(*c)) && c[1] != '\0') {
      ++c;
    }
  }
  const char* dirEnd = lastSeparator != nullptr ? lastSeparator + 1 : driveEnd;
  const char* end = path + std::strlen(path);
  const char* nameEnd = lastDot != nullptr ? lastDot : end;
  bool ok = CopyPart(drive, driveSize, path, driveEnd);
  ok = CopyPart(dir, dirSize, driveEnd, dirEnd) && ok;
  ok = CopyPart(fname, fnameSize, dirEnd, nameEnd) && ok;
  ok = CopyPart(ext, extSize, nameEnd, end) && ok;
  return ok ? 0 : ERANGE;
}

void _splitpath(const char* path, char* drive, char* dir, char* fname, char* ext) {
  _splitpath_s(path, drive, 0, dir, 0, fname, 0, ext, 0);
}
