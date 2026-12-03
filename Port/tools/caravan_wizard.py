#!/usr/bin/env python3
"""Caravan build wizard: choose the client's capabilities, then configure and build it.

Run it from anywhere in the repository:

    python3 Port/tools/caravan_wizard.py

It asks which compiler preset to use and which optional capabilities to build
in (Port/cmake/CaravanFeatures.cmake), shows the plan, then runs CMake. Every
question has a command-line flag, so it also runs unattended:

    python3 Port/tools/caravan_wizard.py --preset linux-gcc --enable clientinfo,data-ini --yes

The capabilities follow the rodecomp-plugins of the same purpose
(https://github.com/rodecomp/rodecomp-plugins); all of them are off in a plain
build, which keeps the client's own behaviour.
"""

from __future__ import annotations

import argparse
import json
import os
import platform
import shlex
import shutil
import subprocess
import sys
from dataclasses import dataclass, field
from pathlib import Path

REPO = Path(__file__).resolve().parents[2]


@dataclass(frozen=True)
class Capability:
    key: str  # wizard / --enable name
    option: str  # CMake option
    title: str
    description: str


CAPABILITIES = [
    Capability(
        "clientinfo",
        "CARAVAN_CLIENTINFO",
        "Read clientinfo.xml",
        "Reads data\\clientinfo.xml at start-up: the server address and port (--server is then not used), "
        "langtype, GM account lists, loading screens and <readfolder>. The client otherwise uses its built-in "
        "Korean configuration.",
    ),
    Capability(
        "data-folder-first",
        "CARAVAN_READ_DATA_FOLDER_FIRST",
        "Read data folder first",
        "Reads loose files in the data folder before the GRF archives, so you can change files without repacking "
        "a GRF. clientinfo.xml's <readfolder> turns it on as well when clientinfo.xml is read.",
    ),
    Capability(
        "data-ini",
        "CARAVAN_DATA_INI",
        "Multiple GRFs (DATA.INI)",
        "Loads the GRF archives listed in DATA.INI's [Data] section (0= has the highest priority) instead of "
        "data.grf only. Missing archives are skipped; with no usable entry the client loads data.grf. A DATA.INI "
        "can also be built into the client, so its folder needs none.",
    ),
    Capability(
        "translate",
        "CARAVAN_TRANSLATE_TEXT",
        "Translate text to English",
        "Shows in English the Korean texts built into the client itself: some window titles and buttons, the "
        "report window, the play-time notice, dates. Texts from the data files (msgstringtable, item names) "
        "come from your data folder.",
    ),
    Capability(
        "custom-paths",
        "CARAVAN_CUSTOM_PATHS",
        "Custom paths",
        "Loads your own files in place of the client's, as named in a CustomPaths.toml (the CustomPaths "
        "plugin's settings) built into the client: e.g. SystemEN\\itemInfo.lua for English item names, "
        "SystemEN\\mapInfo.lub for map names, quest lists, rune tables, clientinfo.xml, licence, login BGM. "
        "Caravan's default points every table at SystemEN.",
    ),
    Capability(
        "service-fixes",
        "CARAVAN_SERVICE_FIXES",
        "Service fixes",
        "Makes a non-Korean langtype (e.g. 12 in clientinfo.xml) behave like the Korean client, as a "
        "ServiceFixes.toml built into the client says (the ServiceFixes plugin's settings): load "
        "the Korean ExternalSettings (no 'GetTableIntValueForC: attempt to call a nil value' errors when only "
        "service_korea exists), no message-string decoding, service flags always stored.",
    ),
    Capability(
        "skip-eula",
        "CARAVAN_SKIP_EULA",
        "Skip EULA",
        "Starts at the login step without the licence agreement (shown for langtype 12 and a few other "
        "services) or the warning screen (Korea), like the LoginFlow plugin's StartScreen = Skip.",
    ),
    Capability(
        "skip-sso",
        "CARAVAN_SKIP_SSO",
        "Skip SSO login",
        "Logs in with the account and password typed in the login window (the plain login packet, which "
        "rAthena checks) for every langtype. Korean, Brazilian (12) and French clients otherwise send the "
        "launcher's SSO token, so the login window cannot log in. Like the ClientInfo plugin's AlwaysSendLogin.",
    ),
    Capability(
        "multi-instance",
        "CARAVAN_MULTIPLE_INSTANCES",
        "Allow multiple instances",
        "Lets several clients run at the same time. Matters on Windows: the Linux and macOS builds already "
        "allow it.",
    ),
    Capability(
        "text-code-page",
        "CARAVAN_TEXT_CODE_PAGE",
        "Text code page for every langtype",
        "Keeps the client's text in one code page (1252, Western European, by default) whatever the langtype, "
        "like the original client on a Windows with that code page. With the English langtypes the port "
        "otherwise uses the Korean code page, so accents typed in the chat (é ç ã) become '?'. Langtype 12 "
        "(Brazil) already uses 1252. Not for Korean, Japanese or Chinese servers: their names in the UTF-8 "
        "tables would become '?'.",
    ),
]

DEFAULT_TEXT_CODE_PAGE = 1252

@dataclass(frozen=True)
class BuiltInFile:
    capability: str  # Capability.key it belongs to
    variable: str  # CMake cache variable
    flag: str  # command-line flag
    name: str  # the file as the RO folder has it
    question: str


# Settings files that can be built into the client, so it does not depend on
# the RO folder having them (a missing plugins/ folder silently brought back
# the Korean item names).
BUILT_IN_FILES = [
    BuiltInFile("data-ini", "CARAVAN_DATA_INI_FILE", "--data-ini-file", "DATA.INI",
                "A DATA.INI can be built into the client: its archive list is then used and the client folder "
                "needs no DATA.INI. Empty: the client reads the DATA.INI of its folder."),
    BuiltInFile("custom-paths", "CARAVAN_CUSTOM_PATHS_FILE", "--custom-paths-file", "plugins/CustomPaths.toml",
                "The CustomPaths.toml to build into the client (the RO folder's plugins/ is never read). "
                "Empty: Caravan's default, Port/features/defaults/CustomPaths.toml (SystemEN tables)."),
    BuiltInFile("service-fixes", "CARAVAN_SERVICE_FIXES_FILE", "--service-fixes-file", "plugins/ServiceFixes.toml",
                "The ServiceFixes.toml to build into the client (the RO folder's plugins/ is never read). "
                "Empty: Caravan's default, Port/features/defaults/ServiceFixes.toml (Korean ExternalSettings only)."),
]


PRESETS = {
    "Darwin": ["macos-clang"],
    "Linux": ["linux-gcc", "linux-clang"],
    "Windows": ["windows-msvc", "windows-clang-cl"],
}


def system_name() -> str:
    name = platform.system()
    return "Windows" if name.startswith(("Windows", "CYGWIN", "MSYS")) else name


def available_presets() -> list[str]:
    """The configure presets of CMakePresets.json that fit this platform."""
    try:
        data = json.loads((REPO / "CMakePresets.json").read_text(encoding="utf-8"))
        names = {preset["name"] for preset in data.get("configurePresets", []) if not preset.get("hidden")}
    except (OSError, ValueError, KeyError):
        names = set()
    wanted = PRESETS.get(system_name(), [])
    return [name for name in wanted if not names or name in names]


# --- interaction -----------------------------------------------------------------------------

class Abort(Exception):
    pass


def ask(prompt: str, default: str = "") -> str:
    suffix = f" [{default}]" if default else ""
    try:
        answer = input(f"{prompt}{suffix}: ").strip()
    except EOFError:
        raise Abort() from None
    return answer or default


def ask_yes_no(prompt: str, default: bool) -> bool:
    hint = "Y/n" if default else "y/N"
    while True:
        answer = ask(f"{prompt} ({hint})").lower()
        if not answer:
            return default
        if answer in ("y", "yes"):
            return True
        if answer in ("n", "no"):
            return False
        print("  Please answer y or n.")


def ask_choice(prompt: str, choices: list[str], default: str) -> str:
    for index, choice in enumerate(choices, 1):
        marker = " (default)" if choice == default else ""
        print(f"  {index}. {choice}{marker}")
    while True:
        answer = ask(prompt, default)
        if answer in choices:
            return answer
        if answer.isdigit() and 1 <= int(answer) <= len(choices):
            return choices[int(answer) - 1]
        print(f"  Choose 1-{len(choices)} or a name.")


def wrap(text: str, indent: str = "     ", width: int = 88) -> str:
    lines, line = [], ""
    for word in text.split():
        if line and len(indent) + len(line) + 1 + len(word) > width:
            lines.append(indent + line)
            line = word
        else:
            line = f"{line} {word}" if line else word
    if line:
        lines.append(indent + line)
    return "\n".join(lines)


# --- plan ------------------------------------------------------------------------------------

@dataclass
class Plan:
    preset: str
    enabled: list[Capability]
    build_dir: Path
    run_tests: bool
    data_dir: Path | None
    built_in: dict[str, Path] = field(default_factory=dict)  # CMake variable -> file built into the client
    text_code_page: int = DEFAULT_TEXT_CODE_PAGE  # with the text-code-page capability

    def cmake_definitions(self) -> list[str]:
        on = {capability.option for capability in self.enabled}
        definitions = [f"-D{capability.option}={'ON' if capability.option in on else 'OFF'}" for capability in CAPABILITIES]
        # Always passed, so a cached file of an earlier run does not linger.
        for entry in BUILT_IN_FILES:
            definitions.append(f"-D{entry.variable}={self.built_in.get(entry.variable, '')}")
        definitions.append(f"-DCARAVAN_TEXT_CODE_PAGE_NUMBER={self.text_code_page}")
        return definitions

    def commands(self) -> list[list[str]]:
        cmake = shutil.which("cmake") or "cmake"
        commands = [
            [cmake, "--preset", self.preset, "-B", str(self.build_dir), *self.cmake_definitions()],
            [cmake, "--build", str(self.build_dir), "--target", "ragexe"],
        ]
        if self.run_tests:
            commands.append([cmake, "--build", str(self.build_dir)])
            commands.append([shutil.which("ctest") or "ctest", "--test-dir", str(self.build_dir), "--output-on-failure"])
        if system_name() == "Darwin":
            commands.append([cmake, "--build", str(self.build_dir), "--target", "ragexe_app"])
        return commands


def parse_capabilities(text: str) -> list[Capability]:
    by_key = {capability.key: capability for capability in CAPABILITIES}
    by_option = {capability.option.lower(): capability for capability in CAPABILITIES}
    result: list[Capability] = []
    for name in filter(None, (part.strip().lower() for part in text.split(","))):
        capability = by_key.get(name) or by_option.get(name)
        if capability is None:
            raise SystemExit(f"unknown capability '{name}'; known: {', '.join(by_key)}")
        if capability not in result:
            result.append(capability)
    return result


def default_build_dir(preset: str) -> Path:
    # A tree of its own, so the plain build of the preset (build/port/<preset>) stays as it is.
    return REPO / "build" / "port" / f"caravan-{preset}"


def interactive_plan(args: argparse.Namespace, presets: list[str]) -> Plan:
    print("Caravan build wizard")
    print("====================")
    print("Builds the Caravan client with the capabilities you choose. All of them are off in a plain build.\n")

    if args.preset:
        preset = args.preset
    elif len(presets) == 1:
        preset = presets[0]
        print(f"Compiler preset: {preset}\n")
    else:
        print("Compiler preset:")
        preset = ask_choice("Preset", presets, presets[0])
        print()

    preselected = parse_capabilities(args.enable) if args.enable else []
    if args.text_code_page is not None:
        preselected.append(capability_by_key("text-code-page"))
    text_code_page = args.text_code_page
    built_in = built_in_from_flags(args)
    data_dir = Path(args.data).expanduser() if args.data else None
    enabled: list[Capability] = []
    print("Capabilities:")
    for index, capability in enumerate(CAPABILITIES, 1):
        print(f"\n  {index}. {capability.title}")
        print(wrap(capability.description))
        if ask_yes_no("     Build it in?", capability in preselected or args.all):
            enabled.append(capability)
            for entry in BUILT_IN_FILES:
                if entry.capability == capability.key and entry.variable not in built_in:
                    path = ask_built_in_file(entry, data_dir)
                    if path is not None:
                        built_in[entry.variable] = path
            if capability.key == "text-code-page" and text_code_page is None:
                text_code_page = ask_code_page()
    print()

    build_dir = Path(args.build_dir) if args.build_dir else default_build_dir(preset)
    run_tests = args.tests or ask_yes_no("Build and run the tests too?", False)
    if data_dir is None and system_name() == "Darwin":
        while True:
            answer = ask("Copy ragexe.app into your RO data folder? Folder (empty: no)", "")
            if answer.lower() in ("", "n", "no"):
                break
            candidate = Path(answer).expanduser()
            if candidate.is_dir():
                data_dir = candidate
                break
            print(f"  {candidate} is not a folder.")
    return Plan(preset, enabled, build_dir, run_tests, data_dir, built_in,
                text_code_page if text_code_page is not None else DEFAULT_TEXT_CODE_PAGE)


def capability_by_key(key: str) -> Capability:
    return next(capability for capability in CAPABILITIES if capability.key == key)


def code_page(text: str) -> int:
    """argparse type and answer check: a positive code page number."""
    if not text.isdigit() or int(text) <= 0:
        raise argparse.ArgumentTypeError(f"'{text}' is not a code page number (e.g. 1252)")
    return int(text)


def ask_code_page() -> int:
    print(wrap("The code page: 1252 Western European (Portuguese, Spanish, French, German, ...), 1250 Central "
               "European, 1251 Cyrillic, 1254 Turkish."))
    while True:
        answer = ask("     Code page", str(DEFAULT_TEXT_CODE_PAGE))
        try:
            return code_page(answer)
        except argparse.ArgumentTypeError as error:
            print(f"     {error}")


def flag_attribute(entry: BuiltInFile) -> str:
    return entry.flag.lstrip("-").replace("-", "_")


def built_in_from_flags(args: argparse.Namespace) -> dict[str, Path]:
    result: dict[str, Path] = {}
    for entry in BUILT_IN_FILES:
        text = getattr(args, flag_attribute(entry))
        if not text:
            continue
        path = Path(text).expanduser().resolve()
        if not path.is_file():
            raise SystemExit(f"{path} is not a file ({entry.flag})")
        result[entry.variable] = path
    return result


def ask_built_in_file(entry: BuiltInFile, data_dir: Path | None) -> Path | None:
    print(wrap(entry.question))
    # Offer the RO folder's own file when the wizard knows the folder.
    default = data_dir / entry.name if data_dir is not None and (data_dir / entry.name).is_file() else None
    while True:
        answer = ask(f"     {Path(entry.name).name} to build in (empty: none)", str(default) if default else "")
        if not answer or answer.lower() in ("n", "no", "none"):
            return None
        path = Path(answer).expanduser().resolve()
        if path.is_file():
            return path
        print(f"     {path} is not a file.")


def print_plan(plan: Plan) -> None:
    print("Plan")
    print("----")
    print(f"  Preset:            {plan.preset}")
    print(f"  Build folder:      {plan.build_dir}")
    names = ", ".join(capability.title for capability in plan.enabled) or "none (the client's own behaviour)"
    print(f"  Capabilities:      {names}")
    if any(capability.key == "text-code-page" for capability in plan.enabled):
        print(f"  Text code page:    {plan.text_code_page}")
    for entry in BUILT_IN_FILES:
        if entry.variable in plan.built_in:
            print(f"  {Path(entry.name).name + ':':19}{plan.built_in[entry.variable]} (built in)")
    if plan.data_dir is not None:
        print(f"  Install into:      {plan.data_dir}")
    print("  Commands:")
    for command in plan.commands():
        print("    " + " ".join(shlex.quote(part) for part in command))
    print()


def run(plan: Plan) -> int:
    for command in plan.commands():
        print("\n$ " + " ".join(shlex.quote(part) for part in command), flush=True)
        result = subprocess.run(command, cwd=REPO)
        if result.returncode != 0:
            print(f"\nFailed (exit code {result.returncode}): {' '.join(command[:3])} ...", file=sys.stderr)
            return result.returncode
    return 0


def install(plan: Plan) -> int:
    if plan.data_dir is None:
        return 0
    if system_name() != "Darwin":
        return 0
    app = plan.build_dir / "bin" / "ragexe.app"
    if not plan.data_dir.is_dir():
        print(f"\n{plan.data_dir} is not a folder; ragexe.app was not copied.", file=sys.stderr)
        return 1
    if not (plan.data_dir / "data.grf").exists() and not (plan.data_dir / "DATA.INI").exists():
        print(f"\nNote: {plan.data_dir} has no data.grf or DATA.INI; is it your RO folder?")
    target = plan.data_dir / "ragexe.app"
    if target.exists():
        shutil.rmtree(target)
    shutil.copytree(app, target, symlinks=True)
    print(f"\nCopied ragexe.app to {target}")
    return 0


def print_next_steps(plan: Plan) -> None:
    print("\nDone.")
    names = ", ".join(capability.title for capability in plan.enabled) or "none"
    print(f"Capabilities built in: {names}")
    executable = plan.build_dir / "bin" / ("ragexe.exe" if system_name() == "Windows" else "ragexe")
    data = shlex.quote(str(plan.data_dir)) if plan.data_dir else "<RO folder>"
    server = "" if any(c.key == "clientinfo" for c in plan.enabled) else " --server 127.0.0.1"
    print("Run it with:")
    print(f"  {shlex.quote(str(executable))} --data {data}{server} -t:<password> <account> M <server name>")
    if system_name() == "Darwin" and plan.data_dir is not None:
        print(f"  open -n {shlex.quote(str(plan.data_dir / 'ragexe.app'))} --args{server} -t:<password> <account> M <server name>")
    if any(c.key == "clientinfo" for c in plan.enabled):
        print("The server and port are those of data\\clientinfo.xml (this build ignores --server).")


def main() -> int:
    parser = argparse.ArgumentParser(description="Choose Caravan's capabilities, then configure and build the client.")
    parser.add_argument("--preset", help="CMake configure preset (default: the platform's first one)")
    parser.add_argument("--enable", help="comma-separated capabilities: " + ", ".join(c.key for c in CAPABILITIES))
    parser.add_argument("--all", action="store_true", help="enable every capability")
    parser.add_argument("--none", action="store_true", help="enable no capability (a plain build)")
    parser.add_argument("--build-dir", help="build folder (default: build/port/caravan-<preset>)")
    parser.add_argument("--tests", action="store_true", help="also build and run the tests")
    parser.add_argument("--data", help="macOS: copy ragexe.app into this RO data folder")
    for entry in BUILT_IN_FILES:
        title = next(c.title for c in CAPABILITIES if c.key == entry.capability)
        parser.add_argument(entry.flag, help=f"a {Path(entry.name).name} to build into the client (turns on {title}; "
                                             f"the RO folder then needs no {entry.name})")
    parser.add_argument("--text-code-page", type=code_page, metavar="N",
                        help=f"the code page of the client's text for every langtype (turns on "
                             f"{capability_by_key('text-code-page').title}; default {DEFAULT_TEXT_CODE_PAGE})")
    parser.add_argument("--yes", "-y", action="store_true", help="no questions: use the flags and defaults, then build")
    parser.add_argument("--dry-run", action="store_true", help="show the plan and the commands, run nothing")
    parser.add_argument("--list", action="store_true", help="list the capabilities and exit")
    args = parser.parse_args()

    if args.list:
        for capability in CAPABILITIES:
            print(f"{capability.key:18} {capability.option:32} {capability.title}")
            print(wrap(capability.description, indent="    "))
        return 0

    presets = available_presets()
    if args.preset and presets and args.preset not in presets:
        print(f"Note: '{args.preset}' is not a preset for {system_name()} ({', '.join(presets)}); using it anyway.")
    if not presets and not args.preset:
        print(f"No preset for {system_name()}; pass --preset.", file=sys.stderr)
        return 2

    try:
        if args.yes:
            preset = args.preset or presets[0]
            enabled = [] if args.none else (list(CAPABILITIES) if args.all else parse_capabilities(args.enable or ""))
            build_dir = Path(args.build_dir) if args.build_dir else default_build_dir(preset)
            built_in = built_in_from_flags(args)
            for entry in BUILT_IN_FILES:
                if entry.variable in built_in and not any(c.key == entry.capability for c in enabled):
                    enabled.append(next(c for c in CAPABILITIES if c.key == entry.capability))
            if args.text_code_page is not None and capability_by_key("text-code-page") not in enabled:
                enabled.append(capability_by_key("text-code-page"))
            plan = Plan(preset, enabled, build_dir, args.tests, Path(args.data).expanduser() if args.data else None,
                        built_in, args.text_code_page or DEFAULT_TEXT_CODE_PAGE)
        else:
            plan = interactive_plan(args, presets)
        print_plan(plan)
        if args.dry_run:
            return 0
        if not args.yes and not ask_yes_no("Start the build?", True):
            print("Nothing was built.")
            return 0
    except (Abort, KeyboardInterrupt):
        print("\nCancelled; nothing was built.")
        return 130

    if shutil.which("cmake") is None:
        print("cmake was not found on PATH.", file=sys.stderr)
        return 2
    status = run(plan)
    if status == 0:
        status = install(plan)
    if status == 0:
        print_next_steps(plan)
    return status


if __name__ == "__main__":
    os.chdir(REPO)
    sys.exit(main())
