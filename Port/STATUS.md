# Port status

## Milestones

| Phase | Goal | State |
|---|---|---|
| 1 | Skeleton: CMake, SDL3 window, Vulkan clear, CI | done |
| 2 | Every client unit compiles (MSVC, GCC, Clang) | done |
| 3 | Link and boot headless with real data | done |
| 4 | Vulkan 2D: Direct3D 9 on Vulkan, UI, text, login screen | done |
| 5 | Network: log in to rAthena, character select, enter a map | done (Windows; Linux under WSLg) |
| 6 | Vulkan 3D: world, models, effects; Granny `.gr2` models | done (Windows; Linux builds and runs) |
| 7 | Audio, video, IME / text input | **in progress** (audio done) |
| 8 | macOS on Apple Silicon (arm64, Vulkan on MoltenVK) | planned |
| 9 | Settings and setup tool, polish, packaging, releases (Windows, Linux, macOS) | later |

Recent milestones (2026-12-02):

- Playable on Windows against rAthena: walk, fight, skills, chat, UI.
- x64 pointer-truncation sweep (audit build; fixes in `Source/`, matching
  build unchanged); normal-attack damage restored (`ActorHitInfo` layout).
- Vulkan: render-pass synchronisation fix (black blocks over world and UI).
- The port's own Granny2 loader: guild flags, emperium, guardians and
  treasure box textured and animated.
- Linux: the client in a WSLg window, logged in through the Windows host;
  MSVC printf prefixes (`%I64d`) translated for glibc.
- Code published on `SilverPhoenix28/rodecomp` (branch `main`).

## Upcoming

Phase 7, in this order:

1. ~~**Audio** on miniaudio~~: done (see "Phase 7" below); in-game listening
   check still open.
2. **Video**: Bink cut-scenes are skipped today. No open Bink decoder exists,
   so skipping is the likely answer; decide and document.
3. **IME / text input**: Korean composition on Windows (IMM32) and Linux
   (SDL text editing events), clipboard.

Phase 8, macOS on Apple Silicon (arm64). The 64-bit work is done, and the
Linux shim layer is POSIX code, so most of the port carries over. What is
specific to macOS (survey of 2026-12-02):

1. **Toolchain and CI**: a `macos-clang` preset (Apple Clang, Ninja,
   `arm64`, deployment target 13+), a macOS job on `macos-14` runners. The
   client builds with Clang already (`linux-clang`); Clang reads the CP949
   literal copies (sources.cmake), as on Linux.
2. **Vulkan on MoltenVK**: link the Vulkan loader with MoltenVK (Vulkan SDK
   for macOS, or Homebrew `molten-vk`); enable
   `VK_KHR_portability_enumeration` / `VK_KHR_portability_subset`. The
   portability subset has **no triangle fans**: the backend maps
   `D3DPT_TRIANGLEFAN` to `VK_PRIMITIVE_TOPOLOGY_TRIANGLE_FAN`
   (`render/d3d9/D3D9Device.cpp`), so convert fans to triangle lists on the
   CPU when the device reports `triangleFans = false`. Check the other subset
   limits too (point size, separate stencil masks, image view formats). SDL3
   creates the `CAMetalLayer` surface.
3. **x86 intrinsics in `Source/`**: SSE2 in nine files (`_mm_loadu_si128` /
   `_mm_xor_si128` / `_mm_storeu_si128` in the GRF and message-table
   ciphers, `_mm_sqrt_ss` / `_mm_set_ss` / `_mm_cvtss_f32` in the math and UI
   code). Provide them on arm64 through a compat header on NEON (sse2neon,
   MIT, or SIMDe) found first on the include path, so `Source/` does not
   change. `ThirdParty` (xxhash, zlib) already has arm64 paths.
4. **Win32 shims on Darwin**: reuse `compat/linux/impl` with the
   differences behind `__APPLE__`:
   - path interposition (`HostPathInterpose.c`): Mach-O uses two-level
     namespaces, so `dlsym(RTLD_NEXT)` interposition of libc does not reach
     calls from other images; use `__DATA,__interpose` or wrap at compile time
     (macros in the compat headers, as for `gethostbyname`);
   - the curl stand-in export: `-exported_symbol _curl_*` instead of
     `--export-dynamic-symbol`;
   - no `/proc` (`DataFolder.cpp`, `Kernel32Files.cpp`): use
     `_NSGetExecutablePath`; time, threads and sockets are POSIX already;
   - fonts: FreeType plus fontconfig from Homebrew, or CoreText for font
     lookup (`GdiText.cpp`); a Korean font is needed (Apple SD Gothic Neo
     ships with macOS).
5. **arm64 behaviour the x86 client may rely on**: a weaker memory model than
   x86 (data races between the client's threads, e.g. the resource loader,
   can show up only on ARM: run ThreadSanitizer); `char` is signed on Apple
   arm64 as on x86 (no change); unaligned loads are fine.
6. **App bundle**: `ragexe.app` with MoltenVK and the dylibs embedded,
   ad-hoc signing for local runs; Developer ID signing and notarisation for
   releases (phase 9).
7. **Audio, IME**: miniaudio (phase 7) supports Core Audio; SDL3 text
   editing events cover the macOS input methods.

Done when: the client builds on an Apple Silicon Mac, logs in to rAthena
(`--server`), and plays like on Linux, with Vulkan validation clean under
MoltenVK.

Then phase 9:

1. **Settings and setup tool**: the registry settings already go to
   `rodecomp-registry.txt`; a port version of `Setup.exe` (resolution, sound,
   graphics) or an in-client equivalent, on all three platforms.
2. The backlog below (alt-tab mode restore, mipmaps, screenshots,
   validation).
3. Packaging for Windows, Linux and macOS, release builds in CI.

## Phase 1: skeleton (done)

The phase 1 window + clear demo is now the `port_vkclear` tool; `ragexe` is the
client.

| Item | State |
|---|---|
| `Port/` CMake build, presets for MSVC / clang-cl / GCC / Clang | done |
| Pinned deps: SDL 3.4.22, Vulkan-Headers + volk `vulkan-sdk-1.4.363.0` (SHA-256) | done |
| SDL3 window, event pump, Alt+Enter borderless fullscreen | done |
| Vulkan 1.2 baseline, 1.3 features when present, portability enumeration | done |
| Device selection, swapchain (FIFO/MAILBOX/IMMEDIATE + fallback), recreate on resize/out-of-date, minimise | done |
| 2 frames in flight, per-image present semaphores | done |
| Validation layer + debug messenger, errors -> exit code 1 | done |
| Tests: swapchain selection (unit), headless clear + readback (GPU) | done |

Verified:
- Windows 11, RX 9070 XT (AMD driver), MSVC 14.52 x64: build, tests, interactive runs.
- Linux (WSL Ubuntu 26.04, GCC 15.2, Clang 21.1): build, tests and a 120-frame
  Xvfb + lavapipe smoke run, **0 validation errors / 0 warnings** with the
  Khronos validation layer, for both compilers.

## Phase 2: compile everything (done)

Every unit of `data/compile.json` that the port does not replace compiles:
**908 of 976 units** (68 excluded, see `sources.cmake`).

| Compiler | Failing units | Warnings in Port/ code |
|---|---|---|
| MSVC 14.52 x64 (Windows) | 0 | 0 |
| GCC 15.2 (Linux) | 0 | 0 |
| Clang 21.1 (Linux) | 0 | 0 |
| clang-cl (Windows) | not tried locally (no LLVM in this VS install); CI | |

Progress of the censuses (failing units): MSVC x64 419 -> 0, GCC 826 -> 0,
Clang 10 -> 0 (after GCC).

**Matching build unchanged**: proven by a *full clean* rebuild of all 977 units
after the last `Source/` edit, compared section by section with the baseline:
`.text`, `.data`, `.reloc` identical; `.rdata` differs only in the 22 debug
metadata bytes (PDB GUID, timestamps). `td check` has not been run (no `td`
setup on this machine). See NOTES.md for why only *full* rebuilds count as proof
here.

`Source/` / `ThirdParty/` edits: 150 files, +752 / -609, plus one new header
(`Source/Utility/Cipher/CipherException.h`). All listed with their reasons in
NOTES.md ("Phase 2").

### Link census (input for phase 3)

Linking all GCC objects: **380 unresolved symbols, 0 duplicate definitions**.
Full list, grouped: [`LINK_CENSUS.md`](LINK_CENSUS.md) (regenerate with
`Port/tools/census/link_census.py`).

| Group | Symbols | Phase |
|---|---|---|
| Win32 / CRT shims (Port/compat) | 213 | 3 |
| Miles `AIL_*` (miniaudio) | 47 | 7 (stubs in 3) |
| Granny2 | 46 | stub in 3 |
| Anti-cheat / protector stubs | 18 | 3 |
| Bink | 12 | stub in 3 |
| Defined in excluded DX7/DX9 units (`ClearFrame`, `SquareRoot`, `g_configured*`, ...) | 9 | 3 |
| Stove SDK | 7 | stub in 3 |
| Embedded browser | 7 | stub in 3 |
| Excluded `RenderAdapter.cpp` (RenderSystemHolder, adapters) | 6 | 3 |
| Instantiations provided by MSVC linkage preludes / ODR (`CUIListBoxEx<...>::OnCreate`, `CTokenizer::operator[]`) | 5 | 3 (port linkage TU) |
| ijl15 / D3DX | 3 | 3 |
| Vulkan backend (`CRenderSystemVK`, `CRendererVK`) | 2 | 4 |
| Crash handler, entry point, misc | 5 | 3 |

## Phase 3: link and boot headless (done)

| Item | Windows (MSVC x64) | Linux (GCC / Clang) |
|---|---|---|
| `ragexe` links (client + port layer) | done | done (GCC and Clang) |
| Boots with KR data: all managers, Lua / GRF data, login mode, 300 frames, clean exit | **done** (0 error dialogs) | **done** (GCC and Clang, headless, 0 error dialogs) |
| Win32 API on POSIX / SDL3 (`compat/linux/impl`, 204 functions) | real Win32 | done |
| Security: GameGuard, Themida, GGHash, process scan | inert stubs / compiled out | same code |
| Granny, Bink, Miles, Stove, browser, crash handler | stubs (Miles: silent driver) | same code |
| ijl15 (JPEG) on stb_image | done | same code |
| libcurl | inert stand-in | same code (exported for `GetProcAddress`) |
| Registry -> port settings file | done | done |
| CryptoAPI MD5/RC4, BCrypt AES (GRF) | real APIs | `compat/crypto`, tested against the real APIs |
| Lua 5.1 bytecode with 4-byte `size_t` | done | same code |
| MSVC 14.29 `uniform_int_distribution` / `shuffle` | done (test vs real 14.29) | same code |
| Packet layout audit for x64 | done: no wire/file struct changes size (NOTES.md) | same |
| `UIItemWindows.cpp` `%d` with `intptr_t` | done (`static_cast<int>`) | same |

Still headless on Linux: text drawing (GDI on FreeType) and the IME bridge come
with later phases; `SDL_VIDEO_DRIVER=dummy` runs without a window.

Renderer: `CRenderSystemVK` / `CRendererVK` are headless in phase 3 (CPU
surfaces and textures, frames counted, nothing drawn); phase 4 draws.

Tests: Windows 6/6 (`swapchain_selection`, `vulkan_headless_clear`,
`registry`, `msvc1429_random`, `crypto`, `cp949_literals`); Linux 5/5 (the GPU
test needs a Vulkan driver).

Matching build after the phase 3 `Source/` edits (guards in `ThemidaMgr.h`,
`Launcher.cpp`, `RuneSystem.h`; `int` casts in `UIItemWindows.cpp`): full clean rebuild, `.text` / `.data` /
`.reloc` identical, `.rdata` only debug metadata.

Run it: `ragexe --data <RO folder> [--frames N]`. The client writes to its
data folder like the original (`savedata/`, `rodecomp-registry.txt`, and it
compacts `data.grf` on start through `CGPakUpdate`); use a copy of the folder.

## Phase 4: Vulkan 2D (done; open items in the backlog below)

The client's own Direct3D 9 backend (`Source/Render/DX9`) runs on the port's
Direct3D 9 implementation over Vulkan (`render/d3d9`); see NOTES.md.

| Item | Windows (MSVC x64) | Linux (GCC / Clang) |
|---|---|---|
| `IDirect3D9Ex` / `IDirect3DDevice9Ex` / textures / surfaces on Vulkan | done | done (same code, `compat/linux/d3d9.h`) |
| Fixed-function shaders (2 stages, alpha test, fog), pipeline cache | done | done |
| D3DX (load / save surfaces, projection matrix) without D3DX | done | done |
| Age-rating dialog and login screen render | **done** (AMD RX 9070 XT) | **done** (lavapipe, headless) |
| GDI text into surfaces | real GDI | FreeType + fontconfig |
| Vulkan validation on the start-up screens | not run (no layers installed) | 0 errors / 0 warnings |
| Login screen in a real window (manual run) | **done** (user check, 2026-12-01) | to check (needs a desktop session) |
| Window resize | not applicable: the client's window is fixed-size, as in the original | same |
| Other resolutions (OptionInfo.lua WIDTH / HEIGHT), windowed | done (1600x900) | to check |
| Fullscreen: display switched to the game's resolution, restored on exit | **done** (1920x1080 on a 2560x1440 monitor) | SDL exclusive fullscreen; to check |
| Restore the desktop mode while alt-tabbed out (like D3D9Ex) | to do | to do |
| Mipmaps (`AUTOGENMIPMAP`) | not reported (level 0 only) | same |
| Screenshot save (`SaveBitmap` / `SaveJpeg`) | to check | to check |
| IME composition | phase 7 | phase 7 |

Debug aids: `RODECOMP_SCREENSHOT` / `RODECOMP_SCREENSHOT_FRAME`,
`RODECOMP_INPUT_SCRIPT` (README).

## Phase 5: network, log in to rAthena (done)

| Item | Windows (MSVC x64) | Linux (GCC / Clang) |
|---|---|---|
| Never contact official servers (official names -> `--server`) | done (import override, verified) | done (winsock2.h redirect) |
| Packet ids unobfuscated (as the decompiled client already sends them) | yes, no change needed | same |
| Login server: SSO login with `-t:<password> <account> <sex> <server>` | **done** | **done** (WSLg, rAthena on the Windows host via `--server`) |
| Char server: server list, character list, character select | **done** | **done** |
| Map server: enter the map (Prontera, UI, chat, minimap) | **done** (the black blocks were a Vulkan sync bug, fixed in phase 6) | **done**; HP / SP / AP bar text fixed (`%I64d`, NOTES.md) |
| x64 packet layouts on the wire (audit in phase 3) | no issues seen so far | same |
| Login window credentials (non-SSO login) | not used by the Korean service | same |

## Phase 6: Vulkan 3D (done on Windows)

| Item | Windows (MSVC x64) | Linux (GCC / Clang) |
|---|---|---|
| Black blocks over the world and the UI (render passes without barriers) | **fixed** (barrier between passes, NOTES.md) | same code, builds |
| Ground culling (`D3DCULL_CW` -> Vulkan front face) | checked in game, correct | same |
| Prontera with WoE guild flags (`.gr2`): error dialog, then crash | **fixed** | same code, builds |
| Granny `.gr2` models (guild flags, emperium, guardians, treasure box) | **done**: own loader (Port/media/granny), textured and animated, checked in game | builds, not run |
| Lightmaps, RSM models, effects, water: visual check against the original | **done** (compared in game by the user, 2026-12-02) | headless only |

## Phase 7: audio, video, text input (in progress)

| Item | Windows (MSVC x64) | Linux (GCC / Clang) |
|---|---|---|
| Miles API (47 `AIL_*`) on miniaudio, `Port/audio` | done | done (same code) |
| Sound effects: WAV from the GRF (PCM; IMA / MS ADPCM and MP3 decoded) | done; 13 KR effects decode | same code |
| BGM streams (`BGM/*.mp3`), loop counts, pause, fades, NPC music | done; login BGM opens | done; `bgm.mp3` found in `BGM/` |
| 3D mode ("Miles Fast 2D Positional Audio"): distance, panning | done; left / right to check by ear | same |
| Sound on by default (`SOUNDMODE` 1, Setup's default) | done | done |
| No audio device: silent, the client keeps running | done | done |
| Tests: `port_audio_test` (null backend) | passes | passes |
| Listening check in game (effects, BGM, volumes, `/bgm` `/sound`) | to do (user) | to do |
| Video (Bink) | next | |
| IME / text input | later | |


Open items moved out of their phase (2026-12-01):

1. Fullscreen: restore the desktop mode while alt-tabbed out, like D3D9Ex
   (today the game's mode stays until it exits).
2. In-game screenshot save (`SaveBitmap` / `SaveJpeg` through
   `D3DXSaveSurfaceToFileA`): untested.
3. Mipmaps: `AUTOGENMIPMAP` is not reported, only level 0 reaches the GPU
   (minified textures alias).
4. Re-check the Clang build after phase 4.
5. Linux: runs in a WSLg window; SDL exclusive fullscreen and a native
   (non-WSL) desktop still to check.
6. Vulkan validation on Windows (no layers installed there).
7. libcurl stand-in: web requests fail (seen at character select); decide
   whether the port needs real HTTP (emblems, web pages) and to where.

## Open items

1. Repository: published on `SilverPhoenix28/rodecomp` (remote `fork`),
   branch `main`; `port/phase1-skeleton` holds the same history. `origin` is
   upstream `rodecomp/rodecomp`.
2. `td` is not set up here, so `td check` has not been run.
3. Granny2 (`.gr2`): the port's own loader since phase 6 (NOTES.md,
   "Granny2"); the Ragnarok files are its only test corpus.
4. `scripts/exe/build_exe.py` does not record header dependencies on this
   machine (localized MSVC output), see NOTES.md.
