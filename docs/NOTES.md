# Caravan port notes

Findings and decisions. Every claim here was checked against the code at
`41343cfaa` (main, 2026-12-01) unless it says otherwise.

## Survey (before phase 1)

### Live renderer: DX9 (Direct3D9Ex)

`RenderSystemHolder::Initialize` (`Source/Render/DeviceContext/DCSurface.cpp`)
instantiates the backend. `PreferredBackend()` (`DCSurface.h`) falls back to
`RENDER_BACKEND_DX9` unless the Lua global `RenderSystemDefault` or the
`RENDERSYSTEM` option (`ServiceOptions.cpp`) pick DX7. The exe imports
`Direct3DCreate9Ex`. **DX9 is the reference backend for the Vulkan port.**

Fixed-function state actually used (grep of `Source/`):

- Texture-stage ops: `MODULATE`, `SELECTARG1`, `SELECTARG2`, `DISABLE`, `ADD`,
  `BLENDTEXTUREALPHA`, `MODULATEALPHA_ADDCOLOR`, `MODULATE2X`, `BLENDDIFFUSEALPHA`,
  `ADDSIGNED`. Args `TEXTURE`, `DIFFUSE`, `CURRENT`, with `COMPLEMENT` and
  `ALPHAREPLICATE`. (428 `SetTextureStageState` calls; the per-site list goes
  into `render/vulkan/STATE_COVERAGE.md` in phase 4.)
- Render states: alpha test (`ALPHAREF`/`ALPHAFUNC`, mostly `GREATEREQUAL`),
  blend (`ONE`, `SRCALPHA`, `INVSRCALPHA`, `BLENDOPALPHA`), Z enable/write/func,
  cull, ambient, fog (`LINEAR` only, vertex or table, `RANGEFOGENABLE`).
- Formats: A8R8G8B8, X8R8G8B8, R5G6B5, A1R5G5B5, X1R5G5B5, A4R4G4B4, D24S8,
  INDEX16. No DXT.
- FVF: XYZRHW, DIFFUSE, SPECULAR, TEX1, TEX2. 2 lights, 6 `SetTransform`.
- Draws: mostly `DrawPrimitive`; `DrawPrimitiveUP` / `DrawIndexedPrimitiveUP` (3 each).

### External APIs (from the import table of Ragexe 2026-02-19)

| Library | Use | Port plan |
|---|---|---|
| Mss32 (Miles) | 47 `AIL_*`, incl. 3D samples/providers/listener, ADPCM/ASI | miniaudio; the binding is a `GetProcAddress` table in `Resource/Audio/MilesRuntime.h` |
| binkw32 | 12 `Bink*` | stub, optional FFmpeg |
| D3DX9_43 | `LoadSurfaceFromMemory/FromSurface`, `FilterTexture`, `SaveSurfaceToFileA`, `MatrixPerspectiveFovLH` | small port implementations |
| granny2 | 46 `Granny*` (`.gr2` models) | stub first (see below) |
| ijl15 | Intel JPEG `ijlInit/Read/Write/Free` | stb_image / libjpeg-turbo |
| libcurl (dynamic) | `curl_easy_*`, `curl_formadd`, `curl_slist_*` (`Network/Http/CURLMgr.cpp`) | real libcurl |
| BaseSDK / IAPSDK (Stove) | launcher login, cash shop | stubs |
| USER32 (65), GDI32 (22), gdiplus (10), IMM32 (9), ADVAPI32 (registry 5 + Crypt*), bcrypt (7), WS2_32 (16), IPHLPAPI, WINMM, ole32/oleaut32, SHELL32, SHLWAPI | | compat shims, SDL3, FreeType, JSON config |
| t2embed, IMESCHLP, dbghelp, psapi (dynamic) | embedded fonts, IME, crash dumps | stubs / port code |

`PakCrypto.cpp` uses `CryptDeriveKey`/`CryptDecrypt` (encrypted GRF entries) and
`Utility/AES.cpp` uses bcrypt AES: both need a portable crypto implementation.

The KR `data.grf` starts with the magic `Event Horizon`, not `Master of Magic`:
a newer, encrypted container that `Source/Archive` must handle. The port reads
it through the decompiled code, so this matters only for external tools.

### Granny2

Used for: WoE guild flags (`model\3dmob\guildflag90_1.gr2`, loaded at startup,
`GRANNY_ACTOR_GUILD_FLAG`), any job whose name in the job table ends in `.gr2`
(`CGameMode::NewActor`), with `JT_ZOMBIE_DRAGON` / `JT_HUGELING` as "large
monsters", and an apparently dead 3D-player path (`CGrannyPc`, never
constructed). Stubbing it hides those models; everything else is unaffected.

The port has its own Granny runtime since phase 6, in `Port/media/granny`
(library `port_granny`, no client headers) plus two glue files compiled with
the client: `GrannyApi.cpp` (the 46 imported functions and 2 data exports)
and `GrannyClientStructs.cpp` (the structures the client reads directly, in
its layout; separate because the client header declares the API
`__declspec(dllimport)`).

- Files: format version 6, 32-bit little endian, exporter SDK 2.1.0.5. Six
  sections, most compressed with **Oodle0** (`Oodle0.cpp`). Pointers are
  resolved through the fixup tables, not patched (64-bit host). Objects are
  read by member name through the type trees inside each file (`Gr2File`).
- Textures use encoding 3, a **wavelet codec** with its own arithmetic coder
  (`WaveletTexture.cpp`); images of 256 pixels or fewer are raw RGBA.
- Animation: Granny 2.1 B-spline curves (degree 0 / 2, one knot per control),
  controls on a model clock with loop counts, blended into a local pose;
  world = local x parent, composite = inverse world x world (row vectors);
  skinning deforms position and normal into PNT332.
- Source: written from granny-ro-js (MIT, github.com/stitchuuuu/granny-ro-js),
  credited in the file headers. Its README says it consulted a leaked Granny
  SDK source "as an asm-cite oracle for edge cases"; the user accepted that
  (2026-12-02). No RAD code or binaries are in the port.
- Checks (the downloaded package could not be run as an oracle here): all 21
  Ragnarok `.gr2` files decompress to their exact sizes and parse; all 17
  textures decode to clean images; rest-pose composites are identity within
  1e-5 for the bind-pose models; every animation track binds to a bone. In
  game: Prontera guild flags, emperium, guardians and treasure box render
  textured and animated.
- The guild flags do not move, as in the original: `GetAnimation` skips loading
  for model index 1 (`job != JT_SWORDMAN`), which is the flag's index.
- `port_gr2_probe` dumps files (`--summary`, `--textures DIR`);
  `port_grf_probe` can save entries (`RODECOMP_PROBE_OUT`).

### MSVC-isms

`__declspec(noinline)` ×1973, `__forceinline` ×695, `__declspec(safebuffers)` ×78,
`__declspec(dllimport)` ×122, `__stdcall` ×315, `__try/__except` (Launcher,
NThread), `_mbs*` ×70, ATL `CComPtr` / `CA2W` (12 files), `#pragma pack` in 110
files, 297 forced-include linkage preludes in `Source/Linkage/` (the port build
must force-include them as well).

### x64 blockers

- **462 `reinterpret_cast<int>(pointer)` in 68 files.** Ill-formed on x64 (the
  target type is narrower than a pointer). Fix: `std::intptr_t` and widening the
  receiving parameters/fields. On x86 MSVC `intptr_t` is `int`, so the matching
  build should be unaffected; this must be proven per file with `td check`.
  `UIWindow::SendMsg` already takes `std::intptr_t`.
- **Lua bytecode**: the shipped `.lub` files are Lua 5.1 bytecode with
  `sizeof(size_t) == 4` (header `1b 4c 75 61 51 00 01 04 04 04 08 00`). A 64-bit
  Lua rejects them, so the port needs its own patched `lundump.c` (ThirdParty/
  stays untouched).
- 591 layout `static_assert`s are guarded by `_WIN32 && !_WIN64`; packet structs
  need explicit x64 size tests.

### Planned exclusions / replacements

Excluded, replaced under `Port/`: `Render/DX7/*`, `Render/DX9/*`,
`Render/Device/{Direct3DErrors,DisplayMode,RenderAdapter}.cpp`, `Client/Browser/*`,
`Client/Stove/*`, `Security/{NProtectGameGuardMgr,ProcessSecurity,ThemidaMgr,FileSignatureVerifier}.cpp`,
`Recovered/nProtect`, `Client/Application/{Launcher,ApplicationWindow,ApplicationMessages,UnhandledExceptionHandler}.cpp`.

Kept: `Security/ReassemblyPacketMgr` and `Security/SecondPwdRandom` (packet
reassembly and second password, not anti-cheat).

Preferred technique: shim at the API level where the surface is small (registry,
GDI text, IMM, Winsock, `LoadLibraryA`/`GetProcAddress` table), and shadow
`Render/DX9/RenderSystemDX9.h` / `Render/DX7/RenderSystemDX7.h` with port
headers on an include path ahead of `Source/`, so `DCSurface.cpp` creates
`CRenderSystemVK` without edits.

## Phase 1 decisions

- **Build entry**: root `CMakeLists.txt` only adds `Port/`; `Port/` also
  configures on its own. The matching build does not use CMake.
- **Dependencies** come from `FetchContent` with release tarballs pinned by
  SHA-256 (reproducible, no git clones). `RODECOMP_PORT_SYSTEM_DEPS=ON` tries
  `find_package` first (distro / vcpkg packaging). volk is compiled from
  `volk.c` into `port::volk`, so no Vulkan SDK is needed to build.
- **Loader**: SDL opens the Vulkan loader and volk is initialised from
  `SDL_Vulkan_GetVkGetInstanceProcAddr`, so both use the same loader.
- **API version**: instance created as 1.3 when the loader supports it, else
  1.2; device baseline 1.2. Dynamic rendering / synchronization2 / extended
  dynamic state are enabled from 1.3 core or their extensions and exposed as
  `DeviceFeatures` for phase 4.
- **Render pass**: phase 1 clears through a classic `VkRenderPass`, which works
  on every 1.2 driver and on MoltenVK. Whether CRendererVK uses dynamic rendering
  with a render-pass fallback is decided in phase 4.
- **Swapchain format**: `B8G8R8A8_UNORM` (else `R8G8B8A8_UNORM`), never an SRGB
  format: D3D9 fixed function blends in gamma space, and an SRGB target would
  change every blend.
- **Present modes**: FIFO default. MAILBOX ↔ IMMEDIATE fall back to each other,
  then to FIFO.
- **Synchronisation**: 2 frames in flight with fences; the acquire semaphore is
  per frame, the render-finished semaphore per swapchain image (it may only be
  reused once that image is acquired again). The frame fence is reset only after
  a successful acquire, so an out-of-date acquire cannot deadlock.
- **Validation**: the debug messenger counts errors; `caravan` exits with 1 and
  the headless test fails if any were reported. CI runs Linux under
  lavapipe + `vulkan-validationlayers`.
- **Windows subsystem**: console for now (logs visible); GUI subsystem with
  packaging in phase 8.

## Matching build check (phase 1)

Phase 1 adds files only (`Port/`, `CMakeLists.txt`, `CMakePresets.json`,
`.github/workflows/port.yml`) and touches nothing under `Source/`, `data/`,
`scripts/`, `ThirdParty/` or `Recovered/`.
`scripts/exe/build_exe.py` (MSVC 14.29.30133 from VS 2026, SDK 10.0.19041) was
run before the change, then again after it from scratch (`build/exe` deleted,
`RODECOMP_OBJECT_CACHE=off`, 977/977 units recompiled):

| Section | Baseline vs. rebuild |
|---|---|
| `.text` | identical |
| `.data` | identical |
| `.reloc` | identical |
| `.rdata` | 22 bytes differ: 16 = PDB GUID (CodeView record), 6 = link timestamps in the debug directory |

So the code and data are byte-identical; the file hash differs only by link
metadata (the build is not `/Brepro`). Note for future checks: building into a
*different* `--out` directory changes the PDB path stored in `.rdata`, which
moves the data after it and changes ~12k `.text` bytes. Always compare builds
made into the same output directory, section by section.

`td check` was **not** run: `td` is not set up on this machine.

## Phase 2: compile everything

Result: 908 of 976 units compile on MSVC 14.52 x64, GCC 15.2 and Clang 21.1
with no errors and no warnings in port code (STATUS.md).

### How the matching build is proven unchanged

There is no `td` setup on this machine, so `td check` was not run. Instead:
full clean rebuild of `build/exe` with `scripts/exe/build_exe.py`
(`rm -rf build/exe`, `RODECOMP_OBJECT_CACHE=off`, all 977 units), then a
section-by-section comparison with the baseline exe saved before any change.
Accepted only if `.text`, `.data`, `.reloc` are identical and `.rdata` differs
only inside the debug directory (PDB GUID + timestamps, 22 bytes).

**Only full rebuilds count.** `build_exe.py` records each unit's header
dependencies from MSVC's `/showIncludes`, whose prefix is localized ("Observação:
incluindo arquivo:" here). On this machine 973 of 977 units record no header at
all, so an incremental build ignores header edits and relinks stale objects.
Setting `VSLANG=1033` did not change that. Worth reporting upstream; until then,
use full rebuilds on non-English Windows.

Also: build the baseline and the change **from the same checkout folder into
the same `--out` directory** (normally `build/exe` both times). Two path
dependencies make otherwise identical builds compare as changed (found
2026-12-02 while comparing `main` with upstream `origin/main`):

- **Output path length.** The debug directory (`.rdata$zzzdbg`) holds the full
  PDB path, so its size follows the length of the `--out` path (0x490 for
  `.../exe-main`, 0x49c for `.../exe-upstream-samepath`). Everything after it in
  `.rdata` moves, and with it ~12k `.text` bytes and most of `.reloc`.
  `compare_exe.py` ignores the debug bytes themselves, not that shift. Two
  different directories of equal length compare fine.
- **Source folder.** MSVC names anonymous namespaces after the source file's
  path (`?A0x22e15372@@`), so a baseline built in another worktree has
  different RTTI names (~900 `.data` bytes in `??_R0` type descriptors) and a
  different symbol order inside some units (`GPak.cpp`: ~250 `.text` bytes).

To build a baseline without disturbing a branch, check out the baseline commit
in the same folder (`git checkout --detach <commit>`), build into an `--out`
of the same length, then switch back. Done that way, current `main` against
upstream `origin/main` (41343cfaa) gave `MATCHING BUILD UNCHANGED` (36 debug
bytes in `.rdata`).

**Lesson:** "equivalent" rewrites must be proven, never assumed. `size > 0` ->
`size != nullptr` on a pointer changed the binary (the compiler deletes the
`!= nullptr` test because the pointer was dereferenced just before, but keeps the
relational one).

### Source/ edits (150 files, +752 / -609, one new header)

All proven by the full rebuild above. Three kinds:

1. **No code generated.**
   - 38 runs of x86 layout checks (`static_assert`, `typedef char X[cond ? 1 : -1]`)
     in 16 files wrapped in the repository's own `#if defined(_WIN32) && !defined(_WIN64)`.
   - `UIProbabilityTable.cpp`: declaration of an explicit specialization before
     its first use (MSVC tolerated the late specialization).

2. **Same type / same code on x86 MSVC.** `std::intptr_t` is `int` there.
   - `reinterpret_cast<int>(` -> `reinterpret_cast<std::intptr_t>(` (462 casts,
     68 files); `CMode::SendMsg` arguments and return type; `Render(int argument)`
     and its helpers; `OnGroundSkillEffect` third argument (38 places);
     `CEffect::SetResource`; the link-wrap mode chain (`WrapLinkText` & co.).
   - `std::min/max/clamp` with mixed `unsigned`/`size_t`: explicit `<std::size_t>`
     or `<std::intptr_t>`; `GetWorksheet(std::size_t{0})`; casts where an
     `intptr_t` message argument is stored into an `int`.
   - Talk-box request: `*reinterpret_cast<const char* const*>(request + 4)`
     instead of `reinterpret_cast<const char*>(request[4])`.
   - ConcRT checksum: explicit low 32 bits of `AllocationBase`.
   - `alignas(8) const` instead of `const alignas(8)`; `10000000LL` instead of
     `10000000i64`; property reads `m_title` / `m_itemIdText` written as the
     getter calls `Title()` / `ItemIdText()`; `static_cast<std::uint32_t>` in a
     braced initializer (`UIGuildWnd.cpp`).
   - `CipherException` (new header `Utility/Cipher/CipherException.h`): an alias
     of `std::exception` on MSVC, `std::runtime_error` elsewhere (only MSVC's
     `std::exception` has a `const char*` constructor). 22 `throw` sites.

3. **`RODECOMP_PORT` guards (21)**, keeping the original text for the matching build:
   - MSVC STL internals reproduced only for byte-matching: explicit instantiations
     / specializations naming `std::set::_Mybase`, `std::_Ref_fn`,
     `std::_Func_impl_no_alloc`, `_Find_last`, `std::_List_unchecked_const_iterator`,
     a `std::for_each` overload, the `unordered_map` internals in
     `MessageTable.cpp`, `std::allocator::deallocate` in `ColoredText.cpp`.
     The standard library provides the same behaviour.
   - `std::array::_Elems` (4 sites): `.data()` in the port.
   - `vector3d::operator=` (a member-wise copy): left implicit in the port, so the
     type is trivially copyable and can sit in `EffectPrimitiveSlot`'s anonymous
     struct (MSVC-only leniency otherwise).
   - `__declspec(property)` declarations (MSVC only; uses call the getters).
   - `File/ResourcePath.cpp`: `size != nullptr` for the original `size > 0`.
   - `World.h`: `LoadDeferredModels` returns `std::uint32_t` (Windows' DWORD) on
     non-Windows, where `unsigned long` is 64-bit.
   - `GroupedInteger.h`: an extra `long long` overload (distinct from `std::int64_t`
     on LP64 Linux).
   - `UISwapEquipmentWnd.cpp`: the port passes `.c_str()` to a varargs format
     where the original passes the `std::string` object (undefined behaviour that
     MSVC tolerates; every neighbouring call uses `.c_str()`).
   - `Script/NLuaState.cpp`: its own `void* g_entryQueueMgr` (a separate global,
     `gl_24849`, that happens to share the name of `CEntryQueueMgr* g_entryQueueMgr`)
     is file-local in the port. MSVC mangles variable types, Itanium does not.

### Port-side layer (no Source/ edits)

- **Linkage preludes** (`Source/Linkage/<unit>.h`) are not force-included: they
  name MSVC 14.29 STL internals. Phase 3 needs a small port linkage TU for the
  few explicit instantiations they also provide (`CUIListBoxEx<...>::OnCreate`).
- **`Port/compat/PortPrelude.h`** (forced into C++ units): `<chrono>`, `<cmath>`,
  `<list>`, `<utility>` that MSVC 14.29 headers leaked; `_Xtime_get_ticks` redirect.
- **`Port/compat/msvc/`** (GCC/Clang only):
  - `MsvcExtensions.h`: `__declspec(...)`, `__forceinline` -> `inline __attribute__((used))`
    (standalone functions defined `__forceinline` in one .cpp and called from
    others need an emitted copy), calling conventions, `__int64` = `std::int64_t`
    (`long` on LP64), `__try/__except/__finally` (documented limitation: an early
    `return` inside `__try` skips the `__finally` block; only Launcher's process scan).
  - `MsvcCrt.h`: `*_s` functions with MSVC semantics, `_stricmp`, `_itoa`, 32-bit
    time functions, `_byteswap_*`, CRT internals the decompiled code calls
    (`__stdio_common_vsscanf`, `_vsnprintf_s_l`, `std::_Random_device`, ...).
- **`Port/compat/linux/`** (non-Windows include path): `windows.h` and the other
  SDK headers the units include. LP64-safe types (DWORD is 32-bit). Constants
  generated from mingw-w64 by `Port/tools/win32_constants` (exact values, 335;
  see [`WIN32_CONSTANTS.md`](WIN32_CONSTANTS.md)).
  Function declarations only; implementations are phase 3 (link census).
  `<Windows.h>` (capital W) is generated into the build tree.
  Winsock: BSD sockets plus Winsock-signature `send`/`recv` overloads.
- **Shadow headers** (`Port/render/shadow`, searched before `Source/`):
  `Render/DX9/RendererDX9.h` and `RenderSystemDX9.h` alias `CRendererDX9` /
  `CRenderSystemDX9` to the Vulkan classes (declarations in
  `Port/render/vulkan/RendererVK.h`, `RenderSystemVK.h`).
- **Excluded additionally**: `Render/Device/RenderAdapter.cpp` (defines
  `CRenderSystemDX9::Initialize`).

### Encoding

- MSVC: `/source-charset:utf-8 /execution-charset:.949`, as in the matching build.
- GCC: `-finput-charset=UTF-8 -fexec-charset=CP949`.
- Clang / clang-cl (no CP949 execution charset): the 224 units with Korean text
  compile from copies made by `Port/cmake/cp949_literals.py`, which rewrites
  narrow literals as CP949 octal escapes (comments and `L""`/`u8""` untouched).
  No header contains Korean literals.
- Verified: all 3,268 distinct Korean narrow literals in `Source/` produce
  byte-identical bytes with MSVC 14.29 `.949`, GCC `-fexec-charset=CP949` and
  Clang on the converted copy. Unit test: `Port/tests/cp949_literals_test.py`.
- `wchar_t` stays 32-bit on Linux (UTF-32); OS-boundary conversions go through
  the port's `MultiByteToWideChar` / `WideCharToMultiByte` (phase 3).

### Win32 surface

About 570 Win32 / D3D / CRT identifiers are used by the included units (mingw
names: winuser 148, wingdi 60, winbase 32, ...). The Linux headers declare only
those. The link census (`LINK_CENSUS.md`) lists the 213 functions phase 3 must
implement.

## Phase 3: link and boot

### Survey

- **Entry**: `WinMain` (`Client/Application/Launcher.cpp`) stays the entry
  point. The port's `main()` (Port/app) builds a command line (it contains `1rag1`,
  the switch the original patcher passes) and calls it. `InitApp` registers a
  window class and creates the window with `CreateWindowExA`; frames run in
  `g_modeMgr.Run`, which pumps messages through `PumpApplicationMessages`
  (`PeekMessageA` / `DispatchMessageA` -> `WindowProc`).
- **Windows**: the Win32 surface is the real one (user32, gdi32, imm32, advapi32,
  bcrypt, ws2_32, winmm, ...). The client's own window is a native window, and
  the Vulkan surface is created from its `HWND`.
- **Linux**: the shims in `Port/compat/linux/win32` implement the functions of the
  link census. The windowing ones are a bridge onto SDL3: `CreateWindowExA` makes
  an SDL window, `PeekMessageA` turns SDL events into `MSG`s for the client's
  `WindowProc`, and the Vulkan surface comes from SDL.
- **Anti-cheat / protector**: no Themida or GameGuard code in the port (user
  decision, 2026-12-01). `CNProtectGameGuardMgr`, `CThemidaMgr` and the GameGuard
  file-hash manager `CGGHashMgr` (with `GGHash.cpp`, `FileSignatureVerifier.cpp`)
  are replaced by inert stubs in `Port/stubs`. `CThemidaMgr::IsProtected()` is an
  inline check that gates GRF decryption and the login digest; it is compiled out
  in the port (returns true) with a `RODECOMP_PORT` guard in `ThemidaMgr.h`.
  The launcher's own-process scan (`CheckClientProcessNT/9x`, psapi/toolhelp)
  is skipped in the port with a guard in `WinMain`.
- **Startup reads the registry**: `ReadSetup()` loops (running `Setup.exe`)
  until `HKLM\Software\Gravity Soft\RenewSetup` and `...\Ragnarok` exist. The
  Linux registry shim is a small file-backed store in which keys under
  `Software\Gravity Soft` always exist; missing values fall back to the client's
  defaults.
- **Crypto**: `PakCrypto.cpp` derives an RC4 key from an MD5 hash (CryptoAPI,
  `PROV_RSA_FULL`, `CALG_MD5` -> `CALG_RC4`); `Utility/AES.cpp` uses bcrypt AES
  (ECB / CBC / CFB). Linux gets portable MD5 / RC4 / AES implementations behind
  the same API; a Windows test compares them with the real CryptoAPI / bcrypt.
- **Files**: the client uses Windows paths (`data\...`, mixed case) through
  `CreateFileA`, `fopen`, `_access`, `_mkdir`, ... On Linux, paths are
  translated (`\` -> `/`, case-insensitive lookup) by the shims; CRT calls are
  redirected with the linker's `--wrap`.
- **Lua 5.1 bytecode** has a 4-byte `size_t`: the port replaces
  `ThirdParty/lua/src/lundump.c` by a patched copy (`Port/thirdparty/lua`).
- **Excluded in addition**: `Utility/Hash/GGHashMgr.cpp`, `Utility/Hash/GGHash.cpp`,
  `Security/FileSignatureVerifier.cpp`, `ThirdParty/lua/src/lundump.c`.

### Findings while booting on Windows (2026-12-01)

Each of these stopped the client; all are fixed in the port without changing
the matching build (full clean rebuild: `.text`/`.data`/`.reloc` identical).

1. **Settings registry.** The official 32-bit client keeps its settings under
   `WOW6432Node`; the 64-bit port saw no keys and `ReadSetup()` looped forever
   waiting for `Setup.exe`. The port now keeps the client's keys
   (`HKLM|HKCU\Software\Gravity*`) in its own file-backed store
   (`compat/registry`, `rodecomp-registry.txt` in the data folder); every such
   key exists, missing values fall back to the client's defaults. Windows
   reaches it by defining the import pointers `__imp_RegOpenKeyExA` & co.
   (`compat/windows/RegistryImports.cpp`); other keys still use the real registry.
2. **Scripts loaded before `main()`.** Several managers load `System/*.lub` from
   global constructors. The data folder switch (`--data`, `RODECOMP_DATA_DIR`)
   therefore runs in an initializer that precedes the client's
   (`app/DataFolder.cpp`: `#pragma init_seg(lib)` / `init_priority(101)`).
3. **libcurl.** `CCURLMgr` refuses to start without `libcurl.dll`, and its
   destructor then calls an uninitialised pointer (original bug). The port
   answers `LoadLibraryA("libcurl.dll")` with its own executable, which exports
   `curl_*` functions (`stubs/CurlStub.cpp`, `compat/windows/ModuleImports.cpp`).
   Until 2026-12-03 they were inert (`CURLE_FAILED_INIT`); now they post to the
   web server, see "Web services: guild emblems over HTTP" in phase 5.
4. **Heap corruption in the rune system** (original bug). `L_SetRuneSetReward`
   writes `values[7]` of `std::int64_t values[7]`. On x86 the 8 bytes land on
   `received` and heap padding; on x64 they hit the next heap block's header.
   Port-only fix: 7 bytes of slack after `RuneSetReward::received`
   (`RODECOMP_PORT` guard in `RuneSystem.h`), so the write stays in the object.
   Found with ASan (`-DRODECOMP_PORT_ASAN=ON`) and `cdb -hd` + heap dumps.
5. **Themida thread check.** Besides `IsProtected()`, GRF decryption checks
   `CThemidaMgr::IsProtectedThread()`; both are compiled out in the port.
6. **Random numbers differ between standard libraries.** The GRF header keys
   come from `std::mt19937(9999)` + `std::uniform_int_distribution`, and the
   PIN keypad is `std::shuffle`d with a server seed. MSVC 14.29 maps engine
   output with `_Rng_from_urng`; newer MSVC and libstdc++ use Lemire's method,
   so encrypted GRF entries failed to decrypt. `compat/msvc/Msvc1429Random.h`
   reimplements the 14.29 algorithms (x86 widths); the prelude routes the
   client's `std::uniform_int_distribution` (macro) and `std::shuffle` (more
   constrained overload) to it. Test values come from the real 14.29 x86 STL;
   the PIN permutations equal rAthena's `pincode_decrypt`.
7. **Message boxes** are logged (`compat/windows/DialogImports.cpp`); with
   `--frames N` they are not shown, so unattended runs never block.

Known original bug left as is: `CSession::InitMapTypeInfoTable` reads one byte
past `MapInfoTable.scp` (harmless read, reported by ASan).

Debugging tools added: `port_grf_probe` (opens a GRF through the client's
archive code), `RODECOMP_HEAP_CHECK=1` (Windows heap validation at Lua loads and
message boxes), the ASan build option.

### Linux Win32 layer (2026-12-01)

`compat/linux/impl/` implements the 204 Win32 / MSVC CRT functions the client
links against, on POSIX and SDL3. It is an OBJECT library linked into `caravan`.

| File | Covers |
|---|---|
| `Kernel32Files.cpp` | files, directories, `FindFirstFileA`, file mappings, `_wfopen`, `_splitpath` |
| `Kernel32Sync.cpp` | handles, threads, `_beginthreadex`, mutexes, semaphores, events, critical sections, waits |
| `Kernel32System.cpp` | memory (`Virtual*`, `Global*`), time, system info, modules, processes |
| `Text.cpp` | code pages (CP949 via iconv, cached 64K tables), DBCS helpers, `_mbs*`, `lstr*`, `wsprintfA` |
| `HostPath.cpp`, `HostPathInterpose.c` | Windows paths -> host paths; libc interposers for the CRT |
| `User32.cpp` | windows, per-thread message queues, SDL event -> `WM_*` translation, input, cursor, clipboard, `MessageBoxA` |
| `Gdi32.cpp` | GDI objects, IMM and GDI+ stand-ins (text drawing comes with FreeType later) |
| `Advapi32.cpp` | registry -> `compat/registry`; CryptoAPI and BCrypt on `compat/crypto` |
| `Misc.cpp` | winmm timers, Winsock helpers, `ws2_32.dll` lookups, shell, OLE `BSTR`, `GetAdaptersInfo` |

Paths: `HostPath()` converts ANSI (CP949) to UTF-8, `\` to `/`, drops trailing
spaces and dots of each name like Windows does, and matches existing names
case-insensitively. The client's own CRT calls (`std::fopen`, `_access`,
`_mkdir`, `std::ofstream`, Lua's `fopen`) reach it because the executable
defines `fopen`, `fopen64`, `access`, `mkdir`, `rmdir`, `unlink`, `remove`,
`rename`, `chmod` itself and forwards to libc (`dlsym(RTLD_NEXT)`). Absolute
POSIX paths pass through unchanged. Paths handed back to the client
(`GetModuleFileNameA`, `GetCurrentDirectoryA`) use backslashes.

Crypto: `compat/crypto` (MD5, RC4, AES ECB/CBC/CFB-8 with BCrypt's padding and
error rules). `port_crypto_test` checks it on Windows against the real
CryptoAPI and BCrypt (460+ random cases, the client's exact calls).

### Findings while booting on Linux (2026-12-01)

1. **`"data.grf "`.** The client opens its archive with a trailing space, which
   Windows ignores; Linux created an empty second file and `CGPak::Open`
   crashed reading it. `HostPath()` now drops trailing spaces and dots.
2. **Backslash paths.** `CSession::Init` splits `GetModuleFileNameA` on `\`.
3. **GCC optimises on undefined behaviour MSVC leaves alone.** The client
   compiles with `-fno-delete-null-pointer-checks` (`CMapPropertyMgr::Clear`
   tests `this != nullptr` and is called before the manager exists),
   `-fno-strict-aliasing`, `-fwrapv`, and on GCC
   `-fno-aggressive-loop-optimizations`: the rune overrun above
   (`values[7]`) let GCC drop the loop's exit test, so the loop ran on, read
   Lua stack slot 0 ("ErrData ... itemID:0") and wrote `values[8]`.
4. **Static destruction order.** `PakRegistry`'s destructor unmaps its GRF view
   after `main()`; the shims' tables were already destroyed. Their
   process-wide state is now allocated once and never destroyed.
5. **`ws2_32.dll`.** `InitializeConnections` takes `send` / `recv` from
   `GetProcAddress(LoadLibraryA("ws2_32.dll"))`; the port answers with
   Winsock-signature wrappers (`MSG_NOSIGNAL` on send). Winsock's `select`
   ignores its first argument (the client passes 0), so `select` is redirected
   to a version that computes it.
6. **Clang and `__forceinline` constructors.** `CMiniPartyWndSortArea`'s
   constructor is `__forceinline`, defined in `MiniPartyPlacement.cpp` and
   called from `MiniPartyManager.cpp`. Clang emits only the base-object
   constructor (C2) of an inline `used` constructor; the caller needs the
   complete-object one (C1). `client/linkage/MiniPartyPlacement.cpp` replaces
   the unit: it includes the original and, on Clang, defines C1 as an alias of
   C2 (identical without virtual bases).

### x64 packet layout audit (2026-12-01)

No packet or file structure changes size on x64 (Windows LLP64 or Linux LP64).
Checked: every `#pragma pack(1)` block and every struct whose name marks a wire
or file format (`PACKET_*`, `*Packet`, `*Record`, `*Header`, `*_sub`, ...) for
pointer-sized types, `long`, `size_t`, `time_t`, `wchar_t` and containers. All
hits are in-memory structures. `ActorNameCacheHeader::count` is a `size_t`
written at offset 0 with records from offset 4: on x64 the first record
overwrites its upper half, and `Load` reads it as a 4-byte `int`, so the saved
cache stays the same. The remaining `long` uses are locals or in-memory fields
used consistently (`%lx` with `unsigned long`, zlib's `uLongf`).

## Phase 4: Vulkan 2D

### Decision: Direct3D 9 on Vulkan

The client's Direct3D 9 backend (`Source/Render/DX9`, ~2,800 lines: render
queues, texture modes, surfaces, screenshots) only calls about 40 methods of
`IDirect3DDevice9Ex` / `IDirect3DTexture9` / `IDirect3DSurface9` and 5 D3DX
helpers. Instead of re-implementing that backend as `CRenderSystemVK`, the
port implements exactly those interfaces on Vulkan (`render/d3d9`) and
compiles the original DX9 units unchanged, so the client's own queue and
state logic runs. Chosen with the user (2026-12-01). Nothing loads
`d3d9.dll` or D3DX; `Direct3DCreate9Ex` and the D3DX functions are the port's.

- `render/d3d9/D3D9Objects.h`, `D3D9Device.cpp`, `D3D9Resources.cpp`,
  `D3D9Direct3D.cpp`: `IDirect3D9Ex`, `IDirect3DDevice9Ex`, textures and
  surfaces. Windows derives from the SDK's interfaces; Linux uses
  `compat/linux/d3d9.h`, which declares the same interfaces in the same order.
  Unused methods log `PORT_TODO` once and return `D3DERR_INVALIDCALL`.
- `render/d3d9/VkBackend.*`: the Vulkan side (instance, device, swapchain, a
  device-memory suballocator, per-frame scratch buffers, render passes,
  pipelines, samplers, present). No Direct3D knowledge.
- `render/d3d9/shaders/`: one fixed-function vertex + fragment shader pair.
  SPIR-V is generated by `compile_shaders.py` (glslangValidator) and checked in
  (`FixedFunctionSpirv.h`), so builds need no shader compiler; target
  `port_shaders` regenerates it.
- `render/d3d9/D3DX.cpp`: `D3DXLoadSurfaceFromMemory/FromSurface` (point and
  bilinear), `D3DXMatrixPerspectiveFovLH`, `D3DXSaveSurfaceToFileA` (stb),
  `D3DXFilterTexture` (no-op, see mipmaps below).
- `Render/DX7` stays excluded; `render/shadow/Render/DX7/RenderSystemDX7.h`
  maps `CRenderSystemDX7` to `CRenderSystemDX9`. `render/RenderSupport.cpp`
  keeps the few backend-neutral functions the originals put in DX7 units
  (`CRenderer::BlendColor`, `DecodeSprite`, `DrawBackBufferText`, ...).

### How the emulation works

- **Fixed function.** All client draws are pretransformed (`D3DFVF_XYZRHW` +
  diffuse + specular + 1-2 texture coordinates; the client projects on the CPU),
  so there is no transform or lighting stage. The vertex shader maps D3D9 pixel
  centres (integers) to Vulkan's (+0.5) and uses `w = 1 / rhw` for perspective
  correct interpolation. The fragment shader implements the two texture stages
  (`D3DTOP_*` with `D3DTA_*` arguments, COMPLEMENT / ALPHAREPLICATE), the
  specular add, vertex fog (pretransformed vertices carry the fog factor in
  the specular alpha) and the alpha test on 8-bit alpha. Unbound stages read
  white, as in Direct3D 9. Blend, depth, cull and colour-write state are part
  of the pipeline key; pipelines are created on first use and cached.
- **Ordering.** Everything is recorded into one command buffer per frame, in
  call order. Render passes start lazily and end before any transfer, so
  uploads, blits and readbacks happen exactly where the client issued them.
  Barriers are coarse (all commands to all commands): correct first.
- **Surfaces.** Every surface keeps its pixels in system memory in its D3D
  format; `LockRect` and `GetDC` expose that memory. Textures upload to a
  BGRA8 `VkImage` when next drawn after a change. Render targets (back buffer,
  render-target textures) live on the GPU and are read back when locked.
  `GetDC` gives GDI a DIB section in the surface's own format (A1R5G5B5 for
  the client's UI windows) and copies it back on `ReleaseDC`.
- **Mipmaps.** The device reports no `D3DCAPS2_CANAUTOGENMIPMAP`, and only
  level 0 of a texture reaches the GPU (CPU levels exist for `GetLevelCount`).
- **Fullscreen** (`Windowed = FALSE`) switches the display mode to the back
  buffer's size, like Direct3D 9's exclusive mode, and restores it on reset or
  release: `ChangeDisplaySettingsEx(CDS_FULLSCREEN)` on Windows (undone by
  Windows if the process ends), SDL exclusive fullscreen on Linux (Wayland
  scales instead). Chosen with the user over borderless scaling.
- **Present** blits the back buffer to the swapchain image (scaled if the
  window size differs). Without a surface (SDL dummy driver,
  `RODECOMP_HEADLESS=1`) frames are rendered and not presented.
- Validation (`RODECOMP_VK_VALIDATION=1`, lavapipe): 0 errors, 0 warnings for
  the start-up screens.

### Linux text

`compat/linux/impl/GdiText.cpp` draws GDI text with FreeType into the DC's DIB
like GDI: fonts resolved through fontconfig (face name, weight, italic, and the
LOGFONT character set as a language: 굴림 / HANGUL_CHARSET finds an installed
Korean font), GDI sizing (negative height = em, positive = cell height from the
OS/2 Windows metrics), monochrome glyphs for `NONANTIALIASED_QUALITY`, TA_*
alignment, OPAQUE / TRANSPARENT backgrounds, a per-language fallback face, and
GDI's habit of writing zero into unused / alpha bits. `EnumFontFamiliesExA`
enumerates fontconfig's families honestly (the client then falls back to
creating its font without a face name). `AddFontResourceExA` and GDI+
`PrivateFontCollection::AddFontFile` register files with fontconfig and read
the family name with FreeType. Linux builds need `libfreetype-dev` and
`libfontconfig-dev`, and a Korean font to show Korean text (e.g. `fonts-nanum`).

**Font sizes follow the VDMX table (2026-12-03).** UI text was visibly larger
than on Windows (the collapsed basic info window filled its width). The
client asks for cell heights (positive `lfHeight`): that window is Arial 14,
the login screens Verdana 13. The port turned a cell height into an em size
with the OS/2 Windows ascent and descent (Arial: 14 × 2048 / 2288 = 12.5,
so 13 px). GDI uses the font's `VDMX` table instead, which lists the hinted
ascent and descent per pixel size: the largest size whose extent fits the
height (Arial 11 px: 11 + 3 = 14), and that row's ascent and descent as the
metrics. A Windows screenshot of that window is Arial 11 px pixel for pixel.
`OpenFace` now reads `VDMX` (1:1 ratio group; the first exact match, else the
last size below, like Wine's `load_VDMX`); fonts without one, or heights
outside the table, keep the formula. `RODECOMP_LOG=debug` logs each font
request with the file and size chosen
(`Font 'Arial' height 14 ... -> .../Arial.ttf (Arial), 11 px`). Ruled out on
the way: the Windows lookup (`EnumFontFamiliesExA` finds Verdana there too)
and the langtype (the window always asks for family 1, Arial).

### Debug aids

- `RODECOMP_SCREENSHOT=<file.png>` with `RODECOMP_SCREENSHOT_FRAME=<n>`
  (default 60) writes the back buffer of frame n.
- `RODECOMP_INPUT_SCRIPT="200:click X Y;260:key 13;300:text abc"` posts input
  at given frames (`render/d3d9/DebugInput.cpp`). `click` moves the real cursor
  on Windows, because the client reads it with `GetCursorPos`.

### Graphics options froze for seconds: mode list per index (2026-12-02)

Opening the display settings stalled the client for about 3 s on Windows
before the window appeared. `CUIGroupGraphics::LoadModes` calls
`EnumerateDisplayModesDX9` (`Source/Render/Device/DisplayMode.cpp`), which asks
`GetAdapterModeCount` and then `EnumAdapterModes` once per index. The port's
`Direct3D9` built the whole list again from `EnumDisplaySettings` on every one
of those calls. On a desktop that reports 317 modes (18 sizes, each repeated
for every refresh rate and scaling mode), one pass costs about 10 ms, so the
window paid 318 passes.

`Direct3D9` now snapshots the list in `GetAdapterModeCount` (and
`GetAdapterDisplayMode`), and `EnumAdapterModes` reads the snapshot. That
matches real Direct3D, whose mode list is fixed between calls. The list also
holds distinct sizes only: the client sorts and deduplicates what it gets, and
the port reports every mode at 60 Hz anyway. Linux and macOS (SDL) had the
same per-index re-enumeration, but SDL caches its mode list, so they did not
stall.

## Phase 5: network (rAthena)

### The port never contacts official servers

The Korean client does not take its account server from clientinfo.xml: it
builds `kro-acc1.ragnarok.co.kr:6900` (and agency addresses) itself
(`Contents/Configuration/ServiceConfiguration.cpp`, `Client/Mode/LoginMode.cpp`).
Before a guard existed, a scripted login on 2026-12-01 connected there and
sent the Korean SSO login packet (empty account and token, the PC's MAC
address and local IP). Since then every name lookup of the official domains
(`ragnarok.co.kr`, `gravity.co.kr`, `onstove.com`, `gate8.com`) resolves to the
configured private server instead (`net/ServerRedirect`; `--server HOST` /
`RODECOMP_SERVER`, default 127.0.0.1). Windows overrides the client's
`gethostbyname` import (`compat/windows/NetworkImports.cpp`; `dumpbin /imports`
no longer lists it), Linux redirects it in `compat/linux/winsock2.h`. Ports
stay those of the client's strings (6900, rAthena's default). The redirect is
logged once per name.

### Logging in to rAthena

- The local test server is the Windows rAthena next to the repository
  (`../rathena`, PACKETVER 20260219, `PACKET_OBFUSCATION` disabled, test
  account `tester` / `tester`); `scripts/rathena` has the Docker equivalent.
- Packet obfuscation needs nothing: `Security/ReassemblyPacketMgr` XORs packet
  ids with a key whose three state words start at 0 and are reset to 0 by
  every `Notify(1/2)`. (The original's key setup is in Themida-virtualized code
  the decompilation does not reproduce.) The client sends plain ids.
- The Korean login is SSO: the account and the token come from the launcher's
  command line, `1rag1 -t:<token> <account> <sex> <server>` (Launcher.cpp), and
  the login window is skipped. rAthena takes the token as the password, so
  `caravan --data <RO> -t:tester tester M Local` logs in.
- Verified on Windows (2026-12-01): login server accepts the SSO login, the
  server list shows, the char server sends the character list (character
  select screen with sprite and stats), and the map server logs the character
  in; the client shows Prontera with its UI. Linux builds the same path; a
  Linux run needs a server it can reach (WSL's 127.0.0.1 is not the Windows
  host's).

### Web services: guild emblems over HTTP (2026-12-03)

Symptom: no guild emblems, and uploading one did nothing. The client does not
get emblems through zone packets: `CGuildMgr::GetEmblemFilename` looks for
`_tmpEmblem/<server>_<guild>_<version>.ebm`, and when it is missing
`CGuildEmblemReqBundle` asks `CEmblemDataMgr::Download`, which posts a
multipart form (`AID`, `AuthToken`, `WorldName`, `GDID`, `Version`) to
`<base>/emblem/download` through libcurl. Only an HTTP 200 is turned into the
`ID_CR_NEW_EMBLEM_DOWNLOAD` pseudo-packets that write the file. The libcurl
stand-in failed every request, so nothing was ever written. The same path
serves the emblem upload, account / character settings, the party agency
and the vending store backup; rAthena's `web-server` (port 8888) implements
them and checks the token the login server sends (`use_web_auth_token`,
read in `LoginMode.cpp`, accept packet versions 3 and 5).

Fix, all in `Port/`:

- `net/HttpClient` is a small HTTP/1.1 client: multipart POST, Content-Length,
  chunked or close-delimited responses, interim `100 Continue`, connect and
  total timeouts (the client asks for 3 s each). No HTTPS: rAthena's web
  server speaks plain HTTP.
- `stubs/CurlStub.cpp` implements the part of the libcurl API the client uses
  (`CURLPostHander.cpp`): `curl_formadd` with `COPYNAME` / `COPYCONTENTS` /
  `FILE` (the emblem image, a UTF-8 path read from disk at perform time),
  `curl_slist_*`, `curl_easy_setopt` (URL, headers, form, write callback,
  timeouts), `curl_easy_perform`, `CURLINFO_RESPONSE_CODE`. The client's
  `Content-Type`, `Expect: 100-continue` and `Connection` headers are
  replaced by the client's own (boundary, whole body at once, one request
  per connection).
- **Every request goes to the configured web server**, whatever host the URL
  names; only the path is kept. The base URL comes from Lua
  (`CSession::ResolveAccountServiceBase`: `AssistAddr`, else
  `AssistAddrTbl["<service host>:<port>"]`), and the client's service hosts
  include raw Gravity addresses (`211.172.247.115`), so redirecting by domain
  like `net/ServerRedirect` would not be enough. The web server is
  `--web-server HOST[:PORT]` / `RODECOMP_WEB_SERVER`, default the `--server`
  host on port 8888. The first request per original host is logged.
- A URL without a scheme is http, like libcurl: servers set
  `AssistAddr = "127.0.0.1:8888"`, which the first version rejected.

Checked on Windows against a local rAthena with `web-server` (2026-12-03):
emblems show and upload. `port_http_client_test` covers parsing, the
multipart body, the redirection and a POST to a loopback server.

### Findings while playing on Windows (2026-12-01)

1. **Walking crashed (pointer truncation).** Phase 2 turned
   `reinterpret_cast<int>(pointer)` into `reinterpret_cast<std::intptr_t>`, but
   36 call sites still stored the result in a `const int` before passing it to
   an actor's `SendMsg` (move routes, chat text, skill entries, damage
   messages, ...). On x64 that drops the upper half of stack and heap
   addresses; `ZC_NOTIFY_PLAYERMOVE` crashed in `CPlayer::SendMsg` (AM_MOVE).
   Those variables are `std::intptr_t` now (the same type as `int` on x86, so
   the matching build is unaffected). Two look-alikes are intentional:
   `UISkillDelayInfo::SetSkill` carries a skill id in a `void*`, and
   `ThreadSafeBuffer::GetBuffer` truncates a pseudo-handle.
2. **The rest of the pointer truncations (x64 audit).** An audit build
   (`-DRODECOMP_PORT_X64_AUDIT=ON`, MSVC C4244 / C4267) lists every 64 -> 32 bit
   narrowing in the client; filtered to pointer casts it found five more real
   ones, all widened to `std::intptr_t`: `CLoginMode::ShowLoginError` (login
   error text, used as a `%s` argument), `CGameMode::ShowFormattedNotice`
   (notice text, `%s`), `CRenderObject::SendValueMessage` (attack target
   position), `CSkillActionMgr::OnGroundSkillEffect` (actor pointer, forwarded
   to an `intptr_t` parameter) and `UITextButton::m_value` (tree-node pointers
   sent back to the parent). Pointers passed to parameters that ignore them
   (`ResourceMgr::LoadAliases`, `ReplayFileList::Open`, `CPc::DrawBody`,
   `SpawnDamageDigits`, `PlayGroundSkillEffect`, `AddSpriteCellOverlay`,
   `RenderLod`, `ResetCurrent`, the settings callbacks) and thread
   pseudo-handles used as keys are left as they are.
   Matching build after these `Source/` edits (2026-12-02): full clean
   rebuild, `.text` / `.data` / `.reloc` identical, `.rdata` only debug
   metadata.

## Phase 6: Vulkan 3D

### Black blocks: render passes without barriers (2026-12-02)

In game, black rectangles covered the world and also pieces of the UI, and
they piled up over a few seconds. With the clear color forced to magenta the
blocks turned magenta, so nothing was drawn there, even though the UI draws
without a depth test. With the depth test off, or with no depth writes for
blended draws (the actor sprites), the world blocks went away. Ruled out:
the depth clear (applied every frame), the cull winding, the alpha test, and
memory overlap in the suballocator (checked with an overlap tracker).

Cause: the render passes declare no subpass dependencies, and `Transition`
emitted a barrier only when the layout changed. The client's frame is split
into many passes (each texture upload ends one), so consecutive passes wrote
the same color and depth images without synchronization. On the RX 9070 XT
(RDNA4, compressed color and depth) whole tiles were lost: depth tiles came
out as garbage, color tiles fell back to the clear color. `Transition` now
always emits its barrier, also between passes on the same images. The
"black lightmapped ground" seen in phase 5 was the same bug.

Ground culling: `D3DCULL_CW` with `VK_FRONT_FACE_CLOCKWISE` is right; flipping
the front face as an experiment made most of the ground disappear.

### Normal-attack damage not shown (2026-12-02)

`ReceiveActorAction` builds an `ACTSTRUCT` (it has a virtual destructor, so a
vtable pointer comes first) and sends its address with `AM_ACTION`; the
receiver reads it as `ActorHitInfo`, whose first member stood for that
pointer as a 4-byte `int`. On x64 every field was read 4 bytes early: no
damage numbers and no hit animation for normal attacks (skills use
`ActorSkillInfo` and were fine). `ActorHitInfo::padding_0000` is now
`void*` (same layout on x86; matching build unchanged).

### Linux: MSVC printf size prefixes (2026-12-02)

The client formats 64-bit values with MSVC's `%I64d` (HP / SP / AP bars:
`UIBarGraph.cpp` "%3I64d  /  %3I64d"; also zeny grouping, reform errors).
glibc does not know `I64`, so the bars showed format text instead of numbers.
`compat/msvc/MsvcCrt.h` now rewrites `I64` -> `ll`, `I32` -> nothing and
`I` -> `z` (TranslateFormat) in the `_vsnprintf_s` / `vsprintf_s` /
`_vsnprintf` family. Plain `sprintf` calls still go to glibc; the only one
with `%I64d` is the crash report.

## Phase 7: audio, video, text input

### Audio: Miles on miniaudio (2026-12-02)

The client talks to Miles Sound System 6 (`Mss32.dll`) through 47 `AIL_*`
imports (`Contents/Sound/SoundMgr.cpp`, `Resource/Audio/WaveResource.cpp`;
`MilesRuntime.h` declares a `GetProcAddress` table that nothing uses). The
port implements exactly those functions in `Port/audio/MilesApi.cpp` (client
glue, so the dllimport binds locally as for Granny) on a small mixer of its
own (`Port/audio/Mixer.cpp`) over a miniaudio playback device. miniaudio
0.11.26 is pinned in `cmake/PortDependencies.cmake` (public domain / MIT-0)
and built from `miniaudio.c` without its engine, node graph, resource
manager, encoders and FLAC.

Why a mixer of our own and not `ma_engine`: the client polls a fixed pool of
handles for Miles' status codes, sets 0..127 volumes, Miles loop counts
(0 = forever) and pauses streams from a fade thread. Mirroring those
semantics directly is a few hundred lines; mapping them onto `ma_sound` would
need the same bookkeeping plus the engine's own attenuation model.

What the client relies on, and what the port does:

- **WAV images without a length.** `AIL_set_sample_file` gets a pointer to a
  whole RIFF file in memory and no size; Miles trusts the header. The port
  walks the chunks to the end of `data` (a `data` size past the RIFF size is
  cut to it) and decodes with dr_wav to stereo float at the device rate, once
  per play (sounds are short; no cache yet). All of a sample of 13 effects
  from the KR `data.grf` are 16-bit mono PCM, 22 or 44 kHz, several with
  chunks after `data`.
- **Decompression returns WAV images.** `CWave::Load` keeps PCM as it is and
  calls `AIL_decompress_ADPCM` (IMA ADPCM) / `AIL_decompress_ASI` (MP3) for the
  rest; both return a 16-bit PCM WAV image that the client frees with
  `AIL_mem_free_lock`, so the port allocates them with `malloc`.
  `AIL_WAV_info` sets `initial` to the file start, which is how the ADPCM
  decoder finds the whole file. `AIL_file_type` also reports MP3-in-WAV
  (format 0x55) as MP3, so it goes through the ASI path.
- **Status codes.** Sample / stream status is 2 (done), 4 (playing),
  8 (stopped = paused). A sample that was never started is done (the client
  only takes handles whose status is 2). `AIL_start_stream` restarts from the
  beginning; a stream that was opened but not started is done.
- **Streams.** `AIL_open_stream(driver, "bgm\01.mp3", 0)` reads a file from
  the data folder; miniaudio's `ma_decoder_init_file` opens it with `fopen`,
  which the port already translates on Linux (case-insensitive `BGM/`,
  backslashes; `compat/linux/impl/HostPathInterpose.c`). MP3 is decoded in
  the audio callback. NPC music (`ReceiveNpcBgm`) fades the main stream out
  on the client's fade thread, plays a secondary stream once, then resumes the
  main one (`GameMode.cpp` polls `IsComplete` / `IsStopped`).
- **3D mode** (`SOUNDMODE` 2) enumerates providers and only accepts
  "Miles Fast 2D Positional Audio"; the port offers exactly that one. It
  renders distance (full volume within the minimum distance, then
  minimum / distance, silent beyond the maximum, like `PlayData2D` does in the
  client) and left/right balance. Room type is -1 (unsupported, as with the
  fast 2D provider), so the client never sets rooms. The listener stays at the
  origin; the client passes positions relative to the player and turns the
  listener with the camera (`SetListenerYaw`). Panning uses DirectSound 3D's
  left-handed convention (right = up x forward). **To check by ear**: the
  client is not consistent about the sign of relative positions
  (`player - actor` in `UpdateLoopSounds`, `target - player` elsewhere), so
  some sounds may come from the mirrored side even in the original.
- **Device format.** The client opens the driver at 22050 Hz, 16 bit, mono in
  2D mode (stereo in 3D mode). The port's device runs at its native rate,
  stereo float, and resamples every sound; the requested format is logged.
- **No device.** `CSoundMgr::Create` failing ends the client ("Audio System
  Init Failed"). The port instead runs silent when no device opens
  (headless CI, no sound card): samples are done at once, endless streams
  report playing. `RODECOMP_AUDIO=0` forces this; `RODECOMP_AUDIO=null` uses
  miniaudio's null backend (no output, real timing), which the tests use.

### Sound was off: SOUNDMODE (2026-12-02)

`ReadSetup` reads `SOUNDMODE` and the other sound values from
`HKLM\Software\Gravity Soft\Ragnarok`; with no value the mode stays 0 and
`CSoundMgr::Initialize` returns before opening a driver. The port's settings
store (`rodecomp-registry.txt`) never had it, because Setup.exe never ran.
The store now answers `SOUNDMODE` = 1 (2D, Setup's default; a Korean install
has 1 with `DIGITALRATETYPE` 0 and `DIGITALBITSTYPE` 0, which are also the
client's defaults) until a value is stored (`PortRegistry.cpp`, `kDefaults`).

The data copy used for test runs (`port-run`) had no `BGM/` folder; the
client then logs "cannot open stream bgm\01.mp3" and plays effects only.

## Phase 8: macOS on Apple Silicon (2026-12-02)

Built and run on an Apple M4 Max, macOS 27.2, Apple Clang 21 (Xcode),
MoltenVK and the Khronos loader 1.4.341. Preset `macos-clang`: arm64,
deployment target 13.3 (libc++'s `<format>` floating-point formatters,
which client units instantiate, need `std::to_chars`, available on macOS
13.3 and later). Everything below is behind `__APPLE__`, `APPLE` or
arm64 checks; Linux and Windows build as before.

### Toolchain

- **Apple Clang is `AppleClang`**, not `Clang`: the check that switches on
  the CP949-literal copies (`sources.cmake`) now matches both, otherwise the
  units with Korean literals fail ("initializer-string ... too long").
- **SSE on NEON.** `compat/arm64/` holds `<emmintrin.h>`, `<xmmintrin.h>`,
  `<immintrin.h>`, `<mmintrin.h>` and `<x86intrin.h>` stand-ins that include
  sse2neon (MIT, pinned in `PortDependencies.cmake`, arm64 only); they come
  first on the client units' include path, so `Source/` is unchanged. The
  wrapper is called `PortSse2Neon.h`: a `Sse2Neon.h` next to the stand-ins
  shadowed `<sse2neon.h>` on the case-insensitive APFS volume.
- **libpng NEON**: libpng 1.6 turns its NEON filters on for arm64, but their
  sources (`arm/`) are not in the original build: `PNG_ARM_NEON_OPT=0`.
- **Classic Mac OS checks in ThirdParty**: Apple's SDK defines `TARGET_OS_MAC`,
  which old zlib and libpng read as classic Mac OS. libpng then wants `<fp.h>`
  (`compat/darwin/fp.h` includes `<math.h>`); zlib's `zutil.h` defines
  `fdopen(fd, mode)` as `NULL`, which breaks `<stdio.h>` read after it, so C
  units force-include `<stdio.h>` first. `compat/darwin/malloc.h` stands in for
  `<malloc.h>`.
- **`std::int64_t` is `long long`** on Darwin (`long` on Linux): the Linux-only
  `long long` overload of `FormatGroupedInteger` (`GroupedInteger.h`) would be
  a redefinition; excluded on Apple.
- **libc++ differences**:
  - `std::list::erase` is not `noexcept`, so the explicit instantiation in
    `ShortcutDrop.cpp` with `noexcept` is an error; it only steers MSVC and is
    now skipped in the port (`#if !defined(RODECOMP_PORT)`, like
    `PakFile.cpp`).
  - libc++ members are hidden and excluded from explicit instantiation;
    `GameObject.cpp` includes the matching build's EffectPrim prelude, whose
    `extern template list<CGameObject*>::push_back` then leaves the call
    unresolved. `client/linkage/PortLinkage.cpp` instantiates it.
- **Apple arm64 C++ ABI: inline key functions.** A key function that is later
  defined `inline` stops being the key function; the next virtual function
  takes over. `UIStaticItem`'s first virtual (its destructor) is defined
  `__forceinline` in `UIStaticItem.cpp`, so that unit expects
  `UITextButton.cpp` (`Paint`) to emit the vtable, and `UITextButton.cpp`,
  which never sees the inline definition, expects the reverse: "vtable for
  UIStaticItem" undefined. `client/linkage/UIStaticItem.cpp` (Apple only)
  compiles the unit with that destructor out of line.
- **`MiniPartyPlacement.cpp`**: Apple Clang emits the complete-object
  constructor itself; the ELF `.set` alias is skipped (it is also not valid
  Mach-O assembly).
- **iconv** is a separate library (`-liconv`).

### Win32 shims on Darwin (`compat/linux/impl`)

- **Path interposition.** Mach-O binds symbols per image, so the executable's
  own `fopen` & co. (how Linux catches libstdc++'s `std::fstream`) would not
  reach libc++'s calls. dyld's `__DATA,__interpose` does, but only in a dylib
  loaded at launch; dyld ignores it in the main executable (tested). The
  interposers are built into `libcaravan_launch.dylib` next to `caravan`; they
  call `rodecomp_port_host_path` in the executable through a run-time binding
  (`-U`). Calls from inside the interposing image are not redirected, so the
  "real" function there is the libc symbol itself.
- **Data folder before global constructors.** Mach-O ignores
  `init_priority` and runs the executable's initializers in link order, which
  puts the client's objects (whose managers load `System/*.lub` from global
  constructors) before `DataFolder.cpp`: CAchievementMgr, CPetEvolutionMgr,
  ... failed to open their files. Every dylib's initializers run before the
  executable's, so `DataFolder.cpp` is part of `libcaravan_launch.dylib` on
  macOS. The command line comes from `_NSGetArgv` (no `/proc`).
- **No `/proc`, no `sysinfo`**: `GetModuleFileNameA` uses
  `_NSGetExecutablePath`, `GlobalMemoryStatus` sysctl and the Mach VM
  statistics; `stat` times are `st_*timespec` (creation time is the birth
  time); `GetAdaptersInfo` reads MAC addresses from `AF_LINK` /
  `sockaddr_dl`.
- **Text (`?? ?????` instead of Korean).** Apple's libiconv converts to
  `"WCHAR_T"` through the C locale and rejects every double-byte CP949
  character; the conversion asks for `"UTF-32LE"` on macOS (`wchar_t` is
  UTF-32 there, as on Linux).
- **Exit crash: "mutex lock failed: Invalid argument".** `PakRegistry`'s
  destructor runs after `main()` and locks the shims' global `std::mutex`es,
  which were already destroyed. glibc tolerates locking a destroyed mutex;
  libc++ on Darwin gets `EINVAL` and throws. The globals are now
  `PORT_NO_DESTROY` (`platform/NoDestroy.h`: `[[clang::no_destroy]]`, which
  keeps their constant initialisation and drops only the destructor).
- **The curl stand-in** needs no export flag: Mach-O executables export their
  global symbols, and `dlopen(nullptr)` + `dlsym` finds them.

### Vulkan on MoltenVK

- **Which library.** `dlopen` of a bare name no longer searches
  `/usr/local/lib` on current macOS. volk hard-codes that folder; SDL does
  not, and failed with "Failed to load Vulkan Portability library". Two
  different libraries for one instance would also be wrong.
  `platform/VulkanLibrary.cpp` picks one (bundle `Frameworks/` first, then the
  Khronos loader in `/usr/local/lib` or Homebrew, then MoltenVK directly), sets
  `SDL_HINT_VULKAN_LIBRARY`, and `VulkanInstance` gives volk the same
  library's `vkGetInstanceProcAddr`. `SDL_VULKAN_LIBRARY` overrides it.
- **Portability subset features** are now queried and enabled
  (`VkPhysicalDevicePortabilitySubsetFeaturesKHR`, a beta extension:
  `VK_ENABLE_BETA_EXTENSIONS` in `VulkanDevice.cpp`). MoltenVK reports
  `triangleFans = true` (it emulates them); `pointPolygons` and
  `samplerMipLodBias` are false and unused by the client. Where a device has
  no fans, `VkBackend::Draw` rewrites a `D3DPT_TRIANGLEFAN` draw as an
  indexed triangle list (same winding); not exercised on MoltenVK.
- **Primitive restart.** MoltenVK warns for every pipeline that Metal cannot
  disable primitive restart. Direct3D 9 has none, but a strip would only
  restart at index 0xFFFF, which a 16-bit user-pointer draw of at most 65535
  vertices never uses. Logged once at info level, not counted as a
  validation warning.
- Validation (Khronos layer through the loader): **0 errors, 0 warnings** on
  the age-rating and login screens and character select; no validation
  message logged in Prontera either (that run ends from the map without the
  summary line).
- The window is high-DPI (`SDL_WINDOW_HIGH_PIXEL_DENSITY`): a 1024x768 client
  presents a 2048x1536 swapchain on a Retina display.

### arm64 memory order: world models (ThreadSanitizer, 2026-12-02)

`-DRODECOMP_PORT_TSAN=ON` (new option, separate tree) through login and into
Prontera reported one race: `CWorld::LoadDeferredModels` (the model loader
thread, `WorldModelLoading.cpp`) appends to `models` and publishes each entry
with `InterlockedIncrement(&pending)`; `CWorld::OnProcess` on the main thread
reads `pending` with a plain load and then `models[published]`. `models` is
reserved beforehand, so it never reallocates; the issue is ordering. On x86
loads are not reordered with other loads, so the original is safe there. On
arm64 the element read may be satisfied before the `pending` read and see a
pointer not yet written: an intermittent crash in the world. The port reads
`pending` with `std::atomic_ref<long>(...).load(std::memory_order_acquire)`
(`WorldObjects.cpp`, behind `RODECOMP_PORT`; C++20, so it works with MSVC
too), which pairs with the interlocked increment's release.

With that fixed, a second run (login, Prontera, exit) reported two races that
are in the original client's logic, not in arm64 ordering, so x86 has them
too; left as they are for now:

- `TextureCache::Load` (`g_texMgr`'s map) is called by the model loader
  thread under `ResourceMgr`'s mutex and by the main thread
  (`GroundGeometry::UpdateWater`) without it; both insert into the same
  `std::map`. A crash candidate while a map loads.
- `CSoundMgr::Destroy` at exit clears `g_soundMgr` while a fade thread
  (`CSoundMgr::FadeThread`, started by `FadeOutMode`) may still read it.

TSan then aborts at exit because it reported races (`__tsan::finalize`); that
is not a client crash.

Under TSan the first run also hung after "Client exited with 0": `atos`
failed to symbolise and TSan waited on it. Point it at Homebrew's LLVM:
`TSAN_OPTIONS=external_symbolizer_path=/opt/homebrew/opt/llvm/bin/llvm-symbolizer`.

### Accented letters typed as `?` (Linux and macOS, 2026-12-03)

With `<langtype>12</langtype>` (Brazil), "é ç â ê ã à è" typed in the chat
became `?`. SDL hands typed text (and the clipboard) to the shims as UTF-8,
and `User32.cpp` converted it to the ANSI code page, 949, which has none of
these letters. The client does not keep its text in the ANSI code page:
`InitializeLanguage` sets `g_textCodePage` per service (1252 Brazil and
France, 1251 Russia, 1258 Vietnam, 949 Korea, 0 = ANSI for the English
services). It draws text with its own per-charset code page
(`TextContext::CodePage`), so only input was wrong. On Windows, `WM_CHAR` for
an ANSI window comes in the input language's code page, so nothing is needed
there.

- `CaravanAfterServiceStrings` (always, not a capability) passes
  `g_inlineCharset ? LanguageCodePage(layout) : g_textCodePage`, the rule of
  `CLanguageBase`, to `port::SetClientTextCodePage` (`platform/TextInput.h`).
  The shims convert `WM_CHAR` and `CF_TEXT` (both directions) with it. The log
  shows `Typed text: code page 1252`.
- `CLanguageBase defaultCharset` is a function-local static of
  `InitializeLanguage`, built *before* the switch sets `g_textCodePage`, so its
  `codePage` is 0 (949 here) until a `WM_INPUTLANGCHANGE`. Its cursor moves and
  Backspace (`CharPrevExA` / `CharNextExA`) would then treat 0xE9 as a lead
  byte and "éa" as one character. The shims post one `WM_INPUTLANGCHANGE`
  when the main SDL window is created; the client's handler sets `codePage`
  itself.
- The English services keep code page 0 = 949, because the port's ANSI code
  page stays Korean for the file names (`RODECOMP_CODEPAGE=1252` changes
  both). The `CARAVAN_TEXT_CODE_PAGE` capability covers them (next section).

### Text code page for every langtype: `CARAVAN_TEXT_CODE_PAGE` (2026-12-03)

`RODECOMP_CODEPAGE=1252` would let any langtype type accents, but it also
changes the ANSI code page of paths, fonts and `GetUserDefaultLangID`, and
Korean file names in the GRF and the data folder then stop matching. The
capability changes only the client's text code page:
`CaravanAfterServiceStrings` overwrites `g_textCodePage` with
`CARAVAN_TEXT_CODE_PAGE_NUMBER` (default 1252) right after
`InitializeLanguage`, for every langtype, and gives the shims the same
number. Setting `g_textCodePage` and not only the shims matters: the edit
boxes step through text with `CharNextExA(g_textCodePage)`, and the client's
input object takes it on the `WM_INPUTLANGCHANGE` the shims post. With 0
(949 here) both would read 0xE9 as a lead byte. It also changes the UTF-8
tables the client converts with `g_textCodePage` (`FromUtf8`: hotkeys, cash
emotions, reputation, messenger). That is right for Western servers, and the
reason it is not meant for Korean, Japanese or Chinese ones. Services with
inline charsets (Germany, instant event) keep `g_inlineCharset`; there the
shims use the chosen code page, while the input object still follows the
keyboard (949 in the port). Wizard: the capability's question asks for the
number; `--text-code-page N` turns it on. Checked on macOS with langtype 1:
log `Text code page: 1252 (langtype 1 had 0)`, `Typed text: code page 1252`.

The capability also lifts the America service's "English only" refusal
(`MSI_ENGLISHONLY`). With langtype 1 the client runs every chat line, whisper,
chat room title and new or changed character name through
`CSession::ValidateCharacterName`, which rejects any byte above 0x7F, so an
accented line was answered with that message and not sent. All seven call
sites go through that one function, so a single hook point
(`CaravanAllowNonAsciiText`, `Contents/Jobs/JobInheritance.cpp`) makes it
accept everything when the capability is on. The server keeps its own rules
(rAthena: `char_name_option` / `char_name_letters` for names).

### Text without a key press drops its first letter (Linux and macOS, 2026-12-04)

A chat line starting with an accented letter typed with a dead key ("´" then
"e") lost the "é" right after the Enter that sent the previous line; typing
any other letter and deleting it made accents work again. The client decides
on each `WM_KEYDOWN` whether typed characters go to the edit box
(`UIWindowMgr::ProcessKeyDown` sets `imeInputActive`), and its `WM_CHAR`
handler drops characters while that flag is 0. Windows always sends the key
first (the letter's key, or `VK_PROCESSKEY` from an IME). SDL does not: a
letter composed from a dead key on macOS, or committed by an IBus / XIM input
method on Linux, arrives as `SDL_EVENT_TEXT_INPUT` with no key event of its
own, so the character was judged by the previous key, the Enter, which had
computed the flag before it focused or reset the chat. The shim
(`User32.cpp`, `g_keyDownSinceText`) now posts a `WM_KEYDOWN` / `WM_KEYUP`
pair with `VK_PACKET` (what Windows' `SendInput` uses for text without a key)
before text that no key-down preceded. `VK_PACKET` is bound to no hotkey, the
edit controls and `CLanguageBase::KeyDown` ignore it, and unlike
`VK_PROCESSKEY` it does not reach `PumpApplicationMessages`'s
`ProcessKey` (the Taiwanese input).

### "Cannot init d3d" and a hang at exit: the taskbar RECT (Linux, 2026-12-05)

The linux-clang build (the CI AppImage) failed at start-up most of the time
with `Vulkan device creation failed: std::bad_alloc` and "Cannot init d3d OR
grf file has problem", or aborted on `vkCreateSwapchainKHR ...
VK_ERROR_OUT_OF_HOST_MEMORY`; once in a while it opened a 1920x1 swapchain.
linux-gcc built from the same tree worked. Two bugs:

- **The window was 1565571611 pixels wide.** `InitApp` (Launcher.cpp)
  shrinks the window by the taskbar when it is at least as large as the
  screen: it calls `FindWindowA("Shell_TrayWnd")`, `GetWindowRect` only if
  that found a window, then reads the `RECT` either way. No taskbar exists
  on Linux, so it read uninitialised stack; the branch is taken with the
  usual 1920x1080 setting because `GetSystemMetrics(SM_CXSCREEN)` answers its
  1920x1080 fallback before SDL is up. GCC's stack happened to give equal
  garbage (no change), Clang's a huge width, which went into
  `CreateWindowExA`, SDL, `GetClientRect` and the back buffer. Initialising
  the `RECT` in Source/ would change the matching build, so `User32.cpp`
  answers `FindWindowA("Shell_TrayWnd")` with a handle only `GetWindowRect`
  knows (`TrayHwnd`): an empty rectangle, so the client keeps the size. The
  macOS build shares the shim and the latent bug.
- **The process then hung at exit** (4 minutes until killed; the core shows
  `pthread_cond_destroy` under `exit`). `Kernel32Sync.cpp`'s one condition
  variable for every wait was a plain global: when the client calls `exit()`
  with worker threads still waiting on it, glibc's `pthread_cond_destroy`
  blocks for those waiters forever (macOS returns `EBUSY`). It is now a
  leaked function-local object on every compiler (`PORT_NO_DESTROY` is
  Clang-only).

### HiDPI and the system cursor (Linux and macOS, 2026-12-02)

- The client lays its UI out in pixels and is not DPI-aware. The SDL window
  is created with `SDL_WINDOW_HIGH_PIXEL_DENSITY`, and the shim used to
  report its size in physical pixels: on a 2x Retina screen the 1024x768
  window became a 2048x1536 back buffer and every menu was drawn at half
  size. Now client coordinates are window points (`ClientScale` in
  `User32.cpp`), as Windows treats a program without a DPI manifest: the
  back buffer is 1024x768 and the present blit scales it to the swapchain,
  nearest at a whole scale (2x stays sharp), linear otherwise.
  `RODECOMP_HIDPI=1` restores physical pixels.
- The system cursor showed on top of the client's own. In windowed mode the
  client hides it from `WM_SETCURSOR` with `SetCursor(nullptr)`
  (`ApplicationWindow.cpp`; the decompiled `IsWindowed()` is true when
  *fullscreen*, so `ShowCursor(FALSE)` in `Launcher.cpp` only runs
  fullscreen). Windows sends `WM_SETCURSOR` before each mouse message; the
  shim did not, and its `SetCursor` changed nothing. It now posts
  `WM_SETCURSOR` (`HTCLIENT`) with each motion, and the system cursor is
  visible only while the `ShowCursor` counter is >= 0 and a cursor is set.
- Double clicks lost their second click: the shim turned every second
  press of a fast pair into `WM_LBUTTONDBLCLK`, but the client's window
  class has no `CS_DBLCLKS` (`InitApp`, `style = 0`) and `CMouse::Message`
  ignores that message, so it saw one press and two releases. Windows sends
  double-click messages only to classes with `CS_DBLCLKS`; the shim now does
  the same, and the client times the two `WM_LBUTTONDOWN` itself.
- Clicks could vanish, most often at character select and with trackpad
  taps: the client drains every queued message, then samples the buttons
  once per frame (`CMouse::Update`), so a press and release that reach the
  queue in the same drain never show as a press, and the second click of a
  double click is lost. The shim pumps SDL on each `PeekMessage`, so a tap
  (a few ms) always landed in one drain. A release now waits until the
  client's drain has found the queue empty once since the press (a frame
  has run); the events after it stay queued in order.

### What runs (2026-12-02)

- `ctest`: 7/7, the GPU test on MoltenVK (not skipped).
- `port_vkclear --validation`: Cocoa window, 120 frames, 0 / 0.
- `caravan` against the repository's rAthena (`scripts/rathena`, Docker via
  OrbStack): SSO login, character select, enter Prontera; the world, RSM
  models, sprites, UI and Korean text render; clean exit (code 0).
- Audio: miniaudio opens Core Audio (the Mac's speakers).
- Not done yet: playing at length (walking, combat, skills), longer TSan
  sessions (only login and entering a map so far), IME composition (SDL text
  editing events, phase 7).

### caravan.app

`cmake --build --preset macos-clang --target caravan_app` runs
`tools/macos/make_app.py`: `caravan` and `libcaravan_launch.dylib` in
`Contents/MacOS`, MoltenVK and the Homebrew libraries (FreeType, fontconfig,
libpng, brotli, libintl) in `Contents/Frameworks` with `@rpath` install names,
`fonts.conf` for the macOS font folders (`GdiText.cpp` sets
`FONTCONFIG_FILE` to it), ad-hoc signature. Without `--data` the app uses the
folder that contains `caravan.app`, like the Windows client sits in its data
folder. MoltenVK is used directly (no loader, so no validation layers from the
bundle). Developer ID signing and notarisation: phase 9.

## Capabilities and the build wizard (2026-12-02)

Requested: build the client with optional behaviour (read clientinfo.xml,
read the data folder first, several GRFs from DATA.INI, English texts,
several instances), taken from the
[rodecomp-plugins](https://github.com/rodecomp/rodecomp-plugins)
(ClientInfo, ReadDataFolderFirst, GrfsEmbedded's DATA.INI source,
TranslateText, AllowMultipleInstances).

- **Why not the plugins themselves.** They are x86 DLLs that hook functions of
  the matching executable at run time (`RoPluginHost.dll`, decorated names,
  `relsig.lock`). Caravan compiles `Source/` itself, for x64 and arm64, so it
  has no such executable to hook. The behaviour is reimplemented in
  `Port/features/`, following each plugin's documented decisions; the code is
  Caravan's own (the plugins repository carries no licence).
- **Hook points.** `Source/` calls `features/CaravanHooks.h` at nineteen places
  in eleven units (plus `luaL_loadfile` in `ThirdParty/lua`, for custom paths), each inside `#if defined(RODECOMP_PORT)` (no comments, no
  new literals): the instance mutex, the `data.grf` load and both sides of
  `InitializeServiceStrings` (`Launcher.cpp`), `PakRegistry::Read`,
  `UIWindow::DrawTextAt` / `DrawRightAlignedText`, `CConnection::Connect`,
  and `CSession::ValidateCharacterName` among others (the list in
  `CaravanHooks.h` is complete).
  AGENTS.md rule 2 names them as the one exception to "Source/ only for
  64-bit and Linux fixes". A capability that is off returns at once; the
  matching build never sees the calls.
- **Build time, not run time.** Each capability is a CMake option
  (`cmake/CaravanFeatures.cmake`) that defines `CARAVAN_*` for the glue unit
  `features/Features.cpp` only, so switching one rebuilds a few files.
  `Port/tools/caravan_wizard.py` asks for them, configures
  `build/port/caravan-<preset>`, builds, runs the tests on request and
  (macOS) packages `caravan.app`.
- **Recommended set.** The wizard's checklist (and `--recommended`) starts
  with every capability ticked except "read data folder first" and
  DATA.INI: those two depend on the RO folder's layout (loose files that may
  be stale, a DATA.INI that may not exist), while the others only fix what
  a private server needs anyway. A plain CMake build and `--yes` without
  capability flags still build none, so scripts keep their meaning.
- **Arrow-key menus.** The checklist, the preset choice and the yes/no
  questions read single keys (`tty.setcbreak` on Unix, which keeps Ctrl+C
  working; `msvcrt.getwch` on Windows) and redraw in place with ANSI cursor
  movement; lines are cut to the terminal width, since a wrapped line would
  break moving back over the menu. File names and the code page stay typed
  answers. Without a terminal on both ends, `TERM=dumb`, or an MSYS / Cygwin
  Python (no msvcrt), the numbered text prompts are used. Checked on macOS
  through a pty: arrows, Space, `r`, Enter, Ctrl+C (exit 130, terminal and
  cursor restored), and the piped fallback. The Windows key path is not yet
  checked on Windows.
- **Saved selections.** `--save FILE` (or the question after the plan)
  writes the capabilities and their settings as JSON (`"format": 1`);
  `--load FILE` starts from one. The preset, build folder and RO folder are
  left out on purpose: they belong to one machine, a selection is meant to
  be shared per server. Built-in files under the JSON's folder are stored
  relative to it and resolved against it on load, so a folder with the JSON
  and its TOMLs moves as one. Flags win over the file; a setting given as a
  flag turns its capability on, a loaded one does not (it may belong to a
  capability the file leaves off). In the wizard, loaded settings are the
  defaults of their questions. Unknown capabilities, missing files and wrong
  types stop with a message naming the file.
- **Graphical wizard (2026-12-09).** `caravan_wizard_gui.py` serves one
  page (`caravan_wizard_gui.html`, no outside resources) from
  `http.server` and reuses the terminal wizard's capability list, `Plan`
  and selection format, so both give the same CMake options and read each
  other's backups. A page rather than Tk: Homebrew's Python 3.15 and
  several Linux distributions ship without `_tkinter`. Because the server
  reads and writes files and runs builds, it binds 127.0.0.1 only, answers
  only `Host: 127.0.0.1:<port>` / `localhost:<port>` (DNS rebinding), and
  every API call needs a random token from the address it printed, sent in
  a header another site cannot set. The file picker lists folders through
  the server, as a browser's own picker gives no path. Stop must end the
  whole build: `cmake --build` alone dies on SIGTERM while its ninja is
  re-parented and keeps compiling, so each command runs in a process group
  of its own (`start_new_session`; Windows: `taskkill /T`). Caravan's
  default TOMLs are not written from the page (they are the repository's
  files, built into everyone's client); an edit is saved as a copy.
  Backups are zips of `selection.json` and `import/`: the selection is
  written from a staged copy of `import/`, so its paths are relative
  (`import/Auras.toml`) and restore maps them to the restoring clone's
  `import/`. A restore reads only `selection.json` and `import/...` members
  (no absolute or `..` paths: a zip is outside data), checks the selection
  before touching `import/`, leaves identical files (and their dates)
  alone, and stops with 409 on a file with other content until the page
  says replace or keep.
- **clientinfo.xml (core).** Read through `CFile` (so the data folder / GRF
  order applies) and the client's `XmlDocument`. Before
  `InitializeServiceStrings`: the `<clientinfo>` tags as the client's own
  `ReadClientInfo` reads them, minus its error boxes for a missing
  `<servicetype>` (a private server's file sets `<langtype>` instead; the
  client never calls `ReadClientInfo`), and `g_serviceType` from connection
  0's `<langtype>`. After it: GM lists (replacing kRO's built-in IDs),
  loading screens, `g_serviceFlag07 = langtype`, and the server:
  `net/ServerRedirect` resolves the official names to `<domain>` or
  `<address>` when `--server` / `RODECOMP_SERVER` is not given, and
  `Connect` replaces the built-in port (6900) with `<port>` for connections
  addressed by host name (login, agency). Character and map servers come
  as IP addresses from the server and are untouched. Not done: the
  plugin's server list window, Cancel button, quit prompt, login version
  flags, SSO and fixed-server options.
- **langtype changes more than the server.** With the KR data and
  `<langtype>12</langtype>` (Brazil), the login works, but the client then
  loads that service's message tables and draws Korean map names with a Latin
  charset (garbled map-name banner). That is the client's behaviour for that
  service type; the plugins have a separate KoreanText plugin for it.
- **English texts.** 16 CP949 patterns (`%d` matches a number), the strings
  the TranslateText plugin covers, each checked to exist in `Source/`; the
  English is Caravan's. The table is UTF-8 and converted to CP949 once with
  `MultiByteToWideChar` / `WideCharToMultiByte` (the port's own on Linux and
  macOS); a self-check logs a warning and translates nothing if that
  conversion is missing. Clang has no CP949 execution charset, hence no
  Korean literals in port code.
- **DATA.INI.** Keys 9 down to 0 of `[Data]` are added in that order (the
  archive added last is searched first, so `0=` wins). `PakRegistry::Add`
  keeps an archive that failed to open and the first lookup through it
  crashes, so missing files are skipped; with no usable entry the client loads
  `data.grf`. Unlike the plugin, Caravan never writes to DATA.INI.
- **Folders with Western spellings of Korean names.** A user's English
  data folder had `data/texture/À¯ÀúÀÎÅÍÆäÀÌ½º/` (929 images): the CP949
  bytes of "유저인터페이스" read as Windows-1252, as a GRF tool on a Western
  Windows (or Wine) writes them, and a Mac copy stores it with decomposed
  accents. A client with that code page finds the folder; the port (code
  page 949) looked for "유저인터페이스" and fell back to the GRF's Korean
  images, so "data folder first" seemed to do nothing for textures.
  `HostPath` now also tries that Western spelling for a component it cannot
  find (all builds, not only with a capability). Checked with a trace of
  every loose read during login and entering a map: no file that exists
  loose is missed any more (9 of 29 interface images were before). Item and
  map names in that folder's `System/*_true.lub` are the official Korean
  ones, so they stay Korean, and with `<langtype>12</langtype>` they are
  drawn in a Latin charset (garbled).
- **Custom paths.** English data sets (ROenglishRE) keep their tables in
  `SystemEN\`, but the client loads hard-coded names (`System\iteminfo_true.lub`,
  `system\mapInfo_true.lub`, ...); on Windows the CustomPaths plugin
  redirects them. `CARAVAN_CUSTOM_PATHS` uses that plugin's own
  CustomPaths.toml format (`[settings.<Name>]` `value`), built into the
  client (see "Plugin settings built in" below). Where the plugin hooks five loaders by the name each gets,
  Caravan redirects at three places every one of them ends in, by suffix of
  the path opened (whole components, case and `/` `\` ignored, the text
  before kept, an extension-less name matching its `.lub` and `.lua`):
  `PakRegistry::Read` / `Exists` (CFile, LoadLuaResource, LuaScript::Load,
  clientinfo.xml), `luaL_loadfile` (`ThirdParty/lua/src/lauxlib.c`; CItemInfoMgr,
  MapInfoMgr, tipbox, CLuaInstance), and the port's `AIL_open_stream` (BGM).
  `Licence` sets `g_licenceFileName` after `InitializeServiceStrings`. Checked:
  with the user's folder, item names ("Knife", "Cotton Shirt") and the map
  banner ("Remote Island") are English; the 40 `GetTable*ValueForC` Lua errors
  of that folder are the same with and without the redirects.
- **Service fixes.** `CSession::LoadExternalSettings` picks
  `Lua Files\service_<country>\ExternalSettings_*` by `g_serviceType`; with
  `<langtype>12</langtype>` that is `service_brazil`, absent from KR data, so
  every `GetTable*ValueForC` call of `CSession` raised a Lua error box (40 per
  login). The ServiceFixes plugin (patches 0001-0003) is followed:
  `CARAVAN_SERVICE_FIXES` takes a built-in ServiceFixes.toml
  (`features/PluginSettings`: `value` over `default`; a setting left out is
  on; see "Plugin settings built in" below) and hooks the switch head of
  `LoadExternalSettings` (Korea), `DecodeMessageRot` (text as is) and
  `SetServiceFlags` (store for every service). Checked with the user's folder
  (only KoreanExternalSettings on): 0 boxes instead of 40, login and map as
  before.
- **clientinfo.xml under another name.** Servers often ship it as
  `sclientinfo.xml` (or similar) so it does not clash with an official
  client's. `CARAVAN_CLIENTINFO_NAME` (wizard: `--clientinfo-name` or the
  question after the checklist) names the file, relative to `data\` as the
  client's resources are, so it is found loose or in a GRF alike. CMake
  turns `/` into `\`, refuses `..`, absolute paths and characters outside
  `A-Z a-z 0-9 _ . - ( )` and space, and writes it into
  `caravan-generated/CaravanClientInfoName.h` (a backslash survives that
  better than a `-D` on every compiler's command line). The log lines name
  the file read. A CustomPaths.toml `ClientInfo` setting still redirects only
  a path ending in `clientinfo.xml`, so with a custom name it no longer
  applies; the two are alternatives. Checked on macOS: configure with
  `System/my info(2).xml` writes `"System\\my info(2).xml"` and the
  features unit compiles; `../x.xml` stops the configure; with the
  capability off the default is untouched.
- **clientinfo.xml owns the server.** With `CARAVAN_CLIENTINFO`, `main()`
  ignores `--server` and `RODECOMP_SERVER` (a warning each) and `--help`
  leaves `--server` out: the server is clientinfo.xml's, or 127.0.0.1 when it
  names none (`CaravanServerFromClientInfo()`).
- **DATA.INI built in.** `CARAVAN_DATA_INI_FILE=<file>` (wizard:
  `--data-ini-file` or its question) makes CMake write the file's bytes as
  `\xNN` escapes into `<build>/caravan-generated/CaravanDataIni.h` (CP949
  names survive every execution charset; pieces of 32 bytes for MSVC); the
  client then parses that text and never reads a DATA.INI of its folder. Only
  the file's name goes into the binary. Editing the file reconfigures
  (`CMAKE_CONFIGURE_DEPENDS`); the wizard always passes the option, so an
  earlier file does not stay in the cache. Checked: no DATA.INI in the
  folder, built-in `0=extra.grf, 1=data.grf` (with a CP949 comment line)
  loads both and logs in.
- **Plugin settings built in, not read at run time.** CustomPaths and
  ServiceFixes first read `plugins/<Name>.toml` from the RO folder, like the
  Windows plugins, so one folder served both clients. That failed quietly:
  a folder whose `plugins/` was removed (the Windows DLLs are no use on a
  Mac) loaded the Korean `System/iteminfo_true.lub` again, drawn garbled in
  langtype 12's Latin charset, with only a log warning to show for it. Both
  TOMLs are now built in like DATA.INI (`caravan_embed_file` in
  `cmake/CaravanFeatures.cmake`): `CARAVAN_CUSTOM_PATHS_FILE` /
  `CARAVAN_SERVICE_FIXES_FILE` (wizard: `--custom-paths-file`,
  `--service-fixes-file` or its question, which offers the `--data` folder's
  file), and when empty the defaults in `features/defaults/` (every table
  from `SystemEN`; Korean ExternalSettings only, as the user's set had it).
  The RO folder's `plugins/` is never read. A plugin's own TOML works as is
  (same parser). Checked on macOS: a copy of the RO folder without `plugins/`
  logs the `SystemEN` redirects and the service fixes from the built-in
  files; a plain build (both off) still builds; 8/8 tests.
- **Skip EULA.** WinMain sets `g_loginStartMode` to `LOGIN_STATE_LICENSE`
  (Taiwan, Malaysia, Singapore, Indonesia primary, Brazil), the account step,
  or `LOGIN_STATE_WARNING` (Korea and the rest); `CLoginMode::Initialize`
  starts there. `CARAVAN_SKIP_EULA` hooks right after that choice and turns
  the licence or warning into `LOGIN_STATE_SELECT_ACCOUNT`, the step both lead
  to (the LoginFlow plugin's StartScreen = Skip, WARP's HideLicense).
- **Logging in from the login window.** Korea, Brazil and France send the
  SSO packet (0x825) with the launcher's token (`-t:`), never the typed
  password, so rAthena answers "Invalid password". `CARAVAN_SKIP_SSO` makes
  `CLoginMode::OnChangeState(LOGIN_STATE_CONNECT_ACCOUNT_SERVER)` take the plain
  login branch (0x64, `m_accountId` / `m_password`, client type from the real
  service type), the ClientInfo plugin's AlwaysSendLogin. The login window's
  OK first goes to Korea's agency step (`LOGIN_STATE_CONNECT_AGENCY`,
  kro-agency:6951-6953, a CT_AUTH packet); with a server from clientinfo.xml,
  `CARAVAN_CLIENTINFO` sends it straight to the account login instead, as the
  plugin does (before, the agency packet reached rAthena's login port and the
  first attempt failed). Checked: typing the password in the login window, one
  Enter logs in ("Authentication accepted", no SSO) and enters the map.
- **Multiple instances.** The Linux / macOS shims keep named kernel objects
  per process, so `MutexInit` never collides there; the option matters on
  Windows.
- **Checked (macOS, all five on):** the capabilities log line; DATA.INI with
  `0=extra.grf, 1=missing.grf, 2=data.grf` adds 2, skips 1, adds 0; the KR
  `data.grf` has its own `data\clientinfo.xml` (no `<clientinfo>` element),
  so with "data folder first" off the client reads that one and ignores it,
  and with it on it reads the loose private-server file (langtype 12,
  `127.0.0.1:6900`); a `<port>6901</port>` sends the login packet to 6901 (a
  listener got it); login to rAthena and entering the map with langtype 12;
  the CP949 self-check passes. The English texts were not seen on screen (the
  windows that show them need clicks); the unit test covers the matching.
- **Graphical wizard starts from the last build (2026-12-09).** Found
  while checking "flag emotes does not work": the client in use had been
  built without it. The page always started from the recommended set, so
  restarting the wizard (to pick up new capabilities) and building again
  turned off every non-recommended capability ticked before (flag emotes,
  SlashCommands, ...), with nothing on the page to say so. Now
  `caravan_wizard_gui.py` without `--load` reads the default build folder's
  `CMakeCache.txt` (`caravan_wizard.selection_from_cache`): the capability
  options, the built-in files that still exist, the code page and the
  clientinfo.xml name. An option missing from the cache (a capability newer
  than that configure) takes its `recommended` default, the same choice a
  fresh start would make. The page shows "From the last build". Only the
  default preset's folder is read, since that is where the page builds
  unless told otherwise. The terminal wizard keeps starting from the
  recommended set, which its documentation and `--yes` scripts rely on.
- **No console window on Windows (2026-12-09).** Requested: a capability
  so the Windows client opens no terminal window, in the wizard's
  recommended set. `CARAVAN_NO_CONSOLE` links `caravan` with
  `/SUBSYSTEM:WINDOWS /ENTRY:mainCRTStartup` (MSVC and clang-cl; `-mwindows`
  otherwise), so `main()` stays the entry point and nothing in the client
  changes. A GUI-subsystem process gets no console, so the log on stderr
  would be lost when it is started from a terminal: `main()` first calls
  `AttachParentConsole` (app/ClientMain.cpp), which attaches to the parent's
  console and reopens only the streams without a handle on `CONOUT$`. Handles
  a parent passed (ctest's pipes, `caravan > log.txt`) are kept, so tests and
  redirected logs behave as before. The terminal does not wait for a GUI
  program, so its prompt returns at once and the log follows it. Only the
  `caravan` target changes; `port_grf_probe` and the other tools keep their
  console. Lines logged before `main()` (DataFolder.cpp's static
  initializers) still go to `OutputDebugString` only. The option is defined
  in `cmake/CaravanFeatures.cmake` like the others (and listed in the
  capabilities log line), but applied in `client/CMakeLists.txt`, since it is
  a link setting rather than behaviour in `features/Features.cpp`. Not yet
  checked on Windows.

- **FPS counter (2026-12-09).** Requested: a `/fps` command that toggles a
  frame rate counter in the top-right corner. `CARAVAN_FPS_COUNTER`
  (features/FpsCounter.cpp) parses `/fps`, `/fps on`, `/fps off` like
  `/vsync` (shared parser, features/ChatCommands.h; the same SlashCommands
  hook points and private talk types, see "Plugin capabilities", VSync).
  Drawing it through the client was ruled out: its own counter
  (`CRenderer::DrawBackBufferText`, "%.01f fps") exists only for the DX7
  renderer and writes into the back buffer through GDI, and a call after
  `DrawWindows` would be a new `Source/` hook point. The port's renderer
  draws it instead (render/vulkan/FpsOverlay.h): `VkBackend::Present` counts
  presents (`FpsCounter`, rounded presents per second over at least 500 ms)
  and, while it is shown, copies a CPU-drawn image (built-in 5x7 font, light
  text on an opaque dark box, redrawn only when the value changes) into the
  swapchain image with `vkCmdCopyBufferToImage`, after the back buffer
  blit and a transfer-write barrier. No pipeline, shader or font file;
  it shows on every screen. Font pixels are 2 screen pixels per back buffer
  pixel, so it keeps its size against the UI on HiDPI windows. It is drawn
  only for 8-bit BGRA / RGBA swapchains (what `ChooseSurfaceFormat` picks),
  since the copy writes raw bytes. Screenshots (the client's and
  `RODECOMP_SCREENSHOT`) read the back buffer, so they never include it;
  `port_fps_overlay_test` covers the counter, the image and the parser.
  It sits over the corner of the minimap, which the game also places
  top-right.

- **PNG screenshots (2026-12-11).** Requested: screenshots saved as PNG.
  `CMode::TakeScreenshot` (Client/Mode/ModeScreenshot.cpp) names the file
  `ScreenShot\<name>screen<server>NNN.jpg`, skips names already taken, saves
  it through `CRendererDX9::SaveLogo` with `D3DXIFF_JPG` (1) after drawing
  `scr_logo.bmp` over the corner, and prints "<path> is Saved." in the chat.
  `CARAVAN_PNG_SCREENSHOTS` changes only the extension, at one hook point
  after `std::string extension(".jpg")` (`CaravanScreenshotExtension`), so
  the free-name loop and the chat line use `.png` too. The format the client
  passes stays JPG; instead the port's `D3DXSaveSurfaceToFileA`
  (render/d3d9/D3DX.cpp) writes any name ending in `.png` (any case) as PNG.
  Real D3DX would write JPEG bytes into such a file, but no client code
  saves a `.png` name otherwise, and a second hook point in `SaveLogo`
  (Render/DX9) would add a link from the renderer to the capabilities for
  nothing. The PNG is 24-bit RGB without alpha, like the JPEG (the back
  buffer is opaque); stb_image_write's PNG is lossless but not the
  smallest (roughly 2-4x a 90-quality JPEG at 1080p). Trade screenshots
  (`MM_SCREENSHOT` from the exchange windows) go through the same function.
## CI: clang jobs, macOS runner, artifacts (2026-12-03)

- **linux-clang: sized `operator delete`.** The merge of rodecomp/main
  (#13) brought `PakFileDeleter::Destroy` (Source/Archive/PakFile.cpp),
  which calls `operator delete(self, sizeof(CPakFile))` like MSVC's scalar
  deleting destructor. MSVC and GCC declare the sized form by default; Clang
  only from 19, and Ubuntu 24.04's is 18.1.3 ("no matching function for call
  to 'operator delete'"). The client units now get `-fsized-deallocation`
  with Clang / AppleClang (Port/client/CMakeLists.txt), not a `Source/`
  edit. Checked in an ubuntu:24.04 container with its clang 18.1.3: the call
  fails without the flag and compiles with it.
- **windows-clang-cl: STL1000.** The runner's LLVM (`C:\Program Files\LLVM`,
  20.1.8, first on PATH) is older than the STL of its Visual Studio 18
  accepts ("Unexpected compiler version, expected Clang 22 or newer"). The
  job now puts Visual Studio's own clang-cl first (`%VCINSTALLDIR%Tools\Llvm`),
  which matches its STL, and only without that component builds with the
  runner's LLVM and `_ALLOW_COMPILER_AND_STL_VERSION_MISMATCH` (a warning in
  the log). Locally, a clang-cl older than the STL fails the same way; use
  Visual Studio's or a newer LLVM. (The job, and that step, were then
  dropped: see "One job per platform" below.)
- **windows-clang-cl, after the job was dropped.** Without CI the preset
  broke four ways; fixed in Port/ (checked locally with Visual Studio 18's
  clang-cl 22.1.3, the wizard's recommended set, 9/9 tests):
  - `__report_rangecheckfailure` (Client/Mode/GameMode.cpp, rodecomp sync
    #25): cl knows the /GS handler without a declaration, clang-cl does not.
    PortPrelude.h declares the vcruntime export for clang-cl.
  - Functions defined `__forceinline` in one .cpp and called from others
    (Replay::Record, CWorld::AddPcPosUnindexed, ...): cl emits an
    out-of-line copy, clang-cl does not ("undefined symbol" at link).
    PortPrelude.h maps `__forceinline` to `inline __attribute__((used))` as
    MsvcExtensions.h does for GCC / Clang. On COFF `used` becomes a
    `/INCLUDE:` directive, so it must not reach the SDK's inline functions
    (MapViewOfFile2 pulled in MapViewOfFileNuma2, RtlSetVolatileMemory):
    the SDK defines `FORCEINLINE` only `#ifndef FORCEINLINE`, so the prelude
    defines it first as `inline __attribute__((always_inline))`, what
    clang-cl's keyword means.
  - client/linkage/MiniPartyPlacement.cpp's C1 -> C2 alias is Itanium-only
    and now skips `_MSC_VER` (the MSVC ABI has one constructor symbol).
  - It then built but crashed at start-up in CMapPropertyMgr::Clear (called
    from CSession::Init on a null manager): clang-cl got none of the
    optimiser flags the GCC / Clang branch has, so it dropped the
    `this != nullptr` guard. Port/client/CMakeLists.txt now passes
    `/clang:-fno-delete-null-pointer-checks /clang:-fno-strict-aliasing
    /clang:-fwrapv` to clang-cl. Checked: 300 frames to the login screen on
    a KR data folder, as the MSVC build does.
- **macOS job cancelled.** `macos-14` was retired; the job was cancelled
  within a second with "The configuration 'macos-14-arm64-us-default' is not
  supported" and no runner. It moved to `macos-15`, and on 2026-12-05 to
  `macos-26` (arm64) and `macos-26-intel` (x86_64), the current images
  (`macos-latest` points to macOS 26 since June 2026).
- **Artifacts.** The workflow uploaded none. It now uploads
  `caravan-windows-x64` (windows-msvc `caravan.exe` and `bin/*.dll`),
  `caravan-linux-x86_64` (`caravan` in a tarball, which keeps the
  executable bit a zip drops) and `caravan-macos-arm64` (`caravan.app` zipped
  with `ditto`, which keeps its symlinks and ad hoc signature). Only the
  client is uploaded: the tools (`port_grf_probe`, `port_gr2_probe`,
  `port_vkclear`) are for development and stay out.
- **Artifacts carry the capabilities.** Every job
  configures with `CARAVAN_CAPABILITIES`: the repository's Actions variable of
  that name, so the set changes without a commit, else `--recommended
  --enable data-folder-first,data-ini` (every capability today but named, so
  a capability added later is not shipped without a decision). The value
  reaches the steps through the environment only, never pasted into script
  text. Taking the wizard's output inside `eval "args=($(...))"` let a bad
  value build without capabilities (the substitution's failure does not stop
  `bash -e` there); a plain assignment first does, and PowerShell checks
  `$LASTEXITCODE`. The options
  come from `caravan_wizard.py --cmake-args`, which prints the `-D` options
  of a selection and exits, so the list is not repeated in YAML and the build
  stays in the preset's folder (the test and artifact paths do not change).
  (The clang jobs first built the plain client; since the rename below every
  job builds the capabilities.) Windows
  configures from PowerShell: Git Bash's `/usr/bin/link` would shadow
  MSVC's `link.exe`. Checked locally: the bash configure of the workflow
  turns on the ten capabilities, the macOS build passes, ctest 8/8. The
  PowerShell step is not run outside CI.

## The executable is `caravan`; AppImage (2026-12-03)

- **Rename.** The client executable, its CMake targets and the macOS
  bundle were `ragexe`, the name of the original `Ragexe.exe`; they are now
  `caravan` (`caravan.exe`), targets `caravan` / `caravan_app`,
  `caravan.app` (bundle identifier `org.rodecomp.caravan`) and
  `libcaravan_launch.dylib`, and the CI artifacts `caravan-*`. The client
  does not depend on its own file name: the one check that does, the
  launcher's search for a running `Ragexe.exe` / `Sakexe.exe`
  (`CheckClientProcessNT`, Source/Client/Application/Launcher.cpp), is
  compiled out with `RODECOMP_PORT`. `Source/`, the matching build and the
  `RODECOMP_*` names are unchanged. A folder that has an older `ragexe.app`
  keeps it; the wizard's `--data` copies `caravan.app` next to it.
- **Every CI job builds the capabilities.** The clang jobs no longer build
  the plain client: all five configure with `CARAVAN_CAPABILITIES`. The
  plain configuration is the capabilities' "off" branch (each hook returns
  at once) and builds locally with the preset alone.
- **AppImage.** `Port/tools/linux/make_appimage.sh <bin> [out]` packs
  `caravan` with linuxdeploy (MIT), pinned to release 1-alpha-20251107-1 and
  checked by the SHA-256 GitHub lists for the release asset, x86_64 and
  aarch64. linuxdeploy bundles the libraries caravan links except its
  exclude list (glibc, libvulkan, fontconfig, freetype, X11 / Wayland), so the
  host's Vulkan driver and fonts are used; the AppImage needs the glibc of
  the system it was built on (2.39 on the CI's Ubuntu 24.04).
  `APPIMAGE_EXTRACT_AND_RUN=1` because runners and containers have no FUSE.
  The icon (`Port/tools/linux/caravan.svg`, a covered wagon) is drawn for
  Caravan, not taken from the game. Started from an AppImage, the executable
  sits in a temporary mount and the working directory is the caller's, so
  `DataFolder.cpp` takes the folder of `$APPIMAGE` (set by the AppImage
  runtime) when neither `--data` nor `RODECOMP_DATA_DIR` is given, like
  `caravan.app`. Not yet run outside CI: the linux-clang job is the first
  run of the script and of the AppImage.
- **One job per platform.** CI builds windows-msvc, linux-clang and
  macos-clang only, each uploading its artifacts (Linux: the tarball and
  the AppImage, built with Clang). linux-gcc and windows-clang-cl were
  dropped from CI to halve its time; both presets stay in
  CMakePresets.json and build locally, and the compiler-specific notes
  (GCC flags, the clang-cl STL1000 above) still apply there.
  windows-clang-cl came back (2026-12-05) after it broke four ways unseen
  ("windows-clang-cl, after the job was dropped" above): a second entry of
  the Windows matrix that builds and runs the tests with Visual Studio's
  clang-cl (put first on PATH, the step fails if the image lacks it) and
  uploads nothing, so the release keeps one Windows file, the MSVC build.

## Linux arm64 and macOS x86_64 (2026-12-03)

- **`char` is signed everywhere.** MSVC (and so the decompiled code) treats
  `char` as signed: CP949 lead bytes are tested with `c < 0`, and chars are
  widened expecting sign extension. x86 and Apple arm64 agree; Linux on
  arm64 (AAPCS64) makes `char` unsigned. The client units and port code now
  build with `-fsigned-char` on GCC / Clang (Port/client/CMakeLists.txt,
  PortCompilerOptions.cmake), a no-op where it was already signed. aarch64
  builds made before this flag may have misread text or packets.
- **Target architecture, not host.** `RODECOMP_PORT_ARM64` (the NEON
  stand-ins for SSE, libpng without NEON) followed `CMAKE_SYSTEM_PROCESSOR`,
  which is the build machine's when not cross-compiling: an x86_64 macOS
  build on Apple Silicon took the arm64 path, and `compat/arm64` stops such a
  build. It now follows `CMAKE_OSX_ARCHITECTURES` on Apple (one architecture;
  two stop the configure), the compiler's target on MSVC
  (`CMAKE_CXX_COMPILER_ARCHITECTURE_ID`, for a later Windows ARM64), else the
  processor; the configure logs "Port: target architecture ...".
- **macOS x86_64.** Preset `macos-clang-x64` (inherits `macos-clang`,
  `CMAKE_OSX_ARCHITECTURES=x86_64`). Nothing else in the code is
  arm64-specific: the UIStaticItem key-function replacement is valid under
  both Apple ABIs, and the x86_64 build uses the compiler's real SSE
  headers. Homebrew's libraries are single-architecture, so there is no
  universal build: one tree per architecture, an Intel Homebrew
  (`/usr/local`) for x86_64. `make_app.py` picks a MoltenVK holding the
  executable's architecture (a Mac may have both Homebrews) and stops if any
  bundled library lacks it; `VulkanLibrary.cpp` also tries
  `/usr/local/opt/{vulkan-loader,molten-vk}`. The wizard and the Makefile
  default to the preset of the Mac's architecture. Checked on Apple Silicon:
  `macos-clang-x64` configures with "target architecture x86_64 (NEON
  stand-ins for SSE: OFF)", every client unit compiles for x86_64, and the
  link fails only on Homebrew's arm64-only FreeType and fontconfig (every
  missing symbol is `FT_*` or `Fc*`); the arm64 build, app and ctest are
  unchanged. CI built it on `macos-26-intel` (now on `macos-26`, see "macOS
  without Homebrew" below). That runner is a VM without
  a Metal device: `port_vulkan_headless_clear_test` aborted inside the
  driver before logging any GPU (SIGABRT, no exception to turn into
  "skipped"), so the job runs ctest with `--label-exclude gpu` and logs
  `system_profiler SPDisplaysDataType`. The GPU test still runs on the
  arm64 runner, which exposes a paravirtual Metal device.
- **Linux arm64.** The same presets, built natively; CI builds linux-clang
  on `ubuntu-24.04-arm` (lavapipe and the validation layers exist for
  arm64), with its tarball and AppImage (`make_appimage.sh` already took
  aarch64). Artifacts are named by architecture: `caravan-linux-<arch>`,
  `caravan-linux-<arch>-appimage`, `caravan-macos-<arch>`.
- **Not done.** Neither has been played: the Linux arm64 and macOS x86_64
  builds are checked by CI's build and tests only. Windows ARM64: the
  detection above is ready; a `windows-11-arm` job and sse2neon under MSVC
  are the next steps.

## macOS without Homebrew (2026-12-15)

- **Why.** The `macos-clang-x64` job on `macos-26-intel` failed in
  "Install build dependencies" (run 49294985147, PR #37), before any code
  was built. Homebrew no longer builds Intel bottles ("Tier 3"), so
  `brew install fontconfig` built its dependencies from source, Python
  3.15 included (57 minutes); the image's python.org Python 3.15 already
  owned `/usr/local/bin/idle3.15`, `pip3.15`, `python3.15`, so linking
  `python@3.15` failed and `brew` exited 1. GitHub also removes its Intel
  macOS runners in 2027. The same run's arm64 job was never picked up by a
  runner ("not acquired ... after multiple attempts"): GitHub capacity, not
  the code; such a job only needs a re-run.
- **Tried first: an Intel Homebrew on an arm runner** (PR #38, first two
  commits). Homebrew's `install.sh` aborts on any Mac whose `uname -m` is
  not arm64 ("Homebrew on macOS is only supported on Apple Silicon
  processors!"), Rosetta included. `brew` itself still runs in `/usr/local`
  under Rosetta (a clone of Homebrew/brew there works), but every Intel
  keg is built from source under Rosetta, slowly, by a configuration
  Homebrew no longer supports. Dropped for the next point.
- **`Port/tools/macos/build_deps.py`.** Builds, for one `--arch`, into a
  prefix: expat and FreeType (CMake), fontconfig (meson), all shared with
  `CMAKE_OSX_DEPLOYMENT_TARGET` / `-mmacosx-version-min` 13.3 (the preset's;
  Homebrew's libraries carry the build machine's macOS instead), and takes
  `libMoltenVK.dylib` from Khronos' release (universal, minimum macOS 12),
  thinned to the target with `lipo`. Sources are pinned by URL and SHA-256.
  meson, ninja and pkgconf come from PyPI into a venv; gperf is Xcode's.
  Cross-compiling with `-arch` needs no Rosetta, so an Apple Silicon Mac
  builds either architecture. Points that cost a try each:
  - FreeType without zlib (and bzip2, PNG, HarfBuzz, Brotli: GdiText opens
    plain TrueType / OpenType files). With zlib, `freetype2.pc` requires a
    `zlib.pc` the SDK lacks, pkg-config fails and meson falls back to
    other lookups.
  - FreeType without HVF (`FT_DISABLE_HVF`): FreeType 2.15 links
    `/usr/lib/libhvf.dylib` when the SDK has it, which is new in macOS 27;
    that FreeType would not load on macOS 26 or older.
  - meson gets a native file with `cmake = 'false'`: its CMake dependency
    method searched Homebrew and found an arm64 FreeType and `json-c`
    (fontconfig's optional dependency) for an x86_64 build. With it off,
    only pkgconf answers, and `PKG_CONFIG_LIBDIR` limits it to the prefix.
  - Absolute install names (`CMAKE_MACOSX_RPATH=OFF`,
    `CMAKE_INSTALL_NAME_DIR`), as Homebrew's: the build tree finds the
    libraries without an rpath, and `make_app.py` follows them (it resolves
    `@rpath` next to the binary only).
  - A final check: every library is the target's architecture only and
    links only the prefix, system frameworks and `libSystem` / `libc++` /
    `libobjc` (no newer system library sneaks in, as libhvf did).
- **Using it.** Configure with `CMAKE_PREFIX_PATH=<prefix>`,
  `CMAKE_IGNORE_PREFIX_PATH=/opt/homebrew;/usr/local` (the runner image has
  a Homebrew on PATH, hence a CMake search prefix; an arm64 FreeType from it
  fails an x86_64 link, as in the first local test of `macos-clang-x64`
  above) and `PKG_CONFIG` / `PKG_CONFIG_LIBDIR` on the venv's pkgconf and
  the prefix. MoltenVK: `RODECOMP_PORT_MOLTENVK` (new CMake cache entry,
  passed to `make_app.py --moltenvk`, which now also checks its
  architecture) for `caravan.app`, and `SDL_VULKAN_LIBRARY` for ctest and
  runs from the build tree (`VulkanLibrary.cpp` takes SDL's hint first).
  No Khronos loader: the app already loads MoltenVK directly; validation
  layers stay a Homebrew / Vulkan SDK matter on a developer's Mac.
- **CI.** Both macOS jobs run on `macos-26` (Apple Silicon) and call
  `build_deps.py` for their architecture, a few minutes, no cache; no
  `brew` anywhere. x86_64 installs Rosetta for its tests; its GPU-labelled
  tests stay excluded (aborted on the Intel VM; untried under Rosetta).
- **Checked locally** (Apple Silicon, macOS 27): `build_deps.py` for
  x86_64 and arm64 with the Command Line Tools' Python 3.9; libraries of the
  target only, minimum macOS 13.3 (MoltenVK 12.0), linking only the prefix
  and the system. Caravan `macos-clang-x64` configured with Homebrew
  ignored (CMake: "Found Freetype ... 2.15.0", "Found Fontconfig ...
  2.18.4" from the prefix), built, the 9 non-GPU tests pass under Rosetta,
  and so does `port_vulkan_headless_clear_test` on this Mac's GPU;
  `caravan_app` bundles libexpat, libfontconfig, libfreetype and
  libMoltenVK only. The GPU test stays excluded in the x86_64 CI job until
  it has run on a runner's paravirtual Metal device.
- **Not done.** The app is still unplayed on an Intel Mac. Local developers
  on Apple Silicon can keep Homebrew for arm64 (README.md).

## Release workflow (2026-12-03)

- `release.yml` calls `port.yml` (`workflow_call`) instead of copying its
  jobs, so a release is built and tested exactly like CI; it then downloads
  every `caravan-*` artifact, so a platform added to `port.yml` is released
  without editing `release.yml` (the notes table has a generic row for an
  unknown file).
- `port.yml` now runs on branch pushes only (`branches: ["**"]`): path
  filters do not apply to tag pushes, so a release tag would otherwise
  build twice.
- The upload-artifact zips are unpacked by download-artifact; the Windows
  folder (exe and DLLs) is zipped again, the AppImages are renamed
  `caravan-linux-<arch>.AppImage` next to their tarballs.
- The workflow creates the tag (manual runs only, `workflow_dispatch` with
  the version): a `check` job refuses a malformed version or an existing tag
  or release before the build, and the tag is pushed only after every
  platform passed, so a failed release leaves nothing to clean up. It is
  annotated (github-actions as tagger, the entered notes as message) and
  points at `github.sha`, the commit the build jobs built. A tag pushed with
  `GITHUB_TOKEN` starts no other workflow.
- `gh release create --verify-tag --notes-file ... --generate-notes` puts
  the written notes first and GitHub's merged pull requests after them.
  Inputs reach the scripts through `env`, never pasted into them.
- Checked locally: actionlint, and the collect / notes steps run on fake
  artifacts shaped like the real ones. The workflow itself first runs with
  the first release.


## rodecomp sync up to c19c57a34 (2026-12-04)

- Upstream moved its linkage-only explicit instantiations (`template
  __declspec(noinline) ...`, GPak's cipher class / function templates) out
  of the game units into `Source/Linkage/<unit>.h` preludes. The port does
  not force-include those (they name MSVC 14.29 STL internals), so the
  `#if !defined(RODECOMP_PORT)` blocks around the old instantiations simply
  go away with upstream's side of each conflict. GCC links without the GPak
  instantiations: every use sees the template definitions.
- `Contents/Messenger/WhisperBlockMgrTreeTypes.h` (new) names
  `std::_Tree_node`; its include in `WhisperBlockMgr.cpp` is now inside
  `#if !defined(RODECOMP_PORT)`, like the code that uses it.
- `CSession::GetTraitStat` became `inline` in `UIChooseSellBuyWnd.cpp` while
  `GameMode.cpp` and `UIBasicInfoWnd.cpp` still call it through the plain
  declaration. MSVC keeps an out-of-line copy; GCC and Clang do not.
  `client/linkage/UIChooseSellBuyWnd.cpp` replaces the unit and takes the
  function's address so a copy is emitted (as `PortLinkage.cpp` does for
  `CTokenizer::operator[]`).
- **Replacement units and CP949 literals (Clang).** That replacement broke
  every Clang build (macOS, clang-cl, linux-clang) at runtime: the
  replacement `#include`s the original, and the CP949-literal copies
  (`sources.cmake`) were only made for unit paths under `Source/`, so the
  original's Korean literals stayed UTF-8. Entering a map crashed in
  `UICheckBox::SetImages` (`UITipboxWnd::OnCreate`): `"유저인터페이스\\tipbox\\
  checkBox.bmp"` missed in the GRF, `ResourceMgr::Load` returned null and
  `bitmap->image.width` read address 0x11c. GCC and MSVC were fine (their
  execution charset applies to included files too). Now, when a replaced
  unit's original needs a copy, `sources.cmake` converts it to
  `<build>/Port/client/cp949-replaced/<unit>` and puts that tree's top
  folder ahead of the shape's `-I`, so the replacement's unchanged
  `#include` line finds the copy. Check: the object holds the CP949 bytes of
  the literal and no UTF-8 `유저인터페이스`.

## rodecomp sync up to 27030b56b (2026-12-08)

664 upstream commits (c19c57a34..27030b56b).

- **Conflicts.** Upstream renamed `CRenderObject::render.position` to
  `placement.position` across the skill / effect code, so nearly every
  conflict was a `SendMsg(..., reinterpret_cast<std::intptr_t>(&...render.position))`
  line: upstream's line with the `intptr_t` cast applied again. Upstream also
  moved whole functions to new units (`CGameMode::HandleActorPick` to
  `GameModeActorPick.cpp`, packet handlers inside `GameModePackets.cpp` /
  `LoginMode.cpp`), so the port's edits came back without a conflict. After
  the merge every `reinterpret_cast<int>(` in `Source/` was rewritten, and
  three locals that hold the result became `std::intptr_t`. A script checked
  that every line the port had added since c19c57a34 still exists in the
  merged tree. Other port edits applied again: `CEZ2STRScreenEffect` became
  `CEZ2STREffect` (`SetResource(std::intptr_t)`), the `static_cast<int>`
  narrowing of minimap quest-mark arguments (`UIEditctrlWnd.cpp`), and the
  `RODECOMP_PORT` guard around `vector3d::operator=` (upstream added
  `// INLINED`).
- **MSVC STL internals written directly in game units.** Upstream now
  decompiles some STL instantiations as explicit specializations inside
  the units, not in `Source/Linkage` preludes: `std::_Sort_unchecked`
  (`Session.cpp`, `SessionAchievements.cpp`), `std::lower_bound` written with
  `_Adl_verify_range` (`Session.cpp`), `vector::_Emplace_reallocate`
  (`ColoredText.cpp`, `EffectMemoryMgr.cpp`), `vector::_Resize_reallocate` /
  `~vector` (`MessengerMember.cpp`), `vector::operator=` /
  `_Clear_and_reserve_geometric` (`ModelKeyframes.cpp`),
  `_Tree_head_scoped_ptr` / `_Tree_temp_node` (`ClientMessenger.cpp`,
  `WhisperBlockMgr.cpp`), and explicit instantiations of `std::_...`
  helpers. These are now inside `#if !defined(RODECOMP_PORT)`. The same
  goes for two linkage-only instantiations that libc++ accepts but
  libstdc++ rejects (linux-clang CI): `vector<unsigned char>::assign<const
  unsigned char*, 0>` (`Replay.cpp`; the `0` is MSVC's `enable_if`
  parameter) and `allocator<ModelQuaternionKey>::allocate`
  (`ModelKeyframes.cpp`). The port's
  STL has its own equivalents, and the callers (`std::sort`,
  `push_back`, ...) are unchanged.
- **Functions moved out of excluded DX7 units.** `ClientSin`, `ClientCos`
  and `SquareRoot` moved from `Render/DX7/RendererFogDX7.cpp` to
  `Utility/Math/ClientAngles.cpp` as x87 `__asm` (fsin / fcos / fsqrt).
  They are now guarded there, and `render/RenderSupport.cpp` keeps the port's
  `std::sin` / `std::cos` / `std::sqrt` copies. `DecodeSprite` moved from
  `Render/DX7/TextureDX7.cpp` to `Render/Textures/SpriteAtlas.cpp`
  as portable C++. The port's copy in `RenderSupport.cpp` was a duplicate
  symbol and has been removed.
- `AES.h` gained `CAES::DecryptECB`, which throws `std::exception(const char*)`
  (MSVC only). It now throws `CipherException`, like `Encrypt` (see
  `Utility/Cipher/CipherException.h`).
- `ConcurrencyResourceManager.h` uses `__declspec(nothrow)`.
  `compat/msvc/MsvcExtensions.h` maps it to `__attribute__((nothrow))`.
- `Connection.cpp` lost its `#include "Network/Packets/PacketLengths.h"`
  (upstream's prelude provides it). The port prelude
  `client/linkage/Source/Network/Connection/Connection.cpp.h` adds the
  include again. New preludes are picked up at configure time, so re-run
  `cmake --preset ...`.

## rodecomp sync up to 7613943ea (2026-12-09)

15 upstream commits (27030b56b..7613943ea). The merge had no conflicts.

- **New pointer-in-`int` message arguments.** Upstream decompiled
  `CGameMode::ReceiveShowImage` and `ReceiveShowImage2` (fn_48651,
  fn_48647) into `GameModePackets.cpp`; both pass the image name to
  `SendMsg(MM_SHOW_IMAGE, ...)` with `reinterpret_cast<int>(name)`, which
  truncates the stack pointer on 64-bit. Both now use
  `reinterpret_cast<std::intptr_t>`, like the other `MM_SHOW_IMAGE` callers.
- The new `__forceinline` emitter helpers in `MonsterSkillEffects.cpp`
  (`CWarningPlaneEffect::ProcessEmitter`, `CFromTheAbyssEffect::CreateBall`
  / `KillBall`, `CJupitelThunderHit::ProcessEmitter` /
  `ProcessHitEmitter`) are only called from that unit, so GCC / Clang need no
  out-of-line copy (compare "Typical link failure" in the sync skill).

## rodecomp sync up to 588ab0304 (2026-12-29)

4566 upstream commits (5d980b877..588ab0304), the largest sync so far: 106
conflicted files. Upstream split and moved whole units (`GameObject.cpp`,
`RenderObject.cpp` and `ColoredText.cpp` are gone), renamed many members and
now writes MSVC STL specialisations straight into game units. Every conflict
took upstream's side, then the port edits (`git diff 5d980b877 main -- Source
ThirdParty`) were applied again one by one, following code that moved.
`Source/Linkage` is upstream's, unchanged. Built and tested on macOS only;
see the pull request for what ran where.

- **Includes that only the linkage preludes have.** Upstream drops an
  `#include` from a unit when its `Source/Linkage/<unit>.h` prelude already
  has it. The port does not compile the preludes (they are full of MSVC
  instantiations), so hundreds of units lost declarations. `sources.cmake`
  (`rodecomp_prelude_includes`) now writes `prelude_includes/<unit>.h` in the
  build tree with only the prelude's `#include` lines and force-includes it.
  It skips other `Linkage/` files, MSVC-internal headers (`<xmemory>`, ...)
  and the DirectDraw surface header.
- **What the preludes declare besides includes** goes into a hand-written
  port prelude, `Port/client/linkage/Source/<unit>.cpp.h`, one per unit that
  needs it: the navigation frame counters (`ResourceMgr.cpp`), a
  specialisation used before its declaration (`UIProbabilityTable.cpp`), a
  missing `<thread>`, `<mbstring.h>` or `CGameMode.h`, and
  `std::exception(const char*)` (`compat/msvc/MsvcException.h`) for the AES
  and Rijndael units. The one for `Connection.cpp` is no longer needed.
- **A game specialisation declared only in a prelude is a silent bug.**
  `UIQuestDisplay.cpp` uses `CUIListBoxEx<CUIQuestItem, ...>::SelectIndex`,
  which `UIRenewQuestUI.cpp` specialises. Without the declaration the unit
  instantiates the generic function: MSVC fails to link (LNK2005), but GCC and
  Clang link and may call the wrong one. Its port prelude declares it. Check
  `Source/Linkage` for `template <>` declarations of non-`std` classes.
- **MSVC STL specialisations in game units.** 89 definitions of members such
  as `std::_Tree<...>::_Erase_tree` or `std::vector<T>::_Emplace_reallocate`
  are inside `#if !defined(RODECOMP_PORT)`. They only pin MSVC's code
  generation; libc++ and libstdc++ use their own.
- **Pointer-in-`int` arguments.** `reinterpret_cast<int>(ptr)` is
  `std::intptr_t` again everywhere, with the locals that hold the result
  (`const int argument = ...` in the packet handlers), the `Render`
  overrides, `OnGroundSkillEffect`'s last argument and the `mode` of
  `AddItemLinkLine` / `AddNavigationLinkLine`. A `Render(int)` left in one
  class would hide the base's function instead of overriding it: search all
  derived classes when a virtual signature changes.
- **Build with the capabilities on.** The presets leave them off, and then
  the bodies of most plugins are not compiled. `DataTweaks.cpp` still used
  `CGuildMgr::m_timeout` (now `m_maxEmblemSize`) and only the wizard's build
  failed; `ClientFixes.cpp` had the same kind of rename. After a sync, also
  build a tree with every `CARAVAN_*` option on.
- **Standard headers.** `PortPrelude.h` gained eight headers that units use
  without including them. macOS did not show it: libc++ reaches them through
  other headers, libstdc++ does not have to.
- **No longer replaced: `MiniPartyPlacement.cpp`.** The constructor it worked
  around is not `__forceinline` any more, so Clang emits both constructor
  symbols and the port's alias clashed with one of them.
- **`netapi32`** is linked on Windows: the login code calls `Netbios`.
- **Finding silent truncation.** A cast to `std::intptr_t` still truncates when
  the parameter or field that receives it is an `int`, and nothing fails to
  compile. Clang's `-Wshorten-64-to-32`, limited to `intptr_t` sources, lists
  them all without the MSVC audit build. It found `UITVTextButton::m_value` and
  `UITVBitmapButton::m_value`, which hold `UITreeView`'s node pointers (an old
  bug, `std::intptr_t` now). The other receivers ignore the argument
  (`AddSpriteCellOverlay`, `Replay::OpenFile`, `CPc::DrawBody`, ...).
- **`std::min(unsigned, size())`** does not deduce on 64-bit. These calls name
  the type (`std::min<std::size_t>`), which is `unsigned` on x86.
- **`const alignas(8) T x`** (`TownInfoMgr.cpp`) puts the attribute where only
  MSVC accepts it; it is `alignas(8) const T x` now.
- **Shared code that moved into excluded units.** `CRenderer::ClearFrame` and
  `TextureCache::Upload` now live in Direct3D 7 units, and the packet key
  manager (`CReassemblyPacketMgr`) in `NProtectGameGuardMgr.cpp`. The port has
  copies in `render/RenderSupport.cpp` and `stubs/SecurityStubs.cpp`; no
  GameGuard code came with them. `s_threadIds` (Themida) is an unused set.
- **The in-game browser opens links.** `UIWindowMgr::EnsureSpecialBrowser`
  moved out of the excluded browser units, so the client now gets an object
  and calls `Navigate` on it, where the old stub returned null and the address
  was lost. `Navigate` accepts only http(s) addresses (or bare host names),
  because `ShellExecuteA` would open files and programs too.
- **New exclusions**: `Client/Input/KeyboardSecurity.cpp` (loads SoftCamp's
  keyboard protection DLL; nothing uses it) and Lua's stand-alone `lua.c`,
  which defines `main`.
- **compat additions**: constants from the generator, but only the ten new
  ones were merged into `Win32Constants.h`. Run on macOS, it picks another
  `d3d.h` and drops or rewrites existing D3D entries; compare before
  committing its output. Also `lstrlenW`, `_mbsnbcpy` / `_mbsnbcat`,
  `SuspendThread`, `nb30.h` (`Netbios` always fails) and two bcrypt functions
  without callers that return `STATUS_NOT_SUPPORTED`.

## rodecomp sync up to 5d980b877 (2026-12-15)

230 upstream commits (b5d6a7e4d..5d980b877). 4 conflict hunks in 4 files,
all upstream rewriting a line that carried a port cast; each took
upstream's code with the cast applied again.

- **Pointer-in-`int` arguments.** `reinterpret_cast<int>(ptr)` is
  `std::intptr_t` again in `CGameMode::HandleActorPick` (the
  `AM_PROCEEDTOUCHSKILL` skill-use pointer), `ReceiveNotifyGroundSkill`
  (the actor passed to `OnGroundSkillEffect`), `CGameActor`'s
  will-be-attacked list (`&message.targetAid`) and `CRenderObject`'s
  `AM_WILL_BE_ATTACKED` message.
- **New MSVC STL instantiation.** `LoginMode.cpp` now explicitly
  instantiates `std::vector<LoginStringRecord>::_Destroy` as
  `__forceinline`. `_Destroy` is an MSVC STL member (libc++ and libstdc++
  have none, and Clang rejects an `inline` explicit instantiation anyway),
  so the line is inside `#if !defined(RODECOMP_PORT)`, like the other
  STL-internal instantiations. The usual `std::_[A-Z]` grep misses this
  form (`std::vector<...>::_Destroy`); grep for `::_[A-Z]` too.
- **`alignas(4)` on a pointer local.** `CEZ2STREffect::OnProcess`
  (`EZ2STREffect.cpp`) declares `alignas(4) CGameActor* actor`. On x86 that
  is the pointer's natural alignment; on 64-bit, an `alignas` below it is
  ill-formed (Clang: "requested alignment is less than minimum alignment").
  The port compiles the same line without `alignas`, under
  `#if defined(RODECOMP_PORT)`; the x86 tokens stay exactly upstream's.
- **`_ReadWriteBarrier`.** The new `PacketCodecStub` (`Connection.cpp`)
  calls MSVC's compiler-only barrier. `compat/linux/intrin.h` now defines it
  as an empty `asm volatile` with a `"memory"` clobber, which is the same
  thing for GCC / Clang (no instruction, no reordering across it).

## rodecomp sync up to b5d6a7e4d (2026-12-14)

1073 upstream commits (c27a36f03..b5d6a7e4d). 43 conflict hunks in 24 files.
Most come from upstream reformatting whole functions (`CGameMode::SendMsg`
in particular) around port edits; each took upstream's code and had the
edit applied again. Afterwards the port's edits in every `Source/` file it
touches were compared with the previous sync's, line for line: the same set,
apart from the casts on new upstream lines.

- **Pointer-in-`int` arguments.** 41 `reinterpret_cast<int>(ptr)`, mostly in
  rewritten code (`GameMode.cpp` skill chat, `MM_SHOW_IMAGE`, the
  `MM_REQ_JOIN_GROUP` / `MM_OPEN_WRITE_RODEX` menu cases, replay windows;
  `AM_SETPOS` / `AM_STANDENTRY2` / `AM_WILL_BE_ATTACKED` in the notices,
  packets and actors; `SendMsg` calls in the chat, Rodex, make-character,
  swap-equipment and messenger windows), use `std::intptr_t` again.
- **Lost guards.** Upstream dropped blank lines next to port `#if` blocks, so
  taking its side removed half of a guard: the `#endif` after the port's
  archive / service-string block and the `#if !defined(RODECOMP_PORT)`
  before the process check in `Launcher.cpp`, the x86-only assert blocks'
  `#endif` in `Session.h` (three) and `Replay.h`, and the `#endif` of the
  `std::vector` instantiation in `Replay.cpp`. The `CaravanHooks.h` include
  in `GameModePackets.cpp` went the same way.
- **Hook points kept** on upstream's rewritten code: `CaravanApBar` (both
  player-gauge cases), `CaravanAllowGuildNameSpaces`, `CaravanNameTooShort`,
  `CaravanDeletionCountdown`'s `if (!countdown)` around the date line (now
  with upstream's decimal literals), and `CaravanCaptchaBufferSize(39600)`
  (upstream writes the 0x9AB0 length as 39600).
- **Other port edits again on rewritten code**: the seven
  `ForbiddenWords::Mask` temporaries, the chat request read through
  `request + 4`, `std::min<std::intptr_t>` in the manner-point clamp
  (previous sync), `static_cast<int>` for the quest marks in
  `UIEditctrlWnd.cpp`, and `std::intptr_t` for `CGroundScope::Render` and the
  first `Render` override in `Npc.h`.
- **New upstream code the port could not compile.** `HitLineEffect.cpp` now
  scales by `g_effectScaleSeventyPercent`, which upstream defines in
  `Client/Browser/BrowserPopupDispatch.cpp` (the original keeps that float
  among the browser's data) and declares in `BrowserPopupDispatch.h`. The
  port does not compile `Source/Client/Browser/`, and that header derives
  from `IDispatch`, which the Linux / macOS Windows headers lack. The
  replacement unit `client/linkage/HitLineEffect.cpp` defines the header's
  include guard and declares the float itself before it includes the
  original. `stubs/ServiceStubs.cpp`, the browser's stand-in, defines the
  float.

## rodecomp sync up to c27a36f03 (2026-12-11)

587 upstream commits (7613943ea..c27a36f03). 22 conflict hunks in 15 files,
all of them upstream rewriting code that carried a port edit; each took
upstream's code with the edit applied again.

- **Pointer-in-`int` arguments.** The rewritten `MM_REQ_JOIN_GROUP` /
  `MM_OPEN_WRITE_RODEX` menu cases (`GameMode.cpp`), `AM_SETPOS`
  (`GameModeNotices.cpp`), `AM_MOVEENTRY2` (`GameModePackets.cpp`),
  `AM_PROCEEDTOUCHSKILL` (`GameModeActorPick.cpp`), `MM_SEND_TEXT_TO_NPC`
  (`UINpcTextEditDialogWnd::SendMsg`) and `FuncDrawWNDChar::Draw` use
  `reinterpret_cast<std::intptr_t>` again. `CGameMode::SendMsg` keeps its
  `std::intptr_t` signature on top of upstream's new locals; the chat text
  request keeps reading the pointer through `request + 4`, now with
  upstream's `StringFormat`.
- **Moved code.** The signboard objects moved from `SignBoard.cpp` to the
  new `SignBoardObjects.cpp`; `C3DCooRendering::Render` and `CIcon::Render`
  take `std::intptr_t` there. `SessionTraits` is gone upstream.
  `SpriteLayerResourcesMapDtor` now derives from the MSVC `_Mybase` and
  stays inside the port's `#if !defined(RODECOMP_PORT)` block.
- **Hook points kept** on upstream's rewritten code: `CaravanApBar` in both
  player-gauge cases (upstream inlined the toggle into an `else` branch),
  `CaravanAllowGuildNameSpaces` (upstream dropped the `invalid` flag),
  `CaravanLoadBoneAnimation` (upstream added `< 0` checks), and
  `CaravanCharacterServerChosen`, now right after upstream's new
  `g_session.m_serverName` assignment, which it needs.
- **x86-only asserts.** The new `GroundLightmapInfo` / `GroundLightmapIndex`
  size asserts went into the existing x86 block in `GroundResource.h`
  (fixed-width members, so they would hold anyway). `ClientAngles.cpp`
  keeps `SquareRoot` (inline x87 asm) out of the port; upstream's new
  `QuaternionToMatrix` / `matrix::MakeInverseScaled` / `MakeView` follow it
  outside the guard.
- **New upstream code the port could not compile.**
  - `EmotionHotkeys.cpp` explicitly instantiates `std::_Traits_equal`
    (MSVC STL internal) in the game unit itself, not in a Linkage prelude;
    guarded with `#if !defined(RODECOMP_PORT)`.
  - `GameMode.cpp` passes `&(std::string&)std::string("")` to
    `ForbiddenWords::Mask` (7 places): binding a temporary to a non-const
    reference is an MSVC extension. They use the standard form upstream
    already writes in `UIFrameWnd.cpp`,
    `&const_cast<std::string&>(static_cast<const std::string&>(std::string("")))`.
  - `MM_REQ_GIVE_MANNER_POINT` clamps `argument3` with
    `std::min(std::max(argument3, 0), 30000)`; with the port's
    `std::intptr_t` argument the deduction fails, so both take
    `<std::intptr_t>` (the same instantiation as `<int>` on x86, compare
    `UIRuneSystemWnd.cpp`).
  - The GPak RC6 decryptor uses `_rotr`; `compat/msvc/MsvcCrt.h` now has it
    next to `_rotl`.
  - `JobNameInitialization.cpp` and `UITextButton.cpp` explicitly
    instantiate `std::map`'s copy constructor in the game unit. libstdc++
    declares it `= default`, and GCC rejects an explicit instantiation of a
    defaulted member ("definition of explicitly-defaulted"); Clang and
    libc++ accept it. Both are guarded with `#if !defined(RODECOMP_PORT)`,
    like the other instantiations that exist only for MSVC's linkage.
  - GCC link failure: `CEquipmentPropertiesMgr::GetInstance` is `inline`
    in `EquipmentProperties.h`, and `Launcher.cpp` / `GameModePackets.cpp`
    call it through the plain declaration in `EquipmentPropertiesMgr.h`.
    Upstream moved its other callers into the new `EquipmentPropertyStore.cpp`;
    GCC inlines them all and emits no copy (Clang still emits one).
    `client/linkage/PortLinkage.cpp` takes its address in a `volatile`
    global, as it does for `CTokenizer::operator[]`. A header inline needs
    no replacement unit.

## Inventory icon tabs (2026-12-09)

Requested: the inventory's tabs as icons, as in the Latin American client,
whose storage window this client already matches once its bitmaps are in
the data folder.

- **What the client does.** `UIItemWnd::OnCreate` builds a `UITabControl`
  with four text labels (`MSI_STORE_TABNAME_0`, `MSI_INVENTORY_TABNAME_1`,
  `MSI_STORE_TABNAME_6`, `MSI_INVENTORY_TABNAME_3`) and
  `UITabControl::DrawVerticalTab` writes them as vertical text; no bitmap
  is involved, so no data file can change it. The storage window, by
  contrast, already draws bitmaps (`UITab` style 3, `tab_item_0N.bmp`).
- **Where later clients' icons are.** `basic_interface\tab_pri_01.bmp` to
  `tab_pri_04.bmp` (21x134): the whole four-tab strip, one image per active
  tab (its icon in colour, the favourites tab blue). The name says nothing
  about the inventory, so a name search missed them; matching the icons cut
  from a screenshot of the Latin American client against every UI bitmap
  found them, and the strip matches that screenshot pixel for pixel at
  window (0, 17), its last column on the window's divider line. The Korean
  data of February 2026 does not have them.
- **The change.** Capability `CARAVAN_INVENTORY_ICON_TABS` (off by default,
  not in the recommended set: it changes the original look). Two hook points:
  after `OnCreate` added the tabs, `CaravanInventoryTabsCreated` gives the
  tab control the strip's size and position and tab heights of 34, 34, 34, 35
  (`caravan::TabStripHeights`, unit-tested): the control steps by
  height - 1 and is sum(height - 1) + 1 tall, so this makes it exactly 134
  tall with the strip's 33-row steps. At the start of `DrawVerticalTab`,
  `CaravanDrawVerticalTab` draws `tab_pri_0<active + 1>.bmp` for index 0 and
  nothing for the others. Selecting, dragging an item onto the favourites tab
  (`TabAt`) and the "new" mark (`Paint`) stay the client's code.
  `TabAt` sums whole heights, so its boundaries fall at rows 34, 68, 102
  against the drawn 34, 67, 100: at most two rows off, as for every tab control.
- **Fallbacks.** No `tab_pri_01.bmp` at window creation: nothing changes.
  The drawing also checks that the control has the bitmap's size, so a
  strip appearing later (another skin) never draws over text-tab geometry,
  and identifies the inventory's control through `g_windowMgr.itemWnd`
  rather than a stored pointer that a later window could reuse. The names go
  through `Resolve`, so skins can replace the strip.

## Aura limits (2026-12-09)

Requested: the custom aura levels of the Auras plugin (rodecomp-plugins,
`Plugins/Graphics/Auras`, setting `AuraLimits`).

- **What the client does.** `CGameActor::UpdateMaxLevelAura` (after the
  "hide aura" option, `TT_HIDE_AURA_ON_OFF`) sorts the actor's effective job
  into a group (tree group two, tree group three, Super Novice 2, expanded,
  mercenary / homunculus, Doram, the rest) and sends that group's aura
  message (`AM_MAKE_LEVEL185_EFFECT`, `..._LEVEL4TH_...`, `..._LEVEL160_...`,
  `..._LEVEL150_...`, `..._LEVEL99_...`) only when the base level equals the
  group's maximum from `CSession` (`m_maxLevel`, `m_maxBaseLevel4th`, ...);
  otherwise it clears `hasLevelAura`. A server with other caps, or one that
  wants the aura over a range of levels, cannot express that.
- **The plugin's rule, kept.** Entries
  `"firstJob[-lastJob] : minLevel[-maxLevel] = 99|150|160|185|4th"`; the first
  whose job range holds `GetEffectiveJob(-1)` and whose level range holds
  `characterLevel` sends that aura's message (the plugin's 0x93 / 0x96 are
  `AM_MAKE_LEVEL150_EFFECT` / `AM_MAKE_LEVEL185_EFFECT` in this tree); no
  match clears `hasLevelAura`, as the client does below the maximum. An empty
  list keeps the game's rules. A malformed entry makes the plugin refuse to
  load; Caravan logs the entry and keeps the game's rules (nothing applied
  in part). Caravan's parser is stricter than the plugin's `sscanf_s` in one
  case: `"4053 4113 : ..."` (two numbers without a dash) is refused, where
  `sscanf_s` silently read 4053.
- **The change.** Capability `CARAVAN_AURA_LIMITS` (off by default, not in the
  recommended set). One hook point, after the "hide aura" check:
  `CaravanUpdateMaxLevelAura(*this)` returns true when the list decided.
  The list comes from an Auras.toml built into the client like CustomPaths and
  ServiceFixes (`CARAVAN_AURAS_FILE`, default
  `Port/features/defaults/Auras.toml` with no entries), so a plugin's own
  `plugins/Auras.toml` can be given as it is. Only `AuraLimits` is read;
  `AuraSprites` and `CostumeAuras` are not built in.
- **List settings.** `ParsePluginSettings` now reads arrays of strings, on one
  line as the plugin manager writes them (`toml_edit`) or over several lines
  with comments and a trailing comma; `PluginSettingList` returns them.
  Anything else in brackets is ignored like other unknown values. Parsing and
  matching are unit-tested (`port_features_test`).

## Flag emotes (2026-12-09)

Requested: the FlagEmotes plugin (rodecomp-plugins,
`Plugins/Interface/FlagEmotes`, setting `Flags`).

- **What the client does.** The flag hotkeys (`HK_FLAG_1`..`HK_FLAG_10`,
  dispatched as hotkey + 200 by `UIWindowMgr`) call
  `UIWindowMgr::SendFlagEffect`, which picks an emoticon name per service
  type and sends it to the current mode as `MM_CASH_EMOTION`; `CGameMode`
  looks the name up in the data's emotion tables
  (`CCashEmotionMgr::FindEmotionId`) and requests that emotion. Korea has a
  flag on hotkeys 1-9, Russia / Europe another order, Brazil, India,
  Indonesia, the Philippines, Malaysia and Taiwan one or two; every other
  service (America, Japan, ...) none, so the hotkeys do nothing there.
- **The plugin's rule, kept.** `Flags` lists the names for hotkeys 1, 2, ...;
  a named hotkey sends that name, an empty or missing entry keeps the client's
  choice. No current mode: nothing, as before (the hook point is after the
  client's own check). The name is not checked against the data (only the
  data knows it); a name the data lacks shows nothing, as in the client.
  Caravan also drops, with a warning, an entry that is not an identifier or
  that comes after the tenth hotkey; the plugin ignores entries past the
  tenth silently.
- **Different default.** The plugin's default list is empty. Caravan's
  `Port/features/defaults/FlagEmotes.toml` holds the Korean client's nine
  flags, so turning the capability on makes the hotkeys work for any
  langtype; a list of one's own is built in with `CARAVAN_FLAG_EMOTES_FILE`.
- **The change.** Capability `CARAVAN_FLAG_EMOTES` (off by default, not in the
  recommended set). One hook point at the start of `SendFlagEffect`, after the
  current-mode check: `CaravanSendFlagEmote(*mode, hotkey)`. The names are kept
  for the life of the process because `MM_CASH_EMOTION` carries the
  pointer. Name handling is unit-tested (`port_features_test`).

## Plugin capabilities (2026-12-09)

Requested: more of the rodecomp-plugins as capabilities (ChatBoxLimits,
ChatFilters, ChatRepeat, DisableDoram, HideFeatures, IgnoreErrors,
KoreanNotices, NetworkTweaks, WindowFrame, ClientFixes, ApBarAllJobs, the
three window FPS fixes, InputLimits, CharacterDeletion, SlashCommands,
AllowModifiedGrfs, CamAngle, FreeIndoorCamera, VSync for Vulkan). Decided
with the user: one capability per plugin; FixShortcutWindowFps and
FixSkillWindowFps (about 25 hook points and copies of two Paint functions)
wait for a measurement of whether the port has their per-frame cost.

- **AllowModifiedGrfs needs nothing.** The port's `CGGHashMgr`
  (`stubs/SecurityStubs.cpp`, hard rule 3) is an inert stand-in whose
  `VerifyBuffer` / `VerifyFile` accept everything, so modified GRFs already
  load.
- **One capability, one unit.** `caravan_plugin_capability(<option> <Plugin>
  <description>)` (`cmake/CaravanFeatures.cmake`) declares the option and
  `<option>_FILE`, builds `<option>_FILE` or `features/defaults/<Plugin>.toml`
  into the client, and compiles `features/plugins/<Plugin>.cpp` always: with
  the option off its hook functions return their "no change" answer, so
  `Source/` needs no `#if` per capability. The unit reads its settings once,
  on first use, through `CARAVAN_BUILT_IN_SETTINGS(<Plugin>)`
  (`features/BuiltInSettings.h`), which logs the file it came from. The
  capabilities log line names the plugin capabilities built in
  (`CARAVAN_PLUGIN_CAPABILITY_NAMES`). The wizard's `PLUGIN_CAPABILITIES`
  table adds each to the checklist (not recommended) with its
  `--<key>-file` question.
- **Settings types.** The plugins' `int`, `float` and `string` / `enum`
  settings are read with `PluginSettingInt` / `PluginSettingFloat`
  (clamped to the plugin's `min` / `max`) and `PluginSettingString`. Floats
  are parsed by hand: `strtod` follows the C locale, and a decimal-comma
  locale would read `-45.5` as `-45`. Unit-tested.
- **Hook points.** Each plugin hook is one call in `Source/` inside
  `#if defined(RODECOMP_PORT)`, placed where the plugin's detour acts:
  before the original body when the detour replaces or filters it, at the
  end when it runs after the original. Where the plugin changes one value
  inside a function, the hook changes that value (the tilt range, the repeat
  grade, the bracket loop's condition).

### DisableDoram

`CSession::LoadExternalSettings` is the only writer of `m_makeableDoram`
(`MakeableRace.Doram`); the character creation windows read it. A hook at the
end of that function (`CaravanExternalSettingsLoaded`, a general "settings
loaded" point) clears it, as the plugin's after-detour does.

### FreeIndoorCamera

`CSession::IsIndoorMapName` is the only reader of `indoorRswTable.txt`
(called once, from `CGameMode::InitializeCamera`); the hook makes it answer
false, so every map gets `canRotateView` and the outdoor pitch and distance
limits.

### ChatFilters

`NoSwearFilter`: `ForbiddenWords::Load` refuses `manner.txt` (compared without
case, as the plugin's `_stricmp`), its only file, so `g_forbiddenWords` stays
empty. `NoLookalikeWarning`: `CSession::IsDifferentName` answers 1; its only
callers gate the `MSI_ID_WARNING(_GUILD)` lines of incoming whispers.

### ChatRepeat

`CGameMode::ShowRestrictedNotice(grade)` is the check every chat path runs
with `sameChatRepeatCount` and refuses at grade 2. The hook rewrites the grade
it judges: 0 below the limit (or always, with `Unlimited`), else at least 2,
so the game's own exceptions (service mode 3, Germany) and notice stay, as
the plugin's detour calling the original with `max(grade, 2)`. Caravan's
default `Mode` is `Unlimited` (the plugin's is `Default`, which does
nothing).

### FixMinimapWindowFps

Each frame `CGameMode::DrawMiniMapMarker` sends the minimap window a
show / hide for every town button, and `UIMinimapZoomWnd::SendMsg` answers by
re-enabling (invalidating) the button and the window. The hook drops a
command that would leave the button exactly as it is (shown at that place,
or hidden), or that names no button; the client's own code handles the rest.
Read through the public `UIButton::Disabled()` and `geometry`.

### CamAngle

`Pitch`: at the end of `CGameMode::InitializeCamera`, a map without view
parameters gets `g_cameraPitch`, `camera.pitch` and `camera.desiredPitch` set
to it. `Range`: `ProcessRightButtonDrag` sets `range = 20.0f` on rotatable
maps and clamps the Shift+right-drag tilt with it; the hook replaces that
value, which gives exactly the plugin's re-clamp (lower `-45 - range`, upper
`range - 45` with Ctrl inside the zoom cap, else `range - 70`) without
redoing the tilt after the original.

### ClientFixes

`ItemDescBrackets`: `WrapRichText`'s `while (*current == '[')` loop gets
`&& !CaravanIgnoreTextBrackets()`, the same as the plugin's copy of the
function without that loop (NEMO's `jnz -> jmp`). `TetraVortexBlack`: the
plugin sets the frame-fade primitive's `totalTexture` from 8 to 0, but then
`PrimFrameFade` clamps the frame index to `frames - 1 = -1` and
`RenderTeiRect` reads `textures[-1]` (and before the first step still draws
`tv-1.bmp`). Caravan sets the primitive's slots' `alphaB` to 0 instead:
`RenderTeiFacingSlots` skips a slot with alpha <= 0 and `PrimFrameFade` only
lowers it, so nothing of it is drawn while the effect keeps its timing.
Both are on in Caravan's default file (off in the plugin's).

### KoreanNotices

Three hook points: `CRenderer::DrawHourlyBanner` returns at once (the
plugin resets the banner's state every frame instead), `InitializeState`'s
`ServiceKorea` help block gets `&& !CaravanSkipLoginHelp()`, and before
`ProcessIncomingPackets` tests `g_playTimeNoticeHours != elapsedHours` the
hook stores `elapsedHours` there, as the plugin does, so the notice counts as
shown. The play-time notice is a Korean literal on every langtype, which is
why Caravan's default turns it off (the plugin keeps it).

### HideFeatures

`UIWindowMgr::EnsureWindow` returns no window for a suppressed id. Every
caller of these ids either ignores the result (`EnsureWindow(WID_NCASH_CALLWND)`
in `InitializeState`, `WID_ROULLETTEWND` in the notices) or tests it, and so
do the callers that pass an id from data (`UIMiniBtnWnd`, replay chunks,
item tabs). The plugin creates the Cash Shop call button and hides it;
Caravan does not create it, since nothing needs it to exist. The Cash Shop
hotkey case of `ProcessShortcutKey` breaks out before it asks the server for
the shop. `GravityImages`: `TextureCache::Load` takes `CaravanTextureName(name)`,
which turns `유저인터페이스\T_GameGrade.tga`, `T_R<n>.tga`, `T_중력성인.tga` and
`T_테입<n>.tga` into the folder name `유저인터페이스\`. No file has that name, so
`Create` makes a 1x1 transparent texture and `Load` caches it (null would
crash `DrawLoginOverlay`). `ShowRoulette` calls
`EnsureWindow(WID_OPENROULLETTEWND)` from a hook at the end of
`InitializeState`; the client's own case shows the button when the game
option is on.

### SlashCommands

Hooks at the start of `CGameMode::ExecuteTalkType` (`Who` on Taiwan, China,
Malaysia and Singapore; `HideBuildInfo` prints the lines itself, the build
line empty), at the start of `GetUserCountText` (the `MSI_NUMPEOPLE` number
line) and at the end of `CSession::GetTalkType` (`UnknownCommands`).
`SetOption` and `FindServiceOption` look option names up through
`GetTalkType` and test for `TT_UNKNOWN`; they hold a
`CaravanOptionLookupScope` (CaravanHooks.h) so the rewrite stays off for
them, as the plugin counts its own detours of both. WARP's EnableShowName is
`CARAVAN_SERVICE_FIXES`' `ServiceFlags`.

### ChatBoxLimits

Each input box's `OnCreate` sets `maximum = 70`; the hook after that line
replaces it. The plugin's ranges stay: 255 fits the 256-byte buffers chat
rooms and whispers copy into, 361 the `0x16A` buffer of
`SendNpcInputText`. NPC dialogs: `ProcessIncomingPackets` copies
`ZC_SAY_DIALOG(2)` text into a `char[0x803]` without a length check (2 KB
on the stack of a client function; a server can overflow it). The plugin
reaches the same point by rewriting the packet in `CConnection::ReadPacket`;
Caravan's hook at the two cases shows a text that does not fit itself, from
a 4096-byte buffer, cut to `NpcDialog - 1` bytes, and leaves shorter text to
the client. Caravan's default chat box is 200 characters (the server may
still cut a longer line); the other boxes stay at 70.

### InputLimits

The plugin raises what `UIEditCtrl::Length` returns while the login,
character creation and rename handlers run; Caravan's hooks are the tests
themselves: `CaravanLoginLengthsOk(id, password)` replaces UILoginWnd's
`password >= 6 && id >= 4`, `CaravanNameTooShort(length)` the `< 4` / `>= 4`
name tests, and `MM_REQ_MAKE_GUILD`'s space test gets
`&& !CaravanAllowGuildNameSpaces()`. With `Username` on but `Password` off, a
short ID and a short password show the ID message, not the password one (the
client's `else if` order). `NonAsciiNames` shares the hook of
`CARAVAN_TEXT_CODE_PAGE`: `CaravanAllowNonAsciiText` asks
`caravan::InputLimitsAllowNonAsciiNames()` (features/plugins/PluginHooks.h),
so `ValidateCharacterName` keeps one hook call.

### NetworkTweaks

`NoNagle` and `Proxy` share the `CConnection::Connect` hook point of
`CARAVAN_CLIENTINFO`: `CaravanRedirectConnection` now also gets the socket
(as `std::uintptr_t`) and, after the clientinfo port, calls
`caravan::NetworkTweaksConnecting` (features/plugins/PluginHooks.h).
TCP_NODELAY is set there, before `connect()`. `Proxy` sets every
connection's address to the private server's
(`port::net::ConfiguredServerHost()`, resolved once), keeping the port; the
plugin asks ClientInfo or remembers the first connection, but in Caravan the
login server is always the configured one, so this never reaches another
host. `SendMD5Hash`: a hook at the start of `SendExecutableDigest` sends the
MD5 of the running executable (`GetModuleFileNameA(g_instance)`, Caravan's
binary) without the service-type gate and the hardcoded digests. A server
that checks client hashes has to list Caravan's build. `PacketKeys`: after
`CReassemblyPacketImpl::Notify`'s reset (event != 0) zeroes seed,
multiplier and increment, `CaravanPacketKeys` loads the configured three,
as older clients' `InitKeys` did. Neither changes what the client protects:
the hash is the honest one and the keys are the server's own (hard rule 3).

### CharacterDeletion

`UseEmail`: `CaravanDeletionServiceScope` (CaravanHooks.h) sets
`g_serviceType` to `ServiceAmerica` while it lives, unless it is America,
Germany or Brazil, and restores it. It is declared at the start of
`OnChangeState`'s `LOGIN_STATE_REQUEST_DELETE_CHARACTER` case (packet
choice) and of `UIEmailAddressWnd::Paint` (prompt label), the plugin's two
scopes. `Countdown`: in `UISlotBmpButton::Paint` the hook fills the
`TIMESTAMP_STRUCT`'s hour, minute and second with the time left until
`deleteDate` (`time()`, as `Timestamp::IsBeforeNow`), and the month/day line
at y 0x28 is not drawn. The plugin moves it off the button through
TextDrawHooks.

### ApBarAllJobs

The nine `IsTreeGroupThree(GetDisplayJob())` tests that lay the AP bar out
(the plugin's forced scopes: the basic info window's constructor,
`SetHeight`, `RefreshLayout`, `Paint`, `EnsureWindow(WID_BASICINFOWND)`,
`BasicInfoWndInfo::IsValid` and `Reset`, which the plugin covers through
`EnsureWindow`'s `UM_SETINFO`, and the two player-gauge cases of
`CGameMode::SendMsg`) become `CaravanApBar(<that test>)`. Nothing else
changes: the plugin has to suspend its forced answer in
`GetMaxBaseLevel` / `GetMaxJobLevel`, and here those are never affected.
`Reset` is also forced when it runs outside `EnsureWindow` (the defaults
reset), so the reset size always matches what `IsValid` accepts.

### VSync

Port-side only: the client's DeviceOwnerDX9 leaves
`D3DPRESENT_INTERVAL_DEFAULT` and the port's `Device9` turns that into
FIFO. `vk::PresentModeFor(vsync)` (render/vulkan/Swapchain.h) now gives
that answer unless `vk::SetPresentModeOverride` chose another, which
`caravan::VSyncStarting()` does from `CaravanAfterServiceStrings`, before
InitApp creates the device; every swapchain rebuild asks again, so the
choice survives a resize or an out-of-date surface. The DirectX plugin's
"off" is a sync interval of 0 (tearing allowed), which is IMMEDIATE;
Caravan prefers MAILBOX by default (no tearing, still uncapped) and falls
back to IMMEDIATE, which is all MoltenVK offers besides FIFO.

**/vsync (2026-12-09).** Requested: a chat command to turn vsync on and
off, vsync on by default. `Enabled` now defaults to on (the plugin's and
the game's default; the capability used to start with vsync off), and
`/vsync`, `/vsync on`, `/vsync off` change it in game:

- *No new hook point.* The SlashCommands unit owns the two talk type hook
  points (`CaravanTalkTypeOffset` in `CSession::GetTalkType`,
  `CaravanExecuteTalkType` in `CGameMode::ExecuteTalkType`) and is compiled
  whatever capabilities are on, so its outer functions ask VSync first
  (`VSyncTalkType`, `VSyncExecute`, features/plugins/PluginHooks.h) and then
  the SlashCommands settings. Only a TT_UNKNOWN result is rewritten, outside
  SetOption / FindServiceOption lookups (the same rule UnknownCommands
  follows; that check moved to the outer function), so a client command of
  the same name would still win.
- *The argument rides in the talk type.* `ExecuteTalkType` gets the talk
  type and `parts`, not the text, and the client's own command lookup
  fills no `parts` for an unknown command. `VSyncTalkType` parses the text
  and returns one of three Caravan talk types (toggle, on, off), far above
  the client's (TalkType.h ends below 300). Every chat path that calls
  `GetTalkType` sends `MM_PROCESS_TALK_TYPE` with that value right after,
  so no state is kept between the two calls.
- *Swapchain rebuild.* `SetPresentModeOverride` now also bumps
  `vk::PresentModeGeneration()`; `VkBackend::Present` rebuilds the swapchain
  when the generation its swapchain was built for differs, through the same
  `RecreateSwapchain` a resize uses. Turning vsync on sets FIFO as the
  override (the startup state "on" sets none, which is FIFO too).
- Not saved: the next start uses `Enabled`. The chat line "VSync on/off"
  is Caravan's own text, not a msgstringtable entry.

### WindowFrame

`caravan::WindowFrameStarting()` hands the settings to
`port::SetMainWindowFrame` (platform/MainWindowFrame.h) at startup. The
first top-level window created afterwards is InitApp's, and both
CreateWindowExA shims apply them to it: on Linux and macOS the SDL window
(title, and `SDL_WINDOW_BORDERLESS` at the primary display's bounds when
the requested size covers them); on Windows a new import shim,
compat/windows/WindowImports.cpp, defines `__imp_CreateWindowExA` as
DialogImports.cpp does for MessageBoxA (tool window style, WS_SYSMENU,
popup at the screen's size after `SetProcessDPIAware`, then
`SetWindowTextW` with the UTF-8 title). The plugin's SysMenu makes the frame
resizable with a maximize button by rerouting several WindowProc messages
for its dependent plugins; Caravan's renderer does not follow a resized
window, so only WS_SYSMENU is added (InitApp's style already has
WS_MINIMIZEBOX, which shows only with it). The client already passes
SC_MINIMIZE and SC_CLOSE to DefWindowProcA in a window.

### IgnoreErrors

Every message box already goes through the port's MessageBoxA shims, which
log it. They now ask `port::MessageBoxFiltered(text, caption)`
(platform/MessageBoxFilter.h) and return the default button without showing
the box when the filter says so. `caravan::IgnoreErrorsStarting()` installs
the filter at startup. It sorts a box by caption and text: Lua (inside
`LuaScript::Error`, marked by a `CaravanLuaErrorScope` hook point since its
caption is a script or function name; "Lua error", "Lua Error",
"CLuaInstance", a `.lua` / `.lub` caption, "Fail to load HatEffectInfo\..."),
Palette, Quest ("not found quest info", any case), EntryQueue ("Load
Failed" naming EntryQueue), then Resource (any other "Error" caption). The
plugin reimplements the functions that show these boxes; this covers the
same boxes without copies of client code. The quest windows' in-game
confirm boxes have one more hook at the start of `UIWindowMgr::Confirm`.
Differences from the plugin: Resource also drops the inlined
ShowErrorDialog copies (the plugin keeps those), and the HatEffectInfo loads
still report failure; `LoadLuaDataFiles` only shows a box for those and
goes on.

### DataTweaks

Requested: the DataTweaks plugin (rodecomp-plugins, `Plugins/Data/DataTweaks`,
1.1.0) as a capability, `CARAVAN_DATA_TWEAKS`
(features/plugins/DataTweaks.cpp). One hook point per setting, each where
the plugin's detour acts:

- **EmblemMaxSize**: the end of `CGuildMgr::Create` sets `m_maxEmblemSize`, the
  limit the upload check (UIGuildWnd) and `CEmblemRes::Load` (buffer 1.2x)
  read.
- **ViewIdLimit**: after `InitResourceNameTables`' 3000 accname names, the
  table grows to the limit and ids from 3000 are asked from `ReqAccName`.
  The filler is the client's `_병아리모자`, written as CP949 bytes. An id
  ReqAccName answers with nil keeps the filler (the client would store null).
- **No3DBoneLimit**: `GrannyAnimationLibrary::GetAnimation`, before its
  `job > JT_WIZARD` test, loads `model\3dmob_bone\<job>_<action>.gr2` for
  ids 10 to 99 and every action (the plugin hooks `PlayAnimation`, which only
  calls GetAnimation). The "too many vertex granny model!" box in
  `C3dGrannyModelRes::Load` is skipped with it.
- **EffectToolAllMaps**: `LoadMapEffectScript`'s early return on maps without
  emitter effects is skipped.
- **StateIconsFromLub**: after `GetEFSTImgFileName`'s Lua call, its answer
  (null for "") is returned without the built-in fallback; the one caller
  (RagEffect.cpp) checks for null.
- **ItemInfoPerServer**: `CItemInfoMgr::Load` returns at once at launch;
  `CaravanCharacterServerChosen` (LoginMode, right after `m_serverName` is
  set, where the plugin hooks `CCheckAttendanceMgr::LoadLocal`) clears the
  description lines, runs the item info file with `main(serverName)` and
  calls `SetItemInfo(g_itemDescriptions)`, a global the port links directly.
  The file is the client's own name (`CItemInfoMgr::GetFileName`), not the
  plugin's literal `SystemEN\iteminfo.lua`: `luaL_loadfile` goes through
  `CaravanCustomPath`, and CustomPaths' default `ItemInfo` setting maps the
  client's name to that same file, so the two agree when both capabilities
  are on, and the client's file is used when CustomPaths is off.
- **CaptchaBufferSize**: both `AddImageData` functions take the buffer size
  from the hook (`#if`/`#else` around the two lines, since the size is both
  the length and the allocation).
- **HomunAiSkills**: `AiSkillGround` / `AiSkillObject` hand the call to
  Caravan's copy without the homunculus / mercenary skill checks (and
  SkillObject's "skill known" check, as the plugin does), with null checks on
  the actors the client dereferences unchecked.
- **CpsUncompress is not offered.** It forwards zlib's `uncompress` to
  Gravity's `cps.dll` from the client folder; that DLL is 32-bit Windows
  code, which the 64-bit client (and Linux / macOS) cannot load. A settings
  file that turns it on logs a warning and keeps zlib.

The defaults file is the plugin's defaults (nothing changes); the plugin's own
`DataTweaks.toml` can be given as `CARAVAN_DATA_TWEAKS_FILE`.
