import json
import pathlib
import shutil
import subprocess
import sys

import format.constants
import format.model


def clang_command(root: pathlib.Path, files: list[pathlib.Path]) -> list[str]:
    return [
        format.constants.CLANG_FORMAT,
        "-i",
        f"--style=file:{root / '.clang-format'}",
        *[str(path) for path in files],
    ]


def cmake_command(root: pathlib.Path, files: list[pathlib.Path]) -> list[str]:
    # `-c/--config-files` is nargs='+': close it with `-i` before the files.
    return [
        format.constants.CMAKE_FORMAT,
        "-c",
        str(root / ".cmake-format.json"),
        "-i",
        *[str(path) for path in files],
    ]


def python_command(root: pathlib.Path, files: list[pathlib.Path]) -> list[str]:
    """Build the black command for ``files``; black reads no configuration."""
    # ``root`` stays in the signature so every stage builds commands the same way.
    return [format.constants.BLACK, *[str(path) for path in files]]


def prettier_command(
    executable: str, parser: str, files: list[pathlib.Path]
) -> list[str]:
    return [
        executable,
        "--yes",
        format.constants.PRETTIER,
        "--write",
        "--parser",
        parser,
        "--tab-width",
        format.constants.PRETTIER_TAB_WIDTH,
        "--end-of-line",
        format.constants.PRETTIER_END_OF_LINE,
        *[str(path) for path in files],
    ]


def require_tools(targets: format.model._Targets) -> bool:
    """Return False, after reporting, if a needed formatter is missing from PATH."""
    required: list[str] = []

    if targets.clang:
        required.append(format.constants.CLANG_FORMAT)

    if targets.cmake:
        required.append(format.constants.CMAKE_FORMAT)

    if targets.python:
        required.append(format.constants.BLACK)

    if targets.prettier:
        required.append(format.constants.NPX)

    missing = [tool for tool in required if shutil.which(tool) is None]

    for tool in missing:
        sys.stderr.write(f"error: {tool} not found in PATH.\n")

    return not missing


def resolve_prettier() -> str:
    """Return the ``npx`` executable path that runs prettier."""
    return shutil.which(format.constants.NPX) or ""


def _run(
    command: list[str], cwd: pathlib.Path, capture: bool = True
) -> tuple[int, str]:
    """Execute ``command``, returning ``(returncode, combined output)``."""
    if capture:
        result = subprocess.run(
            command,
            cwd=cwd,
            check=False,
            stdout=subprocess.PIPE,
            stderr=subprocess.PIPE,
            text=True,
            encoding="utf-8",
            errors="replace",
        )

        return result.returncode, result.stdout + result.stderr

    result = subprocess.run(
        command,
        cwd=cwd,
        check=False,
        stdout=subprocess.DEVNULL,
        stderr=subprocess.DEVNULL,
    )

    return result.returncode, ""


def check_json(path: pathlib.Path) -> str:
    """Return why ``path`` is unusable JSON, or ``""`` when it parses."""
    try:
        json.loads(path.read_bytes().decode("utf-8-sig"))
    except (ValueError, UnicodeError, OSError) as error:
        return f"invalid JSON: {error}"

    return ""
