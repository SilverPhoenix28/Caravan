# Caravan

**A portable Ragnarok Online client for Windows x64, Linux and macOS, rendered with Vulkan.**

Caravan takes the decompiled Ragnarok Online client (Ragexe 2026-02-19) and
builds it as a native 64-bit program on today's systems. It plays on servers
such as [rAthena](https://github.com/rathena/rathena).
Bring your own RO data folder: the repository ships no game data and no
proprietary libraries.

| Platform | Compiler | State |
|---|---|---|
| Windows x64 | MSVC 19.3x, clang-cl | playable: log in, maps, combat, skills, UI, 3D world, sound |
| Linux x86_64 | GCC ≥ 13, Clang ≥ 17 | builds and runs (tested in a WSLg window) |
| macOS on Apple Silicon | Apple Clang (Vulkan on MoltenVK) | builds, logs in, enters maps; `.app` bundle |

Port phases 1 to 6 (build, link, 2D, network, 3D, Granny models) are done.
Phase 7 (audio is done; video and IME text input remain) and phase 8 (macOS)
are in progress. [`docs/STATUS.md`](docs/STATUS.md) has the milestones and
what comes next.

## What is different from the original client

- **Renderer**: Direct3D 9, as the client uses it, implemented on Vulkan 1.2,
  so one renderer covers all three platforms (MoltenVK on macOS).
- **Platform layer**: SDL3 for windows and input; a Win32 compatibility layer
  for Linux and macOS (paths, registry, code pages, CRT).
- **Middleware rewritten in the open**: Miles Sound System on miniaudio,
  Granny2 `.gr2` models through Caravan's own loader, ijl15 on stb_image.
- **Your server**: the client's built-in official server names all resolve
  to the server you choose (`--server`, default 127.0.0.1). Caravan never
  contacts official servers.

## Quick start

Requirements: CMake ≥ 3.25, Ninja, a C++20 compiler and network access on
the first configure (dependencies are downloaded and pinned by hash).
Running needs a Vulkan 1.2 driver; building does not need the Vulkan SDK.

```sh
# Windows, from an "x64 Native Tools" prompt
cmake --preset windows-msvc
cmake --build --preset windows-msvc
ctest --preset windows-msvc

# Linux
cmake --preset linux-gcc          # or linux-clang
cmake --build --preset linux-gcc

# macOS (Apple Silicon)
brew install cmake ninja freetype fontconfig molten-vk vulkan-loader
cmake --preset macos-clang
cmake --build --preset macos-clang --target ragexe_app   # bin/ragexe.app
```

Then run it against your server, with a **copy** of your RO folder (the
client writes to its data folder, like the original):

```sh
build/port/<preset>/bin/ragexe --data <RO folder> --server 127.0.0.1 \
    -t:<password> <account> <M|F> "<server name>"
```

A local rAthena for testing is in [`scripts/rathena`](scripts/rathena)
(Docker). Linux packages, every option and environment variable, and the
source layout are in [`docs/README.md`](docs/README.md).

## Repository

```
Port/         Caravan: the portable build (CMake), compatibility layer, Vulkan renderer,
              audio, Granny2 loader, tests and tools
Source/       the decompiled client (C++), shared with the matching build
ThirdParty/   third-party sources the client was built with
Recovered/    recovered sources used by the matching build only
scripts/      matching build (exe/), local rAthena (rathena/), decompilation workspace helpers
data/         compile.json and other data for the matching build
docs/         Caravan's documentation: build and run, status, notes, contributor guide
```

## Built on rodecomp

Caravan grew out of [rodecomp](https://github.com/rodecomp/rodecomp), a
matching decompilation of Ragexe 2026-02-19: C++ that compiles, with MSVC
v142 for x86, to the same machine code as the original executable. `Source/`
is that decompilation, and Caravan compiles the same files.

That matching build still lives here and must stay byte-identical: Caravan
changes `Source/` only in ways that compile to the same x86 code, and fixes
everything else under `Port/`.

```sh
python scripts/exe/build_exe.py    # matching x86 build -> build/exe/Ragexe.exe
python scripts/exe/gen_ide.py      # optional: build/Ragexe.sln and a compilation database
```

## Contributing

- Work on Caravan (anything under `Port/`, and `Source/` edits for 64-bit or
  other platforms): read [`AGENTS.md`](AGENTS.md) for the rules,
  build and test commands, and commit and pull request conventions;
  [`docs/NOTES.md`](docs/NOTES.md) records the design decisions and what each
  phase found.
- Decompilation work (matching functions with the `td` workflow): read
  [`docs/DECOMPILATION.md`](docs/DECOMPILATION.md) and [`CODING_RULES.md`](CODING_RULES.md).

Caravan's code is ordinary, commented C++20. The no-comments and annotation
rules of `CODING_RULES.md` apply only to `Source/`.

## Credits

Caravan is built on [rodecomp](https://github.com/rodecomp/rodecomp), the
matching decompilation of the Ragnarok Online client. Everything under
`Source/`, the matching build and its tooling come from the rodecomp project
and its contributors; Caravan would not exist without their work. Third-party
libraries are credited, with their licences, in the files that use them.

Ragnarok Online is a trademark of Gravity Co., Ltd. Caravan is not affiliated
with or endorsed by Gravity.
