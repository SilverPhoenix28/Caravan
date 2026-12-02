"""Extract the values of the Win32/D3D constants the port needs from the
mingw-w64 headers, resolving simple references between them.

Usage: extract_constants.py <win32_surface.json> <mingw include dir> <out.h>
"""
import json
import re
import sys
from pathlib import Path

surface = json.loads(Path(sys.argv[1]).read_text())
mingw = Path(sys.argv[2])
out = Path(sys.argv[3])

CORE = {"winuser.h", "wingdi.h", "winbase.h", "winnt.h", "minwindef.h", "fileapi.h", "imm.h", "wincrypt.h",
        "bcrypt.h", "winsock.h", "winsock2.h", "processthreadsapi.h", "synchapi.h", "memoryapi.h", "winreg.h",
        "winnls.h", "shellapi.h", "winerror.h", "timeapi.h", "mmsystem.h", "ntdef.h", "minwinbase.h",
        "t2embapi.h", "tlhelp32.h", "handleapi.h", "d3d9.h", "d3d.h", "d3dtypes.h", "d3d9types.h", "d3d8types.h",
        "winsvc.h", "sysinfoapi.h", "libloaderapi.h", "windef.h", "mmsyscom.h", "inaddr.h", "ws2def.h",
        "winbase.h", "errhandlingapi.h", "synchapi.h", "mmiscapi2.h", "timezoneapi.h", "t2embapi.h"}

# Every simple #define in the core headers: NAME -> value text.
defines = {}
DEFINE = re.compile(r"^\s*#\s*define\s+(\w+)[ \t]+([^\n]*?)\s*(?://.*|/\*.*)?$", re.M)
for name in CORE:
    for header in mingw.rglob(name):
        text = re.sub(r"\\\n", " ", header.read_text(encoding="latin-1"))
        for match in DEFINE.finditer(text):
            defines.setdefault(match.group(1), match.group(2).strip())

# Enumerators of the D3D enums (D3DTOP_*, D3DTA_* are #defines; D3DTSS_*/D3DPT_*/D3DFMT_* are enums).
enums = {}
for name in ("d3d9types.h",):
    for header in mingw.rglob(name):
        text = header.read_text(encoding="latin-1")
        for body in re.findall(r"typedef\s+enum\s+\w*\s*{(.*?)}", text, re.S):
            value = -1
            for item in re.findall(r"(\w+)\s*(?:=\s*([^,]+))?,", body + ","):
                key, expr = item
                if expr:
                    expr = expr.strip()
                    try:
                        value = int(eval(re.sub(r"(\d+)[uUlL]+", r"\1", expr), {}, dict(enums)))
                    except Exception:
                        continue
                else:
                    value += 1
                enums[key] = value

# Extra names reported missing by the compiler that the token scan cannot see
# (e.g. used only in headers it skips). One name per line.
extra = Path(sys.argv[4]).read_text().split() if len(sys.argv) > 4 else []
wanted = sorted(set(k for k, v in surface.items() if v["kind"] in ("macro", "enum") or k in defines or k in enums) | set(extra))
emitted = {}
missing = []


def emit(name, depth=0):
    if name in emitted or depth > 8:
        return
    if name in enums:
        emitted[name] = str(enums[name])
        return
    value = defines.get(name)
    if value is None or "(" in name:
        missing.append(name)
        return
    # Pull in referenced constants first (e.g. WM_USER, MAKEINTRESOURCE wrappers are skipped).
    for ref in re.findall(r"\b[A-Z_][A-Z0-9_]{2,}\b", value):
        if ref != name and (ref in defines or ref in enums):
            emit(ref, depth + 1)
    emitted[name] = value


for name in wanted:
    if re.fullmatch(r"[A-Z][A-Z0-9_]*", name):
        emit(name)

lines = [f"#define {k} {v}" for k, v in emitted.items() if v and not v.startswith("_MINGW")]
out.write_text("\n".join(lines) + "\n")
print(len(lines), "constants written;", len(missing), "not found:", " ".join(sorted(set(missing))))
