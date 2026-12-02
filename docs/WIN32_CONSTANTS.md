# Win32 constants generator

The generator lives in `Port/tools/win32_constants/`.

`Port/compat/linux/win32/Win32Constants.h` holds the values of the Win32 /
Direct3D constants that the port's `Source/` units use (`WM_*`, `VK_*`,
`MB_*`, charsets, `D3DTOP_*`, error codes, ...). The values are taken from the
mingw-w64 headers (public domain), so nothing is typed from memory.

Regenerate it when `Source/` starts using a constant the Linux build reports as
undeclared:

```sh
# 1. Get the mingw-w64 headers (reference data only; nothing is compiled).
curl -sL -o mingw.tar.bz2 \
  "https://sourceforge.net/projects/mingw-w64/files/mingw-w64/mingw-w64-release/mingw-w64-v12.0.0.tar.bz2/download"
tar -xjf mingw.tar.bz2 --wildcards '*/mingw-w64-headers/include/*'
MINGW=mingw-w64-v12.0.0/mingw-w64-headers/include

# 2. From the repository root:
python Port/tools/win32_constants/win32_surface.py . $MINGW surface.json
python Port/tools/win32_constants/extract_constants.py surface.json $MINGW constants_raw.h \
       Port/tools/win32_constants/extra_constants.txt
python Port/tools/win32_constants/make_constants_header.py constants_raw.h \
       Port/compat/linux/win32/Win32Constants.h
```

- `win32_surface.py` lists the identifiers the port's units use that mingw
  defines (the "Win32 surface", see [`NOTES.md`](NOTES.md)).
- `extract_constants.py` resolves their values, plus every name in
  `extra_constants.txt`: names the token scan misses (used only in headers it
  skips, e.g. `WAIT_TIMEOUT`), and a few values mingw lacks are set by hand in
  the compat headers instead (the t2embed `E_*` codes come from the Windows SDK).
- `make_constants_header.py` writes the header, dropping names that Linux system
  headers own (socket constants) or that the hand-written compat headers define.

Add a name to `extra_constants.txt` when the compiler reports it missing.
