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

    for dirpath, dirnames, filenames in os.walk(root):
        directory = pathlib.Path(dirpath)

        try:
            rel = directory.relative_to(root).parts
        except ValueError:
            rel = ()

        dirnames[:] = [
            name for name in dirnames if not _in_skipped_directory(rel + (name,))
        ]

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

            data = _read_text_file(path)

            if group and data is not None:
                if group == "prettier":
                    parser = format.constants.PRETTIER_PARSERS[path.suffix.lower()]
                    targets.prettier.setdefault(parser, []).append(path)
                else:
                    getattr(targets, group).append(path)

            if data is not None:
                targets.text.append(path)
                targets.text_data[path] = data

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


def _read_text_file(path: pathlib.Path) -> bytes | None:
    """Return ``path``'s bytes when it is small UTF-8 text without NULs."""
    try:
        if path.stat().st_size > format.constants.MAX_TEXT_BYTES:
            return None

        data = path.read_bytes()
    except OSError:
        return None

    if b"\x00" in data:
        return None

    try:
        data.decode("utf-8")
    except UnicodeError:
        return None

    return data


def _require_config(root: pathlib.Path, targets: format.model._Targets) -> None:
    """Exit with status 1 when a configured formatter's config file is missing."""
    required = (
        (".clang-format", targets.clang),
        (".cmake-format.json", targets.cmake),
    )

    for name, files in required:
        if files and not (root / name).is_file():
            sys.stderr.write(
                f"error: {root / name} not found; cannot format {len(files)} file(s).\n"
            )

            sys.stderr.write("       Run this script from the repository root.\n")
            sys.exit(1)
