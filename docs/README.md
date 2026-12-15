# Caravan: building and running

Caravan is the portable build of the decompiled client for **Windows x64**, **Linux x86_64**
and **arm64**, and **macOS** on Apple Silicon (arm64, phase 8) and Intel (x86_64), with **Vulkan** as its only
renderer (MoltenVK on macOS); it is the project's main focus. It sits next
to the matching x86 build of the rodecomp decompilation and never replaces it: `scripts/exe/build_exe.py` is
unaffected by anything in this folder.

Caravan plays on servers such as rAthena (see `scripts/rathena`). It ships no
proprietary binaries or game data: bring your own RO data folder.

Current state: **phases 1-6 done** (2026-12-02). `caravan` is the decompiled
client linked with the port layer, on Windows x64 (MSVC) and Linux (GCC,
Clang). It logs in to rAthena, enters maps and plays: walking, combat with
damage numbers, skills, UI, the 2D sprites and the 3D world (ground, RSM
models, effects, water) on Vulkan, and Granny `.gr2` models (WoE flags,
emperium, guardians) through the port's own loader. Windows is the main
test platform; Linux runs in a WSLg window against a Windows-hosted rAthena.
Sound (phase 7): effects and background music through
miniaudio, in place of Miles Sound System. macOS on Apple Silicon (phase 8,
in progress): the client builds with Apple Clang, runs on MoltenVK, logs in
to rAthena and enters maps; `caravan.app` packs it with its libraries.
See [`STATUS.md`](STATUS.md) for milestones and what is next,
[`NOTES.md`](NOTES.md) for the survey, design decisions and what each phase
found, and [`AGENTS.md`](../AGENTS.md) for contributors (people and agents).

## Building

Requirements: CMake ≥ 3.25, Ninja, a C++20 compiler (MSVC 19.3x x64 or
clang-cl on Windows; GCC ≥ 13 or Clang ≥ 17 on Linux; Apple Clang from Xcode
on macOS), and network access on the
first configure (dependencies are downloaded and pinned by hash). No Vulkan SDK
is needed to build; running needs a Vulkan 1.2 driver.

```sh
# Windows, from an "x64 Native Tools" prompt (or after vcvars64.bat; see below)
cmake --preset windows-msvc         # or windows-clang-cl
cmake --build --preset windows-msvc
ctest --preset windows-msvc

# Linux
cmake --preset linux-gcc        # or linux-clang
cmake --build --preset linux-gcc
ctest --preset linux-gcc

# macOS (Apple Silicon), Xcode or the Command Line Tools
brew install cmake ninja freetype fontconfig molten-vk vulkan-loader
cmake --preset macos-clang
cmake --build --preset macos-clang
ctest --preset macos-clang
cmake --build --preset macos-clang --target caravan_app   # bin/caravan.app

# macOS without Homebrew (what CI does), either architecture on Apple Silicon:
# FreeType, fontconfig and expat built for --arch, MoltenVK from Khronos
deps=$HOME/caravan-deps-x86_64
python3 Port/tools/macos/build_deps.py --arch x86_64 --prefix "$deps"
export PATH="$deps-work/venv/bin:$PATH"   # ninja
export PKG_CONFIG="$deps-work/venv/bin/pkgconf" PKG_CONFIG_LIBDIR="$deps/lib/pkgconfig"
cmake --preset macos-clang-x64 "-DCMAKE_PREFIX_PATH=$deps" \
      "-DCMAKE_IGNORE_PREFIX_PATH=/opt/homebrew;/usr/local" \
      "-DRODECOMP_PORT_MOLTENVK=$deps/lib/libMoltenVK.dylib"
cmake --build --preset macos-clang-x64
SDL_VULKAN_LIBRARY="$deps/lib/libMoltenVK.dylib" ctest --preset macos-clang-x64
cmake --build --preset macos-clang-x64 --target caravan_app
```

Linux on arm64 uses the same presets as x86_64 (`linux-gcc`, `linux-clang`),
built natively. Each build targets one architecture: the macOS presets pin
it (`macos-clang` arm64, `macos-clang-x64` x86_64), as Homebrew's libraries
are single-architecture. Homebrew no longer installs on Intel Macs nor builds
Intel bottles, so for x86_64 use `build_deps.py` (above), which compiles the
libraries for the chosen architecture on any Mac with Xcode or the Command
Line Tools and gives them the presets' minimum macOS (13.3). The x86_64 app
also runs on Apple Silicon through Rosetta; the arm64 one does not run on
Intel.

macOS needs MoltenVK at run time (Homebrew `molten-vk`, or the LunarG Vulkan
SDK); the Khronos loader (`vulkan-loader`) is optional and adds the validation
layers (`brew install vulkan-validationlayers`). `caravan.app` carries MoltenVK
and the libraries it needs, is signed ad hoc for this Mac, and uses the folder
it sits in as the data folder when started without `--data`.

Linux needs the usual SDL3 build dependencies (X11/Wayland/xkbcommon headers),
FreeType and fontconfig (`libfreetype-dev libfontconfig-dev`), and a Korean
font at run time for Korean text (e.g. `fonts-nanum`);
see the package list in `.github/workflows/port.yml`. Clang builds (including
clang-cl) also need Python 3: units with Korean text are compiled from copies
whose string literals are rewritten as CP949 escapes (`cmake/cp949_literals.py`).

Option `-DRODECOMP_PORT_BUILD_CLIENT=OFF` skips the decompiled client sources.

### Windows prerequisites

- **Visual Studio 2022 or 2026** (Community is enough) with the workload
  "Desktop development with C++" (MSVC x64 tools and a Windows SDK). It
  brings CMake and Ninja too; a separate CMake ≥ 3.25 on PATH also works.
- **For `windows-clang-cl`**: the Visual Studio component "C++ Clang Compiler
  for Windows" (Installer > Modify > Individual components). Use that
  clang-cl rather than a standalone LLVM: Visual Studio's STL rejects a
  clang-cl older than the one it ships with (STL1000, NOTES.md). From an
  administrator terminal:

  ```powershell
  & "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\setup.exe" modify `
    --installPath "<Visual Studio folder>" `
    --add Microsoft.VisualStudio.Component.VC.Llvm.Clang `
    --add Microsoft.VisualStudio.Component.VC.Llvm.ClangToolset --passive
  ```

  (`--passive` needs the elevated terminal; without it the installer opens
  its window and asks for elevation itself.)
- **Python 3** (the wizard; clang-cl also needs it for the CP949 literal
  copies).

Every build needs the compiler environment loaded in its terminal: CMake
reports "CMAKE_C_COMPILER: cl (or clang-cl) is not a full path and was not
found in the PATH" otherwise. Use the "x64 Native Tools Command Prompt for
VS", or load it into PowerShell (e.g. as a function in your `$PROFILE`):

```powershell
function vsdev {
    $vswhere = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"
    $vs = & $vswhere -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
    $env:PATH = "$(Split-Path $vswhere);$env:PATH"   # VsDevCmd calls vswhere by name
    $here = Get-Location
    Import-Module "$vs\Common7\Tools\Microsoft.VisualStudio.DevShell.dll"
    Enter-VsDevShell -VsInstallPath $vs -SkipAutomaticLocation -DevCmdArguments "-arch=x64 -host_arch=x64" | Out-Null
    Set-Location $here
}
```

then `vsdev; python Port/tools/caravan_wizard.py`. For the graphical wizard,
`Port\tools\caravan_wizard_gui.ps1` does both: it loads that environment
when the terminal has no `cl` / `clang-cl` (`-NoVsDev` skips it), finds
Python 3.9+ (the `py` launcher, else `python`, not the Microsoft Store
stub) and starts the page (`-Load`, `-Port`, `-NoBrowser`; run it with
`powershell -ExecutionPolicy Bypass -File ...` when scripts are blocked).
The environment puts
Visual Studio's clang-cl on PATH as well (`clang-cl --version` to check).
If a configure failed because the compiler was not found, delete that build
folder before trying again: CMake keeps the failed compiler check in its
cache.

### Make shortcuts (macOS, Linux, WSL)

The top-level `Makefile` (GNU make; macOS's 3.81 is enough) wraps the
commands of this file. `make` lists the targets, `make -n <target>` prints a
target's commands without running them. Windows has no make by default; use
the commands above there.

| Target | Runs |
|---|---|
| `make configure` / `build` / `test` / `all` | the plain build in `build/port/<preset>` (`all`: build, test and, on macOS, `caravan.app`); `clean` deletes that tree |
| `make app` | macOS: `bin/caravan.app` of the plain build |
| `make wizard` | the build wizard (starts from `SELECTION` when set) |
| `make wizard-gui` | the wizard in a browser page: settings file editor, backups (starts from `SELECTION` when set) |
| `make wizard-recommended` | the recommended capabilities, no questions |
| `make wizard-save SELECTION=f.json` | choose interactively, save, build nothing (loads the file first when it exists) |
| `make wizard-load SELECTION=f.json` | build a saved selection, no questions |
| `make wizard-list` | the capabilities |
| `make run DATA=<RO copy> ACCOUNT=... PASSWORD=...` | the plain build against `SERVER` (default 127.0.0.1); every run target needs `DATA`, `ACCOUNT` and `PASSWORD` |
| `make run-caravan DATA=...` | the wizard's build (no `--server`: clientinfo.xml's server, or 127.0.0.1) |
| `make smoke DATA=...` | `FRAMES` frames (default 600), no sound, message boxes logged |
| `make validate DATA=...` | with the Vulkan validation layers |
| `make install DATA=...` | macOS: copy the wizard's `caravan.app` into the RO folder |
| `make tsan` / `make audit` | ThreadSanitizer / 64-bit narrowing builds in `build/port/<preset>-tsan` / `-audit` |
| `make exe` / `exe-baseline` / `exe-compare` | the matching `Ragexe.exe` and its check (AGENTS.md, "Proving the matching build") |

Settings go on the command line or in the environment: `PRESET` (default
`macos-clang` on Apple Silicon, `macos-clang-x64` on an Intel Mac,
`linux-gcc` on Linux), `DATA`, `SELECTION`,
`SERVER`, `ACCOUNT`, `PASSWORD`, `SEX`, `SERVER_NAME`, `FRAMES`,
`WIZARD_ARGS` (more wizard flags, e.g. `--tests`), `ARGS` (more `caravan`
arguments), `BASELINE` (default `build/exe-baseline`). A leading `~` in
`DATA` and `SELECTION` is expanded by make, since zsh passes `DATA=~/RO`
through unexpanded.

Outputs land in `build/port/<preset>/` (`bin/caravan`, `tests/`).

CI (`.github/workflows/port.yml`) builds natively on a runner of each
architecture (windows-msvc and windows-clang-cl x64; linux-clang x86_64 and
arm64; macos-clang arm64 and macos-clang-x64 x86_64) and uploads each build
as a workflow artifact on the run's page, the client only (windows-clang-cl
is built and tested but not uploaded; the tools
`port_grf_probe`, `port_gr2_probe` and `port_vkclear` are not uploaded):

- `caravan-windows-x64`: `caravan.exe` and its DLLs;
- `caravan-linux-x86_64`, `caravan-linux-arm64`: a tarball of the `caravan`
  executable;
- `caravan-linux-x86_64-appimage`, `caravan-linux-arm64-appimage`:
  `caravan-<arch>.AppImage`, one file for most distributions with glibc 2.39
  or newer (Ubuntu 24.04, Debian 13, Fedora 40, ...). The download drops its
  executable bit: `chmod +x` it;
- `caravan-macos-arm64` (Apple Silicon), `caravan-macos-x86_64` (Intel):
  `caravan.app`, signed ad hoc: after unzipping, clear the download
  quarantine with `xattr -dr com.apple.quarantine caravan.app`.

Bring your own RO folder to run them. Put `caravan.app` or the AppImage in
it: started without `--data`, both use the folder they sit in, like the
Windows client. `make appimage` (Linux) packs one locally
(`Port/tools/linux/make_appimage.sh`, x86_64 or aarch64).

Every CI job builds with the recommended capabilities plus "read data folder
first" and DATA.INI, with Caravan's default CustomPaths.toml and
ServiceFixes.toml and no DATA.INI built in, so the artifacts read
clientinfo.xml and DATA.INI from the RO folder. The plain client (no
capabilities) is not built in CI; `cmake --preset <preset>` builds it. To
change the set, give the
repository an Actions variable `CARAVAN_CAPABILITIES` (Settings > Secrets
and variables > Actions > Variables) holding wizard flags, e.g.
`--recommended --clientinfo-name sclientinfo.xml`; unset, the workflow uses
`--recommended --enable data-folder-first,data-ini`. A value the wizard
rejects fails the configure step instead of building without capabilities.

### Releases

`.github/workflows/release.yml` publishes a GitHub release. It builds every
platform with `port.yml` (the same jobs, capabilities and tests), then
attaches one file per build: `caravan-windows-x64.zip`,
`caravan-linux-<arch>.tar.gz`, `caravan-linux-<arch>.AppImage`,
`caravan-macos-<arch>.zip`, and a `SHA256SUMS`.

Run it from the Actions tab (release > Run workflow): pick the branch
(normally `main`), enter the version (`v0.9.0`), optionally notes for the
release, and whether it is a draft. The workflow creates the tag itself: it
first checks that neither the tag nor the release exists, builds, and only
when every platform passed tags the commit it built (annotated, the notes as
its message) and publishes the release. A failed build leaves no tag. A
version with a hyphen (`v0.9.0-rc1`) makes a pre-release. With the `gh` CLI:

```sh
gh workflow run release.yml -f version=v0.9.0 -f notes="What this release brings"
```

The release notes are a downloads table, how to run, the capabilities built
in, the notes entered, then GitHub's list of pull requests merged since the
previous release.

Names from before the rename keep their `rodecomp` spelling for now: the
`RODECOMP_*` environment variables and CMake options, `rodecomp-registry.txt`
and the CMake project name. They work as documented below.

## Capabilities and the build wizard

Caravan can be built with optional capabilities, all off in a plain build
(which keeps the client's own behaviour). They follow the
[rodecomp-plugins](https://github.com/rodecomp/rodecomp-plugins) of the same
purpose, built in at compile time instead of hooked at run time:

| Capability | CMake option | What it does |
|---|---|---|
| Read clientinfo.xml | `CARAVAN_CLIENTINFO` | reads `data\clientinfo.xml`: the server address and port of its first `<connection>` (`--server` and `RODECOMP_SERVER` are then ignored), `<langtype>` as the service type, the `<aid>` / `<yellow>` GM lists, loading screens, and the `<clientinfo>` tags (`<readfolder>`, `<servicetype>`, ...). `CARAVAN_CLIENTINFO_NAME=<name>` reads another file in its place, relative to `data\` (e.g. `sclientinfo.xml`; wizard: `--clientinfo-name`). No server list window or login packet tweaks yet. |
| Read data folder first | `CARAVAN_READ_DATA_FOLDER_FIRST` | loose files in the data folder win over the GRF archives (also turned on by clientinfo.xml's `<readfolder>`) |
| Multiple GRFs | `CARAVAN_DATA_INI` | loads the archives of `DATA.INI`'s `[Data]` section (`0=` has the highest priority) instead of `data.grf` only; missing ones are skipped; `CARAVAN_DATA_INI_FILE=<file>` builds a DATA.INI into the client instead, so its folder needs none |
| Translate text to English | `CARAVAN_TRANSLATE_TEXT` | the Korean texts built into the client (some titles and buttons, the report window, the play-time notice, dates); data-file texts come from your data folder |
| Custom paths | `CARAVAN_CUSTOM_PATHS` | loads your own files in place of the client's, as a CustomPaths.toml (the CustomPaths plugin's format) built into the client names them: `SystemEN\itemInfo.lua` (English item names), `SystemEN\mapInfo.lub` (map names), quest lists, rune tables, tipbox, clientinfo.xml, licence, login BGM. `CARAVAN_CUSTOM_PATHS_FILE=<file>` picks the file; empty builds in `Port/features/defaults/CustomPaths.toml` (every table from `SystemEN`). The RO folder's `plugins/` is not read |
| Service fixes | `CARAVAN_SERVICE_FIXES` | makes a non-Korean langtype behave like the Korean client, as a ServiceFixes.toml (the ServiceFixes plugin's format) built into the client says: the Korean `ExternalSettings` (no "GetTableIntValueForC: attempt to call a nil value" boxes when the data has only `service_korea`), no message-string decoding, service flags always stored. `CARAVAN_SERVICE_FIXES_FILE=<file>` picks the file; empty builds in `Port/features/defaults/ServiceFixes.toml` (Korean ExternalSettings only) |
| Skip EULA | `CARAVAN_SKIP_EULA` | starts at the login step without the licence agreement (langtype 12 and a few others) or the Korean warning screen, like the LoginFlow plugin's StartScreen = Skip |
| Skip SSO login | `CARAVAN_SKIP_SSO` | logs in with the account and password typed in the login window (the plain login packet rAthena checks) for every langtype; Korean, Brazilian (12) and French clients otherwise send the launcher's SSO token, so the login window cannot log in (the ClientInfo plugin's AlwaysSendLogin) |
| Allow multiple instances | `CARAVAN_MULTIPLE_INSTANCES` | lets several clients run at once on Windows (Linux and macOS always allow it) |
| No console window | `CARAVAN_NO_CONSOLE` | Windows: links `caravan.exe` as a GUI program (`/SUBSYSTEM:WINDOWS`, `main` still the entry point), so starting it from Explorer or a shortcut opens no console window next to the game; started from a terminal, the log still shows there (the prompt returns at once, the lines follow it). No effect on Linux and macOS |
| Text code page for every langtype | `CARAVAN_TEXT_CODE_PAGE` | keeps the client's text in one code page, `CARAVAN_TEXT_CODE_PAGE_NUMBER` (default 1252), whatever the langtype: accents typed in the chat (é ç ã) work with the English langtypes too, which otherwise use the port's Korean ANSI code page. Unlike `RODECOMP_CODEPAGE`, file names stay Korean. Not for Korean, Japanese or Chinese servers (their names in UTF-8 tables become `?`). Wizard: `--text-code-page N` |
| FPS counter | `CARAVAN_FPS_COUNTER` | the `/fps` chat command shows and hides a frame rate counter in the window's top-right corner (`/fps on`, `/fps off` set it); hidden at start, not saved, not in screenshots. Not in the wizard's recommended set |
| PNG screenshots | `CARAVAN_PNG_SCREENSHOTS` | saves the screenshots taken with Print Screen (and the trade window's) in the `ScreenShot` folder as lossless PNG (`screen<name>NNN.png`) instead of JPEG; the chat line names the `.png` file. Not in the wizard's recommended set |
| Inventory icon tabs | `CARAVAN_INVENTORY_ICON_TABS` | draws the inventory's four tabs (usable, equipment, etc., favourites) as icons, like later clients, from `basic_interface\tab_pri_01.bmp` to `tab_pri_04.bmp` in your data folder or GRF (the Latin American client has them; this client's data does not); without them the text tabs stay. Not in the wizard's recommended set |
| Aura limits | `CARAVAN_AURA_LIMITS` | chooses the max-level aura (99, 150, 160, 185, 4th) from job and base level ranges, as the `AuraLimits` list of an Auras.toml (the Auras plugin's format, `"firstJob[-lastJob] : minLevel[-maxLevel] = aura"`) built into the client says, instead of only at each job's exact maximum level; the first matching entry wins, no match shows none, the "hide aura" option still wins. `CARAVAN_AURAS_FILE=<file>` picks the file (wizard: `--auras-file`); empty builds in `Port/features/defaults/Auras.toml`, which has no entries (the game's rules). Not in the wizard's recommended set |
| Flag emotes | `CARAVAN_FLAG_EMOTES` | chooses the flag emoticon each flag hotkey (Ctrl+1..9) shows, as the `Flags` list of a FlagEmotes.toml (the FlagEmotes plugin's format: `ET_FLAG`, `ET_BR_FLAG`, ... for hotkeys 1, 2, ...; an empty entry keeps the client's flag) built into the client says; the client otherwise picks them per service type and most (America, Japan, ...) show none. `CARAVAN_FLAG_EMOTES_FILE=<file>` picks the file (wizard: `--flag-emotes-file`); empty builds in `Port/features/defaults/FlagEmotes.toml`, the Korean client's nine flags. Not in the wizard's recommended set |
| Disable Doram | `CARAVAN_DISABLE_DORAM` | plugin DisableDoram: the character creation screen shows the Doram race as "coming soon" and refuses it, as if the server's ExternalSettings had `MakeableRace.Doram = false`. No settings |
| Free indoor camera | `CARAVAN_FREE_INDOOR_CAMERA` | plugin FreeIndoorCamera: the maps of `indoorRswTable.txt` get the outdoor camera (free rotation, outdoor zoom and pitch). No settings |
| Chat filters off | `CARAVAN_CHAT_FILTERS` | plugin ChatFilters: `NoSwearFilter` (default on) never loads `manner.txt`, so no word is censored; `NoLookalikeWarning` (default off) drops the whisper warnings about names that only look like a friend's or guild member's |
| Chat repeat limit | `CARAVAN_CHAT_REPEAT` | plugin ChatRepeat: `Mode` `Default` / `Unlimited` / `Custom` with `Limit` (0-127, the game's 2) decides how often the same chat line may be sent in a row. Caravan's default: `Unlimited` |
| Minimap window FPS fix | `CARAVAN_FIX_MINIMAP_WINDOW_FPS` | plugin FixMinimapWindowFps: on maps with town buttons the minimap window repaints only when your position or a button changes, not every frame. No settings |
| Camera angle | `CARAVAN_CAM_ANGLE` | plugin CamAngle: `Pitch` (-65 to -35, the game's -45) is the camera angle a map without view parameters starts at; `Range` (10 to 65, the game's 20) how far Shift+right-drag tilts it. The default file keeps the game's values |
| Client fixes | `CARAVAN_CLIENT_FIXES` | plugin ClientFixes: `ItemDescBrackets` wraps text with an unclosed `[` at the right place; `TetraVortexBlack` stops Tetra Vortex from darkening the screen (the primitive is made transparent, see NOTES.md). Both on in Caravan's default (the plugin's are off) |
| Korean notices off | `CARAVAN_KOREAN_NOTICES` | plugin KoreanNotices: the Korean hourly banner is never drawn; `PlayTimeNotice` off (Caravan's default; on in the plugin) removes the hourly Korean "%d hours have passed" notice shown on every langtype; `HelpMessage` (default off) keeps Korea's help lines and play-time request after login. In the wizard's recommended set |
| Hide features | `CARAVAN_HIDE_FEATURES` | plugin HideFeatures: `CashShop` (no Cash Shop window or call button, the hotkey does nothing), `Roulette` (no Roulette window or open button), `GravityImages` (no Gravity logo, age rating or ads on the login screen), all on; `ShowRoulette` (needs `Roulette` off) brings the Roulette open button back |
| Slash commands | `CARAVAN_SLASH_COMMANDS` | plugin SlashCommands: `Who` (/w and /who show the player count on every service type, as a number), `HideBuildInfo` (/buildinfo without the build date), both on; `UnknownCommands` (off, experimental) sends an unknown /command as chat |
| Chat box limits | `CARAVAN_CHAT_BOX_LIMITS` | plugin ChatBoxLimits: maximum characters of the chat (`ChatBox`, 200 in Caravan's default, 70 in the plugin's), chat room, whisper (1-255) and NPC input (1-361) boxes, the game's 70 otherwise; `NpcDialog` (2052-4096 bytes) the longest NPC dialog text shown |
| Input limits | `CARAVAN_INPUT_LIMITS` | plugin InputLimits, all on: `Username` / `Password` (short account IDs and passwords at login), `CharacterName` (names of 1-3 characters), `GuildNameSpaces`, `NonAsciiNames` (langtype 1 accepts bytes 0x80 and up in names and titles, as `CARAVAN_TEXT_CODE_PAGE` does) |
| Network tweaks | `CARAVAN_NETWORK_TWEAKS` | plugin NetworkTweaks: `NoNagle` (on: TCP_NODELAY on the game's sockets), `Proxy` (char and map connections go to the login server's address, the private server Caravan connects to), `SendMD5Hash` (packet 0x204 with the MD5 of Caravan's binary on every service type), `PacketKeys` (three hex keys for the packet id encryption; empty: none) |
| Character deletion | `CARAVAN_CHARACTER_DELETION` | plugin CharacterDeletion: `UseEmail` (the deletion prompt asks for the account e-mail and sends `CH_DELETE_CHAR2` on every service type), `Countdown` (the time left instead of the deletion date), both off |
| AP bar for all jobs | `CARAVAN_AP_BAR_ALL_JOBS` | plugin ApBarAllJobs: `Mode` `AllJobs` (default) shows the AP bar of the basic info window and player gauge for every job, `Never` for none; the game shows it for 4th jobs |
| VSync | `CARAVAN_VSYNC` | plugin VSync, for Vulkan, plus Caravan's `/vsync` chat command: `/vsync` toggles vertical sync while the game runs, `/vsync on` / `/vsync off` set it (not saved). `Enabled` (on by default, as in the plugin and the game) is the state at start-up; Caravan's `PresentMode` is used while it is off, `Mailbox` (default: no tearing, uncapped) or `Immediate` (tearing, lowest latency); each falls back to the other, then to FIFO |
| Window frame | `CARAVAN_WINDOW_FRAME` | plugin WindowFrame: `Title` (empty: the game's), `MiniTitle` (Windows: small title bar), `SysMenu` (on; Windows: minimize and close buttons, not the plugin's resizable frame), `Borderless` (a screen-sized window covers the screen without borders) |
| Ignore errors | `CARAVAN_IGNORE_ERRORS` | plugin IgnoreErrors: the `Lua`, `Palette`, `Quest` and `Resource` error boxes (on) and `EntryQueue` (off) are only logged; `Resource` is every remaining box captioned "Error" |
| Data tweaks | `CARAVAN_DATA_TWEAKS` | plugin DataTweaks: `EmblemMaxSize` (largest guild emblem), `ViewIdLimit` (headgear view ids read from accname, up to 32000), `No3DBoneLimit` (3D monster ids 10 to 99 load `model\3dmob_bone\<id>_<action>.gr2`), `EffectToolAllMaps`, `StateIconsFromLub`, `ItemInfoPerServer` (the item info file runs when a character server is chosen, `main(serverName)`), `CaptchaBufferSize`, `HomunAiSkills`. The defaults are the plugin's and change nothing; `CpsUncompress` is not supported (cps.dll is 32-bit Windows code) |

Rows that start with "plugin <Name>" are one rodecomp-plugin each and take
that plugin's settings from a `<Name>.toml` built into the client, in the
plugin's own format: `<option>_FILE=<file>` picks it (wizard:
`--<capability>-file`, e.g. `--chat-repeat-file`), empty builds in
`Port/features/defaults/<Name>.toml`. The RO folder's `plugins/` is never
read. Only "Korean notices off" is in the wizard's recommended set.

The wizard asks for the preset (on Windows `windows-clang-cl` first, the
default with `--yes`; `windows-msvc` first when the compiler environment has
`cl` but no `clang-cl`), then shows the capabilities as a checklist in
groups (server and login, data and text, chat, interface, graphics and
camera, window and system), scrolled to fit the terminal: arrow keys move,
Left / Right jump between groups, PgUp / PgDn page, Space toggles, `g`
toggles the whole group, the highlighted one's description shows below,
and `r` / `a` / `n` pick the recommended set, all, none. It starts from the
recommended set: client setup that most servers need (clientinfo.xml, skip
EULA and SSO, service fixes, custom paths, translation, text code page,
multiple instances, no Korean notices, no console window on Windows);
"read data folder first", DATA.INI and every
capability that changes the game's behaviour are left to you. The
capabilities with a settings file then get one question, whether to build in
Caravan's defaults for all of them, instead of one per file (answer no to
choose each file). It builds into
`build/port/caravan-<preset>` (the plain build is left alone) and, on macOS,
packages `caravan.app` and can copy it into your RO folder. Without a terminal
(answers piped on stdin) it falls back to numbered text prompts:

```sh
python3 Port/tools/caravan_wizard.py                     # questions
python3 Port/tools/caravan_wizard_gui.py                 # the same in a browser page (below)
python3 Port/tools/caravan_wizard.py --list              # the capabilities
python3 Port/tools/caravan_wizard.py --recommended --cmake-args   # only print the -D options (CI, your own configure)
python3 Port/tools/caravan_wizard.py --yes --recommended # the recommended set, no questions
python3 Port/tools/caravan_wizard.py --yes --enable clientinfo,data-ini,translate --tests
python3 Port/tools/caravan_wizard.py --yes --enable clientinfo,data-folder-first,custom-paths,service-fixes   # English data (SystemEN), langtype 12
python3 Port/tools/caravan_wizard.py --yes --all --data ~/RO   # macOS: + copy caravan.app
python3 Port/tools/caravan_wizard.py --yes --enable data-ini --data-ini-file my/DATA.INI   # DATA.INI built in
python3 Port/tools/caravan_wizard.py --yes --enable clientinfo --text-code-page 1252   # accents in the chat, any langtype
python3 Port/tools/caravan_wizard.py --yes --recommended --clientinfo-name sclientinfo.xml   # the server's own clientinfo name
python3 Port/tools/caravan_wizard.py --yes --recommended --dry-run --save my-server.json   # save a selection, build nothing
python3 Port/tools/caravan_wizard.py --yes --load my-server.json   # build it again (or without --yes: start the wizard from it)
make wizard-save SELECTION=my-server.json; make wizard-load SELECTION=my-server.json   # the same through make
python3 Port/tools/caravan_wizard.py --yes --all --custom-paths-file ~/RO/plugins/CustomPaths.toml   # your own CustomPaths.toml built in
```

`caravan_wizard_gui.py` (`make wizard-gui`) is the same wizard in a browser
page, served on 127.0.0.1 and opened for you; nothing needs installing (no
Tk). Besides the capabilities (grouped, with a filter), the settings and the
build (its output in the page, with Stop), it has:

- **a start from your last build**: the page opens with the capabilities
  and settings the default build folder (`build/port/caravan-<preset>`)
  was last built with (its `CMakeCache.txt`; "From the last build" in the
  page), so restarting the wizard and building again keeps what you ticked.
  A capability added to Caravan since then starts as recommended or not.
  Without that build it starts from the recommended set; `--load FILE`
  starts from a selection instead;

- **an editor for the built-in settings files** (the plugins' TOML files,
  DATA.INI), which checks the TOML as you type (Python 3.11+) and marks the
  line of an error. Caravan's defaults in `Port/features/defaults` open
  read-only: Save keeps your edit as your own copy, `import/<name>` (it asks
  before replacing one), and builds that in; Save as… puts it elsewhere. A
  new file (DATA.INI) is saved there too. A file in `import/` under its
  own name (`import/Auras.toml`, `import/DATA.INI`) is what the page builds
  in when no path is given, also for a restored backup that names none;
  Default picks Caravan's file instead. `import/` is a folder in the
  repository that git ignores (all but its README), so your server's
  settings stay out of commits;
- **Save backup…**: pick a folder; a zip, `caravan-backup-<date>-<time>.zip`
  (or a name you give), holds the selection (`selection.json`, the
  `--save` format) and your `import/` folder (all but its README and hidden
  files). A file the selection builds in from outside `import/` is packed
  into the zip's `import/` as well, so the backup has everything the build
  needs. A name ending in `.json` saves the selection alone, as before;
- **Restore backup…**: pick a backup zip (or a selection JSON): its
  `import/` files go into this repository's `import/`, and the page takes
  the selection, pointing at them there, so a backup restores on another
  machine or clone. If `import/` has a file with other content, it asks:
  replace it with the backup's, or keep yours. Only `selection.json` and
  `import/...` are taken from a zip (no paths outside `import/`).

Its file picker is the page's own (a browser cannot hand a file's path to a
page). Options: `--port N`, `--no-browser` (print the address),
`--load FILE`. On Windows, `Port\tools\caravan_wizard_gui.ps1` starts it
with the compiler environment loaded ("Windows prerequisites"). Keep the terminal open while you use it; Quit on the page or
Ctrl+C stops it.

A selection file (`--save`, or the wizard's last question) keeps the
capabilities and their settings (clientinfo.xml name, code page, built-in
files), not the preset or folders, so it can be shared. Built-in files beside
or below the JSON are stored relative to it:

```json
{
  "format": 1,
  "capabilities": ["clientinfo", "translate", "custom-paths", "service-fixes", "skip-eula", "skip-sso"],
  "settings": {
    "clientinfo_name": "sclientinfo.xml",
    "files": { "custom-paths": "CustomPaths.toml" }
  }
}
```

`--load` starts from it; `--enable`, `--recommended` and the setting flags add
to it, `--all` / `--none` replace it.

Or set the options yourself: `cmake --preset linux-gcc -DCARAVAN_DATA_INI=ON`.
The client logs what it was built with: `Caravan capabilities: ...`.

## Running

```sh
build/port/windows-msvc/bin/caravan.exe --data <RO folder> [--frames N]
build/port/linux-gcc/bin/caravan --data <RO folder> [--frames N]
build/port/macos-clang/bin/caravan --data <RO folder> [--frames N]
```

Log in to a server with the launcher arguments the client expects,
`-t:<password> <account> <sex> <server name>`, and point the official server
names at it with `--server` (default 127.0.0.1):

```sh
caravan --data <RO folder> --server 127.0.0.1 -t:pass account M "Server name"
# Linux under WSL, rAthena on the Windows host (the host's address on the
# WSL network: `ip route show default`):
caravan --data <RO folder> --server 172.26.160.1 -t:pass account M "Server name"
```

rAthena must announce an address the client can reach: `char_ip` / `map_ip`
in `conf/import/char_conf.txt` / `map_conf.txt`. For the WSL case use the
host's WSL address; Windows clients can reach it too.

Guild emblems and the other web services need rAthena's `web-server` running
(port 8888) and `use_web_auth_token: yes` in the login server's
configuration; `--web-server` points the client at it when it is not on the
`--server` host.

**Use a copy of your RO folder.** Like the original, the client writes to its
data folder: it can compact `data.grf` at start (`CGPakUpdate`), and it creates
`savedata/`, `Replay/`, `memo/` and the port's settings file
`rodecomp-registry.txt` (the client's registry settings; the real registry is
not touched).

| Option | Meaning |
|---|---|
| `--data DIR` | the RO data folder (default: the current directory) |
| `--server HOST` | the server (default 127.0.0.1); the client's built-in official server names resolve to it, the port never contacts official servers |
| `--web-server HOST[:PORT]` | where the client's web requests go (guild emblems, saved settings): rAthena's `web-server`; default the `--server` host on port 8888. Every web request goes there, whatever address the client's data names |
| `--frames N` | close the client after N frames, and answer message boxes with their default button (smoke tests) |
| `--help` | usage |

| Environment variable | Meaning |
|---|---|
| `RODECOMP_DATA_DIR` | same as `--data` |
| `RODECOMP_SERVER` | same as `--server` |
| `RODECOMP_WEB_SERVER` | same as `--web-server` |
| `RODECOMP_HIDPI` | `1`: on Retina/HiDPI screens, one client pixel is one physical pixel (sharper, but the UI is drawn at half size on a 2x screen); default: one client pixel per window point, scaled at present |
| `RODECOMP_NO_DIALOGS=1` | log message boxes instead of showing them |
| `RODECOMP_REGISTRY_FILE` | another location for `rodecomp-registry.txt` |
| `RODECOMP_CODEPAGE` | the client's ANSI code page on Linux (default 949, Korean) |
| `RODECOMP_HEADLESS=1` | render without a window (Linux also does so when SDL has no video driver) |
| `RODECOMP_LOG=debug` | verbose logging |
| `RODECOMP_AUDIO` | `0` / `off`: no audio device, sounds are silent; `null`: miniaudio's null backend (no output, real timing; tests) |
| `RODECOMP_HEAP_CHECK=1` | Windows: validate the heap at Lua loads and message boxes (debugging) |
| `RODECOMP_VK_VALIDATION=1` | enable the Khronos validation layer (errors are logged and counted) |
| `RODECOMP_SCREENSHOT=file.png` | write the back buffer of frame `RODECOMP_SCREENSHOT_FRAME` (default 60) |
| `SDL_VULKAN_LIBRARY` | macOS: the Vulkan library to load (default: `caravan.app`'s MoltenVK, else the Khronos loader in `/usr/local/lib` or Homebrew, else MoltenVK) |
| `RODECOMP_INPUT_SCRIPT` | scripted input, e.g. `200:click 585 584;260:key 13;300:text abc` (debugging; `click` moves the real cursor on Windows) |

Logging in (Korean client): the account and password go on the command line
like the official launcher passes them, `-t:<password> <account> <sex> <server>`;
for the local rAthena (`scripts/rathena`): `caravan --data <RO folder> -t:tester tester M Local`.
That folder's `Makefile` wraps its Docker Compose commands (`make up`, `make logs
SERVICE=web`, `make down`, ...; `make` lists them). It runs rAthena's web server on
port 8888 too (guild emblems); a database created before the web server was added
needs `make web-sql` once for its tables.

Exit codes of `caravan`: the client's own exit code (0 normally), 3 when the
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
  client/            the decompiled client as CMake targets; caravan; per-unit linkage files
  compat/            PortPrelude.h, MSVC keyword / CRT shims, Linux stand-ins for Windows SDK headers,
                     the Linux / macOS Win32 layer (linux/impl), registry store, crypto, Windows import overrides;
                     arm64/ (SSE intrinsics on NEON, sse2neon), darwin/ (headers macOS lacks)
  platform/          SDL3 window, logging (PORT_TODO)
  render/d3d9/       Direct3D 9 (the interfaces the client uses) on Vulkan, fixed-function shaders, D3DX
  render/vulkan/     instance, device selection, swapchain, frame loop
  render/shadow/     port version of Render/DX7/RenderSystemDX7.h (DX7 requests use Direct3D 9)
  app/               caravan's main() and data folder switch; port_vkclear
  stubs/             inert stand-ins (security, Bink, services, libcurl)
  media/             ijl15 on stb_image
  audio/             Miles Sound System API (MilesApi.cpp, with the client glue) on a mixer over miniaudio
  media/granny/      Granny2 runtime: .gr2 container, Oodle0, wavelet textures, animation,
                     skinning, and the granny2.dll API the client imports
  net/               ServerRedirect (official server names -> --server or clientinfo.xml's server),
                     HttpClient (the client's web requests -> --web-server)
  features/          optional capabilities (CARAVAN_* options) and the hook points Source/ calls
  tests/             unit tests and headless GPU tests
  tools/             caravan_wizard.py (build with capabilities), generators, census scripts, port_grf_probe,
                     port_gr2_probe, macos/ (caravan.app packing)
```

Folders from the full plan (`video/`, `text/`, `config/`, `setup/`)
are added by the phase that first needs them.

Port code is ordinary, commented C++20. The no-comments and annotation rules of
`CODING_RULES.md` apply only to `Source/`.
