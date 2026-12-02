// The port's registry store (Port/compat/registry): scope, Win32 query
// semantics (size probe, ERROR_MORE_DATA, missing values) and persistence.
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>

#include "TestMain.h"
#include "compat/registry/PortRegistry.h"

namespace reg = port::registry;

namespace {

constexpr reg::Handle kLocalMachine = static_cast<reg::Handle>(static_cast<std::intptr_t>(static_cast<std::int32_t>(0x80000002u)));
constexpr reg::Handle kCurrentUser = 0x80000001u;
constexpr std::uint32_t kRegDword = 4;
constexpr std::uint32_t kRegSz = 1;

}  // namespace

int main() {
  const std::string file = "port_registry_test.txt";
  std::remove(file.c_str());
  reg::ResetForTesting(file);

  // Scope: the client's keys only, from either root, any spelling.
  PORT_CHECK(reg::Handles(kLocalMachine, "Software\\Gravity Soft\\Ragnarok"));
  PORT_CHECK(reg::Handles(kLocalMachine, "SOFTWARE\\Gravity Soft\\RenewSetup"));
  PORT_CHECK(reg::Handles(kCurrentUser, "Software\\Gravity\\RagnarokOnline"));
  PORT_CHECK(!reg::Handles(kLocalMachine, "Software\\Microsoft\\Windows"));

  // Keys exist implicitly (ReadSetup's first-run check).
  reg::Handle key = 0;
  PORT_CHECK(reg::Open(kLocalMachine, "Software\\Gravity Soft\\Ragnarok", &key) == reg::kSuccess);
  PORT_CHECK(reg::IsPortHandle(key));
  PORT_CHECK(reg::Open(kLocalMachine, "Software\\Microsoft", &key) != reg::kSuccess || !reg::IsPortHandle(key));
  PORT_CHECK(reg::Open(kLocalMachine, "Software\\Gravity Soft\\Ragnarok", &key) == reg::kSuccess);

  // Missing value.
  std::uint32_t type = 0;
  std::uint32_t value = 0;
  std::uint32_t size = sizeof(value);
  PORT_CHECK(reg::QueryValue(key, "WIDTH", &type, reinterpret_cast<std::uint8_t*>(&value), &size) == reg::kFileNotFound);

  // Setup.exe defaults stand in for values never stored: sound on (2D).
  size = sizeof(value);
  PORT_CHECK(reg::QueryValue(key, "SOUNDMODE", &type, reinterpret_cast<std::uint8_t*>(&value), &size) == reg::kSuccess);
  PORT_CHECK(type == kRegDword && value == 1 && size == 4);
  value = 0;
  PORT_CHECK(reg::SetValue(key, "SoundMode", kRegDword, reinterpret_cast<const std::uint8_t*>(&value), sizeof(value)) == reg::kSuccess);
  value = 7;
  size = sizeof(value);
  PORT_CHECK(reg::QueryValue(key, "SOUNDMODE", &type, reinterpret_cast<std::uint8_t*>(&value), &size) == reg::kSuccess && value == 0);

  // DWORD round trip, case-insensitive names.
  value = 1280;
  PORT_CHECK(reg::SetValue(key, "WIDTH", kRegDword, reinterpret_cast<const std::uint8_t*>(&value), sizeof(value)) == reg::kSuccess);
  value = 0;
  size = sizeof(value);
  PORT_CHECK(reg::QueryValue(key, "width", &type, reinterpret_cast<std::uint8_t*>(&value), &size) == reg::kSuccess);
  PORT_CHECK(type == kRegDword && value == 1280 && size == 4);

  // String: size probe and a too-small buffer.
  const char text[] = "\xB6\xF3\xB1\xD7\xB3\xAA\xB7\xCE\xC5\xA9";  // CP949 bytes survive unchanged
  PORT_CHECK(reg::SetValue(key, "ID", kRegSz, reinterpret_cast<const std::uint8_t*>(text), sizeof(text)) == reg::kSuccess);
  size = 0;
  PORT_CHECK(reg::QueryValue(key, "ID", &type, nullptr, &size) == reg::kSuccess && size == sizeof(text));
  char small[4] = {};
  size = sizeof(small);
  PORT_CHECK(reg::QueryValue(key, "ID", &type, reinterpret_cast<std::uint8_t*>(small), &size) == reg::kMoreData && size == sizeof(text));
  PORT_CHECK(reg::Close(key) == reg::kSuccess);
  PORT_CHECK(!reg::IsPortHandle(key));

  // Persistence: reload from the file.
  reg::ResetForTesting(file);
  PORT_CHECK(reg::Open(kLocalMachine, "software\\gravity soft\\ragnarok", &key) == reg::kSuccess);
  char loaded[32] = {};
  size = sizeof(loaded);
  PORT_CHECK(reg::QueryValue(key, "ID", &type, reinterpret_cast<std::uint8_t*>(loaded), &size) == reg::kSuccess);
  PORT_CHECK(type == kRegSz && size == sizeof(text) && std::memcmp(loaded, text, sizeof(text)) == 0);
  value = 0;
  size = sizeof(value);
  PORT_CHECK(reg::QueryValue(key, "WIDTH", &type, reinterpret_cast<std::uint8_t*>(&value), &size) == reg::kSuccess && value == 1280);
  reg::Close(key);

  std::remove(file.c_str());
  return port::test::Finish();
}
