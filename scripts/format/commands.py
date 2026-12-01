from __future__ import annotations
from json import loads
from pathlib import Path
from shutil import which
from subprocess import DEVNULL, PIPE, run as subprocess_run
from sys import stderr

from format.constants import (
    BLACK,
    CLANG_FORMAT,
    CMAKE_FORMAT,
    NPX,
    PRETTIER,
    PRETTIER_END_OF_LINE,
    PRETTIER_TAB_WIDTH,
)

from format.model import _Targets


def clang_command(root: Path, files: list[Path]) -> list[str]:
    return [
        CLANG_FORMAT,
        "-i",
        f"--style=file:{root / '.clang-format'}",
        *[str(path) for path in files],
    ]


def cmake_command(root: Path, files: list[Path]) -> list[str]:
    # `-c/--config-files` is nargs='+': close it with `-i` before the files.
    return [
        CMAKE_FORMAT,
        "-c",
        str(root / ".cmake-format.json"),
        "-i",
        *[str(path) for path in files],
    ]


def python_command(root: Path, files: list[Path]) -> list[str]:
    """Build the black command for ``files``; black reads no configuration."""
    # ``root`` stays in the signature so every stage builds commands the same way.
    return [BLACK, *[str(path) for path in files]]


def prettier_command(executable: str, parser: str, files: list[Path]) -> list[str]:
    return [
        executable,
        "--yes",
        PRETTIER,
        "--write",
        "--parser",
        parser,
        "--tab-width",
        PRETTIER_TAB_WIDTH,
        "--end-of-line",
        PRETTIER_END_OF_LINE,
        *[str(path) for path in files],
    ]


def require_tools(targets: _Targets) -> bool:
    """Return False, after reporting, if a needed formatter is missing from PATH."""
    required: list[str] = []

    if targets.clang:
        required.append(CLANG_FORMAT)

    if targets.cmake:
        required.append(CMAKE_FORMAT)

    if targets.python:
        required.append(BLACK)

    if targets.prettier:
        required.append(NPX)

    missing = [tool for tool in required if which(tool) is None]

    for tool in missing:
        stderr.write(f"error: {tool} not found in PATH.\n")

    return not missing


def resolve_prettier() -> str:
    """Return the ``npx`` executable path that runs prettier."""
    return which(NPX) or ""


def _run(command: list[str], cwd: Path, capture: bool = True) -> tuple[int, str]:
    """Execute ``command``, returning ``(returncode, combined output)``."""
    if capture:
        result = subprocess_run(
            command,
            cwd=cwd,
            check=False,
            stdout=PIPE,
            stderr=PIPE,
            text=True,
            encoding="utf-8",
            errors="replace",
        )

        return result.returncode, result.stdout + result.stderr

    result = subprocess_run(
        command,
        cwd=cwd,
        check=False,
        stdout=DEVNULL,
        stderr=DEVNULL,
    )

    return result.returncode, ""


def check_json(path: Path) -> str:
    """Return why ``path`` is unusable JSON, or ``""`` when it parses."""
    try:
        loads(path.read_bytes().decode("utf-8-sig"))
    except (ValueError, UnicodeError, OSError) as error:
        return f"invalid JSON: {error}"

    return ""
