#!/usr/bin/env python3
"""Builds the macOS libraries Caravan links, for one architecture, without Homebrew.

    python3 Port/tools/macos/build_deps.py --arch x86_64 --prefix <dir> [--work <dir>]

Installs into <prefix>:

    lib/libexpat, lib/libfreetype, lib/libfontconfig   built from source (shared)
    lib/libMoltenVK.dylib                              Khronos' release (universal)
    etc/fonts/fonts.conf                               fontconfig's own configuration
    lib/pkgconfig/*.pc, include/

and the build tools it used (meson, ninja, pkgconf from PyPI) into a venv,
<work>/venv; its bin folder holds the `ninja` the Caravan build also needs.
Then configure Caravan with

    cmake --preset macos-clang[-x64] -DCMAKE_PREFIX_PATH=<prefix> \\
          -DRODECOMP_PORT_MOLTENVK=<prefix>/lib/libMoltenVK.dylib

and run it (or ctest) with SDL_VULKAN_LIBRARY=<prefix>/lib/libMoltenVK.dylib.

Why: Homebrew's libraries are single-architecture and Homebrew no longer
builds Intel bottles nor installs on Intel (docs/NOTES.md, "macOS without
Homebrew"). Compiling for the target with -arch needs no Rosetta, so an
Apple Silicon Mac builds either architecture, and the libraries get the
preset's deployment target (13.3) instead of the build machine's macOS.

Needs: Xcode or the Command Line Tools (clang, gperf), CMake, Python 3, and
network access (sources are checked against the SHA-256 below).
"""
import argparse
import hashlib
import os
import shutil
import subprocess
import sys
import tarfile
import urllib.request
from pathlib import Path

DEPLOYMENT_TARGET = "13.3"  # CMakePresets.json, macos-clang

# Pinned sources. expat is fontconfig's XML parser. FreeType is built without
# its optional codecs (zlib, bzip2, PNG, HarfBuzz, Brotli): GdiText opens
# plain TrueType / OpenType files, and zlib would make freetype2.pc require a
# zlib.pc the SDK does not have, so meson would not find FreeType. HVF too:
# its library (/usr/lib/libhvf.dylib) is new in macOS 27, so FreeType built on
# a macOS 27 SDK would not load on older systems.
SOURCES = {
    "expat": ("https://github.com/libexpat/libexpat/releases/download/R_2_11_0/expat-2.11.0.tar.xz",
              "61e7614b602201c28a189dafee78f5bceaee192bbde46a930752ff09cf5542fa"),
    "freetype": ("https://downloads.sourceforge.net/project/freetype/freetype2/2.15.0/freetype-2.15.0.tar.xz",
                 "93cd47eb719c325107f2d3cf087d06299e944c3b48a40b55537302304dea1dd5"),
    "fontconfig": ("https://gitlab.freedesktop.org/fontconfig/fontconfig/-/archive/2.18.4/fontconfig-2.18.4.tar.gz",
                   "cecf4125622ed674d5630b6deaeff43e3695afe197bdcc560363a1820d858112"),
    "moltenvk": ("https://github.com/KhronosGroup/MoltenVK/releases/download/v1.4.2/MoltenVK-macos.tar",
                 "f95765a6229cb7b915990a2890ce12ebe36a730b021545d3d52ae69ce4c4024e"),
}
# The /usr/lib libraries the prefix may link (present on macOS 13.3 and later).
SYSTEM_LIBRARIES = ("libSystem.B.dylib", "libc++.1.dylib", "libobjc.A.dylib")
MOLTENVK_DYLIB = "MoltenVK/MoltenVK/dynamic/dylib/macOS/libMoltenVK.dylib"
PYTHON_TOOLS = ["meson==1.11.2", "ninja==1.13.2", "pkgconf==2.4.3.post2"]


def run(*args, cwd=None, env=None):
    print("+", " ".join(map(str, args)), flush=True)
    subprocess.run(list(map(str, args)), check=True, cwd=cwd, env=env)


def fetch(name, downloads):
    url, sha256 = SOURCES[name]
    archive = downloads / url.rsplit("/", 1)[1]
    if not archive.exists() or hashlib.sha256(archive.read_bytes()).hexdigest() != sha256:
        print(f"downloading {url}", flush=True)
        partial = archive.with_suffix(archive.suffix + ".part")
        with urllib.request.urlopen(url) as response, open(partial, "wb") as out:
            shutil.copyfileobj(response, out)
        digest = hashlib.sha256(partial.read_bytes()).hexdigest()
        if digest != sha256:
            partial.unlink()
            sys.exit(f"{url}: SHA-256 {digest}, expected {sha256}")
        partial.rename(archive)
    return archive


def extract(archive, into):
    """Unpacks a source tarball and returns its single top folder."""
    if into.exists():
        shutil.rmtree(into)
    into.mkdir(parents=True)
    with tarfile.open(archive) as tar:
        # The "data" filter (no absolute paths, links out of the folder, ...)
        # exists from Python 3.12 and in security updates of older ones; the
        # Command Line Tools' Python 3.9 lacks it, and the archives are
        # checked by SHA-256 anyway.
        if hasattr(tarfile, "data_filter"):
            tar.extractall(into, filter="data")
        else:
            tar.extractall(into)
    (top,) = [path for path in into.iterdir() if path.is_dir()]
    return top


def cmake_project(source, build, prefix, arch, options):
    if build.exists():
        shutil.rmtree(build)  # a stale cache keeps the tools of an earlier run
    run("cmake", "-S", source, "-B", build, "-G", "Ninja", "-DCMAKE_BUILD_TYPE=Release",
        f"-DCMAKE_INSTALL_PREFIX={prefix}", f"-DCMAKE_PREFIX_PATH={prefix}",
        f"-DCMAKE_OSX_ARCHITECTURES={arch}", f"-DCMAKE_OSX_DEPLOYMENT_TARGET={DEPLOYMENT_TARGET}",
        # This prefix and the SDK, never a Homebrew library (of the wrong
        # architecture, or one the app would then have to bundle).
        "-DCMAKE_IGNORE_PREFIX_PATH=/opt/homebrew;/usr/local",
        "-DBUILD_SHARED_LIBS=ON",
        # Absolute install names, like Homebrew's: the build tree's binaries
        # find the libraries without an rpath, and make_app.py follows them.
        "-DCMAKE_MACOSX_RPATH=OFF", f"-DCMAKE_INSTALL_NAME_DIR={prefix}/lib", *options)
    run("cmake", "--build", build)
    run("cmake", "--install", build)


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--arch", required=True, choices=["arm64", "x86_64"])
    parser.add_argument("--prefix", required=True, type=Path, help="install folder")
    parser.add_argument("--work", type=Path, help="downloads, sources, builds and the tools venv "
                                                  "(default: <prefix>-work)")
    args = parser.parse_args()
    if sys.platform != "darwin":
        sys.exit("macOS only")
    prefix = args.prefix.resolve()
    work = (args.work or Path(f"{prefix}-work")).resolve()
    downloads = work / "downloads"
    for folder in (prefix, downloads):
        folder.mkdir(parents=True, exist_ok=True)

    # Build tools in a venv of their own, first on PATH for every step below.
    venv = work / "venv"
    if not (venv / "bin" / "python").exists():
        run(sys.executable, "-m", "venv", venv)
    run(venv / "bin" / "python", "-m", "pip", "install", "--quiet", "--disable-pip-version-check", *PYTHON_TOOLS)
    env = dict(os.environ)
    env["PATH"] = f"{venv / 'bin'}{os.pathsep}{env['PATH']}"
    # pkgconf sees this prefix only (meson finds freetype2 and expat with it).
    env["PKG_CONFIG"] = str(venv / "bin" / "pkgconf")
    env["PKG_CONFIG_LIBDIR"] = str(prefix / "lib" / "pkgconfig")
    env.pop("PKG_CONFIG_PATH", None)
    os.environ.update(env)
    if shutil.which("gperf") is None:
        sys.exit("gperf not found: install Xcode or the Command Line Tools (xcode-select --install)")

    source = extract(fetch("expat", downloads), work / "src" / "expat")
    cmake_project(source, work / "build" / f"expat-{args.arch}", prefix, args.arch, [
        "-DEXPAT_BUILD_TOOLS=OFF", "-DEXPAT_BUILD_EXAMPLES=OFF", "-DEXPAT_BUILD_TESTS=OFF",
        "-DEXPAT_BUILD_DOCS=OFF", "-DEXPAT_BUILD_PKGCONFIG=ON"])

    source = extract(fetch("freetype", downloads), work / "src" / "freetype")
    cmake_project(source, work / "build" / f"freetype-{args.arch}", prefix, args.arch, [
        "-DFT_DISABLE_BZIP2=ON", "-DFT_DISABLE_PNG=ON", "-DFT_DISABLE_HARFBUZZ=ON",
        "-DFT_DISABLE_BROTLI=ON", "-DFT_DISABLE_ZLIB=ON", "-DFT_DISABLE_HVF=ON"])

    # fontconfig builds with meson only. -arch in the flags targets the
    # architecture; meson still takes it for a native build, which is fine:
    # no step runs what it compiles. meson looks for dependencies with CMake
    # too, which searches Homebrew (it found an arm64 FreeType and json-c
    # there): the native file gives it no cmake, so only pkgconf, limited to
    # this prefix, answers. json-c is optional (fontconfig's tools).
    source = extract(fetch("fontconfig", downloads), work / "src" / "fontconfig")
    flags = f"-arch {args.arch} -mmacosx-version-min={DEPLOYMENT_TARGET}"
    meson_env = dict(env, CFLAGS=flags, LDFLAGS=flags)
    build = work / "build" / f"fontconfig-{args.arch}"
    if build.exists():
        shutil.rmtree(build)
    native = work / "meson-native.ini"
    native.write_text("[binaries]\ncmake = 'false'\n")
    run("meson", "setup", build, source, f"--prefix={prefix}", "--libdir=lib", "--buildtype=release",
        "--default-library=shared", "--wrap-mode=nofallback", f"--native-file={native}",
        "-Dxml-backend=expat",
        "-Ddoc=disabled", "-Dtests=disabled", "-Dtools=disabled", "-Dnls=disabled",
        "-Dcache-build=disabled", "-Diconv=disabled", env=meson_env)
    run("meson", "compile", "-C", build, env=meson_env)
    run("meson", "install", "-C", build, env=meson_env)

    # MoltenVK: Khronos' release is universal; keep only the target's code.
    with tarfile.open(fetch("moltenvk", downloads)) as tar:
        member = tar.getmember(MOLTENVK_DYLIB)
        with tar.extractfile(member) as dylib, open(work / "libMoltenVK.dylib", "wb") as out:
            shutil.copyfileobj(dylib, out)
    run("lipo", work / "libMoltenVK.dylib", "-thin", args.arch, "-output", prefix / "lib" / "libMoltenVK.dylib")

    # Every library must hold the target's code (a mixed prefix fails late)
    # and link only this prefix and the system's libraries that exist on the
    # deployment target (a newer one, like libhvf, fails at load time there).
    for library in sorted((prefix / "lib").glob("*.dylib")):
        if library.is_symlink():
            continue
        archs = subprocess.run(["lipo", "-archs", library], check=True, capture_output=True, text=True).stdout.split()
        if archs != [args.arch]:
            sys.exit(f"{library}: {archs}, expected {args.arch}")
        links = subprocess.run(["otool", "-L", library], check=True, capture_output=True, text=True).stdout
        for line in links.splitlines()[1:]:
            name = line.strip().split(" (compatibility")[0]
            if not name.startswith((f"{prefix}/lib/", "@rpath/libMoltenVK", "/System/Library/Frameworks/",
                                    *(f"/usr/lib/{system}" for system in SYSTEM_LIBRARIES))):
                sys.exit(f"{library.name} links {name}: not this prefix nor a known system library")
        print(f"{library.name}: {args.arch}")
    print(f"done: {prefix} (tools: {venv / 'bin'})")


if __name__ == "__main__":
    main()
