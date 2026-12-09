#include "platform/MessageBoxFilter.h"

#include <atomic>

namespace port {
namespace {

// Set once at startup, before the client shows its first box; read on any
// thread that shows one.
std::atomic<MessageBoxFilter> g_filter{nullptr};

}  // namespace

void SetMessageBoxFilter(MessageBoxFilter filter) {
  g_filter.store(filter, std::memory_order_release);
}

bool MessageBoxFiltered(const char* text, const char* caption) {
  const MessageBoxFilter filter = g_filter.load(std::memory_order_acquire);
  return filter != nullptr && filter(text, caption);
}

}  // namespace port
