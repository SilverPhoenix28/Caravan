<p align="center">
  <img src="docs/banner.jpg" alt="rodecomp" width="720">
</p>

<p align="center"><b>A matching decompilation of the Ragnarok Online client.</b></p>

## How to Build

```sh
python scripts/exe/gen_ide.py      # optional: generate build/Ragexe.sln and the editor compilation database
python scripts/exe/build_exe.py    # or build the .sln -> build/exe/Ragexe.exe
```

## Portable client (Windows x64 / Linux, Vulkan)

[`Port/`](Port/README.md) builds the decompiled client as a 64-bit Windows and
Linux program with a Vulkan renderer, for private servers such as rAthena. It
does not change the matching build. See [`Port/README.md`](Port/README.md),
[`Port/STATUS.md`](Port/STATUS.md) (milestones, what is next) and
[`Port/AGENTS.md`](Port/AGENTS.md) (how to contribute to the port).
