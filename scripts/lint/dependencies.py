import json
import pathlib
import shutil
import subprocess

import lint.common
import lint.constants


def scan(
    root: pathlib.Path, units: list[tuple[pathlib.Path, dict]], jobs: int
) -> dict[pathlib.Path, list[str]]:
    """Return each unit's dependency files (unit first), {} when unavailable."""
    tool = shutil.which(lint.constants.CLANG_SCAN_DEPS)

    if tool is None or not units:
        return {}

    cache_dir = root / lint.constants.BUILD_DIR / lint.constants.CACHE_DIR
    cache_dir.mkdir(parents=True, exist_ok=True)
    database = cache_dir / lint.constants.SCAN_DB
    output = cache_dir / lint.constants.SCAN_OUT

    entries = [
        {
            "directory": str(entry.get("directory", "")),
            "file": str(entry.get("file", "")),
            "command": str(entry.get("command", "")),
        }
        for _relative, entry in units
    ]

    database.write_text(json.dumps(entries), encoding="utf-8")

    command = [
        tool,
        "-format=make",
        f"-compilation-database={database}",
        "-j",
        str(jobs),
        "-o",
        str(output),
    ]

    result = subprocess.run(
        command,
        cwd=root,
        check=False,
        capture_output=True,
        text=True,
        encoding="utf-8",
        errors="replace",
    )

    if result.returncode != 0 or not output.is_file():
        return {}

    return _parse(root, output)


def _parse(root: pathlib.Path, path: pathlib.Path) -> dict[pathlib.Path, list[str]]:
    """Split the makefile blocks into per-unit dependency lists."""
    deps: dict[pathlib.Path, list[str]] = {}
    parts: list[str] = []

    def close() -> None:
        block = "".join(parts)

        parts.clear()
        _target, separator, rest = block.partition(":")

        if not separator or not rest.strip():
            return

        tokens = [
            token.replace("\\ ", " ")
            for token in lint.constants.DEP_SEPARATOR_PATTERN.split(rest.strip())
            if token
        ]

        if len(tokens) < 2:
            return

        relative = lint.common.project_relative(root, tokens[0])

        if relative is not None:
            deps[relative] = tokens

    for line in path.read_text(encoding="utf-8", errors="replace").splitlines():
        if line.endswith(" \\"):
            parts.append(line[:-2])
            parts.append(" ")
            continue

        parts.append(line)
        close()

    if parts:
        close()

    return deps
