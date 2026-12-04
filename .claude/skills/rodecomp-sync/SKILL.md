---
name: rodecomp-sync
description: Sync Caravan's Source/ with the latest upstream rodecomp/main (merge with the right base, re-apply the port's 64-bit / Linux edits, build, test, document), then commit, push and open the pull request. Use when asked to "sync with rodecomp", "merge upstream rodecomp" or "update the decompilation".
---

# Sync with rodecomp

AGENTS.md, "Syncing with rodecomp", is the source of truth; read it first. This
skill is the runbook for doing the whole sync end to end, including the commit
and the pull request. Paths below are relative to the repository root.

Scratch files (conflict helper, PR body, logs) go in the session scratchpad,
never in the repository.

## 1. Prepare

```sh
git status --short                      # must be clean; stop and ask if not
git remote get-url rodecomp || git remote add rodecomp git@github.com:rodecomp/rodecomp.git
git fetch rodecomp main
git fetch origin main && git checkout main && git merge --ff-only origin/main
up=$(git rev-parse --short=9 rodecomp/main)
git log --oneline <last synced sha>..rodecomp/main | wc -l   # nothing new: stop and say so
git checkout -b port/rodecomp-sync-$up main
```

Git identity: if `git config user.email` is empty, do not invent one and do not
use the user's personal email. Use the GitHub account `gh api user` reports
with the address its earlier commits on `main` used (`git log --format='%an <%ae>'
--author=<login> -1`), passed per command through `GIT_AUTHOR_NAME`,
`GIT_AUTHOR_EMAIL`, `GIT_COMMITTER_NAME`, `GIT_COMMITTER_EMAIL` (also needed for
`git merge`, even with `--no-commit`). Do not write it into git config. If
there is no such account, ask the user.

## 2. Merge with the real merge base

```sh
last=$(git log -1 --format=%H --grep='^Port (source): merge rodecomp/main up to' main)
sha=$(git rev-parse <short sha from that commit's subject>)
git replace --graft $last $last^ $sha
test "$(git merge-base HEAD rodecomp/main)" = "$sha"       # else stop: wrong base
git merge --no-commit --no-edit rodecomp/main
```

Keep the graft until the merge commit exists (step 6), then remove it.

## 3. Resolve conflicts

Rule: take upstream's code and apply the port edit to it again; never keep the
port's old copy of a function upstream rewrote. The port edits you will meet
are listed in AGENTS.md (step 4). Cases seen so far:

- **`reinterpret_cast<int>(ptr)`** in a `SendMsg` / message argument: upstream's
  code with `reinterpret_cast<std::intptr_t>(ptr)`.
- **Port side is an `#if !defined(RODECOMP_PORT)` block around
  `template __declspec(noinline) ...` instantiations, upstream side empty**:
  upstream moved them into `Source/Linkage/<unit>.h` preludes, which the port
  does not compile. Take upstream's (empty) side. Confirm with
  `git diff HEAD -- Source/Linkage`.
- x86-only layout `static_assert`s go inside `#if defined(_WIN32) && !defined(_WIN64)`.
- Capability hook points (`Port/features/CaravanHooks.h` calls) stay in their
  `#if defined(RODECOMP_PORT)` blocks on top of upstream's code.

Resolve by editing the conflict blocks, not with `git checkout --theirs/--ours`
on the whole file: that drops port edits elsewhere in the file. For hunks
where upstream's side is right as is, a small script that replaces each
`<<<<<<< HEAD ... ======= (theirs) >>>>>>> rodecomp/main` block with the
`theirs` text is fine; write it to the scratchpad as a file (not inline
Python: escapes get mangled), then fix the remaining hunks by hand.

If the conflicts look far larger than the port's edits, the base is wrong:
`git merge --abort` and redo step 2 (AGENTS.md step 3 has the per-file
`git merge-file` fallback).

## 4. Check the new upstream code

Clean merges bring the same patterns with no conflict:

```sh
git grep -n '<<<<<<<\|>>>>>>>' -- Source ThirdParty         # nothing
git grep -n 'reinterpret_cast<int>(' -- Source               # nothing
git diff <old sha> MERGE_HEAD -- Source ':!Source/Linkage' | grep '^+' \
  | grep -n 'static_assert(sizeof\|static_assert(offsetof\|template __declspec\|std::_[A-Z]'
git diff HEAD -- Source ':!Source/Linkage' | grep '^+#include "Linkage'
```

- A new `static_assert(sizeof...)`: does it hold on LP64 / LLP64? (packed,
  fixed-width members: yes; pointers, `long`, vtables: guard it as above.)
- A new header that names MSVC STL internals (`std::_Tree_node`, `_Mybase`,
  `_List_val`, ...) and is included unconditionally: guard the `#include` with
  `#if !defined(RODECOMP_PORT)` when every use is already guarded.
- A new direct `#include "Linkage/..."` in a game unit: check it builds with
  libstdc++ and libc++ (`Port/client/linkage/PortLinkage.cpp` explains one).

Every `Source/` edit must compile to the same x86 code (AGENTS.md hard rule 2):
no comments, no new string literals, annotations kept.

## 5. Build and test

```sh
cmake --preset linux-gcc   && cmake --build --preset linux-gcc   && ctest --preset linux-gcc
cmake --preset linux-clang && cmake --build --preset linux-clang && ctest --preset linux-clang
```

On Windows add `windows-msvc`, on macOS `macos-clang`. Builds take minutes:
run them in the background and wait for the notification. Grep the log for
`FAILED`, `error:` and `undefined reference` (the locale may translate the
linker's messages, e.g. `referência não definida`).

Typical link failure: upstream made a function `inline` (or `__forceinline`)
in one unit while other units call it through a plain declaration. MSVC
keeps an out-of-line copy; GCC / Clang do not. Fix it in `Port/`, not in
`Source/`: add a replacement unit `Port/client/linkage/<Unit>.cpp` that
`#include`s the original `.cpp` and takes the function's address in a
`volatile` global with external linkage, and register the pair in
`RODECOMP_PORT_REPLACED` (`Port/sources.cmake`). Examples:
`client/linkage/UIChooseSellBuyWnd.cpp`, `client/linkage/MiniPartyPlacement.cpp`.
Port files are ordinary commented C++: explain why in the file header.

The x64 audit build (`-DRODECOMP_PORT_X64_AUDIT=ON`, MSVC) lists new
narrowings; run it when on Windows.

## 6. Matching build

The baseline is `Ragexe.exe` built from `MERGE_HEAD` (a worktree of the
upstream commit), compared with a clean build of the merged tree:

```sh
git worktree add <scratch>/upstream MERGE_HEAD
(cd <scratch>/upstream && python scripts/exe/build_exe.py) && cp <scratch>/upstream/build/exe/Ragexe.exe <scratch>/baseline.exe
rm -rf build/exe && RODECOMP_OBJECT_CACHE=off python scripts/exe/build_exe.py
python Port/tools/compare_exe.py build/exe/Ragexe.exe <scratch>/baseline.exe
```

It needs the MSVC v142 (14.29) + Windows SDK 10.0.19041 toolchain
(`--toolchain`, `RODECOMP_TOOLCHAIN`, `.td/config.json`, or Visual Studio; wine
elsewhere). If none is available, do not fake it: say so, leave the PR's
matching-build box unticked and list it under "Not done". The PR cannot merge
until someone posts `MATCHING BUILD UNCHANGED`.

## 7. Document

Add a NOTES.md section `## rodecomp sync up to <short sha> (<date>)` with what
needed a port edit and why (skip it when nothing did). Update STATUS.md only
if an item changed state.

## 8. Commit, push, pull request

Commit the merge (it must stay a merge commit with `rodecomp/main` as second
parent) using the AGENTS.md message pattern:

```
Port (source): merge rodecomp/main up to <short sha>

Brings in <N> upstream commits (<old short sha>..<short sha>).

Conflicts that needed a port edit again:
- <file>: <what and why>
Port fixes for new upstream code:
- <file>: <what and why>
Documented in docs/NOTES.md, "rodecomp sync up to <short sha>".

Checked: <presets built + ctest>
Matching build: <unchanged (clean build_exe.py + compare_exe.py) | not run: <reason>>

<attribution trailers>
```

Then:

```sh
git replace -d $last                         # remove the graft; never push refs/replace
git push -u origin port/rodecomp-sync-$up
cp .github/pull_request_template.md <scratch>/pr-body.md   # fill in every section
gh pr create --base main --title "Port (source): merge rodecomp/main up to $up" --body-file <scratch>/pr-body.md
```

PR body: fill every template section, delete the placeholder comments and
lines that do not apply, tick only checks that actually ran, paste the
`compare_exe.py` output when there is one, and end with the attribution line.
Remind the user that the squash commit on `main` must keep the subject
`Port (source): merge rodecomp/main up to <short sha>` (the next sync reads
it). Never merge the PR yourself.

## Report

Tell the user: upstream range and commit count, each conflict and how it was
resolved, port fixes, builds and tests run, the matching-build result (or why
it was not run), and the PR URL.
