import fnmatch
import os
import pathlib

import check.constants
import check.lexer
import check.model


def collect(root: pathlib.Path) -> list[tuple[str, pathlib.Path]]:
    """Walk ``root`` and return repository-relative paths and file paths."""
    patterns = _load_gitignore(root)
    entries: list[tuple[str, pathlib.Path]] = []

    for dirpath, dirnames, filenames in os.walk(root):
        directory = pathlib.Path(dirpath)

        try:
            parts = directory.relative_to(root).parts
        except ValueError:
            parts = ()

        dirnames[:] = sorted(
            name for name in dirnames if not _skip_directory(parts + (name,), patterns)
        )

        for name in sorted(filenames):
            file_parts = parts + (name,)

            if _ignored(file_parts, patterns):
                continue

            entries.append(("/".join(file_parts), directory / name))

    return entries


def load(rel: str, path: pathlib.Path) -> check.model._Source | None:
    """Read and lex one C or header file."""
    try:
        text = path.read_text(encoding="utf-8", errors="replace")
    except OSError:
        return None

    lines, tokens, comments, directives, includes = check.lexer.scan(text)

    return check.model._Source(
        path=rel,
        is_header=rel.endswith(".h"),
        text=text,
        lines=lines,
        tokens=tokens,
        comments=comments,
        directives=directives,
        includes=includes,
    )


def _load_gitignore(root: pathlib.Path) -> list[str]:
    try:
        text = (root / ".gitignore").read_text(encoding="utf-8")
    except OSError:
        return []

    return [
        line.strip()
        for line in text.splitlines()
        if line.strip() and not line.strip().startswith(("#", "!"))
    ]


def _skip_directory(parts: tuple[str, ...], patterns: list[str]) -> bool:
    if _ignored(parts, patterns):
        return True

    if parts in {("scripts", "build")}:
        return False

    for name in parts:
        if name == "generated" or name.startswith("cmake-build-"):
            return True

        if name in check.constants.SKIP_DIRS:
            return True

    return False


def _ignored(parts: tuple[str, ...], patterns: list[str]) -> bool:
    if not parts:
        return False

    rel = "/".join(parts)
    name = parts[-1]

    for pattern in patterns:
        target = pattern.strip("/")

        if not target:
            continue

        if pattern.startswith("/"):
            if fnmatch.fnmatch(rel, target) or rel.startswith(target + "/"):
                return True

            continue

        if "/" in target:
            if fnmatch.fnmatch(rel, target) or rel.startswith(target + "/"):
                return True

            continue

        if fnmatch.fnmatch(name, target):
            return True

    return False
