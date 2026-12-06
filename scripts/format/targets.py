import os
import pathlib
import sys

import format.constants
import format.model


def _in_skipped_directory(rel: tuple[str, ...]) -> bool:
    """Return True when a path component is skipped and not explicitly exempt."""
    for index, part in enumerate(rel):
        if part not in format.constants.SKIP_DIRS:
            continue

        if rel[: index + 1] in format.constants.SKIP_DIR_EXEMPTIONS:
            continue

        return True

    return False


def collect_targets(root: pathlib.Path) -> format.model._Targets:
    """Walk ``root`` once and split the format targets into their groups."""
    targets = format.model._Targets()

    for dirpath, _dirnames, filenames in os.walk(root):
        directory = pathlib.Path(dirpath)

        try:
            rel = directory.relative_to(root).parts
        except ValueError:
            rel = ()

        in_skipped_directory = _in_skipped_directory(rel)

        for name in filenames:
            path = directory / name
            group = _target_group(name)

            if name in format.constants.SKIP_FILES or in_skipped_directory:
                if group:
                    targets.skipped += 1

                continue

            if path.suffix in format.constants.SKIP_SUFFIXES:
                continue

            readable = _is_text_file(path)

            if group and readable:
                if group == "prettier":
                    parser = format.constants.PRETTIER_PARSERS[path.suffix.lower()]
                    targets.prettier.setdefault(parser, []).append(path)
                else:
                    getattr(targets, group).append(path)

            if readable:
                targets.text.append(path)

    for files in targets.groups():
        files.sort()

    targets.text.sort()
    return targets


def _target_group(name: str) -> str:
    """Return the group ``name`` belongs to, or ``""`` when nothing formats it."""
    suffix = pathlib.Path(name).suffix.lower()

    if suffix in format.constants.CLANG_EXTENSIONS:
        return "clang"

    if suffix in format.constants.SHADER_EXTENSIONS:
        return "shader"

    if (
        name in format.constants.CMAKE_FILENAMES
        or suffix in format.constants.CMAKE_EXTENSIONS
    ):
        return "cmake"

    if suffix in format.constants.PRETTIER_PARSERS:
        return "prettier"

    if suffix in format.constants.PYTHON_EXTENSIONS:
        return "python"

    return ""


def _is_text_file(path: pathlib.Path) -> bool:
    """Return True when ``path`` is small enough to be UTF-8 text without NULs."""
    try:
        if path.stat().st_size > format.constants.MAX_TEXT_BYTES:
            return False

        data = path.read_bytes()
    except OSError:
        return False

    if b"\x00" in data:
        return False

    try:
        data.decode("utf-8")
    except UnicodeError:
        return False

    return True


def _skip_without_config(root: pathlib.Path, targets: format.model._Targets) -> None:
    """Clear the groups whose explicit configuration file is missing."""
    if targets.clang and not (root / ".clang-format").is_file():
        sys.stderr.write("warning: .clang-format not found; skipping clang-format.\n")
        targets.clang = []

    if targets.cmake and not (root / ".cmake-format.json").is_file():
        sys.stderr.write(
            "warning: .cmake-format.json not found; skipping cmake-format.\n"
        )

        targets.cmake = []
