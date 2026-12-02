// Linux: kernel32 memory, time, system information, modules and processes.
#include <dlfcn.h>
#include <strings.h>
#include <sys/mman.h>
#if defined(__APPLE__)
#include <mach/mach.h>
#include <sys/sysctl.h>
#else
#include <sys/sysinfo.h>
#endif
#include <time.h>
#include <unistd.h>

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <mutex>
#include <unordered_map>

#include "Win32Internal.h"
#include "platform/Log.h"
#include "platform/NoDestroy.h"

namespace port::win32 {

namespace {

// VirtualAlloc regions by base address (VirtualFree / VirtualQuery need the
// size and protection).
struct Region {
  std::size_t size;
  DWORD protect;
};
PORT_NO_DESTROY std::mutex g_regionMutex;
// Process-lifetime state of the shims is allocated once and never destroyed:
// the client's own static destructors (PakRegistry unmapping its GRF view,
// ...) call into the shims after main() returns, in an order C++ leaves
// unspecified across files.
std::unordered_map<const void*, Region>& Regions() {
  static auto& value = *new std::unordered_map<const void*, Region>;
  return value;
}

int ToProtection(DWORD protect) {
  switch (protect & 0xFF) {
    case PAGE_READONLY: return PROT_READ;
    case PAGE_READWRITE: return PROT_READ | PROT_WRITE;
    case 0x01: return PROT_NONE;                          // PAGE_NOACCESS
    case 0x10: return PROT_EXEC;                          // PAGE_EXECUTE
    case 0x20: return PROT_READ | PROT_EXEC;              // PAGE_EXECUTE_READ
    case 0x40: return PROT_READ | PROT_WRITE | PROT_EXEC;  // PAGE_EXECUTE_READWRITE
    default: return PROT_READ | PROT_WRITE;
  }
}

// Handle of the stand-in for ws2_32.dll (never dereferenced).
HMODULE Ws2Module() {
  static int module;
  return reinterpret_cast<HMODULE>(&module);
}

std::size_t PageSize() {
  static const std::size_t size = static_cast<std::size_t>(sysconf(_SC_PAGESIZE));
  return size;
}

void FillSystemTime(const tm& parts, long nanoseconds, LPSYSTEMTIME time) {
  time->wYear = static_cast<WORD>(parts.tm_year + 1900);
  time->wMonth = static_cast<WORD>(parts.tm_mon + 1);
  time->wDayOfWeek = static_cast<WORD>(parts.tm_wday);
  time->wDay = static_cast<WORD>(parts.tm_mday);
  time->wHour = static_cast<WORD>(parts.tm_hour);
  time->wMinute = static_cast<WORD>(parts.tm_min);
  time->wSecond = static_cast<WORD>(parts.tm_sec);
  time->wMilliseconds = static_cast<WORD>(nanoseconds / 1000000);
}

}  // namespace

}  // namespace port::win32

using namespace port::win32;

extern "C" {

// --- debugging --------------------------------------------------------------------------

void OutputDebugStringA(LPCSTR text) {
  if (text != nullptr) {
    PORT_LOG_DEBUG("OutputDebugString: %s", AnsiToUtf8(text).c_str());
  }
}

BOOL IsDebuggerPresent() {
  return FALSE;
}

void RaiseException(DWORD code, DWORD, DWORD, const ULONG_PTR*) {
  // 0x406D1388 is the debugger convention for naming a thread
  // (Utility/Threading/NThread.cpp); there is no debugger to tell.
  if (code == 0x406D1388) {
    return;
  }
  PORT_LOG_ERROR("RaiseException(0x%08X): structured exceptions are not supported by the port", code);
  std::abort();
}

DWORD FormatMessageA(DWORD, LPCVOID, DWORD messageId, DWORD, LPSTR buffer, DWORD size, void*) {
  if (buffer == nullptr || size == 0) {
    return 0;
  }
  const int written = std::snprintf(buffer, size, "error %u", messageId);
  return written > 0 ? static_cast<DWORD>(std::min<int>(written, static_cast<int>(size) - 1)) : 0;
}

LPTOP_LEVEL_EXCEPTION_FILTER SetUnhandledExceptionFilter(LPTOP_LEVEL_EXCEPTION_FILTER) {
  return nullptr;
}

// --- memory -----------------------------------------------------------------------------

LPVOID VirtualAlloc(LPVOID address, SIZE_T size, DWORD type, DWORD protect) {
  if (size == 0) {
    SetLastError(kErrorInvalidParameter);
    return nullptr;
  }
  if (address != nullptr) {
    // Committing pages of a region reserved earlier.
    if (mprotect(address, size, ToProtection(protect)) != 0) {
      SetLastErrorFromErrno();
      return nullptr;
    }
    return address;
  }
  // MEM_RESERVE alone keeps the pages inaccessible until they are committed.
  const bool commit = (type & MEM_COMMIT) != 0;
  void* memory = mmap(nullptr, size, commit ? ToProtection(protect) : PROT_NONE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
  if (memory == MAP_FAILED) {
    SetLastError(kErrorNotEnoughMemory);
    return nullptr;
  }
  std::lock_guard lock(g_regionMutex);
  Regions()[memory] = Region{size, protect};
  return memory;
}

BOOL VirtualFree(LPVOID address, SIZE_T size, DWORD type) {
  if ((type & MEM_RELEASE) == 0) {
    // MEM_DECOMMIT: give the pages back but keep the range.
    return madvise(address, size, MADV_DONTNEED) == 0 ? TRUE : FALSE;
  }
  std::size_t length = 0;
  {
    std::lock_guard lock(g_regionMutex);
    const auto found = Regions().find(address);
    if (found == Regions().end()) {
      SetLastError(487);  // ERROR_INVALID_ADDRESS
      return FALSE;
    }
    length = found->second.size;
    Regions().erase(found);
  }
  munmap(address, length);
  return TRUE;
}

BOOL VirtualProtect(LPVOID address, SIZE_T size, DWORD protect, PDWORD oldProtect) {
  const auto start = reinterpret_cast<std::uintptr_t>(address) & ~(PageSize() - 1);
  const auto end = reinterpret_cast<std::uintptr_t>(address) + size;
  if (mprotect(reinterpret_cast<void*>(start), end - start, ToProtection(protect)) != 0) {
    SetLastErrorFromErrno();
    return FALSE;
  }
  std::lock_guard lock(g_regionMutex);
  const auto found = Regions().find(reinterpret_cast<void*>(start));
  if (oldProtect != nullptr) {
    *oldProtect = found != Regions().end() ? found->second.protect : PAGE_READWRITE;
  }
  if (found != Regions().end()) {
    found->second.protect = protect;
  }
  return TRUE;
}

SIZE_T VirtualQuery(LPCVOID address, MEMORY_BASIC_INFORMATION* info, SIZE_T size) {
  if (info == nullptr || size < sizeof(*info)) {
    SetLastError(kErrorInvalidParameter);
    return 0;
  }
  std::memset(info, 0, sizeof(*info));
  std::lock_guard lock(g_regionMutex);
  for (const auto& [base, region] : Regions()) {
    const auto begin = reinterpret_cast<std::uintptr_t>(base);
    const auto at = reinterpret_cast<std::uintptr_t>(address);
    if (at >= begin && at < begin + region.size) {
      info->BaseAddress = reinterpret_cast<PVOID>(at & ~(PageSize() - 1));
      info->AllocationBase = const_cast<void*>(base);
      info->AllocationProtect = region.protect;
      info->RegionSize = begin + region.size - reinterpret_cast<std::uintptr_t>(info->BaseAddress);
      info->State = MEM_COMMIT;
      info->Protect = region.protect;
      info->Type = 0x20000;  // MEM_PRIVATE
      return sizeof(*info);
    }
  }
  // Not a VirtualAlloc region: report the page as committed read/write memory.
  info->BaseAddress = reinterpret_cast<PVOID>(reinterpret_cast<std::uintptr_t>(address) & ~(PageSize() - 1));
  info->AllocationBase = info->BaseAddress;
  info->RegionSize = PageSize();
  info->State = MEM_COMMIT;
  info->Protect = PAGE_READWRITE;
  info->AllocationProtect = PAGE_READWRITE;
  return sizeof(*info);
}

// Global memory: the client only uses it for clipboard text. A "handle" is the
// block itself, preceded by its size.
HGLOBAL GlobalAlloc(UINT flags, SIZE_T size) {
  auto* block = static_cast<SIZE_T*>((flags & GMEM_ZEROINIT) != 0 ? std::calloc(1, size + sizeof(SIZE_T))
                                                                   : std::malloc(size + sizeof(SIZE_T)));
  if (block == nullptr) {
    SetLastError(kErrorNotEnoughMemory);
    return nullptr;
  }
  block[0] = size;
  return block + 1;
}

LPVOID GlobalLock(HGLOBAL memory) {
  return memory;
}

BOOL GlobalUnlock(HGLOBAL) {
  return TRUE;
}

HGLOBAL GlobalFree(HGLOBAL memory) {
  if (memory != nullptr) {
    std::free(static_cast<SIZE_T*>(memory) - 1);
  }
  return nullptr;
}

BOOL GlobalUnWire(HGLOBAL) {
  return FALSE;
}

void GlobalMemoryStatus(MEMORYSTATUS* status) {
#if defined(__APPLE__)
  // No sysinfo(): total memory from sysctl, available memory from the VM
  // statistics (free + inactive + purgeable pages, what the system can hand
  // out without paging). Swap is dynamic on macOS; vm.swapusage reports it.
  status->dwLength = sizeof(*status);
  std::uint64_t total = 0;
  std::size_t length = sizeof(total);
  sysctlbyname("hw.memsize", &total, &length, nullptr, 0);
  std::uint64_t free = 0;
  vm_statistics64_data_t vm{};
  mach_msg_type_number_t count = HOST_VM_INFO64_COUNT;
  vm_size_t pageSize = 0;
  if (host_page_size(mach_host_self(), &pageSize) == KERN_SUCCESS &&
      host_statistics64(mach_host_self(), HOST_VM_INFO64, reinterpret_cast<host_info64_t>(&vm), &count) == KERN_SUCCESS) {
    free = (static_cast<std::uint64_t>(vm.free_count) + vm.inactive_count + vm.purgeable_count) * pageSize;
  }
  xsw_usage swap{};
  length = sizeof(swap);
  sysctlbyname("vm.swapusage", &swap, &length, nullptr, 0);
  status->dwMemoryLoad = total != 0 ? static_cast<DWORD>(100 - free * 100 / total) : 0;
  status->dwTotalPhys = total;
  status->dwAvailPhys = free;
  status->dwTotalPageFile = total + swap.xsu_total;
  status->dwAvailPageFile = free + swap.xsu_avail;
  status->dwTotalVirtual = static_cast<SIZE_T>(1) << 47;
  status->dwAvailVirtual = static_cast<SIZE_T>(1) << 46;
#else
  struct sysinfo info;
  sysinfo(&info);
  status->dwLength = sizeof(*status);
  const std::uint64_t total = static_cast<std::uint64_t>(info.totalram) * info.mem_unit;
  const std::uint64_t free = static_cast<std::uint64_t>(info.freeram + info.bufferram) * info.mem_unit;
  status->dwMemoryLoad = total != 0 ? static_cast<DWORD>(100 - free * 100 / total) : 0;
  status->dwTotalPhys = total;
  status->dwAvailPhys = free;
  status->dwTotalPageFile = total + static_cast<std::uint64_t>(info.totalswap) * info.mem_unit;
  status->dwAvailPageFile = free + static_cast<std::uint64_t>(info.freeswap) * info.mem_unit;
  status->dwTotalVirtual = static_cast<SIZE_T>(1) << 47;
  status->dwAvailVirtual = static_cast<SIZE_T>(1) << 46;
#endif
}

HANDLE GetProcessHeap() {
  // Never dereferenced; HeapCompact is the only consumer.
  static int heap;
  return &heap;
}

SIZE_T HeapCompact(HANDLE, DWORD) {
  return 0;
}

// --- time -------------------------------------------------------------------------------

DWORD GetTickCount() {
  return static_cast<DWORD>(MonotonicMilliseconds());
}

ULONGLONG GetTickCount64() {
  return MonotonicMilliseconds();
}

BOOL QueryPerformanceCounter(LARGE_INTEGER* counter) {
  timespec now;
  clock_gettime(CLOCK_MONOTONIC, &now);
  counter->QuadPart = static_cast<LONGLONG>(now.tv_sec) * 1000000000LL + now.tv_nsec;
  return TRUE;
}

BOOL QueryPerformanceFrequency(LARGE_INTEGER* frequency) {
  frequency->QuadPart = 1000000000LL;
  return TRUE;
}

void GetLocalTime(LPSYSTEMTIME time) {
  timespec now;
  clock_gettime(CLOCK_REALTIME, &now);
  tm parts;
  localtime_r(&now.tv_sec, &parts);
  FillSystemTime(parts, now.tv_nsec, time);
}

void GetSystemTime(LPSYSTEMTIME time) {
  timespec now;
  clock_gettime(CLOCK_REALTIME, &now);
  tm parts;
  gmtime_r(&now.tv_sec, &parts);
  FillSystemTime(parts, now.tv_nsec, time);
}

void GetSystemTimeAsFileTime(FILETIME* time) {
  timespec now;
  clock_gettime(CLOCK_REALTIME, &now);
  const std::uint64_t ticks = (static_cast<std::uint64_t>(now.tv_sec) + 11644473600ull) * 10000000ull +
                              static_cast<std::uint64_t>(now.tv_nsec) / 100u;
  time->dwLowDateTime = static_cast<DWORD>(ticks);
  time->dwHighDateTime = static_cast<DWORD>(ticks >> 32);
}

DWORD GetTimeZoneInformation(LPTIME_ZONE_INFORMATION info) {
  std::memset(info, 0, sizeof(*info));
  const time_t now = time(nullptr);
  tm parts;
  localtime_r(&now, &parts);
  // Bias: UTC = local time + bias, in minutes.
  info->Bias = static_cast<LONG>(-parts.tm_gmtoff / 60);
  const std::wstring name = Utf8ToWide(parts.tm_zone != nullptr ? parts.tm_zone : "UTC");
  std::wcsncpy(info->StandardName, name.c_str(), 31);
  std::wcsncpy(info->DaylightName, name.c_str(), 31);
  if (parts.tm_isdst > 0) {
    // The current bias already includes daylight saving time; report it as
    // standard bias + daylight bias the way Windows does.
    info->Bias += 60;
    info->DaylightBias = -60;
    return 2;  // TIME_ZONE_ID_DAYLIGHT
  }
  return 0;  // TIME_ZONE_ID_UNKNOWN: no daylight saving time in effect
}

// --- system information -------------------------------------------------------------

void GetSystemInfo(SYSTEM_INFO* info) {
  std::memset(info, 0, sizeof(*info));
  info->wProcessorArchitecture = 9;  // PROCESSOR_ARCHITECTURE_AMD64
  info->dwPageSize = static_cast<DWORD>(PageSize());
  info->lpMinimumApplicationAddress = reinterpret_cast<LPVOID>(0x10000);
  info->lpMaximumApplicationAddress = reinterpret_cast<LPVOID>(0x7FFFFFFEFFFFull);
  const long processors = sysconf(_SC_NPROCESSORS_ONLN);
  info->dwNumberOfProcessors = processors > 0 ? static_cast<DWORD>(processors) : 1;
  info->dwActiveProcessorMask = info->dwNumberOfProcessors >= 64 ? ~DWORD_PTR{0} : (DWORD_PTR{1} << info->dwNumberOfProcessors) - 1;
  info->dwProcessorType = 8664;  // PROCESSOR_AMD_X8664
  info->dwAllocationGranularity = 65536;
  info->wProcessorLevel = 6;
}

BOOL GetVersionExA(OSVERSIONINFOA* info) {
  // Report Windows 10, which every version check of the client accepts.
  if (info == nullptr) {
    SetLastError(kErrorInvalidParameter);
    return FALSE;
  }
  info->dwMajorVersion = 10;
  info->dwMinorVersion = 0;
  info->dwBuildNumber = 19045;
  info->dwPlatformId = 2;  // VER_PLATFORM_WIN32_NT
  info->szCSDVersion[0] = '\0';
  return TRUE;
}

LANGID GetUserDefaultLangID() {
  switch (AnsiCodePage()) {
    case 949: return 0x0412;  // Korean
    case 932: return 0x0411;  // Japanese
    case 936: return 0x0804;  // Chinese (simplified)
    case 950: return 0x0404;  // Chinese (traditional)
    case 874: return 0x041E;  // Thai
    case 1251: return 0x0419;  // Russian
    default: return 0x0409;   // English (United States)
  }
}

BOOL GetCPInfo(UINT codePage, void* info) {
  // CPINFO: UINT MaxCharSize; BYTE DefaultChar[2]; BYTE LeadByte[12].
  auto* bytes = static_cast<BYTE*>(info);
  std::memset(bytes, 0, sizeof(UINT) + 14);
  const UINT resolved = ResolveCodePage(codePage);
  const UINT maxSize = resolved == 949 || resolved == 936 || resolved == 950 || resolved == 932 ? 2 : resolved == CP_UTF8 ? 4 : 1;
  std::memcpy(bytes, &maxSize, sizeof(UINT));
  bytes[sizeof(UINT)] = '?';
  if (maxSize == 2) {
    bytes[sizeof(UINT) + 2] = 0x81;
    bytes[sizeof(UINT) + 3] = resolved == 932 ? 0x9F : 0xFE;
    if (resolved == 932) {
      bytes[sizeof(UINT) + 4] = 0xE0;
      bytes[sizeof(UINT) + 5] = 0xFC;
    }
  }
  return TRUE;
}

// --- modules ----------------------------------------------------------------------------

HMODULE GetModuleHandleA(LPCSTR name) {
  // The executable is the only module the port knows; its "handle" is the
  // dlopen handle of the program itself.
  if (name == nullptr) {
    static void* self = dlopen(nullptr, RTLD_NOW);
    return static_cast<HMODULE>(self);
  }
  return nullptr;
}

HMODULE LoadLibraryA(LPCSTR name) {
  // libcurl.dll is provided by the port's stand-in inside the executable
  // (Port/stubs/CurlStub.cpp); GetProcAddress finds its exported functions.
  if (name != nullptr && strcasecmp(name, "libcurl.dll") == 0) {
    return GetModuleHandleA(nullptr);
  }
  // Winsock: a module handle whose functions come from Ws2Procedure().
  if (name != nullptr && strcasecmp(name, "ws2_32.dll") == 0) {
    return Ws2Module();
  }
  PORT_LOG_DEBUG("LoadLibraryA(%s): no such module in the port", name != nullptr ? name : "(null)");
  SetLastError(kErrorModNotFound);
  return nullptr;
}

BOOL FreeLibrary(HMODULE) {
  return TRUE;
}

FARPROC GetProcAddress(HMODULE module, LPCSTR name) {
  if (module == nullptr || name == nullptr || reinterpret_cast<std::uintptr_t>(name) <= 0xFFFF) {
    SetLastError(127);  // ERROR_PROC_NOT_FOUND
    return nullptr;
  }
  if (module == Ws2Module()) {
    FARPROC procedure = Ws2Procedure(name);
    if (procedure == nullptr) {
      SetLastError(127);
    }
    return procedure;
  }
  void* symbol = dlsym(module, name);
  if (symbol == nullptr) {
    SetLastError(127);
  }
  return reinterpret_cast<FARPROC>(symbol);
}

DWORD LoadModule(LPCSTR, LPVOID) {
  return 2;  // ERROR_FILE_NOT_FOUND (values below 32 are errors)
}

// --- processes --------------------------------------------------------------------------

BOOL CreateProcessA(LPCSTR application, LPSTR commandLine, LPSECURITY_ATTRIBUTES, LPSECURITY_ATTRIBUTES, BOOL, DWORD, LPVOID, LPCSTR,
                    STARTUPINFOA*, PROCESS_INFORMATION* info) {
  // The client starts its patcher / a restarted copy of itself, which are
  // Windows programs.
  PORT_LOG_WARN("CreateProcessA(%s) is not supported on Linux", commandLine != nullptr ? commandLine
                                                                : application != nullptr ? application
                                                                                         : "");
  if (info != nullptr) {
    std::memset(info, 0, sizeof(*info));
  }
  SetLastError(kErrorNotSupported);
  return FALSE;
}

HANDLE OpenProcess(DWORD, BOOL, DWORD) {
  SetLastError(kErrorAccessDenied);
  return nullptr;
}

BOOL TerminateProcess(HANDLE process, UINT code) {
  if (process == GetCurrentProcess()) {
    std::fflush(nullptr);
    _exit(static_cast<int>(code));
  }
  SetLastError(kErrorAccessDenied);
  return FALSE;
}

void ExitProcess(UINT code) {
  // Like Windows, the process ends without running the executable's static
  // destructors (their order differs between platforms and some of the
  // client's assume Windows' teardown).
  std::fflush(nullptr);
  _exit(static_cast<int>(code));
}

}  // extern "C"

int _spawnl(int, const char* path, const char*, ...) {
  PORT_LOG_WARN("_spawnl(%s) is not supported on Linux", path != nullptr ? path : "");
  errno = ENOSYS;
  return -1;
}
