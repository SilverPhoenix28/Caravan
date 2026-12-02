# rodecomp port

A second, portable build of the client for **Windows x64** and **Linux x86_64**,
with **Vulkan** as its only renderer. It sits next to the matching x86 build and
never replaces it: `scripts/exe/build_exe.py`, `td check` and `td compile` are
unaffected by anything in this folder.

The port is for private and development servers (for example rAthena, see
`scripts/rathena`). It contains no anti-cheat, protector or DRM code, and ships
no proprietary binaries or game data: bring your own RO data folder.

Current state: **phase 3 done**. `ragexe` is the decompiled client, linked
with the port layer, on Windows x64 (MSVC) and Linux (GCC, Clang). It boots
with real data: every manager, the Lua scripts and the encrypted GRF data load,
and the login screen renders: the client's own Direct3D 9 backend runs on the
port's Direct3D 9 implementation over Vulkan (phase 4, in progress). There is
no sound yet (phase 7).
See [`STATUS.md`](STATUS.md) for progress and [`NOTES.md`](NOTES.md) for the
survey, design decisions and what each phase found.

## Building

Requirements: CMake ≥ 3.25, Ninja, a C++20 compiler (MSVC 19.3x x64 or
clang-cl on Windows; GCC ≥ 13 or Clang ≥ 17 on Linux), and network access on the
first configure (dependencies are downloaded and pinned by hash). No Vulkan SDK
is needed to build; running needs a Vulkan 1.2 driver.

```sh
# Windows, from an "x64 Native Tools" prompt (or after vcvars64.bat)
cmake --preset windows-msvc
cmake --build --preset windows-msvc
ctest --preset windows-msvc

# Linux
cmake --preset linux-gcc        # or linux-clang
cmake --build --preset linux-gcc
ctest --preset linux-gcc
```

Linux needs the usual SDL3 build dependencies (X11/Wayland/xkbcommon headers),
FreeType and fontconfig (`libfreetype-dev libfontconfig-dev`), and a Korean
font at run time for Korean text (e.g. `fonts-nanum`);
see the package list in `.github/workflows/port.yml`. Clang builds (including
clang-cl) also need Python 3: units with Korean text are compiled from copies
whose string literals are rewritten as CP949 escapes (`cmake/cp949_literals.py`).

Option `-DRODECOMP_PORT_BUILD_CLIENT=OFF` skips the decompiled client sources.

Outputs land in `build/port/<preset>/` (`bin/ragexe`, `tests/`).

## Running

```sh
build/port/windows-msvc/bin/ragexe.exe --data <RO folder> [--frames N]
build/port/linux-gcc/bin/ragexe --data <RO folder> [--frames N]
```

**Use a copy of your RO folder.** Like the original, the client writes to its
data folder: it can compact `data.grf` at start (`CGPakUpdate`), and it creates
`savedata/`, `Replay/`, `memo/` and the port's settings file
`rodecomp-registry.txt` (the client's registry settings; the real registry is
not touched).

| Option | Meaning |
|---|---|
| `--data DIR` | the RO data folder (default: the current directory) |
| `--server HOST` | the private server (default 127.0.0.1); the client's built-in official server names resolve to it, the port never contacts official servers |
| `--frames N` | close the client after N frames, and answer message boxes with their default button (smoke tests) |
| `--help` | usage |

| Environment variable | Meaning |
|---|---|
| `RODECOMP_DATA_DIR` | same as `--data` |
| `RODECOMP_SERVER` | same as `--server` |
| `RODECOMP_NO_DIALOGS=1` | log message boxes instead of showing them |
| `RODECOMP_REGISTRY_FILE` | another location for `rodecomp-registry.txt` |
| `RODECOMP_CODEPAGE` | the client's ANSI code page on Linux (default 949, Korean) |
| `RODECOMP_HEADLESS=1` | render without a window (Linux also does so when SDL has no video driver) |
| `RODECOMP_LOG=debug` | verbose logging |
| `RODECOMP_HEAP_CHECK=1` | Windows: validate the heap at Lua loads and message boxes (debugging) |
| `RODECOMP_VK_VALIDATION=1` | enable the Khronos validation layer (errors are logged and counted) |
| `RODECOMP_SCREENSHOT=file.png` | write the back buffer of frame `RODECOMP_SCREENSHOT_FRAME` (default 60) |
| `RODECOMP_INPUT_SCRIPT` | scripted input, e.g. `200:click 585 584;260:key 13;300:text abc` (debugging; `click` moves the real cursor on Windows) |

Logging in (Korean client): the account and password go on the command line
like the official launcher passes them, `-t:<password> <account> <sex> <server>`;
for the local rAthena (`scripts/rathena`): `ragexe --data <RO folder> -t:tester tester M Local`.

Exit codes of `ragexe`: the client's own exit code (0 normally), 3 when the
data folder cannot be used.

`port_vkclear` is the phase 1 Vulkan demo (an SDL3 window cleared to a colour),
kept as the GPU smoke test: `--frames N`, `--vsync fifo|mailbox|immediate`,
`--fullscreen`, `--validation` (or `RODECOMP_VK_VALIDATION=1`; exit code 1 on
validation errors), `--device N` (or `RODECOMP_VK_DEVICE=N`).
`RODECOMP_TEST_REQUIRE_GPU=1` makes GPU tests fail instead of skipping when no
Vulkan driver is found (CI). `port_grf_probe <archive> <names...>` opens GRF
entries through the client's archive code.

## Layout

```
Port/
  CMakeLists.txt     top-level port build (also added from the root CMakeLists.txt)
  sources.cmake      which Source/ units are compiled (from data/compile.json) and which are replaced
  cmake/             compiler options, pinned dependencies, CP949 literal converter
  client/            the decompiled client as CMake targets; ragexe; per-unit linkage files
  compat/            PortPrelude.h, MSVC keyword / CRT shims, Linux stand-ins for Windows SDK headers,
                     the Linux Win32 layer (linux/impl), registry store, crypto, Windows import overrides
  platform/          SDL3 window, logging (PORT_TODO)
  render/d3d9/       Direct3D 9 (the interfaces the client uses) on Vulkan, fixed-function shaders, D3DX
  render/vulkan/     instance, device selection, swapchain, frame loop
  render/shadow/     port version of Render/DX7/RenderSystemDX7.h (DX7 requests use Direct3D 9)
  app/               ragexe's main() and data folder switch; port_vkclear
  stubs/             inert stand-ins (security, Bink/Miles/Granny, services, libcurl)
  media/             ijl15 on stb_image
  tests/             unit tests and headless GPU tests
  tools/             generators, census scripts, port_grf_probe
```

Folders from the full plan (`audio/`, `video/`, `net/`, `text/`, `config/`,
`setup/`) are added by the phase that first needs them.

Port code is ordinary, commented C++20. The no-comments and annotation rules of
`CODING_RULES.md` apply only to `Source/`.
