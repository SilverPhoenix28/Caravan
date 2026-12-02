#include "compat/registry/PortRegistry.h"

#include <cstdlib>
#include <cstring>
#include <fstream>
#include <map>
#include <memory>
#include <mutex>
#include <set>
#include <sstream>
#include <utility>
#include <vector>

#include "platform/Log.h"

namespace port::registry {
namespace {

// Predefined root keys (low 32 bits of HKEY_CLASSES_ROOT, ...): on 64-bit
// Windows they are sign-extended, so compare the low word only.
constexpr std::uint32_t kCurrentUser = 0x80000001u;
constexpr std::uint32_t kLocalMachine = 0x80000002u;

struct Value {
  std::string name;  // as first written (lookups are case-insensitive)
  std::uint32_t type = 0;
  std::vector<std::uint8_t> data;
};

// Canonical key path ("hklm\software\gravity soft\ragnarok") -> values by
// lower-case name.
using Store = std::map<std::string, std::map<std::string, Value>>;

struct State {
  std::mutex mutex;
  bool loaded = false;
  std::string file;
  Store store;
  // Open handles -> canonical key path.
  std::map<Handle, std::string> handles;
};

State& GetState() {
  static State state;
  return state;
}

std::string Lower(std::string text) {
  for (char& c : text) {
    if (c >= 'A' && c <= 'Z') {
      c = static_cast<char>(c - 'A' + 'a');
    }
  }
  return text;
}

// Joins `base` and `subKey` into a canonical path: lower case, single
// backslashes, no leading / trailing separator.
std::string Join(const std::string& base, const char* subKey) {
  std::string path = base;
  std::string part;
  auto flush = [&] {
    if (!part.empty()) {
      if (!path.empty()) {
        path += '\\';
      }
      path += Lower(part);
      part.clear();
    }
  };
  for (const char* c = subKey != nullptr ? subKey : ""; *c != '\0'; ++c) {
    if (*c == '\\' || *c == '/') {
      flush();
    } else {
      part += *c;
    }
  }
  flush();
  return path;
}

// Values that the official Setup.exe writes and the client reads without a
// usable fallback of its own. A port install has never run Setup, so these
// stand in until a value is stored. SOUNDMODE: without it the client's sound
// mode stays 0 (off); Setup's default is 1 (2D sound), which a Korean install
// shows next to DIGITALRATETYPE 0 (22 kHz) and DIGITALBITSTYPE 0 (16 bit), the
// client's own defaults.
struct DefaultValue {
  const char* key;   // canonical path
  const char* name;  // lower case
  std::uint32_t dword;
};

constexpr DefaultValue kDefaults[] = {
    {"hklm\\software\\gravity soft\\ragnarok", "soundmode", 1},
};

const Value* FindDefault(const std::string& key, const std::string& lowerName) {
  static const std::vector<std::pair<const DefaultValue*, Value>> values = [] {
    std::vector<std::pair<const DefaultValue*, Value>> result;
    for (const DefaultValue& entry : kDefaults) {
      Value value;
      value.name = entry.name;
      value.type = 4;  // REG_DWORD
      for (int i = 0; i < 4; ++i) {
        value.data.push_back(static_cast<std::uint8_t>(entry.dword >> (8 * i)));
      }
      result.emplace_back(&entry, std::move(value));
    }
    return result;
  }();
  for (const auto& [entry, value] : values) {
    if (key == entry->key && lowerName == entry->name) {
      return &value;
    }
  }
  return nullptr;
}

bool InScope(const std::string& path) {
  return path.rfind("hklm\\software\\gravity", 0) == 0 || path.rfind("hkcu\\software\\gravity", 0) == 0;
}

// Path of a parent handle (root or port handle); empty when unknown.
std::string ParentPath(State& state, Handle parent) {
  const auto low = static_cast<std::uint32_t>(parent & 0xFFFFFFFFu);
  if ((parent >> 32) == 0 || (parent >> 32) == 0xFFFFFFFFu) {
    if (low == kLocalMachine) {
      return "hklm";
    }
    if (low == kCurrentUser) {
      return "hkcu";
    }
  }
  const auto it = state.handles.find(parent);
  return it != state.handles.end() ? it->second : std::string();
}

std::string Hex(const std::uint8_t* data, std::size_t size) {
  static const char digits[] = "0123456789abcdef";
  std::string text;
  text.reserve(size * 2);
  for (std::size_t i = 0; i < size; ++i) {
    text += digits[data[i] >> 4];
    text += digits[data[i] & 15];
  }
  return text;
}

std::vector<std::uint8_t> Unhex(const std::string& text) {
  std::vector<std::uint8_t> bytes;
  for (std::size_t i = 0; i + 1 < text.size(); i += 2) {
    bytes.push_back(static_cast<std::uint8_t>(std::strtoul(text.substr(i, 2).c_str(), nullptr, 16)));
  }
  return bytes;
}

// File format, one record per line:
//   key <canonical path>
//   value <hex name> <type> <hex data>     (belongs to the preceding key)
void Load(State& state) {
  if (state.loaded) {
    return;
  }
  state.loaded = true;
  if (state.file.empty()) {
    const char* fromEnvironment = std::getenv("RODECOMP_REGISTRY_FILE");
    state.file = fromEnvironment != nullptr ? fromEnvironment : "rodecomp-registry.txt";
  }
  std::ifstream input(state.file, std::ios::binary);
  if (!input) {
    PORT_LOG_INFO("Registry: %s not found, starting with defaults", state.file.c_str());
    return;
  }
  std::string line;
  std::string key;
  while (std::getline(input, line)) {
    if (!line.empty() && line.back() == '\r') {
      line.pop_back();
    }
    std::istringstream fields(line);
    std::string kind;
    fields >> kind;
    if (kind == "key") {
      std::getline(fields >> std::ws, key);
      state.store[key];
    } else if (kind == "value" && !key.empty()) {
      std::string name;
      std::uint32_t type = 0;
      std::string data;
      fields >> name >> type >> data;
      const std::vector<std::uint8_t> nameBytes = Unhex(name);
      Value value;
      value.name.assign(nameBytes.begin(), nameBytes.end());
      value.type = type;
      value.data = Unhex(data);
      state.store[key][Lower(value.name)] = std::move(value);
    }
  }
  PORT_LOG_INFO("Registry: loaded %zu key(s) from %s", state.store.size(), state.file.c_str());
}

void Save(State& state) {
  std::ofstream output(state.file, std::ios::binary | std::ios::trunc);
  if (!output) {
    PORT_LOG_WARN("Registry: cannot write %s", state.file.c_str());
    return;
  }
  output << "# rodecomp port settings (registry replacement). Hex-encoded names and data.\n";
  for (const auto& [key, values] : state.store) {
    output << "key " << key << '\n';
    for (const auto& [lowerName, value] : values) {
      (void)lowerName;
      // "-" stands for an empty name / empty data (the default value has no name).
      output << "value " << (value.name.empty() ? std::string("-") : Hex(reinterpret_cast<const std::uint8_t*>(value.name.data()), value.name.size()))
             << ' ' << value.type << ' '
             << (value.data.empty() ? std::string("-") : Hex(value.data.data(), value.data.size())) << '\n';
    }
  }
}

}  // namespace

bool IsPortHandle(Handle key) {
  State& state = GetState();
  std::lock_guard lock(state.mutex);
  return state.handles.count(key) != 0;
}

bool Handles(Handle parent, const char* subKey) {
  State& state = GetState();
  std::lock_guard lock(state.mutex);
  const std::string base = ParentPath(state, parent);
  return !base.empty() && InScope(Join(base, subKey));
}

long Open(Handle parent, const char* subKey, Handle* result) {
  if (result == nullptr) {
    return kInvalidParameter;
  }
  State& state = GetState();
  std::lock_guard lock(state.mutex);
  Load(state);
  const std::string base = ParentPath(state, parent);
  if (base.empty()) {
    return kInvalidHandle;
  }
  const std::string path = Join(base, subKey);
  if (!InScope(path)) {
    return kFileNotFound;
  }
  state.store[path];
  // A unique, never-dereferenced token; odd values cannot collide with
  // pointers or Windows kernel handles (multiples of 4).
  static Handle next = 0x7E570001u;
  const Handle handle = next;
  next += 2;
  state.handles[handle] = path;
  *result = handle;
  return kSuccess;
}

long Close(Handle key) {
  State& state = GetState();
  std::lock_guard lock(state.mutex);
  return state.handles.erase(key) != 0 ? kSuccess : kInvalidHandle;
}

long QueryValue(Handle key, const char* name, std::uint32_t* type, std::uint8_t* data, std::uint32_t* size) {
  State& state = GetState();
  std::lock_guard lock(state.mutex);
  const auto handle = state.handles.find(key);
  if (handle == state.handles.end()) {
    return kInvalidHandle;
  }
  if (data != nullptr && size == nullptr) {
    return kInvalidParameter;
  }
  const auto& values = state.store[handle->second];
  const std::string lowerName = Lower(name != nullptr ? name : "");
  const auto it = values.find(lowerName);
  const Value* found = it != values.end() ? &it->second : FindDefault(handle->second, lowerName);
  if (found == nullptr) {
    return kFileNotFound;
  }
  const Value& value = *found;
  if (type != nullptr) {
    *type = value.type;
  }
  const auto needed = static_cast<std::uint32_t>(value.data.size());
  if (size == nullptr) {
    return kSuccess;
  }
  if (data == nullptr) {
    *size = needed;
    return kSuccess;
  }
  if (*size < needed) {
    *size = needed;
    return kMoreData;
  }
  if (needed != 0) {
    std::memcpy(data, value.data.data(), needed);
  }
  *size = needed;
  return kSuccess;
}

long SetValue(Handle key, const char* name, std::uint32_t type, const std::uint8_t* data, std::uint32_t size) {
  State& state = GetState();
  std::lock_guard lock(state.mutex);
  const auto handle = state.handles.find(key);
  if (handle == state.handles.end()) {
    return kInvalidHandle;
  }
  Value value;
  value.name = name != nullptr ? name : "";
  value.type = type;
  if (data != nullptr && size != 0) {
    value.data.assign(data, data + size);
  }
  state.store[handle->second][Lower(value.name)] = std::move(value);
  Save(state);
  return kSuccess;
}

void ResetForTesting(const std::string& path) {
  State& state = GetState();
  std::lock_guard lock(state.mutex);
  state.loaded = false;
  state.file = path;
  state.store.clear();
  state.handles.clear();
}

}  // namespace port::registry
