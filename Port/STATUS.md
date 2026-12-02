# Port status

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

## Phase 5: network, log in to rAthena (done on Windows; Linux in the backlog)

| Item | Windows (MSVC x64) | Linux (GCC / Clang) |
|---|---|---|
| Never contact official servers (official names -> `--server`) | done (import override, verified) | done (winsock2.h redirect) |
| Packet ids unobfuscated (as the decompiled client already sends them) | yes, no change needed | same |
| Login server: SSO login with `-t:<password> <account> <sex> <server>` | **done** | to check (needs a reachable server) |
| Char server: server list, character list, character select | **done** | to check |
| Map server: enter the map (Prontera, UI, chat, minimap) | **done** (the black blocks were a Vulkan sync bug, fixed in phase 6) | to check |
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

## Later phases

3. Link and boot headless: implement the shims above, the port linkage TU, the
   WinMain/WndProc bridge, Lua 5.1 bytecode with 4-byte `size_t`, packet layout
   audit for x64.
4. Vulkan 2D: the Direct3D 9 backend on Vulkan, surfaces, textures, UI, text.
5. Network: log in to rAthena.
6. Vulkan 3D.
7. Audio, IME, config, rosetup.
8. Polish, packaging.

## Backlog

Open items moved out of their phase (2026-12-01):

1. Fullscreen: restore the desktop mode while alt-tabbed out, like D3D9Ex
   (today the game's mode stays until it exits).
2. In-game screenshot save (`SaveBitmap` / `SaveJpeg` through
   `D3DXSaveSurfaceToFileA`): untested.
3. Mipmaps: `AUTOGENMIPMAP` is not reported, only level 0 reaches the GPU
   (minified textures alias).
4. Re-check the Clang build after phase 4.
5. Linux in a real window (only headless runs under WSL so far), including
   SDL exclusive fullscreen.
6. Vulkan validation on Windows (no layers installed there).
8. Phase 5 on Linux: log in against a server reachable from Linux (WSL's
   127.0.0.1 is not the Windows host); walking and chat there.
7. libcurl stand-in: web requests fail (seen at character select); decide
   whether the port needs real HTTP (emblems, web pages) and to where.

## Open items

1. Commits: everything is uncommitted on the local branch `port/phase1-skeleton`.
   `origin` is upstream `rodecomp/rodecomp`; a fork is needed for PRs / CI.
2. `td` is not set up here, so `td check` has not been run.
3. Granny2 (`.gr2`): the port's own loader since phase 6 (NOTES.md,
   "Granny2"); the Ragnarok files are its only test corpus.
4. `scripts/exe/build_exe.py` does not record header dependencies on this
   machine (localized MSVC output), see NOTES.md.
