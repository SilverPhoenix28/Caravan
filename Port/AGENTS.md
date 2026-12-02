# Working on Caravan (Port/)

**Before you change anything under `Port/`, read [`docs/AGENTS.md`](../docs/AGENTS.md).**
It is the contributor guide for Caravan: hard rules, build and test commands,
debugging lessons, and commit and pull request conventions.

Also see [`docs/README.md`](../docs/README.md) (building, running, options),
[`docs/STATUS.md`](../docs/STATUS.md) (what to work on next) and
[`docs/NOTES.md`](../docs/NOTES.md) (design decisions and findings; search it
before debugging).

The hard rules, in short (the guide explains each):

1. The matching x86 build stays byte-identical; prove it after any edit under
   `Source/` or `ThirdParty/`.
2. `Source/` edits are minimal, layout-neutral on x86 and follow
   `CODING_RULES.md` (no comments, no new strings, keep annotations).
3. No anti-cheat, protector or DRM code; only inert stand-ins.
4. Never contact official servers; keep `net/ServerRedirect` wired.
5. No proprietary binaries or game data in the repository.
6. Port code is ordinary, commented C++20.
