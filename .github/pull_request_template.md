<!--
Title: the same pattern as the commit subject, e.g. "Port (audio): ...".
See Port/AGENTS.md, "Commits and pull requests". Remove lines that do not apply.
-->

## What

<!-- One paragraph: the change and the problem it solves. -->

## Why / cause

<!-- For fixes: the root cause; link the Port/NOTES.md section. -->

## How it was checked

- [ ] windows-msvc build + ctest
- [ ] linux-gcc build + ctest (linux-clang / macos-clang when touched)
- [ ] in game: <!-- what was tested: map, actions; screenshots if visual -->
- [ ] Vulkan validation (when `Port/render/` changed)
- [ ] matching build unchanged (when `Source/` or `ThirdParty/` changed): compare_exe.py output below

<!-- Only when Source/ or ThirdParty/ changed:
```
<compare_exe.py output, ending in MATCHING BUILD UNCHANGED>
```
-->

## Docs

- [ ] Port/STATUS.md updated (item state)
- [ ] Port/NOTES.md updated (findings, decisions)

## Not done / follow-ups

<!-- Anything left open, with the Port/STATUS.md item it belongs to. -->
