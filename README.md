# Caravan

**A portable Ragnarok Online client for Windows x64, Linux and macOS, rendered with Vulkan.**

Caravan takes the decompiled Ragnarok Online client (Ragexe 2026-02-19) and
builds it as a native 64-bit program on today's systems. It plays on servers
such as [rAthena](https://github.com/rathena/rathena).
Bring your own RO data folder: the repository ships no game data and no
proprietary libraries.

| Platform | Compiler | State |
|---|---|---|
| Windows x64 | MSVC 19.3x, clang-cl | playable |
| Linux x86_64 | GCC ≥ 13, Clang ≥ 17 | playable; AppImage |
| Linux arm64 | GCC ≥ 13, Clang ≥ 17 | builds (CI); AppImage; not yet played |
| macOS on Apple Silicon | Apple Clang (Vulkan on MoltenVK) | playable; `.app` bundle |
| macOS on Intel (x86_64) | Apple Clang (Vulkan on MoltenVK) | builds (CI); `.app` bundle; not yet played |

The major parts of the game work on all three platforms, which are in the
same state: log in, character select, maps, the 3D world and Granny models,
combat, skills, chat, the UI and sound. What is left is polish across the
codebase and a few minor pieces, such as the Bink cut-scenes (skipped today)
and Korean IME composition.
[`docs/STATUS.md`](docs/STATUS.md) has the milestones and what comes next.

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

### 1. Install the tools

Building needs CMake ≥ 3.25, Ninja, a C++20 compiler, Python 3.9 or newer
(for the build wizard) and network access on the first configure
(dependencies are downloaded and pinned by hash). Running needs a Vulkan 1.2
driver; building does not need the Vulkan SDK.

- **Windows**: Visual Studio 2022 or 2026 (Community is enough) with the
  workload "Desktop development with C++", which brings CMake and Ninja,
  and Python from [python.org](https://www.python.org/downloads/) (or
  `winget install Python.Python.3.12`).
- **Linux**: CMake, Ninja, GCC ≥ 13 or Clang ≥ 17, Python 3 and the
  libraries listed in [`docs/README.md`](docs/README.md).
- **macOS**: `brew install cmake ninja freetype fontconfig molten-vk vulkan-loader`
  (Python 3 comes with the Xcode command line tools).

### 2. Start the build wizard

The wizard opens as a page in your browser, served on your own machine
only; keep its terminal open while you use it.

```sh
# macOS / Linux, from the repository
make wizard-gui                  # or: python3 Port/tools/caravan_wizard_gui.py
```

```powershell
# Windows, from the repository (loads Visual Studio's compiler environment itself)
powershell -ExecutionPolicy Bypass -File Port\tools\caravan_wizard_gui.ps1
```

### 3. Choose and build

1. **Capabilities**: the page starts from the recommended set (★), the
   client setup most private servers need: read `clientinfo.xml`, skip the
   EULA and SSO login, English texts, and so on. Tick what your server wants
   from the other groups (chat, interface, camera, ...); click one to read
   what it does.
2. **Settings**: the `clientinfo.xml` name, the text code page and, for the
   capabilities that have one, their settings file. **Edit…** opens it;
   **Save** keeps your copy in `import/` (ignored by git), which is then
   built in.
3. **Build**: keep the compiler preset the page suggests and press
   **Build**; the output shows in the page. The client lands in
   `build/port/caravan-<preset>/bin/`. On macOS the page can also copy
   `caravan.app` into your RO folder.
4. **Save backup…** keeps your choices and `import/` in a zip;
   **Restore backup…** brings them back later, or on another machine.

### 4. Run

Use a **copy** of your RO folder: the client writes to its data folder, like
the original.

```sh
build/port/caravan-<preset>/bin/caravan --data <RO folder> \
    -t:<password> <account> <M|F> "<server name>"
```

With "Read clientinfo.xml" (recommended) the server and port come from your
RO folder's `data/clientinfo.xml`; without it, add `--server <host>`
(default 127.0.0.1). On macOS, with `caravan.app` copied into the RO folder:
`open -n <RO folder>/caravan.app --args -t:<password> <account> M "<server name>"`.

### Without the wizard

The plain build has every capability off (the client's own behaviour):

```sh
# Windows, from an "x64 Native Tools" prompt
cmake --preset windows-msvc
cmake --build --preset windows-msvc
ctest --preset windows-msvc

# Linux
cmake --preset linux-gcc          # or linux-clang
cmake --build --preset linux-gcc

# macOS (Apple Silicon; on an Intel Mac use the preset macos-clang-x64)
cmake --preset macos-clang
cmake --build --preset macos-clang --target caravan_app   # bin/caravan.app
```

It runs as `build/port/<preset>/bin/caravan --data <RO folder> --server 127.0.0.1 -t:<password> <account> <M|F> "<server name>"`.
On macOS and Linux the `Makefile` wraps these and the other everyday
commands; `make` lists them:

```sh
make test                               # configure, build, run the tests (plain build)
make wizard                             # the wizard's questions in the terminal
make wizard-gui                         # the wizard in a browser page
make run DATA=~/RO-copy ACCOUNT=<account> PASSWORD=<password>   # log in to 127.0.0.1
```

A local rAthena for testing is in [`scripts/rathena`](scripts/rathena)
(Docker; `make -C scripts/rathena up` starts the login, char, map and web
servers, `make -C scripts/rathena` lists the other targets). Linux packages, every option and environment variable, and the
source layout are in [`docs/README.md`](docs/README.md).

## Build wizard and capabilities

Private servers usually run the client with
[rodecomp-plugins](https://github.com/rodecomp/rodecomp-plugins). Caravan
builds the same behaviour into the client instead, as optional
capabilities (all off in a plain build):

- read `clientinfo.xml` (server, port, langtype, GM lists; `--server` is then
  ignored)
- read the data folder before the GRFs
- load the GRFs listed in `DATA.INI`, or a `DATA.INI` built into the client
- English for the client's built-in Korean texts
- custom paths (a CustomPaths.toml built into the client, by default English
  item and map names from `SystemEN`)
- service fixes (a ServiceFixes.toml built into the client)
- skip the EULA screen
- skip SSO login: log in with the password typed in the login window
- multiple instances
- the rodecomp-plugins themselves, one capability each, with their own TOML
  settings built in: chat (filters, repeat, box limits, slash commands, flag
  emotes), interface (hide features, AP bar for all jobs, minimap FPS fix),
  camera and graphics (aura limits, camera angle, free indoor camera, client
  fixes, VSync for Vulkan), login (input limits, character deletion, no
  Doram), network tweaks, window frame, no Korean notices, ignore errors

The wizard asks which ones you want, builds into
`build/port/caravan-<preset>` and, on macOS, packs `caravan.app` and can copy
it into your RO folder:

```sh
python3 Port/tools/caravan_wizard.py              # asks the questions
python3 Port/tools/caravan_wizard.py --list       # lists the capabilities
python3 Port/tools/caravan_wizard.py --yes --recommended
python3 Port/tools/caravan_wizard.py --yes --all --data ~/RO
make wizard                                       # the same, through make
make wizard-save SELECTION=my-server.json         # keep the choices for later
make wizard-load SELECTION=my-server.json         # rebuild them, no questions
```

### The wizard in a browser page

`caravan_wizard_gui.py` is the same wizard as a page in your browser,
served on your own machine only (127.0.0.1); nothing needs installing.
Besides choosing the capabilities and building (the output shows in the
page, with Stop), it:

- edits the settings files (the plugins' TOML files, DATA.INI) with a
  TOML check as you type; Caravan's defaults stay untouched, your copy is
  saved in `import/`, a folder git ignores, and built in from there;
- saves a backup, a zip of your choices and `import/`, into a folder you
  pick, and restores one (on another machine or clone too).

```sh
python3 Port/tools/caravan_wizard_gui.py          # macOS / Linux (or: make wizard-gui)
```

On Windows, the PowerShell script loads Visual Studio's compiler
environment for the build, finds Python and starts it:

```powershell
powershell -ExecutionPolicy Bypass -File Port\tools\caravan_wizard_gui.ps1
```

Each capability is also a CMake option (`-DCARAVAN_CLIENTINFO=ON`, ...).
[`docs/README.md`](docs/README.md), "Capabilities and the build wizard", has
the table of options and what each one does.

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
Makefile      shortcuts for the everyday commands (make lists them)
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

- Read [`AGENTS.md`](AGENTS.md) for the rules,
  build and test commands, and commit and pull request conventions;
  [`docs/NOTES.md`](docs/NOTES.md) records the design decisions and what each
  phase found.
- Edits under `Source/` also follow [`CODING_RULES.md`](CODING_RULES.md).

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
