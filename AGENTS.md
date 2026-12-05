# Working on Caravan (guide for agents and people)

Caravan is the project's main focus: the 64-bit Windows / Linux / macOS
(Apple Silicon, phase 8) build of the decompiled client with a Vulkan
renderer, under `Port/`. This file is the guide for that work.

`Source/` is the decompiled client from rodecomp, the matching
decompilation Caravan builds on. Before you edit anything under `Source/`,
read [`CODING_RULES.md`](CODING_RULES.md) and hard rules 1 and 2 below.

Start with:

- [`docs/README.md`](docs/README.md): building, running, options, layout.
- [`docs/STATUS.md`](docs/STATUS.md): milestones, **Upcoming** (what to do next),
  backlog and open items.
- [`docs/NOTES.md`](docs/NOTES.md): design decisions and everything each phase found.
  Search it before you debug something; the cause may already be written down.

In this file and in `docs/`, bare file paths are relative to `Port/` unless
they start with a top-level folder (`Source/`, `scripts/`, `docs/`, ...), and
`README.md`, `STATUS.md` and `NOTES.md` mean the files in `docs/`.

## Hard rules

1. **The matching build stays byte-identical.** The x86 `Ragexe.exe` built by
   `scripts/exe/build_exe.py` must not change because of the port. After any
   edit under `Source/` or `ThirdParty/`, prove it (see "Proving the
   matching build" below) and say so in your commit message. A change that
   alters the matching build is not mergeable, however small.
2. **`Source/` edits are minimal and layout-neutral on x86.** Prefer fixing
   things in `Port/`. Edit `Source/` only when the decompiled code is wrong
   for 64-bit or for Linux, and only in ways that compile to the same x86
   code: `int` -> `std::intptr_t` where a pointer is stored, a 4-byte
   placeholder -> `void*` where it stands for a pointer. `Source/` follows
   `CODING_RULES.md`: **no comments** except the annotations, no new string
   literals, keep every `// OFFSET:` / `// FUNCTION:` annotation.
   The one other kind of `Source/` (or `ThirdParty/`) edit is a **capability
   hook point**: a call into `Port/features/CaravanHooks.h` inside
   `#if defined(RODECOMP_PORT)` (see docs/NOTES.md, "Capabilities and the
   build wizard"). Keep them few, one call each, and add a new one only when
   no existing hook point fits.
3. **No anti-cheat, protector or DRM code** in the port. Such components
   exist only as inert stand-ins (`stubs/SecurityStubs.cpp`).
   Do not implement them, and do not reimplement or bypass server-side
   protections.
4. **Never contact official servers.** The Korean client hardcodes Gravity's
   account server. `net/ServerRedirect` maps every official name to
   `--server` (default 127.0.0.1) on every platform; keep it wired. Before you
   drive a login with scripted input, read the network path first.
5. **No proprietary binaries or game data in the repository**: no Miles,
   Bink, Granny, D3DX or GDI+ redistributables, no GRF, no client files,
   screenshots of private data only when needed. Bring your own RO folder.
6. **Port code is ordinary, commented C++20.** Explain why, not what. Keep
   files focused, and credit outside sources in the file header with their
   licence (example: `media/granny/*`, written from granny-ro-js, MIT).

## Build, run, test

Windows (from an x64 Native Tools prompt, or after `vcvars64.bat`):

```sh
cmake --preset windows-msvc
cmake --build --preset windows-msvc
ctest --preset windows-msvc
```

`windows-clang-cl` is the same with Visual Studio's "C++ Clang Compiler for
Windows" component; CI builds both. Prerequisites and loading the compiler
environment into PowerShell: README.md, "Windows prerequisites".

Linux (also works in WSL): `cmake --preset linux-gcc` (or `linux-clang`), then
the same build and ctest commands. Packages: see `.github/workflows/port.yml`.

macOS (Apple Silicon; Intel: `macos-clang-x64`): `cmake --preset macos-clang`, the same build and ctest
commands; `--target caravan_app` packs `bin/caravan.app`. Homebrew packages:
`cmake ninja freetype fontconfig molten-vk vulkan-loader` (README).

On macOS / Linux, the top-level `Makefile` wraps these and the commands
below (`make` lists the targets, `make -n <target>` shows what one runs; see
README.md, "Make shortcuts"). Keep it a thin wrapper: when a documented
command changes, change its target too.

Run against a server (rAthena), with a **copy** of the RO folder:

```sh
caravan --data <RO folder> --server <host> -t:<password> <account> <M|F> "<server name>"
```

Unattended runs (smoke tests, screenshots):

| Variable / option | Use |
|---|---|
| `--frames N` | close after N frames; message boxes are logged, not shown |
| `RODECOMP_SCREENSHOT=out.png`, `RODECOMP_SCREENSHOT_FRAME=2200,2235` | PNG of those frames (later ones as `out.png.<frame>.png`) |
| `RODECOMP_INPUT_SCRIPT="200:key 13;260:click 585 584;300:text hello"` | scripted input per frame (with the SSO arguments, `200:key 13;920:key 13;1320:key 13` goes from the age dialog into the map) |
| `RODECOMP_HEADLESS=1` | no window (lavapipe in CI) |
| `RODECOMP_VK_VALIDATION=1` / `--validation` | Vulkan validation layers |
| `RODECOMP_NO_DIALOGS=1` | log message boxes |
| `RODECOMP_LOG=debug` | verbose port logs |
| `RODECOMP_AUDIO=null` / `0` | no sound output for unattended runs (`null` keeps real timing) |

Tools: `port_grf_probe` (read and save GRF entries, `RODECOMP_PROBE_OUT`),
`port_gr2_probe` (dump `.gr2` files: `--summary`, `--textures DIR`).

Debugging crashes: on Windows `cdb` (Windows SDK) with `-c ".lines -e;g;kpn"`
gives a symbolised stack; on Linux `gdb` and an ASan build; on macOS the
crash report in `~/Library/Logs/DiagnosticReports/caravan-*.ips` (symbolised
JSON), or `lldb`. Races: `-DRODECOMP_PORT_TSAN=ON` (separate build tree). Do not run scripted
input on someone's desktop without asking: `click` moves the real cursor.

## Proving the matching build

```sh
# before your change (clean tree), once:
python scripts/exe/build_exe.py && cp build/exe/Ragexe.exe <baseline>/Ragexe.exe
# after your change, a full clean build:
rm -rf build/exe && RODECOMP_OBJECT_CACHE=off python scripts/exe/build_exe.py
python Port/tools/compare_exe.py build/exe/Ragexe.exe <baseline>/Ragexe.exe
```

`MATCHING BUILD UNCHANGED` (only debug metadata differs) is the bar. The
object cache and the build's header dependency tracking are not reliable for
this (NOTES.md), hence the clean rebuild.

## Syncing with rodecomp

`Source/` follows the upstream decompilation (remote `rodecomp`,
`git@github.com:rodecomp/rodecomp.git`, branch `main`). A sync brings in
upstream's new decompiled code, then the port's 64-bit / Linux edits must
still be applied on top of it.

1. `git fetch rodecomp`, then branch from `main` as
   `port/rodecomp-sync-<short sha of rodecomp/main>` (see "Branches").
   Never rebase or cherry-pick upstream commits.
2. **Give git the real merge base before you merge.** Sync PRs are
   squash-merged like every other PR, so `main` has no link to upstream and
   `git merge` would pick a stale base. It then conflicts on code that is
   already in `main` (the sync after #13 used 41343cfaa instead of
   5f7cc023b and got 22 conflicted files). The squash subject of the last
   sync names the upstream commit (`merge rodecomp/main up to <sha>`); add
   that commit as a second parent of the squash commit with a local graft:

   ```sh
   last=$(git log -1 --format=%H --grep='^Port (source): merge rodecomp/main up to' main)
   sha=<upstream sha from that subject>
   git replace --graft $last $last^ $sha
   git merge-base HEAD rodecomp/main     # must print $sha
   git merge rodecomp/main
   # resolve, commit, then remove the graft:
   git replace -d $last
   ```

   The graft lives only in `.git/refs/replace`. Do not push it, and do not
   rewrite `main`'s history instead. Git warns that the GPG signature is
   dropped; that applies only to the local replacement object.
3. **If a merge already started with the wrong base** (the conflicts look
   larger than the port's edits, or a hunk pairs unrelated code), either
   `git merge --abort` and do step 2, or redo the 3-way merge per
   conflicted file with the last synced upstream commit as the base:

   ```sh
   git show HEAD:$f > ours; git show <last synced sha>:$f > base
   git show MERGE_HEAD:$f > theirs
   git merge-file --diff3 -L ours -L base -L theirs ours base theirs   # result in ours
   ```

   What is left is a real conflict between upstream and a port edit. Then
   check that every file changed on only one side since that commit matches
   that side's version exactly.
4. **Rule for each conflict: take upstream's code and apply the port edit
   to it again.** Never keep the port's old copy of a function upstream
   rewrote. The port edits you will see:
   - `reinterpret_cast<int>(ptr)` -> `reinterpret_cast<std::intptr_t>(ptr)`
     (message arguments, `SendMsg`, `SendNotice`), and `static_cast<int>(...)`
     where an `intptr_t` argument goes back into an `int` field;
   - layout `static_assert`s that only hold on x86 inside
     `#if defined(_WIN32) && !defined(_WIN64)`;
   - code that uses MSVC STL internals (`_Mybase`, `_Tree`, `_Tree_node`,
     `_Alloc_construct_ptr`, explicit `template __declspec(noinline) ...`
     instantiations) inside `#if !defined(RODECOMP_PORT)`;
   - capability hook points (`Port/features/CaravanHooks.h`) in their
     `#if defined(RODECOMP_PORT)` blocks.
5. **Check new upstream code too.** Clean merges bring in the same patterns
   with no conflict: `git grep -n 'reinterpret_cast<int>(' -- Source` should
   find nothing, and look at new `static_assert(sizeof...)` and STL-internal
   instantiations. Run the x64 audit build (`-DRODECOMP_PORT_X64_AUDIT=ON`)
   for new narrowings, and build with every compiler CI uses. Upstream
   relies on MSVC behaviour that other compilers lack (example: sized
   `operator delete` on Clang < 19, NOTES.md, "CI: clang jobs").
6. **Matching build:** the baseline is the `Ragexe.exe` built from the
   upstream commit you merged (`MERGE_HEAD`), not from `main`, because
   upstream's own changes alter the exe. The merged tree must give that
   exe byte for byte (`compare_exe.py`); any difference comes from a port
   edit and must be fixed.
7. Commit and PR subject: `Port (source): merge rodecomp/main up to <short sha>`.
   **The squash commit on `main` must keep that subject**, with the sha:
   it is the only record of what was synced, and step 2 of the next sync
   reads it. In the body, list the conflicts that needed a port edit again
   and the `compare_exe.py` result.

## Lessons that cost time (read before debugging)

- **64-bit truncation** is the main source of crashes in game. The original
  stores pointers in `int` and message arguments; the audit build
  (`-DRODECOMP_PORT_X64_AUDIT=ON`, MSVC C4244 / C4267) lists every narrowing.
  Also look for structs that mirror a class with a vtable through a 4-byte
  placeholder (`ActorHitInfo` hid the normal-attack damage).
- **MSVC-only behaviour on Linux**: `%I64d` in printf formats (translated in
  `compat/msvc/MsvcCrt.h`), 4-byte `wchar_t` (`_malloca` sizes), `long` is
  8 bytes, case-insensitive paths with backslashes and CP949 names
  (`compat/linux/impl/HostPath.cpp`), trailing spaces in file names.
- **GCC/Clang optimise away MSVC assumptions**: keep
  `-fno-delete-null-pointer-checks -fno-strict-aliasing -fwrapv`
  `-fno-aggressive-loop-optimizations` (client/CMakeLists.txt explains each).
- **Static destruction order**: the client's globals are destroyed after port
  statics; registries the client may touch at exit are leaked on purpose, and
  global mutexes are `PORT_NO_DESTROY` (libc++ throws on a destroyed mutex).
- **macOS / Mach-O** (NOTES.md, "Phase 8"): `init_priority` is ignored and
  initializers run in link order, so code that must run before the client's
  global constructors lives in `libcaravan_launch.dylib`; libc interposition
  needs dyld's `__interpose` in that dylib; the Apple arm64 C++ ABI moves the
  vtable when a key function is defined inline; Apple's iconv rejects
  `WCHAR_T` for CP949; the volume is case-insensitive (a header named like a
  system header shadows it).
- **Vulkan**: the client splits a frame into many render passes; the backend
  needs its barrier between them (NOTES.md, phase 6). Validate with layers on
  Linux / lavapipe when you touch `render/`.
- **Shell editing pitfalls**: heredocs and inline Python mangle `\n`, `\\`
  and `\0` escapes in C++ sources. Use an editor tool or a script file, and
  build right after.
- Line endings: files are committed with LF (`.gitattributes`); CRLF
  warnings on Windows are harmless.

## How to take work

1. Pick an item from STATUS.md "Upcoming" (in order) or the backlog. If you
   are one of several agents, tell the others which item you took.
2. Read the NOTES.md sections it touches and the client code involved
   (`Source/`), then plan the smallest change in `Port/`.
3. Build Windows and Linux; run the tests; for runtime changes, check in game
   (screenshots via the variables above) or ask the user to.
4. Update STATUS.md (item state) and NOTES.md (what you found, why the fix is
   right). A fix without its explanation will be rediscovered the hard way.
5. Commit only when asked, following "Commits and pull requests" below.

## Commits and pull requests

### Branches

- `main` is always buildable on Windows and Linux. Do not push to it
  directly; work on a branch and open a pull request.
- Branch names: `port/<phase>-<topic>`, e.g. `port/p7-audio`,
  `port/p8-moltenvk-fans`, `port/fix-hp-bar-format`. One topic per branch.
- rodecomp syncs: `port/rodecomp-sync-<short sha>`, where `<short sha>` is
  the upstream `rodecomp/main` commit being merged (e.g.
  `port/rodecomp-sync-2040d3641`). One sync per branch. Delete the branch
  after the merge; the next sync starts a new one from `main`.

### Commit messages

```
Port (<area>[, <platform>]): <what changed, imperative, <= 72 chars>

<Why: the symptom or the goal, and the cause when it is a fix.>
<How: the approach, and anything a reviewer could find surprising.>
<Where it is documented: NOTES.md section, STATUS.md item.>

Checked: <builds run (windows-msvc, linux-gcc, ...), tests, in-game check>
Matching build: unchanged (clean build_exe.py + compare_exe.py)   <- only if Source/ or ThirdParty/ changed
```

- **Subject**: `Port (<area>): ...`. Areas: `render`, `granny`, `audio`,
  `net`, `compat`, `linux`, `macos`, `windows`, `build`, `ci`, `tools`,
  `docs`, `source` (edits under `Source/` for the port). Add the platform when
  the change only affects one: `Port (compat, Linux): ...`.
  Examples from history: `Port (Linux): translate MSVC printf size prefixes`,
  `Port docs: milestones, upcoming work, contributor guide`.
- Imperative mood ("fix", "add", "translate"), no trailing period. The body
  wraps at 72 columns and explains *why*; the diff already shows *what*.
- One logical change per commit. A fix and the refactor it needed are two
  commits; a fix and its NOTES.md entry are one.
- AI agents add their trailers (e.g. `Co-Authored-By:`) after a blank line at
  the end. Never put credentials, tokens, server addresses or
  personal email addresses in a commit.
- Do not commit generated or local files: build output, `__pycache__`,
  `rodecomp-registry.txt`, screenshots, logs, game data.

### Pull requests

Title: the same pattern as the commit subject. Description: GitHub fills it
from [`.github/pull_request_template.md`](.github/pull_request_template.md)
(What, Why / cause, How it was checked, Docs, Not done / follow-ups). Keep
its sections and tick only the checks you actually ran. When you open a PR
from the command line, copy the template, fill it in, then pass the copy:

```sh
cp .github/pull_request_template.md <scratch>/pr-body.md   # fill in every section
gh pr create --title "Port (<area>): ..." --body-file <scratch>/pr-body.md
```

Delete the template's placeholder comments and the lines that do not apply;
AI agents end the description with their attribution line.

Rules for merging:

- CI (`.github/workflows/port.yml`) green on every platform job.
- Any `Source/` or `ThirdParty/` change carries the compare_exe.py output
  showing `MATCHING BUILD UNCHANGED`; without it the PR does not merge.
- Squash-merge single-topic PRs; keep separate commits when they are separate
  logical steps. The merge commit subject follows the commit pattern (for
  rodecomp syncs it must keep the upstream sha, see "Syncing with rodecomp").
- A PR touching the hard rules above (security stubs, server redirect, new
  third-party code or its licence) needs the maintainer's explicit review.
