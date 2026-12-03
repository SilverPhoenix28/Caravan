// port_grf_probe: opens a GRF through the client's own archive code
// (Source/Archive: PakRegistry / CGPak) and reports, per entry name, whether it
// is found and whether it extracts. A debugging tool for the 64-bit archive
// path; it links the same client objects as caravan.
//
// Usage: port_grf_probe <archive> <entry name>...
//   e.g. port_grf_probe data.grf "data\luafiles514\lua files\skillinfoz\jobinheritlist.lub"
// Run it from the data folder (the archive code resolves names relative to it).
// With RODECOMP_PROBE_OUT=DIR, each entry that reads is also saved to
// DIR/<entry name, backslashes as underscores>.
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <string>

#include "Archive/PakRegistry.h"

int main(int argc, char** argv) {
  if (argc < 2) {
    std::fprintf(stderr, "usage: port_grf_probe <archive> <entry name>...\n");
    return 2;
  }
  const bool opened = g_pakRegistry.Add(argv[1]);
  std::printf("open %s: %s\n", argv[1], opened ? "ok" : "FAILED");
  int failures = opened ? 0 : 1;
  for (int index = 2; index < argc; ++index) {
    const char* name = argv[index];
    const bool exists = g_pakRegistry.Exists(name, false);
    std::uint32_t size = 0;
    void* data = exists ? g_pakRegistry.ReadArchive(name, &size) : nullptr;
    std::printf("%-70s exists=%d read=%s size=%u", name, exists ? 1 : 0, data != nullptr ? "ok" : "FAILED", size);
    if (data != nullptr) {
      const auto* bytes = static_cast<const unsigned char*>(data);
      std::printf("  head:");
      for (std::uint32_t i = 0; i < 12 && i < size; ++i) {
        std::printf(" %02x", bytes[i]);
      }
      if (const char* out = std::getenv("RODECOMP_PROBE_OUT")) {
        std::string path = std::string(out) + "/";
        for (const char* c = name; *c != 0; ++c) {
          path += (*c == '\\' || *c == '/') ? '_' : *c;
        }
        if (std::FILE* file = std::fopen(path.c_str(), "wb")) {
          std::fwrite(data, 1, size, file);
          std::fclose(file);
        }
      }
      g_pakRegistry.Free(data);
    } else {
      ++failures;
    }
    std::printf("\n");
  }
  return failures == 0 ? 0 : 1;
}
