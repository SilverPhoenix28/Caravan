"""Link every client object (GCC build) into a throwaway executable and group
the unresolved symbols, for docs/STATUS.md.

Usage (Linux, after building the client objects with GCC):
  python3 Port/tools/census/link_census.py <build dir> docs/LINK_CENSUS.md
"""
import collections
import re
import subprocess
import sys
from pathlib import Path

build = Path(sys.argv[1])
out = Path(sys.argv[2])
objects = sorted(str(p) for p in (build / "Port/client/CMakeFiles/rodecomp_client_objects.dir").rglob("*.o"))
compat = build / "Port/compat/libport_compat.a"
cmd = ["g++", "-o", "/tmp/rodecomp_link_probe", *objects, str(compat), "-lpthread", "-ldl",
       "-Wl,--unresolved-symbols=report-all"]
result = subprocess.run(cmd, capture_output=True, text=True)
log = result.stderr

undefined = collections.Counter()
for match in re.finditer(r"undefined reference to [`']([^'`]+)'", log):
    undefined[match.group(1)] += 1
multiple = sorted(set(re.findall(r"multiple definition of [`']([^'`]+)'", log)))

WIN32_PREFIXES = ("Reg", "Get", "Set", "Create", "Delete", "Find", "Load", "Free", "Close", "Open", "Read", "Write", "Map",
                  "Unmap", "Virtual", "Global", "Imm", "Wait", "Release", "Enter", "Leave", "Initialize", "Message", "Peek",
                  "Dispatch", "Translate", "Post", "Send", "Show", "Move", "Adjust", "Client", "Screen", "Is", "Text",
                  "Select", "Enum", "Add", "Remove", "Fill", "Clip", "Crypt", "BCrypt", "time", "Query", "Sleep", "Exit",
                  "Resume", "Copy", "Def", "Call", "Register", "Destroy", "Update", "Validate", "Window", "Dialog", "End",
                  "Char", "Ptr", "Draw", "Output", "Raise", "Format", "Multi", "Wide", "lstr", "Mul", "Shell", "SHFile",
                  "Path", "StrStr", "Co", "Sys", "WSA", "closesocket", "ioctlsocket", "Heap", "Terminate", "Empty",
                  "Direct3D", "Adjust", "Track", "_beginthreadex", "_endthreadex", "_wfopen", "_splitpath", "_spawnl",
                  "_setmbcp", "_mbs", "_ismbblead", "rodecomp_port_", "Gdiplus", "TTLoad", "TTDelete")


def category(name: str) -> str:
    if name.startswith(("CRendererVK", "CRenderSystemVK")):
        return "Vulkan backend (phase 4)"
    if name.startswith("AIL_"):
        return "Miles API on miniaudio (phase 7)"
    if name.startswith(("CStoveMgr", "g_stoveMgr")):
        return "Stove SDK (stub)"
    if name in ("main", "port::Log(port::LogLevel, char const*, ...)"):
        return "Port entry point / platform library (phase 3)"
    if name.startswith(("s_themida",)):
        return "Security stubs"
    if name.startswith(("UIWindowMgr::EnsureSpecialBrowser", "UIWindowMgr::FindBrowser")):
        return "Embedded browser (stub)"
    if name.startswith(("CUIListBoxEx<", "CTokenizer::")):
        return "Instantiations the MSVC linkage preludes / ODR provide (port linkage TU, phase 3)"
    if name.startswith(("CRenderer::ClearFrame", "CRenderer::DrawBackBufferText", "ClearDirectDrawModes", "SquareRoot",
                        "g_configured", "g_multitexture")):
        return "Defined in excluded DX7/DX9 units (port definitions, phase 3)"
    if name.startswith(("Granny", "_Granny")):
        return "Granny2 (stub)"
    if name.startswith(("Bink", "_Bink")):
        return "Bink (stub / FFmpeg)"
    if name.startswith(("ijl", "D3DX")):
        return "ijl15 / D3DX (port implementations)"
    if name.startswith(("Stove", "Base_", "IAP_")) or "PCSDK" in name:
        return "Stove SDK (stub)"
    if name.startswith(("CWebBrowser", "Browser", "lpPrevWndFunc", "AdviseBrowser", "UnadviseBrowser")):
        return "Embedded browser (stub)"
    if name.split("(")[0].split("::")[0] in ("RenderSystemHolder", "RenderAdapter", "EnumerateRenderAdapters", "SelectedRenderAdapter",
                                             "EnumerateAdaptersDX9", "CRenderSystemDX7", "CRendererDX7", "CTextureDX7", "CSurfaceDX7"):
        return "Excluded render units (RenderAdapter.cpp, DX7)"
    if name.startswith(("CNProtect", "CThemida", "ProcessSecurity", "NProtect", "g_nProtect", "g_themida")) or "GameGuard" in name:
        return "Security stubs"
    if "UnhandledException" in name or name.startswith(("ExceptionFilter", "InvalidParameterHandler", "PurecallHandler")):
        return "Crash handler (port)"
    if name.startswith(WIN32_PREFIXES) or re.match(r"^[A-Z][A-Za-z0-9]+$", name):
        return "Win32 / CRT shims (Port/compat)"
    return "other"


groups = collections.defaultdict(list)
for name in sorted(undefined):
    groups[category(name)].append(name)

lines = ["# Link census (GCC, all client objects + port_compat)", "",
         f"{len(undefined)} unresolved symbols, {len(multiple)} multiply defined.", ""]
for name, items in sorted(groups.items(), key=lambda kv: -len(kv[1])):
    lines.append(f"## {name} ({len(items)})")
    lines.append("")
    lines += [f"- `{item}`" for item in items]
    lines.append("")
if multiple:
    lines.append(f"## Multiply defined ({len(multiple)})")
    lines.append("")
    lines += [f"- `{item}`" for item in multiple]
out.write_text("\n".join(lines) + "\n")
print(f"{len(undefined)} unresolved, {len(multiple)} multiply defined")
for name, items in sorted(groups.items(), key=lambda kv: -len(kv[1])):
    print(f"  {len(items):5}  {name}")
