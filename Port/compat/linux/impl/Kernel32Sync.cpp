// Linux: kernel32 handles, threads and synchronisation objects.
//
// Waitable objects (threads, mutexes, semaphores, events) share one process-
// wide lock and condition variable. The client waits on a handful of objects
// (its async work queue, the deferred model loader, a fade thread), so one
// lock keeps WaitForMultipleObjects simple and correct without contention
// worth optimising.
#include <pthread.h>
#include <time.h>

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstring>
#include <mutex>
#include <unordered_map>

#include "Win32Internal.h"
#include "platform/Log.h"
#include "process.h"
#include "platform/NoDestroy.h"

namespace port::win32 {

namespace {

thread_local DWORD t_lastError = 0;
std::atomic<DWORD> g_nextThreadId{1};
thread_local DWORD t_threadId = 0;

PORT_NO_DESTROY std::mutex g_waitMutex;

// The condition variable every wait sleeps on. Leaked on purpose, on every
// compiler (PORT_NO_DESTROY is Clang-only): when the client calls exit()
// while its worker threads still wait here (the async work queue, the model
// loader; e.g. "Cannot init d3d" at start-up), a static destructor would run
// pthread_cond_destroy with waiters, which glibc answers by blocking forever,
// so the process hung instead of exiting.
std::condition_variable& WaitChanged() {
  static auto* const changed = new std::condition_variable;
  return *changed;
}

// Base of everything WaitForSingleObject / WaitForMultipleObjects accept.
// Both functions run with g_waitMutex held.
struct Waitable : KernelObject {
  virtual bool Signaled(DWORD thread) const = 0;
  // Called once the wait is satisfied: consumes the signal (auto-reset event,
  // semaphore count, mutex ownership).
  virtual void Acquire(DWORD thread) = 0;
};

struct ThreadObject : Waitable {
  DWORD id = 0;
  bool finished = false;
  bool suspended = false;
  DWORD exitCode = 259;  // STILL_ACTIVE
  LPTHREAD_START_ROUTINE start = nullptr;
  LPVOID parameter = nullptr;
  bool Signaled(DWORD) const override { return finished; }
  void Acquire(DWORD) override {}
};

struct MutexObject : Waitable {
  DWORD owner = 0;
  int recursion = 0;
  bool Signaled(DWORD thread) const override { return owner == 0 || owner == thread; }
  void Acquire(DWORD thread) override {
    owner = thread;
    ++recursion;
  }
};

struct SemaphoreObject : Waitable {
  LONG count = 0;
  LONG maximum = 0;
  bool Signaled(DWORD) const override { return count > 0; }
  void Acquire(DWORD) override { --count; }
};

struct EventObject : Waitable {
  bool manualReset = false;
  bool signaled = false;
  bool Signaled(DWORD) const override { return signaled; }
  void Acquire(DWORD) override {
    if (!manualReset) {
      signaled = false;
    }
  }
};

// Named objects live for the process; "MutexInit" (the client's single-
// instance mutex) is the only name the client uses.
// Process-lifetime state of the shims is allocated once and never destroyed:
// the client's own static destructors (PakRegistry unmapping its GRF view,
// ...) call into the shims after main() returns, in an order C++ leaves
// unspecified across files.
std::unordered_map<std::string, std::shared_ptr<KernelObject>>& NamedObjects() {
  static auto& value = *new std::unordered_map<std::string, std::shared_ptr<KernelObject>>;
  return value;
}

DWORD Wait(DWORD count, const HANDLE* handles, bool waitAll, DWORD milliseconds) {
  std::vector<std::shared_ptr<Waitable>> objects;
  for (DWORD index = 0; index < count; ++index) {
    auto object = ObjectAs<Waitable>(handles[index]);
    if (!object) {
      SetLastError(kErrorInvalidHandle);
      return WAIT_FAILED;
    }
    objects.push_back(std::move(object));
  }
  const DWORD thread = CurrentThreadId();
  std::unique_lock lock(g_waitMutex);
  const auto ready = [&]() -> DWORD {
    if (waitAll) {
      for (const auto& object : objects) {
        if (!object->Signaled(thread)) {
          return WAIT_TIMEOUT;
        }
      }
      for (const auto& object : objects) {
        object->Acquire(thread);
      }
      return WAIT_OBJECT_0;
    }
    for (DWORD index = 0; index < count; ++index) {
      if (objects[index]->Signaled(thread)) {
        objects[index]->Acquire(thread);
        return WAIT_OBJECT_0 + index;
      }
    }
    return WAIT_TIMEOUT;
  };
  DWORD result = ready();
  if (result != WAIT_TIMEOUT || milliseconds == 0) {
    return result;
  }
  if (milliseconds == INFINITE) {
    WaitChanged().wait(lock, [&] { return (result = ready()) != WAIT_TIMEOUT; });
    return result;
  }
  WaitChanged().wait_for(lock, std::chrono::milliseconds(milliseconds), [&] { return (result = ready()) != WAIT_TIMEOUT; });
  return result;
}

void* ThreadMain(void* argument) {
  auto* holder = static_cast<std::shared_ptr<ThreadObject>*>(argument);
  std::shared_ptr<ThreadObject> thread = std::move(*holder);
  delete holder;
  t_threadId = thread->id;
  {
    std::unique_lock lock(g_waitMutex);
    WaitChanged().wait(lock, [&] { return !thread->suspended; });
  }
  const DWORD code = thread->start(thread->parameter);
  {
    std::lock_guard lock(g_waitMutex);
    thread->exitCode = code;
    thread->finished = true;
  }
  WaitChanged().notify_all();
  return nullptr;
}

}  // namespace

HANDLE MakeHandle(std::shared_ptr<KernelObject> object) {
  auto* box = new HandleBox;
  box->object = std::move(object);
  return box;
}

std::shared_ptr<KernelObject> ObjectFromHandle(HANDLE handle) {
  const auto value = reinterpret_cast<std::uintptr_t>(handle);
  // Null, INVALID_HANDLE_VALUE and the pseudo handles (-1, -2) are never boxes.
  if (handle == nullptr || value >= static_cast<std::uintptr_t>(-16) || value % alignof(HandleBox) != 0) {
    return nullptr;
  }
  const auto* box = static_cast<const HandleBox*>(handle);
  return box->magic == HandleBox::kMagic ? box->object : nullptr;
}

DWORD CurrentThreadId() {
  if (t_threadId == 0) {
    t_threadId = g_nextThreadId++;
  }
  return t_threadId;
}

DWORD ErrorFromErrno(int error) {
  switch (error) {
    case 0: return 0;
    case ENOENT: return kErrorFileNotFound;
    case ENOTDIR: return kErrorPathNotFound;
    case EACCES:
    case EPERM:
    case EROFS: return kErrorAccessDenied;
    case EEXIST: return kErrorAlreadyExists;
    case ENOMEM: return kErrorNotEnoughMemory;
    case EBADF: return kErrorInvalidHandle;
    case ENOTEMPTY: return kErrorDirNotEmpty;
    case EINVAL: return kErrorInvalidParameter;
    default: return 31;  // ERROR_GEN_FAILURE
  }
}

void SetLastErrorFromErrno() {
  SetLastError(ErrorFromErrno(errno));
}

std::uint64_t MonotonicMilliseconds() {
  timespec now;
  clock_gettime(CLOCK_MONOTONIC, &now);
  return static_cast<std::uint64_t>(now.tv_sec) * 1000u + static_cast<std::uint64_t>(now.tv_nsec) / 1000000u;
}

}  // namespace port::win32

using namespace port::win32;

extern "C" {

DWORD GetLastError() {
  return t_lastError;
}

void SetLastError(DWORD error) {
  t_lastError = error;
}

BOOL CloseHandle(HANDLE handle) {
  if (!ObjectFromHandle(handle)) {
    SetLastError(kErrorInvalidHandle);
    return FALSE;
  }
  auto* box = static_cast<HandleBox*>(handle);
  box->magic = 0;
  delete box;
  return TRUE;
}

// --- processes and threads ------------------------------------------------------------

HANDLE GetCurrentProcess() {
  return reinterpret_cast<HANDLE>(static_cast<std::intptr_t>(-1));
}

DWORD GetCurrentProcessId() {
  return static_cast<DWORD>(getpid());
}

HANDLE GetCurrentThread() {
  return reinterpret_cast<HANDLE>(static_cast<std::intptr_t>(-2));
}

DWORD GetCurrentThreadId() {
  return CurrentThreadId();
}

BOOL SetPriorityClass(HANDLE, DWORD) {
  return TRUE;
}

BOOL SetThreadPriority(HANDLE, int) {
  // Raising priorities needs privileges on Linux; the client runs fine at the
  // default one.
  return TRUE;
}

HANDLE CreateThread(LPSECURITY_ATTRIBUTES, SIZE_T stackSize, LPTHREAD_START_ROUTINE start, LPVOID parameter, DWORD flags,
                    LPDWORD threadId) {
  auto thread = std::make_shared<ThreadObject>();
  thread->id = g_nextThreadId++;
  thread->start = start;
  thread->parameter = parameter;
  thread->suspended = (flags & CREATE_SUSPENDED) != 0;
  pthread_attr_t attributes;
  pthread_attr_init(&attributes);
  pthread_attr_setdetachstate(&attributes, PTHREAD_CREATE_DETACHED);
  // Windows' default is 1 MB; the client's threads are sized for that.
  pthread_attr_setstacksize(&attributes, stackSize != 0 ? std::max<SIZE_T>(stackSize, 65536) : 1024 * 1024);
  auto* holder = new std::shared_ptr<ThreadObject>(thread);
  pthread_t handle;
  const int status = pthread_create(&handle, &attributes, &ThreadMain, holder);
  pthread_attr_destroy(&attributes);
  if (status != 0) {
    delete holder;
    SetLastError(kErrorNotEnoughMemory);
    return nullptr;
  }
  if (threadId != nullptr) {
    *threadId = thread->id;
  }
  return MakeHandle(thread);
}

// Suspending another running thread has no portable equivalent. The only caller,
// NThread::Suspend, is never used by the client and treats this as "not suspended".
DWORD SuspendThread(HANDLE) {
  SetLastError(kErrorInvalidHandle);
  return static_cast<DWORD>(-1);
}

DWORD ResumeThread(HANDLE handle) {
  auto thread = ObjectAs<ThreadObject>(handle);
  if (!thread) {
    SetLastError(kErrorInvalidHandle);
    return static_cast<DWORD>(-1);
  }
  DWORD previous;
  {
    std::lock_guard lock(g_waitMutex);
    previous = thread->suspended ? 1 : 0;
    thread->suspended = false;
  }
  WaitChanged().notify_all();
  return previous;
}

BOOL GetExitCodeThread(HANDLE handle, LPDWORD code) {
  auto thread = ObjectAs<ThreadObject>(handle);
  if (!thread || code == nullptr) {
    SetLastError(kErrorInvalidHandle);
    return FALSE;
  }
  std::lock_guard lock(g_waitMutex);
  *code = thread->exitCode;
  return TRUE;
}

void Sleep(DWORD milliseconds) {
  if (milliseconds == 0) {
    sched_yield();
    return;
  }
  timespec duration{static_cast<time_t>(milliseconds / 1000), static_cast<long>(milliseconds % 1000) * 1000000L};
  while (nanosleep(&duration, &duration) != 0 && errno == EINTR) {
  }
}

// --- waiting ----------------------------------------------------------------------------

DWORD WaitForSingleObject(HANDLE handle, DWORD milliseconds) {
  return Wait(1, &handle, false, milliseconds);
}

DWORD WaitForMultipleObjects(DWORD count, const HANDLE* handles, BOOL waitAll, DWORD milliseconds) {
  if (count == 0 || count > 64 || handles == nullptr) {
    SetLastError(kErrorInvalidParameter);
    return WAIT_FAILED;
  }
  return Wait(count, handles, waitAll != FALSE, milliseconds);
}

HANDLE CreateMutexA(LPSECURITY_ATTRIBUTES, BOOL initialOwner, LPCSTR name) {
  std::lock_guard lock(g_waitMutex);
  if (name != nullptr && name[0] != '\0') {
    const auto found = NamedObjects().find(std::string("mutex:") + name);
    if (found != NamedObjects().end()) {
      SetLastError(kErrorAlreadyExists);
      return MakeHandle(found->second);
    }
  }
  auto mutex = std::make_shared<MutexObject>();
  if (initialOwner) {
    mutex->Acquire(CurrentThreadId());
  }
  if (name != nullptr && name[0] != '\0') {
    NamedObjects().emplace(std::string("mutex:") + name, mutex);
  }
  SetLastError(0);
  return MakeHandle(mutex);
}

BOOL ReleaseMutex(HANDLE handle) {
  auto mutex = ObjectAs<MutexObject>(handle);
  if (!mutex) {
    SetLastError(kErrorInvalidHandle);
    return FALSE;
  }
  {
    std::lock_guard lock(g_waitMutex);
    if (mutex->owner != CurrentThreadId()) {
      SetLastError(288);  // ERROR_NOT_OWNER
      return FALSE;
    }
    if (--mutex->recursion == 0) {
      mutex->owner = 0;
    }
  }
  WaitChanged().notify_all();
  return TRUE;
}

HANDLE CreateSemaphoreA(LPSECURITY_ATTRIBUTES, LONG initial, LONG maximum, LPCSTR) {
  if (maximum <= 0 || initial < 0 || initial > maximum) {
    SetLastError(kErrorInvalidParameter);
    return nullptr;
  }
  auto semaphore = std::make_shared<SemaphoreObject>();
  semaphore->count = initial;
  semaphore->maximum = maximum;
  SetLastError(0);
  return MakeHandle(semaphore);
}

BOOL ReleaseSemaphore(HANDLE handle, LONG count, LPLONG previous) {
  auto semaphore = ObjectAs<SemaphoreObject>(handle);
  if (!semaphore || count <= 0) {
    SetLastError(semaphore ? kErrorInvalidParameter : kErrorInvalidHandle);
    return FALSE;
  }
  {
    std::lock_guard lock(g_waitMutex);
    if (semaphore->count > semaphore->maximum - count) {
      SetLastError(298);  // ERROR_TOO_MANY_POSTS
      return FALSE;
    }
    if (previous != nullptr) {
      *previous = semaphore->count;
    }
    semaphore->count += count;
  }
  WaitChanged().notify_all();
  return TRUE;
}

HANDLE CreateEventA(LPSECURITY_ATTRIBUTES, BOOL manualReset, BOOL initialState, LPCSTR) {
  auto event = std::make_shared<EventObject>();
  event->manualReset = manualReset != FALSE;
  event->signaled = initialState != FALSE;
  SetLastError(0);
  return MakeHandle(event);
}

BOOL SetEvent(HANDLE handle) {
  auto event = ObjectAs<EventObject>(handle);
  if (!event) {
    SetLastError(kErrorInvalidHandle);
    return FALSE;
  }
  {
    std::lock_guard lock(g_waitMutex);
    event->signaled = true;
  }
  WaitChanged().notify_all();
  return TRUE;
}

BOOL ResetEvent(HANDLE handle) {
  auto event = ObjectAs<EventObject>(handle);
  if (!event) {
    SetLastError(kErrorInvalidHandle);
    return FALSE;
  }
  std::lock_guard lock(g_waitMutex);
  event->signaled = false;
  return TRUE;
}

// --- critical sections ----------------------------------------------------------------

void InitializeCriticalSection(LPCRITICAL_SECTION section) {
  std::memset(section, 0, sizeof(*section));
  section->implementation = new std::recursive_mutex;
}

BOOL InitializeCriticalSectionAndSpinCount(LPCRITICAL_SECTION section, DWORD) {
  InitializeCriticalSection(section);
  return TRUE;
}

void DeleteCriticalSection(LPCRITICAL_SECTION section) {
  delete static_cast<std::recursive_mutex*>(section->implementation);
  section->implementation = nullptr;
}

void EnterCriticalSection(LPCRITICAL_SECTION section) {
  static_cast<std::recursive_mutex*>(section->implementation)->lock();
  ++section->recursionCount;
}

void LeaveCriticalSection(LPCRITICAL_SECTION section) {
  --section->recursionCount;
  static_cast<std::recursive_mutex*>(section->implementation)->unlock();
}

// --- MSVC CRT threads -----------------------------------------------------------------

namespace {
struct BeginThreadStart {
  unsigned (*start)(void*);
  void* argument;
};
DWORD BeginThreadMain(LPVOID parameter) {
  const BeginThreadStart start = *static_cast<BeginThreadStart*>(parameter);
  delete static_cast<BeginThreadStart*>(parameter);
  return start.start(start.argument);
}
}  // namespace

std::uintptr_t _beginthreadex(void* security, unsigned stackSize, unsigned (*start)(void*), void* argument, unsigned flags,
                              unsigned* threadId) {
  auto* trampoline = new BeginThreadStart{start, argument};
  DWORD id = 0;
  HANDLE handle = CreateThread(static_cast<LPSECURITY_ATTRIBUTES>(security), stackSize, &BeginThreadMain, trampoline, flags, &id);
  if (handle == nullptr) {
    delete trampoline;
    return 0;
  }
  if (threadId != nullptr) {
    *threadId = id;
  }
  return reinterpret_cast<std::uintptr_t>(handle);
}

void _endthreadex(unsigned code) {
  PORT_LOG_ERROR("_endthreadex(%u) is not supported by the port", code);
  std::abort();
}

}  // extern "C"
