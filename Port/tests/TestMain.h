// A deliberately tiny test harness: the port's tests are few and run in CI on
// machines without a GPU, so a framework dependency is not worth it yet.
#pragma once

#include <cstdio>
#include <cstdlib>

namespace port::test {

inline int g_failures = 0;

// CTest treats this exit code as "skipped" (SKIP_RETURN_CODE), e.g. when no
// Vulkan driver is installed on a CI runner.
inline constexpr int kSkipped = 77;

// Exit code for "no GPU": skipped normally, but a failure when the runner
// promises a Vulkan driver (RODECOMP_TEST_REQUIRE_GPU=1, set by CI on Linux
// where lavapipe is installed), so a broken driver setup cannot pass silently.
inline int NoGpuExitCode() {
  const char* required = std::getenv("RODECOMP_TEST_REQUIRE_GPU");
  return required != nullptr && required[0] == '1' ? 1 : kSkipped;
}

inline int Finish() {
  if (g_failures != 0) {
    std::fprintf(stderr, "%d check(s) failed\n", g_failures);
    return 1;
  }
  std::fprintf(stderr, "all checks passed\n");
  return 0;
}

}  // namespace port::test

#define PORT_CHECK(condition)                                                        \
  do {                                                                               \
    if (!(condition)) {                                                              \
      std::fprintf(stderr, "%s:%d: check failed: %s\n", __FILE__, __LINE__, #condition); \
      ++::port::test::g_failures;                                                    \
    }                                                                                \
  } while (0)
