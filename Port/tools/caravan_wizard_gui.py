#!/usr/bin/env python3
"""Caravan build wizard, graphical: the same choices as caravan_wizard.py in a browser page.

    python3 Port/tools/caravan_wizard_gui.py            # opens the page in your browser
    python3 Port/tools/caravan_wizard_gui.py --no-browser --port 8765

Beyond the terminal wizard it edits the built-in settings files (the plugins'
TOML files, DATA.INI) with a TOML check as you type, restores a selection
backup (the JSON of caravan_wizard.py --save) and saves one into a folder.

Why a page and not Tk: Homebrew's and many Linux distributions' Pythons come
without tkinter, while every Python has http.server and every desktop a
browser; nothing needs installing. The server is a local tool, not a website:

- it listens on 127.0.0.1 only, and answers only requests whose Host is that
  address (a DNS-rebinding page cannot reach it under another name);
- every API call carries a random token, which only the page the wizard opened
  knows, so another site open in the browser cannot read files, write them or
  start a build (it can neither set the header nor read the token);
- it reads and writes the files the person picks, as the person who runs it,
  like the terminal wizard; it builds with the same commands (Plan.commands).
"""

from __future__ import annotations

import argparse
import contextlib
import io
import json
import os
import secrets
import shlex
import shutil
import subprocess
import sys
import tempfile
import threading
import webbrowser
import zipfile
from datetime import datetime
from http import HTTPStatus
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path, PurePosixPath
from urllib.parse import parse_qs, urlparse

sys.path.insert(0, str(Path(__file__).resolve().parent))
sys.dont_write_bytecode = True  # no __pycache__ in Port/tools from importing the wizard
import caravan_wizard as cw  # noqa: E402  (the wizard's capabilities, plan and selection format)

try:
    import tomllib  # Python 3.11+; older ones edit without the check
except ImportError:  # pragma: no cover
    tomllib = None

PAGE = Path(__file__).resolve().parent / "caravan_wizard_gui.html"
DEFAULTS = cw.REPO / "Port" / "features" / "defaults"
# Where your own settings files go by default: in the repository, ignored by
# git (.gitignore keeps only its README), so they stay out of commits.
IMPORT = cw.REPO / "import"
MAX_TEXT_FILE = 2 * 1024 * 1024  # the editor is for settings files, not data


class ApiError(Exception):
    """An error the page shows to the person, with the HTTP status it comes with."""

    def __init__(self, message: str, status: HTTPStatus = HTTPStatus.BAD_REQUEST) -> None:
        super().__init__(message)
        self.status = status


def default_file(entry: cw.BuiltInFile) -> Path | None:
    """Caravan's own file of a built-in setting, built in when none is picked."""
    if not entry.has_default:
        return None
    path = DEFAULTS / Path(entry.name).name
    return path if path.is_file() else None


def imported_files() -> dict[str, str]:
    """The settings files in import/ under their own names (import/Auras.toml ...), by CMake variable:
    the page builds these in when no path is given."""
    found = {}
    for entry in cw.BUILT_IN_FILES:
        path = IMPORT / Path(entry.name).name
        if path.is_file():
            found[entry.variable] = str(path)
    return found


def check_toml(text: str) -> dict:
    if tomllib is None:
        return {"ok": True, "checked": False}
    try:
        tomllib.loads(text)
    except tomllib.TOMLDecodeError as error:
        # 3.14 has lineno/colno; older ones only say "(at line N, column M)" in the message.
        line = getattr(error, "lineno", None)
        if line is None and "at line " in str(error):
            with contextlib.suppress(ValueError):
                line = int(str(error).split("at line ")[1].split(",")[0])
        return {"ok": False, "checked": True, "error": str(error), "line": line}
    return {"ok": True, "checked": True}


def read_text(path: Path) -> tuple[str, str]:
    """A settings file's text and its encoding: UTF-8, else Latin-1, which keeps any byte as it was."""
    if not path.is_file():
        raise ApiError(f"{path} is not a file", HTTPStatus.NOT_FOUND)
    if path.stat().st_size > MAX_TEXT_FILE:
        raise ApiError(f"{path} is larger than {MAX_TEXT_FILE // 1024} KiB; not a settings file?")
    data = path.read_bytes()
    try:
        return data.decode("utf-8"), "utf-8"
    except UnicodeDecodeError:
        return data.decode("latin-1"), "latin-1"


def under(path: Path, folder: Path) -> bool:
    return path.resolve().is_relative_to(folder.resolve())


# --- the page's selection <-> the wizard's Plan --------------------------------------------------

def plan_from(body: dict) -> cw.Plan:
    """The page's form as the terminal wizard's Plan: the same checks, the same CMake options."""
    keys = body.get("capabilities", [])
    if not isinstance(keys, list):
        raise ApiError('"capabilities" must be a list')
    try:
        enabled = cw.parse_capabilities(",".join(map(str, keys)))
    except SystemExit as error:
        raise ApiError(str(error)) from None
    enabled.sort(key=cw.CAPABILITIES.index)
    on = {capability.key for capability in enabled}

    built_in: dict[str, Path] = {}
    files = body.get("files", {}) or {}
    for entry in cw.BUILT_IN_FILES:
        text = str(files.get(entry.variable) or "").strip()
        if not text or entry.capability not in on:
            continue
        path = Path(text).expanduser().resolve()
        if not path.is_file():
            title = cw.capability_by_key(entry.capability).title
            raise ApiError(f"{title}: {path} is not a file")
        built_in[entry.variable] = path

    try:
        code_page = cw.code_page(str(body.get("text_code_page") or cw.DEFAULT_TEXT_CODE_PAGE))
        clientinfo = cw.parse_clientinfo_name(str(body.get("clientinfo_name") or cw.DEFAULT_CLIENTINFO_NAME))
    except argparse.ArgumentTypeError as error:
        raise ApiError(str(error)) from None

    preset = str(body.get("preset") or "")
    if not preset:
        raise ApiError("choose a compiler preset")
    build_dir = Path(str(body.get("build_dir") or "").strip() or cw.default_build_dir(preset)).expanduser()
    data_text = str(body.get("data_dir") or "").strip()
    data_dir = Path(data_text).expanduser() if data_text and cw.system_name() == "Darwin" else None
    return cw.Plan(preset, enabled, build_dir, bool(body.get("tests")), data_dir, built_in, code_page, clientinfo)


def selection_to_page(selection: cw.Selection) -> dict:
    return {
        "capabilities": [capability.key for capability in selection.enabled],
        "files": {variable: str(path) for variable, path in selection.built_in.items()},
        "text_code_page": selection.text_code_page or cw.DEFAULT_TEXT_CODE_PAGE,
        "clientinfo_name": selection.clientinfo_name or cw.DEFAULT_CLIENTINFO_NAME,
    }


# --- the build, one at a time, its output kept for the page to poll ------------------------------

class Build:
    def __init__(self) -> None:
        self.lock = threading.Lock()
        self.lines: list[str] = []
        self.running = False
        self.status: int | None = None
        self.process: subprocess.Popen | None = None
        self.stopped = False

    def log(self, text: str) -> None:
        with self.lock:
            self.lines.extend(text.rstrip("\n").split("\n"))

    def start(self, plan: cw.Plan) -> None:
        with self.lock:
            if self.running:
                raise ApiError("a build is already running", HTTPStatus.CONFLICT)
            self.lines, self.running, self.status, self.stopped = [], True, None, False
        threading.Thread(target=self._run, args=(plan,), daemon=True).start()

    def stop(self) -> None:
        with self.lock:
            self.stopped = True
            process = self.process
        if process is not None:
            stop_process_tree(process)

    def _run(self, plan: cw.Plan) -> None:
        status = 0
        try:
            for command in plan.commands():
                if self.stopped:
                    status = 130
                    break
                self.log("$ " + " ".join(shlex.quote(part) for part in command))
                try:
                    process = subprocess.Popen(command, cwd=cw.REPO, stdout=subprocess.PIPE,
                                               stderr=subprocess.STDOUT, text=True, errors="replace", bufsize=1,
                                               **NEW_PROCESS_GROUP)
                except OSError as error:
                    self.log(f"cannot run {command[0]}: {error}")
                    status = 2
                    break
                with self.lock:
                    self.process = process
                    stopped = self.stopped
                if stopped:  # Stop came between the check above and Popen
                    stop_process_tree(process)
                assert process.stdout is not None
                for line in process.stdout:
                    self.log(line)
                status = process.wait()
                with self.lock:
                    self.process = None
                if status != 0:
                    if self.stopped:
                        self.log("Stopped.")
                        status = 130  # what the page and a shell call an interrupted run
                    else:
                        self.log(f"Failed (exit code {status}).")
                    break
            if status == 0:
                # The terminal wizard's own steps, their messages into the log.
                output = io.StringIO()
                with contextlib.redirect_stdout(output), contextlib.redirect_stderr(output):
                    status = cw.install(plan)
                    if status == 0:
                        cw.print_next_steps(plan)
                self.log(output.getvalue())
        except Exception as error:  # the page must learn that the build ended, whatever happened
            self.log(f"Internal error: {error!r}")
            status = 1
        with self.lock:
            self.running, self.status = False, status


# cmake --build runs ninja, which runs the compilers: stopping cmake alone
# leaves them building (ninja is re-parented and carries on). Each command
# gets a process group of its own, and Stop ends the whole group.
if os.name == "nt":
    NEW_PROCESS_GROUP = {"creationflags": subprocess.CREATE_NEW_PROCESS_GROUP}
else:
    NEW_PROCESS_GROUP = {"start_new_session": True}


def stop_process_tree(process: subprocess.Popen) -> None:
    if process.poll() is not None:
        return
    if os.name == "nt":
        # taskkill /T ends the children too; CTRL_BREAK would ask nicely, but
        # MSBuild and cl ignore it often enough that it is not worth the wait.
        subprocess.run(["taskkill", "/F", "/T", "/PID", str(process.pid)], capture_output=True)
        return
    import signal
    with contextlib.suppress(ProcessLookupError):
        os.killpg(process.pid, signal.SIGTERM)


# --- HTTP ----------------------------------------------------------------------------------------

class Handler(BaseHTTPRequestHandler):
    server: "WizardServer"

    def log_message(self, format: str, *args: object) -> None:  # quiet: the page shows what matters
        if self.server.verbose:
            super().log_message(format, *args)

    def _send(self, status: HTTPStatus, body: bytes, content_type: str) -> None:
        self.send_response(status)
        self.send_header("Content-Type", content_type)
        self.send_header("Content-Length", str(len(body)))
        self.send_header("Cache-Control", "no-store")
        self.send_header("X-Content-Type-Options", "nosniff")
        self.send_header("Referrer-Policy", "no-referrer")
        self.end_headers()
        self.wfile.write(body)

    def _json(self, value: object, status: HTTPStatus = HTTPStatus.OK) -> None:
        self._send(status, json.dumps(value).encode("utf-8"), "application/json; charset=utf-8")

    def _host_ok(self) -> bool:
        port = self.server.server_address[1]
        return self.headers.get("Host", "") in (f"127.0.0.1:{port}", f"localhost:{port}")

    def do_GET(self) -> None:
        self._dispatch("GET")

    def do_POST(self) -> None:
        self._dispatch("POST")

    def _dispatch(self, method: str) -> None:
        if not self._host_ok():
            self._send(HTTPStatus.FORBIDDEN, b"wrong host", "text/plain")
            return
        url = urlparse(self.path)
        query = {key: values[-1] for key, values in parse_qs(url.query).items()}
        if method == "GET" and url.path == "/":
            # The token is in the address the wizard opened; without it, no page.
            if not secrets.compare_digest(query.get("t", ""), self.server.token):
                self._send(HTTPStatus.FORBIDDEN, b"Open the address the wizard printed.", "text/plain")
                return
            page = PAGE.read_text(encoding="utf-8")
            csp = "default-src 'none'; script-src 'unsafe-inline'; style-src 'unsafe-inline'; connect-src 'self'"
            body = page.encode("utf-8")
            self.send_response(HTTPStatus.OK)
            self.send_header("Content-Type", "text/html; charset=utf-8")
            self.send_header("Content-Length", str(len(body)))
            self.send_header("Content-Security-Policy", csp)
            self.send_header("Cache-Control", "no-store")
            self.end_headers()
            self.wfile.write(body)
            return
        if not url.path.startswith("/api/"):
            self._send(HTTPStatus.NOT_FOUND, b"not found", "text/plain")
            return
        if not secrets.compare_digest(self.headers.get("X-Caravan-Token", ""), self.server.token):
            self._json({"error": "missing or wrong token"}, HTTPStatus.FORBIDDEN)
            return
        body: dict = {}
        if method == "POST":
            try:
                length = int(self.headers.get("Content-Length", "0"))
                body = json.loads(self.rfile.read(length) or b"{}")
                if not isinstance(body, dict):
                    raise ValueError
            except ValueError:
                self._json({"error": "the request is not a JSON object"}, HTTPStatus.BAD_REQUEST)
                return
        route = getattr(self, f"api_{method.lower()}_{url.path[5:].replace('/', '_').replace('-', '_')}", None)
        if route is None:
            self._json({"error": f"no {method} {url.path}"}, HTTPStatus.NOT_FOUND)
            return
        try:
            self._json(route(query if method == "GET" else body))
        except ApiError as error:
            self._json({"error": str(error)}, error.status)
        except OSError as error:
            self._json({"error": f"{error.filename or ''}: {error.strerror or error}".lstrip(": ")},
                       HTTPStatus.BAD_REQUEST)

    # --- what the page starts from ---

    def api_get_state(self, _: dict) -> dict:
        presets = cw.available_presets()
        start = self.server.start
        return {
            "system": cw.system_name(),
            "repo": str(cw.REPO),
            "home": str(Path.home()),
            "import_dir": str(IMPORT),
            "sep": os.sep,
            "presets": presets,
            "build_dirs": {preset: str(cw.default_build_dir(preset)) for preset in presets},
            "groups": [name for name, _ in cw.CAPABILITY_GROUPS],
            "capabilities": [
                {"key": c.key, "option": c.option, "title": c.title, "summary": c.summary,
                 "description": c.description, "recommended": c.recommended, "group": c.group}
                for c in cw.CAPABILITIES
            ],
            "files": [
                {"capability": e.capability, "variable": e.variable, "name": Path(e.name).name,
                 "question": e.question, "default": str(default_file(e) or ""), "toml": e.name.endswith(".toml")}
                for e in cw.BUILT_IN_FILES
            ],
            "defaults": {"text_code_page": cw.DEFAULT_TEXT_CODE_PAGE, "clientinfo_name": cw.DEFAULT_CLIENTINFO_NAME},
            "selection": selection_to_page(start),
            "loaded_from": self.server.loaded_from,
            "toml_check": tomllib is not None,
            "imports": imported_files(),
        }

    # --- files and folders ---

    def api_get_ls(self, query: dict) -> dict:
        """A folder's entries for the page's file picker (the browser's own cannot give a path)."""
        text = query.get("path") or str(Path.home())
        path = Path(text).expanduser().resolve()
        while not path.is_dir() and path != path.parent:  # a typed path that is gone: its nearest folder
            path = path.parent
        entries = []
        with os.scandir(path) as scan:
            for item in scan:
                if item.name.startswith(".") and query.get("hidden") != "1":
                    continue
                with contextlib.suppress(OSError):
                    entries.append({"name": item.name, "dir": item.is_dir()})
        entries.sort(key=lambda entry: (not entry["dir"], entry["name"].lower()))
        places = [("Import", IMPORT), ("Home", Path.home()), ("Caravan", cw.REPO), ("Defaults", DEFAULTS)]
        return {"path": str(path), "parent": str(path.parent) if path.parent != path else None,
                "sep": os.sep, "entries": entries,
                "places": [{"name": name, "path": str(place)} for name, place in places if place.is_dir()]}

    def api_get_file(self, query: dict) -> dict:
        path = Path(query.get("path", "")).expanduser().resolve()
        text, encoding = read_text(path)
        return {"path": str(path), "text": text, "encoding": encoding,
                "is_default": under(path, DEFAULTS)}

    def api_post_file(self, body: dict) -> dict:
        """Save the editor's text. Caravan's defaults are not overwritten from here: they are the
        repository's files, built into everyone's client; an edit is saved as your own copy."""
        path = Path(str(body.get("path", ""))).expanduser()
        if not path.is_absolute() or not path.name:
            raise ApiError("give the file's full path")
        path = path.resolve()
        if under(path, DEFAULTS):
            raise ApiError("Caravan's default files are not changed here: use Save as to keep your own copy")
        text = str(body.get("text", ""))
        if path.suffix.lower() == ".toml" and not body.get("force"):
            result = check_toml(text)
            if not result["ok"]:
                return {"saved": False, "check": result}
        if path.exists() and not body.get("overwrite") and body.get("new"):
            raise ApiError(f"{path} exists", HTTPStatus.CONFLICT)
        if not path.parent.is_dir():
            raise ApiError(f"{path.parent} is not a folder")
        encoding = "latin-1" if body.get("encoding") == "latin-1" else "utf-8"
        with open(path, "w", encoding=encoding, newline="") as file:
            file.write(text)
        return {"saved": True, "path": str(path)}

    def api_post_check_toml(self, body: dict) -> dict:
        return check_toml(str(body.get("text", "")))

    # --- selection backups (the terminal wizard's --save / --load JSON) ---

    def api_post_selection_restore(self, body: dict) -> dict:
        """A backup: a zip (selection.json and the import/ folder), or the selection JSON alone."""
        path = Path(str(body.get("path", ""))).expanduser().resolve()
        if not path.is_file():
            raise ApiError(f"{path} is not a file")
        if zipfile.is_zipfile(path):
            selection, restored = restore_zip(path, str(body.get("conflicts", "")))
        else:
            selection, restored = load(path), []
        return {"selection": selection_to_page(selection), "path": str(path), "restored": restored}

    def api_post_selection_save(self, body: dict) -> dict:
        """A zip of the selection and the import/ folder; a name ending in .json saves the selection alone."""
        folder = Path(str(body.get("folder", ""))).expanduser()
        name = str(body.get("name", "")).strip() or backup_name()
        if not folder.is_absolute():
            raise ApiError("choose a folder")
        if "/" in name or "\\" in name or name in (".", ".."):
            raise ApiError("the file name must not contain a folder")
        if not name.lower().endswith((".json", ".zip")):
            name += ".zip"
        if not folder.is_dir():
            raise ApiError(f"{folder} is not a folder")
        path = (folder / name).resolve()
        if path.exists() and not body.get("overwrite"):
            raise ApiError(f"{path} exists", HTTPStatus.CONFLICT)
        plan = plan_from(body)
        if path.suffix.lower() == ".json":
            with contextlib.redirect_stdout(io.StringIO()):  # it prints for the terminal wizard
                cw.save_selection(plan, path)
            return {"path": str(path), "files": []}
        return {"path": str(path), "files": save_zip(plan, path)}

    def api_get_imports(self, _: dict) -> dict:
        return {"imports": imported_files()}

    def api_get_backup_name(self, _: dict) -> dict:
        return {"name": backup_name()}

    # --- plan and build ---

    def api_post_plan(self, body: dict) -> dict:
        plan = plan_from(body)
        return {"commands": [" ".join(shlex.quote(part) for part in command) for command in plan.commands()],
                "definitions": plan.cmake_definitions(), "build_dir": str(plan.build_dir)}

    def api_post_build(self, body: dict) -> dict:
        if cw.shutil.which("cmake") is None:
            raise ApiError("cmake was not found on PATH")
        self.server.build.start(plan_from(body))
        return {"started": True}

    def api_get_build(self, query: dict) -> dict:
        build = self.server.build
        since = int(query.get("since", "0") or 0)
        with build.lock:
            return {"running": build.running, "status": build.status, "lines": build.lines[since:],
                    "next": len(build.lines)}

    def api_post_build_stop(self, _: dict) -> dict:
        self.server.build.stop()
        return {"stopping": True}

    def api_post_quit(self, _: dict) -> dict:
        self.server.build.stop()
        threading.Thread(target=self.server.shutdown, daemon=True).start()
        return {"bye": True}


def backup_name() -> str:
    return f"caravan-backup-{datetime.now():%Y%m%d-%H%M%S}.zip"


# --- backup zips ---------------------------------------------------------------------------------
#
# A backup zip is the selection JSON (caravan_wizard.py's --save format) with
# the import/ folder beside it:
#
#     selection.json        "files": {"aura-limits": "import/Auras.toml", ...}
#     import/Auras.toml ...
#
# so it restores on another machine or clone: the files go into that
# repository's import/, and the selection points at them there. A file the
# selection builds in from outside import/ is packed into the zip's import/
# too, so the backup holds everything the build needs.

SELECTION_NAME = "selection.json"
MAX_BACKUP = 64 * 1024 * 1024  # unpacked; settings files are small, this only stops a zip bomb


def import_contents() -> list[Path]:
    """The files of import/ that a backup keeps: all but its README and hidden files (.DS_Store)."""
    if not IMPORT.is_dir():
        return []
    return sorted(path for path in IMPORT.rglob("*")
                  if path.is_file() and path.name != "README.md"
                  and not any(part.startswith(".") for part in path.relative_to(IMPORT).parts))


def save_zip(plan: cw.Plan, path: Path) -> list[str]:
    with tempfile.TemporaryDirectory(prefix="caravan-backup-") as temp:
        stage = Path(temp)
        staged_import = stage / "import"
        staged_import.mkdir()
        for file in import_contents():
            target = staged_import / file.relative_to(IMPORT)
            target.parent.mkdir(parents=True, exist_ok=True)
            shutil.copy2(file, target)
        # The selection's files, as the staged copies; one from elsewhere joins them under its name.
        built_in: dict[str, Path] = {}
        for variable, file in plan.built_in.items():
            if under(file, IMPORT):
                built_in[variable] = staged_import / file.resolve().relative_to(IMPORT.resolve())
                continue
            target = staged_import / file.name
            counter = 2
            while target.exists() and target.read_bytes() != file.read_bytes():
                target = staged_import / f"{file.stem}-{counter}{file.suffix}"
                counter += 1
            shutil.copy2(file, target)
            built_in[variable] = target
        staged_plan = cw.Plan(plan.preset, plan.enabled, plan.build_dir, plan.run_tests, plan.data_dir,
                              built_in, plan.text_code_page, plan.clientinfo_name)
        with contextlib.redirect_stdout(io.StringIO()):
            cw.save_selection(staged_plan, stage / SELECTION_NAME)
        # Written beside the target, then moved over it: a failed save leaves an older backup whole.
        partial = path.with_name(path.name + ".partial")
        with zipfile.ZipFile(partial, "w", zipfile.ZIP_DEFLATED) as archive:
            archive.write(stage / SELECTION_NAME, SELECTION_NAME)
            for file in sorted(staged_import.rglob("*")):
                if file.is_file():
                    archive.write(file, file.relative_to(stage).as_posix())
        os.replace(partial, path)
        return sorted(file.relative_to(stage).as_posix() for file in staged_import.rglob("*") if file.is_file())


def load(path: Path) -> cw.Selection:
    try:
        return cw.load_selection(path)
    except SystemExit as error:
        raise ApiError(str(error).removeprefix("--load: ")) from None


def restore_zip(path: Path, conflicts: str) -> tuple[cw.Selection, list[str]]:
    """Unpack a backup zip's import/ into the repository's, and its selection pointing there.

    conflicts: a file of import/ that the zip has with other content is replaced
    with "replace", kept with "keep", and otherwise the restore stops (HTTP 409)
    naming them, so the page can ask."""
    with zipfile.ZipFile(path) as archive:
        members = []
        total = 0
        for info in archive.infolist():
            if info.is_dir():
                continue
            name = PurePosixPath(info.filename.replace("\\", "/"))
            # Only selection.json and import/...: no absolute paths, no "..", nothing else
            # (a zip is data from wherever it came from).
            if name.is_absolute() or ".." in name.parts or not (
                    str(name) == SELECTION_NAME or (len(name.parts) > 1 and name.parts[0] == "import")):
                continue
            total += info.file_size
            members.append((info, name))
        if not any(str(name) == SELECTION_NAME for _, name in members):
            raise ApiError(f"{path.name} is not a Caravan backup (no {SELECTION_NAME})")
        if total > MAX_BACKUP:
            raise ApiError(f"{path.name} unpacks to more than {MAX_BACKUP // (1024 * 1024)} MiB; not a backup?")

        with tempfile.TemporaryDirectory(prefix="caravan-restore-") as temp:
            stage = Path(temp)
            for info, name in members:
                target = stage.joinpath(*name.parts)
                target.parent.mkdir(parents=True, exist_ok=True)
                with archive.open(info) as source, open(target, "wb") as out:
                    shutil.copyfileobj(source, out)
            selection = load(stage / SELECTION_NAME)  # checks it before import/ is touched

            staged_import = stage / "import"
            files = sorted(file for file in staged_import.rglob("*") if file.is_file()) if staged_import.is_dir() else []
            different = [file.relative_to(staged_import).as_posix() for file in files
                         if (IMPORT / file.relative_to(staged_import)).is_file()
                         and (IMPORT / file.relative_to(staged_import)).read_bytes() != file.read_bytes()]
            if different and conflicts not in ("replace", "keep"):
                raise ApiError("import/ has other versions of: " + ", ".join(different), HTTPStatus.CONFLICT)
            restored = []
            for file in files:
                relative = file.relative_to(staged_import)
                target = IMPORT / relative
                if relative.as_posix() in different and conflicts == "keep":
                    continue
                if target.is_file() and target.read_bytes() == file.read_bytes():
                    continue  # the same already: left alone, with its own date
                target.parent.mkdir(parents=True, exist_ok=True)
                shutil.copy2(file, target)
                restored.append(relative.as_posix())
            # The selection's staged paths, as their places in the repository's import/.
            for variable, file in list(selection.built_in.items()):
                if under(file, staged_import):
                    selection.built_in[variable] = IMPORT / file.resolve().relative_to(staged_import.resolve())
    return selection, restored


class WizardServer(ThreadingHTTPServer):
    daemon_threads = True

    def __init__(self, port: int, start: cw.Selection, loaded_from: str, verbose: bool) -> None:
        super().__init__(("127.0.0.1", port), Handler)
        self.token = secrets.token_urlsafe(24)
        self.build = Build()
        self.start = start
        self.loaded_from = loaded_from
        self.verbose = verbose


def main() -> int:
    parser = argparse.ArgumentParser(description="Caravan's build wizard in a browser page (local only).")
    parser.add_argument("--port", type=int, default=0, help="port on 127.0.0.1 (default: any free one)")
    parser.add_argument("--no-browser", action="store_true", help="print the address instead of opening it")
    parser.add_argument("--load", metavar="FILE",
                        help="start from this selection (caravan_wizard.py --save); default: what the default "
                             "build folder was last built with, else the recommended set")
    parser.add_argument("--verbose", action="store_true", help="log every request")
    args = parser.parse_args()

    if args.load:
        try:
            start = cw.load_selection(Path(args.load).expanduser())
        except SystemExit as error:
            print(error, file=sys.stderr)
            return 2
        loaded_from = str(Path(args.load).expanduser().resolve())
    else:
        # Start from what the default build folder was last built with (the
        # page builds there unless told otherwise), so restarting the wizard
        # and building again keeps the capabilities ticked last time; without
        # such a build, from the recommended set.
        presets = cw.available_presets()
        build_dir = cw.default_build_dir(presets[0]) if presets else None
        previous = cw.selection_from_cache(build_dir) if build_dir is not None else None
        if previous is not None:
            start = previous
            loaded_from = str(build_dir / "CMakeCache.txt")
            print(f"Starting from the last build in {build_dir}")
        else:
            start = cw.Selection(cw.recommended_capabilities())
            loaded_from = ""

    IMPORT.mkdir(exist_ok=True)  # a fresh clone has only the README if anything; a removed folder comes back
    server = WizardServer(args.port, start, loaded_from, args.verbose)
    address = f"http://127.0.0.1:{server.server_address[1]}/?t={server.token}"
    print("Caravan build wizard: " + address)
    print("Keep this terminal open while you use the page; Ctrl+C (or Quit on the page) stops it.", flush=True)
    if not args.no_browser:
        webbrowser.open(address)
    try:
        server.serve_forever()
    except KeyboardInterrupt:
        print()
    finally:
        server.build.stop()
        server.server_close()
    return 0


if __name__ == "__main__":
    os.chdir(cw.REPO)
    sys.exit(main())
