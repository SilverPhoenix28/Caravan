#!/usr/bin/env python3
"""Packs caravan into a macOS app bundle (phase 8 of docs/STATUS.md).

    python3 Port/tools/macos/make_app.py <build>/bin [--out <dir>] [--moltenvk <libMoltenVK.dylib>]

Produces <out>/caravan.app (default: next to the binaries):

    Contents/MacOS/caravan                    the client
    Contents/MacOS/libcaravan_launch.dylib    path interposers + data folder switch
    Contents/Frameworks/libMoltenVK.dylib    Vulkan (found first by platform/VulkanLibrary.cpp)
    Contents/Frameworks/*.dylib              FreeType, fontconfig and what they need (Homebrew
                                             or Port/tools/macos/build_deps.py)
    Contents/Resources/fonts/fonts.conf      fontconfig setup for the macOS font folders
    Contents/Info.plist

Every non-system library is copied, its install name rewritten to @rpath/<name>,
and caravan gets @executable_path/../Frameworks as an rpath. The bundle is then
signed ad hoc (`codesign -s -`), enough to run it on this Mac; Developer ID
signing and notarisation for releases are phase 9.

The app has no data: like the Windows client, it expects to sit in the RO data
folder (it uses the folder that contains caravan.app), or `--data DIR` /
RODECOMP_DATA_DIR. MoltenVK is used directly, without the Khronos loader, so
validation layers are not available from the bundle (use the build tree).
"""
import argparse
import os
import shutil
import subprocess
import sys
from pathlib import Path

SYSTEM_PREFIXES = ("/usr/lib/", "/System/")
HERE = Path(__file__).resolve().parent

INFO_PLIST = """<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0">
<dict>
  <key>CFBundleExecutable</key><string>caravan</string>
  <key>CFBundleIdentifier</key><string>org.rodecomp.caravan</string>
  <key>CFBundleName</key><string>caravan</string>
  <key>CFBundlePackageType</key><string>APPL</string>
  <key>CFBundleShortVersionString</key><string>0.8</string>
  <key>CFBundleVersion</key><string>8</string>
  <key>LSMinimumSystemVersion</key><string>13.3</string>
  <key>NSHighResolutionCapable</key><true/>
</dict>
</plist>
"""


def run(*args):
    subprocess.run(args, check=True)


def install_name_tool(*args):
    # Its "will invalidate the code signature" warning is expected: the bundle
    # is signed again at the end.
    result = subprocess.run(["install_name_tool", *map(str, args)], capture_output=True, text=True)
    if result.returncode != 0:
        sys.exit(result.stderr)


def dependencies(binary):
    """Install names of the libraries `binary` links (not its own id)."""
    out = subprocess.run(["otool", "-L", str(binary)], check=True, capture_output=True, text=True).stdout
    names = []
    for line in out.splitlines()[1:]:
        name = line.strip().split(" (compatibility")[0]
        if name:
            names.append(name)
    own_id = subprocess.run(["otool", "-D", str(binary)], capture_output=True, text=True).stdout.splitlines()[1:]
    return [name for name in names if name not in own_id]


def resolve(name, origin):
    """A dependency's file: absolute paths as they are, @rpath / @loader_path
    relative to the folder the depending library came from (Homebrew links
    siblings that way, e.g. brotlidec -> @rpath/libbrotlicommon)."""
    if name.startswith("@rpath/") or name.startswith("@loader_path/"):
        candidate = origin.parent / name.split("/", 1)[1]
        return candidate if candidate.exists() else None
    return Path(name)


def architectures(path):
    """The architectures a Mach-O file holds (`lipo -archs`), e.g. {"arm64"} or {"x86_64", "arm64"}."""
    result = subprocess.run(["lipo", "-archs", str(path)], check=True, capture_output=True, text=True)
    return set(result.stdout.split())


def bundle_libraries(roots, frameworks):
    """Copies every non-system library the roots need into `frameworks`, rewriting install names.

    `roots` maps each binary in the bundle to the file it was copied from."""
    origins = dict(roots)
    pending = list(roots)
    done = set()
    while pending:
        binary = pending.pop()
        if binary in done:
            continue
        done.add(binary)
        for name in dependencies(binary):
            if name.startswith(SYSTEM_PREFIXES) or name == "@rpath/libcaravan_launch.dylib":
                continue
            source = resolve(name, origins[binary])
            if source is None or not source.exists():
                sys.exit(f"{binary.name}: cannot find {name}")
            target = frameworks / Path(name).name
            if not target.exists():
                shutil.copy2(source.resolve(), target)
                os.chmod(target, 0o755)
                origins[target] = source.resolve()
                install_name_tool("-id", f"@rpath/{target.name}", target)
                pending.append(target)
            if name != f"@rpath/{target.name}":
                install_name_tool("-change", name, f"@rpath/{target.name}", binary)


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("bin", type=Path, help="the build's bin folder (caravan, libcaravan_launch.dylib)")
    parser.add_argument("--out", type=Path, help="where caravan.app goes (default: the bin folder)")
    parser.add_argument("--moltenvk", type=Path, help="libMoltenVK.dylib to embed (default: Homebrew's)")
    args = parser.parse_args()

    # The executable's architecture decides the MoltenVK: a Mac can have both
    # Homebrews (arm64 in /opt/homebrew, x86_64 in /usr/local under Rosetta).
    arch = architectures(args.bin / "caravan")
    if len(arch) != 1:
        sys.exit(f"caravan holds {sorted(arch)}: build one architecture per tree")
    (arch,) = arch
    moltenvk = args.moltenvk
    if moltenvk is None:
        for candidate in ("/opt/homebrew/opt/molten-vk/lib/libMoltenVK.dylib",
                          "/usr/local/opt/molten-vk/lib/libMoltenVK.dylib", "/usr/local/lib/libMoltenVK.dylib"):
            if Path(candidate).exists() and arch in architectures(candidate):
                moltenvk = Path(candidate)
                break
    if moltenvk is None or not moltenvk.exists():
        sys.exit(f"no {arch} libMoltenVK.dylib found: `brew install molten-vk` (with the {arch} Homebrew), "
                 "or pass --moltenvk (CMake: RODECOMP_PORT_MOLTENVK), e.g. from build_deps.py")
    if arch not in architectures(moltenvk):
        sys.exit(f"{moltenvk} has no {arch} code")

    app = (args.out or args.bin) / "caravan.app"
    if app.exists():
        shutil.rmtree(app)
    macos = app / "Contents" / "MacOS"
    frameworks = app / "Contents" / "Frameworks"
    fonts = app / "Contents" / "Resources" / "fonts"
    for folder in (macos, frameworks, fonts):
        folder.mkdir(parents=True)

    executable = macos / "caravan"
    launch = macos / "libcaravan_launch.dylib"
    shutil.copy2(args.bin / "caravan", executable)
    shutil.copy2(args.bin / "libcaravan_launch.dylib", launch)
    shutil.copy2(moltenvk.resolve(), frameworks / "libMoltenVK.dylib")
    os.chmod(frameworks / "libMoltenVK.dylib", 0o755)
    install_name_tool("-id", "@rpath/libMoltenVK.dylib", frameworks / "libMoltenVK.dylib")
    shutil.copy2(HERE / "fonts.conf", fonts / "fonts.conf")
    (app / "Contents" / "Info.plist").write_text(INFO_PLIST)

    bundle_libraries({executable: args.bin / "caravan", launch: args.bin / "libcaravan_launch.dylib",
                      frameworks / "libMoltenVK.dylib": moltenvk.resolve()}, frameworks)
    install_name_tool("-add_rpath", "@executable_path/../Frameworks", executable)

    # A library of another architecture would only fail when the app starts.
    for library in sorted(frameworks.glob("*.dylib")):
        if arch not in architectures(library):
            sys.exit(f"{library.name} has no {arch} code (copied from another Homebrew?)")

    # Inside out: libraries first, then the bundle (install_name_tool voided their signatures).
    for library in sorted(frameworks.glob("*.dylib")) + [launch]:
        run("codesign", "--force", "--sign", "-", str(library))
    run("codesign", "--force", "--sign", "-", str(app))
    print(app)


if __name__ == "__main__":
    main()
