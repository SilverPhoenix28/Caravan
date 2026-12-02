"""Win32 identifiers used by the port's Source units: identifiers that the
mingw-w64 headers define and Source/ does not define itself."""
import collections
import json
import re
import sys
from pathlib import Path

root = Path(sys.argv[1])
mingw = Path(sys.argv[2])
out = Path(sys.argv[3])

excluded = ("Source/Render/DX7/", "Source/Render/DX9/", "Source/Client/Browser/", "Source/Client/Stove/",
            "Source/Security/NProtectGameGuardMgr", "Source/Security/ProcessSecurity", "Source/Security/ThemidaMgr",
            "Source/Client/Application/UnhandledExceptionHandler", "Source/Linkage/")

COMMENTS = re.compile(r"//[^\n]*|/\*.*?\*/", re.S)
STRINGS = re.compile(r'"(?:\\.|[^"\\])*"' + r"|'(?:\\.|[^'\\])*'")
IDENT = re.compile(r"\b[A-Za-z_]\w*\b")
INCLUDE = re.compile(r"^\s*#\s*include.*$", re.M)


def clean(text):
    return STRINGS.sub(" ", COMMENTS.sub(" ", text))


# Definitions in mingw: macros, typedef names, function names, struct/union/enum tags, enum constants.
mdef = {}
patterns = [
    ("macro", re.compile(r"#\s*define\s+(\w+)")),
    ("type", re.compile(r"\btypedef\b[^;{]*?(\w+)\s*(?:\[[^\]]*\])?\s*;")),
    ("type", re.compile(r"}\s*(\w+)\s*(?:,\s*\*?\s*\w+\s*)*;")),
    ("tag", re.compile(r"\b(?:struct|union|enum)\s+(\w+)\s*{")),
    ("func", re.compile(r"\b(?:WINAPI|APIENTRY|CALLBACK|__stdcall|__cdecl|WSAAPI|NTAPI|STDAPI|WINGDIPAPI|WINBASEAPI|WINUSERAPI)\s+(\w+)\s*\(")),
    ("func", re.compile(r"^\s*\w[\w\s\*]*?\b(\w+)\s*\([^;{)]*\)\s*;", re.M)),
    ("enum", re.compile(r"^\s*(\w+)\s*(?:=\s*[^,\n]+)?,\s*$", re.M)),
]
for header in mingw.rglob("*.h"):
    text = COMMENTS.sub(" ", header.read_text(encoding="latin-1"))
    for kind, pattern in patterns:
        for match in pattern.finditer(text):
            mdef.setdefault(match.group(1), (kind, header.name))

# Definitions in Source (subtracted) and identifier uses.
SDEF = re.compile(r"#\s*define\s+(\w+)|\b(?:class|struct|union|enum(?:\s+class)?)\s+(\w+)|\busing\s+(\w+)\s*=|"
                  r"\btypedef\b[^;]*?(\w+)\s*;|^\s*(\w+)\s*(?:=[^,\n]*)?,", re.M)
sdef = set()
used = collections.Counter()
areas = collections.defaultdict(set)
for path in list((root / "Source").rglob("*.cpp")) + list((root / "Source").rglob("*.h")):
    rel = path.relative_to(root).as_posix()
    if rel.startswith(excluded):
        continue
    text = clean(path.read_text(encoding="utf-8", errors="replace"))
    for match in SDEF.finditer(text):
        sdef.update(g for g in match.groups() if g)
    for token in IDENT.findall(INCLUDE.sub(" ", text)):
        used[token] += 1
        areas[token].add(rel.split("/")[1])

keywords = set("int char void bool float double long short unsigned signed const static return if else for while do "
               "switch case default break continue new delete this true false nullptr auto class struct union enum "
               "public private protected virtual override template typename namespace using sizeof operator inline "
               "extern volatile friend explicit mutable goto try catch throw noexcept decltype constexpr static_cast "
               "reinterpret_cast const_cast dynamic_cast typedef std size_t NULL".split())
result = {}
for token, count in used.items():
    # ALL_CAPS Win32 names are kept even if Source/ seems to define them: the
    # MSVC build already sees the real <windows.h>, so they cannot collide, and
    # the "definition" scan also matches case labels and array initializers.
    is_constant = re.fullmatch(r"[A-Z][A-Z0-9_]*", token) is not None
    if token in mdef and (token not in sdef or is_constant) and token not in keywords:
        kind, header = mdef[token]
        result[token] = {"count": count, "kind": kind, "header": header, "areas": sorted(areas[token])}

out.write_text(json.dumps(result, indent=0, sort_keys=True))
print(len(result), "Win32/CRT identifiers used")
print(collections.Counter(v["header"] for v in result.values()).most_common(40))
